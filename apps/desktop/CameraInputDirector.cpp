#include "CameraInput.hpp"
#include "Director.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QFileInfo>

QJsonObject CameraInput::inputSettings() const {
    QJsonArray presets;
    for (const auto& shot : shotPresets_) presets.append(cst::encodeRect(shot));
    return {{"link",link_},{"hardwareKey",hardwareKey_},{"mode",mode_},{"reconnect",auto_},
            {"tracking",tracking_},{"maxZoom",maxZoom_},{"movementThreshold",movementThreshold_},
            {"centerSubject",centerSubject_},{"stageZone",cst::encodeRect(stageZone_)},{"shotPresets",presets},
            {"videoQuality",videoQuality_.write()}};
}
void CameraInput::readSettings(const QJsonObject& settings) {
    link_=settings["link"].toString();
    hardwareKey_=settings["hardwareKey"].toString();
    mode_=settings["mode"].toString("auto");
    auto_=settings["reconnect"].toBool(true);
    tracking_=settings["tracking"].toBool(true);
    maxZoom_=std::clamp(settings["maxZoom"].toDouble(1.65),1.0,2.0);
    movementThreshold_=std::clamp(settings["movementThreshold"].toDouble(1),0.65,1.40);
    centerSubject_=settings["centerSubject"].toBool();
    videoQuality_=cst::VideoQuality::read(settings["videoQuality"]);
    stageZone_=cst::decodeRect(settings["stageZone"]);
    const auto presets=settings["shotPresets"].toArray();
    shotPresets_=cst::DefaultShots;
    for (int i=0; i<std::min(int(presets.size()),int(shotPresets_.size())); ++i)
        shotPresets_[i]=cst::decodeShot(presets[i],cst::DefaultShots[i]);
}
void CameraInput::setEditingZone(bool enabled) {
    if (editingZone_==enabled || (enabled && (!worker_ || !live_ || picking_))) return;
    editingZone_=enabled;
    boxes_.clear();
    writeControls();
    emit trackingChanged();
}
void CameraInput::setStageZone(const QRectF& bounds) {
    const auto zone=bounds.normalized().intersected(cst::WideShot);
    if (zone.width()<0.05 || zone.height()<0.05) return;
    stageZone_=zone;
    editingZone_=false;
    writeControls();
    save();
    emit trackingChanged();
}
void CameraInput::clearStageZone() {
    setStageZone(cst::WideShot);
}
void CameraInput::holdShot() {
    if (!live_ || !worker_) return;
    shotCrop_=programCrop_;
    shotMode_="hold";
    writeControls();
    emit trackingChanged();
}
void CameraInput::resumeTracking() {
    shotMode_.clear();
    writeControls();
    emit trackingChanged();
}
void CameraInput::recallShot(int slot) {
    if (!live_ || !worker_ || slot<0 || slot>=int(shotPresets_.size())) return;
    shotCrop_=shotPresets_[slot];
    shotMode_="preset";
    shotSlot_=slot;
    writeControls();
    emit trackingChanged();
}
void CameraInput::saveShot(int slot) {
    if (!live_ || !worker_ || slot<0 || slot>=int(shotPresets_.size())) return;
    shotPresets_[slot]=programCrop_;
    save();
    directorMessage_="Current shot saved to preset %1.";
    directorMessage_=directorMessage_.arg(slot+1);
    emit profilesChanged();
}
void CameraInput::saveProfile(const QString& value) {
    const auto name=value.trimmed().left(64);
    if (name.isEmpty()) return;
    profiles_[name]=inputSettings();
    profileName_=name;
    directorMessage_="Profile saved.";
    save();
    emit profilesChanged();
}
void CameraInput::loadProfile(const QString& name) {
    if (!profiles_.contains(name)) return;
    const auto previousLink=link_;
    const auto previousMode=mode_;
    const bool wasActive=active_;
    readSettings(profiles_[name].toObject());
    profileName_=name;
    active_=wasActive && !link_.isEmpty();
    recoveryLock_={};
    shotMode_.clear();
    clearTracking();
    if (previousLink!=link_ || previousMode!=mode_ || !active_) {
        closeWorker();
        modes_.clear();
        retry_.stop();
        attempts_=0;
        if (active_) refresh();
    }
    if (!active_) status_="Profile loaded. Select Reconnect to start the camera.";
    directorMessage_="Profile loaded.";
    writeControls();
    save();
    emit changed();
    emit profilesChanged();
    emit videoQualityChanged();
}
QVariant CameraInput::audioOffset(double videoMs, double audioMs) const {
    if (auto offset=cst::clapOffset(videoMs,audioMs)) return *offset;
    return {};
}
void CameraInput::setVideoQuality(const QString& control, const QVariant& value) {
    auto values=videoQuality_.write();
    if (!values.contains(control)) return;
    values[control]=QJsonValue::fromVariant(value);
    updateVideoQuality(cst::VideoQuality::read(values));
}
void CameraInput::resetVideoQuality() { updateVideoQuality({}); }
void CameraInput::updateVideoQuality(cst::VideoQuality settings) {
    if (settings==videoQuality_) return;
    videoQuality_=settings;
    if (!qualitySync_.isActive()) qualitySync_.start(65);
    qualitySave_.start(300);
    emit videoQualityChanged();
}
void CameraInput::scanAudioClap(const QUrl& recording, qint64 videoMs) {
    if (syncBusy_ || !recording.isLocalFile() || !QFileInfo(recording.toLocalFile()).isFile() || videoMs<0) return;
    syncBusy_=true;
    syncStatus_="Looking for a clap in the recording…";
    emit audioSyncChanged();
    auto* process=new QProcess(this);
    const auto finish=[this,process](const QString& status) {
        syncBusy_=false;
        syncStatus_=status;
        process->deleteLater();
        emit audioSyncChanged();
    };
    connect(process,&QProcess::finished,this,[this,process,finish] {
        const auto data=QJsonDocument::fromJson(process->readAllStandardOutput()).object();
        if (data["audioMs"].isDouble()) {
            emit audioClapFound(data["audioMs"].toInt());
            finish("Audio peak found. Check that it matches the clap.");
        } else {
            finish(data["error"].toString("Audio analysis timed out or could not read the file."));
        }
    });
    connect(process,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError error) {
        if (error==QProcess::FailedToStart) finish("Unable to start the audio check.");
    });
    QTimer::singleShot(12000,process,[process] {
        if (process->state()!=QProcess::NotRunning) process->kill();
    });
    process->start(exe_,{"--find-clap",recording.toLocalFile(),QString::number(videoMs)});
}
