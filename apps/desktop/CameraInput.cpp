#include "CameraInput.hpp"
#include "Director.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <ks.h>
#include <ksmedia.h>

CameraInput::CameraInput(Startup startup, QObject* parent, QString helper) :
    QObject(parent), testing_(startup!=Startup::Normal) {
    shotPresets_=cst::DefaultShots;
    exe_=helper.isEmpty() ? QCoreApplication::applicationDirPath()+"/camera_input.exe" : helper;
    retry_.setSingleShot(true); debounce_.setSingleShot(true);
    qualitySync_.setSingleShot(true);
    qualitySave_.setSingleShot(true);
    connect(&qualitySync_,&QTimer::timeout,this,&CameraInput::writeControls);
    connect(&qualitySave_,&QTimer::timeout,this,&CameraInput::save);
    connect(&retry_,&QTimer::timeout,this,&CameraInput::start);
    connect(&periodic_,&QTimer::timeout,this,&CameraInput::refresh);
    connect(&debounce_,&QTimer::timeout,this,[this] { refresh(); });
    connect(&scan_,&QProcess::finished,this,[this](int code,QProcess::ExitStatus) {
        auto report=QJsonDocument::fromJson(scan_.readAllStandardOutput().trimmed()).object();
        if (code || !report.contains("devices")) {
            if (!worker_) { status_="Device scan failed"; emit changed(); }
            return;
        }
        auto available=report["devices"].toArray().toVariantList();
        const auto selected=[this](const QVariant& v) {
            return v.toMap()["link"].toString().compare(link_,Qt::CaseInsensitive)==0;
        };
        bool present=std::any_of(available.cbegin(),available.cend(),selected);
        // USB enumeration can be incomplete during a background refresh.
        // The worker's frames and watchdog determine if an open stream is healthy.
        if (worker_) {
            const auto current=std::find_if(devices_.cbegin(),devices_.cend(),selected);
            if (!present && current!=devices_.cend()) available.push_back(*current);
            devices_=std::move(available);
            emit changed();
            return;
        }
        devices_=std::move(available);
        if (!present && active_ && !hardwareKey_.isEmpty()) {
            QStringList matches;
            for (const auto& v : devices_) if (v.toMap()["hardwareKey"].toString()==hardwareKey_) matches<<v.toMap()["link"].toString();
            if (matches.size()==1) {
                link_=matches.front(); present=true; save();
            }
        }
        if (active_ && !present) {
            retry_.stop(); attempts_=auto_?0:1; status_="Preferred camera disconnected";
        } else if (active_ && !retry_.isActive() && (auto_ || attempts_==0)) start();
        emit changed();
    });
    connect(&scan_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart && !worker_) { status_=scan_.errorString(); emit changed(); }
    });
    connect(&watch_,&QTimer::timeout,this,[this] {
        if (worker_ && health_.elapsed()>(live_?2200:10000)) {
            lastError_=live_?"No fresh video · possible signal loss":"Camera open timed out";
            worker_->kill();
        }
    });
    if (startup==Startup::Disabled) return;
    QFile file(settingsPath());
    if (!testing_ && file.open(QIODevice::ReadOnly)) {
        auto o=QJsonDocument::fromJson(file.readAll()).object();
        if (o["schema"].toInt()==1) {
            readSettings(o);
            active_=o["active"].toBool() && !link_.isEmpty(); auto_=o["reconnect"].toBool(true);
            profiles_=o["profiles"].toObject();
            profileName_=o["profileName"].toString();
        }
    }
    CM_NOTIFY_FILTER filter{}; filter.cbSize=sizeof(filter); filter.FilterType=CM_NOTIFY_FILTER_TYPE_DEVICEINTERFACE;
    filter.u.DeviceInterface.ClassGuid=KSCATEGORY_VIDEO_CAMERA;
    CM_Register_Notification(&filter,this,notification,&notification_);
    DEVICE_NOTIFY_SUBSCRIBE_PARAMETERS powerCallback{powerNotification,this};
    PowerRegisterSuspendResumeNotification(DEVICE_NOTIFY_CALLBACK,&powerCallback,&power_);
    periodic_.start(8000); watch_.start(250); refresh();
}
CameraInput::~CameraInput() {
    if (qualitySave_.isActive()) save();
    if (notification_) CM_Unregister_Notification(notification_);
    if (power_) PowerUnregisterSuspendResumeNotification(power_);
    closeWorker();
    if (scan_.state()!=QProcess::NotRunning) { scan_.kill(); scan_.waitForFinished(1000); }
}
DWORD CALLBACK CameraInput::notification(HCMNOTIFICATION,void* ctx,CM_NOTIFY_ACTION,PCM_NOTIFY_EVENT_DATA,DWORD) {
    auto* self=static_cast<CameraInput*>(ctx);
    QMetaObject::invokeMethod(self,[self] { self->debounce_.start(400); },Qt::QueuedConnection);
    return ERROR_SUCCESS;
}
ULONG CALLBACK CameraInput::powerNotification(void* ctx,ULONG event,void*) {
    if (event==PBT_APMRESUMEAUTOMATIC) {
        auto* self=static_cast<CameraInput*>(ctx);
        QMetaObject::invokeMethod(self,[self] {
            if (self->worker_) self->health_.restart();
            self->refresh();
        },Qt::QueuedConnection);
    }
    return ERROR_SUCCESS;
}
QString CameraInput::settingsPath() const {
    auto d=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(d); return d+"/input.json";
}
void CameraInput::save() {
    if (testing_) return;
    QSaveFile f(settingsPath());
    if (f.open(QIODevice::WriteOnly)) {
        auto settings=inputSettings();
        settings["schema"]=1;
        settings["active"]=active_;
        settings["profiles"]=profiles_;
        settings["profileName"]=profileName_;
        f.write(QJsonDocument(settings).toJson());
        f.commit();
    }
}
void CameraInput::refresh() {
    if (scan_.state()==QProcess::NotRunning) scan_.start(exe_,{"--list"});
}
QStringList CameraInput::audioInputs() const {
    for (const auto& device : devices_) {
        const auto info = device.toMap();
        if (info["link"].toString().compare(link_, Qt::CaseInsensitive) == 0)
            return info["audioInputs"].toStringList();
    }
    return {};
}
void CameraInput::closeWorker() {
    if (!worker_) return;
    auto* old=worker_; worker_=nullptr; live_=false; old->disconnect(this);
    clearTracking();
    if (old->state()!=QProcess::NotRunning) { old->kill(); }
    if (old->state()==QProcess::NotRunning) old->deleteLater();
    else connect(old,&QProcess::finished,old,&QObject::deleteLater);
}
void CameraInput::writeControls() {
    if (!controls_.isValid()) return;
    QSaveFile file(controls_.filePath("tracking.json"));
    if (!file.open(QIODevice::WriteOnly)) return;
    file.write(QJsonDocument(QJsonObject{{"revision",++revision_},{"selection",selection_},
        {"enabled",tracking_},{"zoom",maxZoom_},{"movementThreshold",movementThreshold_},{"centerSubject",centerSubject_},
        {"picking",picking_},{"zoneEditing",editingZone_},{"stageZone",cst::encodeRect(stageZone_)},
        {"shotMode",shotMode_},{"shotCrop",cst::encodeRect(shotCrop_)},{"restoreLock",recoveryLock_},
        {"videoQuality",videoQuality_.write()},
        {"personFrame",personFrame_},{"personIndex",personIndex_}}).toJson(QJsonDocument::Compact));
    file.commit();
}
void CameraInput::clearTracking(bool resetZoom) {
    boxes_.clear();
    if (resetZoom) appliedZoom_=1;
    trackingStatus_.clear();
    picking_=pickerReady_=subjectLocked_=selectionPending_=false;
    editingZone_=false;
    pickerNotice_.clear();
    personFrame_=personIndex_=-1;
    ++selection_;
    emit trackingChanged();
}
void CameraInput::setTracking(bool enabled) {
    if (tracking_==enabled) return;
    tracking_=enabled;
    recoveryLock_={};
    if (!enabled) shotMode_.clear();
    clearTracking(false);
    writeControls();
    save();
}
void CameraInput::setMaxZoom(double zoom) {
    maxZoom_=std::clamp(zoom,1.0,2.0);
    writeControls(); save(); emit trackingChanged();
}
void CameraInput::setMovementThreshold(double threshold) {
    movementThreshold_=std::clamp(threshold,0.65,1.40);
    writeControls(); save(); emit trackingChanged();
}
void CameraInput::setCenterSubject(bool enabled) {
    if (centerSubject_ == enabled) return;
    centerSubject_ = enabled;
    writeControls();
    save();
    emit trackingChanged();
}
void CameraInput::setPicking(bool enabled) {
    if (picking_==enabled || (enabled && (!worker_ || !tracking_ || !live_ || editingZone_))) return;
    picking_=enabled;
    boxes_.clear();
    pickerNotice_.clear();
    writeControls();
    emit trackingChanged();
}
void CameraInput::lockPerson(int frame, int index) {
    if (!worker_ || !tracking_ || !live_ || editingZone_ || picking_!=pickerReady_ || selectionPending_) return;
    personFrame_=frame; personIndex_=index; ++selection_;
    selectionPending_=true;
    writeControls();
    emit trackingChanged();
}
int CameraInput::subjectCapacity() const { return cst::MaxPeople; }
void CameraInput::resetSubject() {
    personFrame_=personIndex_=-1; ++selection_;
    selectionPending_=false;
    pickerNotice_.clear();
    recoveryLock_={};
    writeControls();
}
void CameraInput::selectCamera(const QString& link) {
    if (link.isEmpty()) return;
    for (const auto& v : devices_) if (v.toMap()["link"].toString()==link) {
        if (link!=link_) {
            mode_="auto"; modes_.clear();
            recoveryLock_={};
            shotMode_.clear();
            programCrop_=cst::WideShot;
        }
        hardwareKey_=v.toMap()["hardwareKey"].toString(); link_=link; reconnect(); return;
    }
}
void CameraInput::selectMode(const QString& mode) { mode_=mode; reconnect(); }
void CameraInput::reconnect() {
    if (link_.isEmpty()) return;
    closeWorker(); retry_.stop(); attempts_=0; active_=true; save(); start();
}
void CameraInput::stop() {
    active_=false; retry_.stop(); closeWorker(); recoveryLock_={}; shotMode_.clear();
    status_="Camera stopped"; save(); emit changed(); emit trackingChanged();
}
void CameraInput::setAutomatic(bool value) {
    auto_=value;
    if (!auto_) retry_.stop(); else if (active_ && !worker_) refresh();
    save(); emit changed();
}
void CameraInput::schedule() {
    clearTracking();
    ++attempts_;
    status_=lastError_.isEmpty()?"Camera stopped delivering video":lastError_;
    if (active_ && auto_) {
        constexpr int delays[]={1,2,4,8,15,30};
        int delay=delays[std::min(attempts_-1,5)];
        status_+=QString(" · retry in %1 s").arg(delay); retry_.start(delay*1000);
    }
    if (active_) refresh();
    emit changed();
}
void CameraInput::start() {
    if (!active_ || worker_) return;
    lastError_.clear(); live_=false; status_="Opening preferred camera"; health_.restart();
    writeControls();
    auto* p=new QProcess(this); worker_=p;
    connect(p,&QProcess::readyReadStandardOutput,this,[this,p] {
        while (p->canReadLine()) {
            auto o=QJsonDocument::fromJson(p->readLine()).object();
            if (o.contains("modes")) { modes_=o["modes"].toArray().toVariantList(); emit changed(); }
            if (o.contains("error")) lastError_=o["error"].toString();
            if (o.contains("frames")) {
                health_.restart(); attempts_=0;
                if (!live_) { live_=true; status_="Camera live"; emit changed(); }
                pickerReady_=o["picking"].toBool();
                boxes_=(picking_ || editingZone_)==pickerReady_ ? o["boxes"].toArray().toVariantList() : QVariantList{};
                subjectLocked_=o["subjectLocked"].toBool();
                programCrop_=cst::decodeShot(o["programCrop"]);
                previewViewport_=cst::decodeRect(o["sourceViewport"]);
                const auto lock=o["lockReference"].toObject();
                if (o["selection"].toInt(-1)==selection_ && cst::decodeLock(lock)) {
                    recoveryLock_=lock;
                    if (o.contains("lockViews")) recoveryViews_=o["lockViews"].toArray();
                }
                if (selectionPending_ && o["selection"].toInt(-1)==selection_) {
                    selectionPending_=false;
                    if (o["selectionAccepted"].toBool()) {
                        pickerNotice_.clear();
                        setPicking(false);
                    } else {
                        pickerNotice_="Selection expired. Choose the person again.";
                    }
                }
                appliedZoom_=o["zoom"].toDouble(1);
                trackingStatus_=o["trackingStatus"].toString();
                emit trackingChanged();
            }
        }
    });
    connect(p,&QProcess::finished,this,[this,p] { if (worker_==p) { worker_=nullptr; live_=false; p->deleteLater(); schedule(); } });
    connect(p,&QProcess::errorOccurred,this,[this,p](QProcess::ProcessError e) {
        if (worker_==p && e==QProcess::FailedToStart) {
            lastError_=p->errorString(); worker_=nullptr; p->deleteLater(); schedule();
        }
    });
    p->start(exe_,{"--capture",link_,qEnvironmentVariable("CST_PROBE_CHANNEL","Program"),mode_,
                   QString::number(QCoreApplication::applicationPid()),"0",
                   controls_.isValid()?controls_.filePath("tracking.json"):QString{},"--views"});
    p->write(QJsonDocument(recoveryLock_.isEmpty() ? QJsonArray{} : recoveryViews_).toJson(QJsonDocument::Compact)+'\n');
    p->closeWriteChannel();
    emit changed();
}
