#include "CameraInput.hpp"
#include "Tracking.hpp"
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

CameraInput::CameraInput(Startup startup,QObject* parent) : QObject(parent),testing_(startup!=Startup::Normal) {
    exe_=QCoreApplication::applicationDirPath()+"/camera_input.exe";
    retry_.setSingleShot(true); debounce_.setSingleShot(true);
    connect(&retry_,&QTimer::timeout,this,&CameraInput::start);
    connect(&periodic_,&QTimer::timeout,this,&CameraInput::refresh);
    connect(&debounce_,&QTimer::timeout,this,[this] { refresh(); });
    connect(&scan_,&QProcess::finished,this,[this](int code,QProcess::ExitStatus) {
        auto report=QJsonDocument::fromJson(scan_.readAllStandardOutput().trimmed()).object();
        if (code || !report.contains("devices")) { status_="Device scan failed"; emit changed(); return; }
        devices_=report["devices"].toArray().toVariantList();
        bool present=std::any_of(devices_.cbegin(),devices_.cend(),[this](const QVariant& v) {
            return v.toMap()["link"].toString().compare(link_,Qt::CaseInsensitive)==0;
        });
        if (!present && active_ && !hardwareKey_.isEmpty()) {
            QStringList matches;
            for (const auto& v : devices_) if (v.toMap()["hardwareKey"].toString()==hardwareKey_) matches<<v.toMap()["link"].toString();
            if (matches.size()==1) {
                closeWorker(); link_=matches.front(); present=true; save();
            }
        }
        if (active_ && !present) {
            closeWorker(); retry_.stop(); attempts_=auto_?0:1; status_="Preferred camera disconnected";
        } else if (active_ && !worker_ && !retry_.isActive() && (auto_ || attempts_==0)) start();
        emit changed();
    });
    connect(&scan_,&QProcess::errorOccurred,this,[this](QProcess::ProcessError e) {
        if (e==QProcess::FailedToStart) { status_=scan_.errorString(); emit changed(); }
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
            link_=o["link"].toString(); hardwareKey_=o["hardwareKey"].toString(); mode_=o["mode"].toString("auto");
            active_=o["active"].toBool() && !link_.isEmpty(); auto_=o["reconnect"].toBool(true);
            tracking_=o["tracking"].toBool(true);
            maxZoom_=std::clamp(o["maxZoom"].toDouble(1.65),1.0,2.0);
            movementThreshold_=std::clamp(o["movementThreshold"].toDouble(1.0),0.65,1.40);
            centerSubject_=o["centerSubject"].toBool();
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
            if (self->active_ && self->auto_) {
                self->closeWorker(); self->retry_.stop(); self->attempts_=0;
            }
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
        f.write(QJsonDocument(QJsonObject{{"schema",1},{"link",link_},{"hardwareKey",hardwareKey_},{"mode",mode_},
            {"active",active_},{"reconnect",auto_},{"tracking",tracking_},{"maxZoom",maxZoom_},
            {"movementThreshold",movementThreshold_},{"centerSubject",centerSubject_}}).toJson());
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
        {"picking",picking_},{"personFrame",personFrame_},{"personIndex",personIndex_}}).toJson(QJsonDocument::Compact));
    file.commit();
}
void CameraInput::clearTracking() {
    boxes_.clear();
    appliedZoom_=1;
    trackingStatus_.clear();
    picking_=pickerReady_=subjectLocked_=selectionPending_=false;
    pickerNotice_.clear();
    personFrame_=personIndex_=-1;
    ++selection_;
    emit trackingChanged();
}
void CameraInput::setTracking(bool enabled) {
    if (tracking_==enabled) return;
    tracking_=enabled;
    clearTracking();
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
    if (picking_==enabled || (enabled && (!worker_ || !tracking_ || !live_))) return;
    picking_=enabled;
    boxes_.clear();
    pickerNotice_.clear();
    writeControls();
    emit trackingChanged();
}
void CameraInput::lockPerson(int frame, int index) {
    if (!worker_ || !tracking_ || !live_ || picking_!=pickerReady_ || selectionPending_) return;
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
    writeControls();
}
void CameraInput::selectCamera(const QString& link) {
    if (link.isEmpty()) return;
    if (link!=link_) { mode_="auto"; modes_.clear(); }
    for (const auto& v : devices_) if (v.toMap()["link"].toString()==link) {
        hardwareKey_=v.toMap()["hardwareKey"].toString(); link_=link; reconnect(); return;
    }
}
void CameraInput::selectMode(const QString& mode) { mode_=mode; reconnect(); }
void CameraInput::reconnect() {
    if (link_.isEmpty()) return;
    closeWorker(); retry_.stop(); attempts_=0; active_=true; save(); start();
}
void CameraInput::stop() {
    active_=false; retry_.stop(); closeWorker(); status_="Camera stopped"; save(); emit changed();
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
                boxes_=picking_==pickerReady_ ? o["boxes"].toArray().toVariantList() : QVariantList{};
                subjectLocked_=o["subjectLocked"].toBool();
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
                   controls_.isValid()?controls_.filePath("tracking.json"):QString{}});
    emit changed();
}
