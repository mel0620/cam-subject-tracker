#include "CameraTracking.hpp"
#include "Director.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <algorithm>

namespace cst {
namespace {
QRectF fit(QSizeF size, QSize output) {
    size.scale(QSizeF(output),Qt::KeepAspectRatio);
    return QRectF((output.width()-size.width())/2,(output.height()-size.height())/2,size.width(),size.height());
}
}
CameraTracking::CameraTracking(QString controls) : controls_(std::move(controls)) {}
void CameraTracking::readControls() {
    if (controls_.isEmpty()) return;
    QFile file(controls_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const auto data = QJsonDocument::fromJson(file.readAll()).object();
    const int revision = data["revision"].toInt(-1);
    if (revision < 0) return;
    if (revision==revision_) return;
    const bool newSession = revision_<0;
    revision_=revision;
    const bool enabled = data["enabled"].toBool();
    if (!enabled && enabled_) { framing_.reset(); result_.reset(); snapshots_.clear(); }
    enabled_=enabled;
    zoom_=std::clamp(data["zoom"].toDouble(1.65),1.0,2.0);
    movementThreshold_=std::clamp(data["movementThreshold"].toDouble(1.0),0.65,1.40);
    centerSubject_=data["centerSubject"].toBool();
    quality_=VideoQuality::read(data["videoQuality"]);
    picking_=data["picking"].toBool() || data["zoneEditing"].toBool();
    const auto zone = decodeRect(data["stageZone"]);
    if (zone!=zone_) {
        zone_=zone;
        result_.reset();
        snapshots_.clear();
        if (!framing_.manual()) framing_.reset();
    }
    const auto shot = data["shotMode"].toString();
    if (shot=="hold") {
        if (shotMode_!="hold") fixedShot_=lastCrop_.value_or(decodeShot(data["shotCrop"]));
    } else if (shot=="preset") {
        fixedShot_=decodeShot(data["shotCrop"]);
    } else {
        fixedShot_.reset();
    }
    shotMode_=shot;
    const int selection = data["selection"].toInt(-1);
    if (selection==selection_) return;
    selection_=selection;
    selectionAccepted_=false;
    const int frame=data["personFrame"].toInt(-1);
    const int index=data["personIndex"].toInt(-1);
    if (frame<0 || index<0) {
        framing_.reset();
        if (newSession && enabled) {
            if (auto restored=decodeLock(data["restoreLock"])) framing_.restoreLock(*restored,TrackingClock::now(),std::move(restoredViews_));
        }
        return;
    }
    if (!enabled) return;
    const auto selected=std::find_if(snapshots_.begin(),snapshots_.end(),[frame](const auto& snapshot) {
        return snapshot.frame==frame;
    });
    const auto now=TrackingClock::now();
    if (selected!=snapshots_.end() && now-selected->time<std::chrono::seconds(2) &&
        static_cast<size_t>(index)<selected->people.size() && selected->people[index].confidence>=SelectableConfidence) {
        framing_.lock(selected->people[index],selected->time);
        for (auto next=std::next(selected); next!=snapshots_.end(); ++next)
            framing_.update({next->time,next->people,{}});
        selectionAccepted_=true;
    }
}
QRectF CameraTracking::process(const QImage& source) {
    const auto now=TrackingClock::now();
    if (now>=nextSample_) {
        nextSample_=now+std::chrono::milliseconds(125);
        readControls();
        if (enabled_ && error_.isEmpty()) {
            if (!detector_) detector_=std::make_unique<PersonDetector>(QCoreApplication::applicationDirPath());
            detector_->submit(source,framing_.attention());
        }
    }
    if (enabled_ && detector_) {
        if (auto fresh=detector_->take()) {
            if (!fresh->error.isEmpty()) error_=fresh->error;
            std::erase_if(fresh->people,[this](const auto& person) { return !zone_.contains(person.box.center()); });
            result_=std::move(*fresh);
            framing_.update(*result_);
            snapshots_.push_back({++selectionFrame_,result_->time,result_->people});
            if (snapshots_.size()>20) snapshots_.pop_front();
        }
    }
    const auto crop=framing_.crop(source.size(),zoom_,enabled_,now,movementThreshold_,centerSubject_,fixedShot_,shotMode_=="hold");
    lastCrop_=QRectF(crop.x()/source.width(),crop.y()/source.height(),crop.width()/source.width(),crop.height()/source.height());
    return crop;
}
QJsonObject CameraTracking::report(const QRectF& crop, QSize source, QSize output) const {
    const auto now=TrackingClock::now();
    const QRectF visible = picking_ ? QRectF(QPointF(0,0),QSizeF(source)) : crop;
    const auto target = fit(visible.size(), output);
    const auto chosen = framing_.target();
    const bool following = framing_.hasTarget(now);
    QJsonArray boxes;
    if (enabled_ && error_.isEmpty() && result_ && now-result_->time<std::chrono::milliseconds(800)) {
        for (size_t i=0; i<result_->people.size(); ++i) {
            const auto& detection = result_->people[i];
            auto box=detection.box;
            if (detection.confidence < SelectableConfidence) continue;
            QRectF raw(box.x()*source.width(),box.y()*source.height(),box.width()*source.width(),box.height()*source.height());
            const auto clipped=raw.intersected(visible);
            if (clipped.isEmpty()) continue;
            boxes.append(QJsonObject{
                {"x",(target.x()+(clipped.x()-visible.x())/visible.width()*target.width())/output.width()},
                {"y",(target.y()+(clipped.y()-visible.y())/visible.height()*target.height())/output.height()},
                {"w",clipped.width()/visible.width()*target.width()/output.width()},
                {"h",clipped.height()/visible.height()*target.height()/output.height()},
                {"personFrame",selectionFrame_},{"personIndex",static_cast<int>(i)},
                {"current",following && box==chosen}
            });
        }
    }
    QString status;
    if (!enabled_) status=fixedShot_ ? "Manual shot" : crop.width()<source.width()-1 ? "Returning to wide" : "Wide shot";
    else if (!error_.isEmpty()) status="Detector unavailable · wide shot";
    else if (!result_) status="Starting person detection";
    else if (following) status=framing_.manual() ? "Subject locked" : "Following person";
    else if (framing_.manual()) status="Subject locked · waiting for the same person";
    else if (framing_.remembering()) status="Waiting for the same person";
    else if (boxes.size()>1) status="Select a person in the preview";
    else status="Looking for a person";
    if (enabled_ && result_ && error_.isEmpty() && !result_->recognizing) status+=" · recognition unavailable, using clothing colors";
    const auto full=fit(QSizeF(source),output);
    QJsonObject details{{"trackingStatus",status},{"trackingError",enabled_ ? error_ : QString{}},{"boxes",boxes},
            {"zoom",source.width()/crop.width()},{"picking",picking_},{"subjectLocked",framing_.manual()},
            {"selection",selection_},{"selectionAccepted",selectionAccepted_},
            {"programCrop",encodeRect(lastCrop_.value_or(WideShot))},
            {"sourceViewport",encodeRect(QRectF(full.x()/output.width(),full.y()/output.height(),
                                               full.width()/output.width(),full.height()/output.height()))}};
    if (auto locked=framing_.lockReference()) details["lockReference"]=encodeLock(*locked);
    return details;
}
std::optional<QJsonArray> CameraTracking::takeViews() {
    if (!framing_.manual() || framing_.memory().revision()==sentViews_) return std::nullopt;
    sentViews_=framing_.memory().revision();
    return encodeViews(framing_.memory().views());
}
void renderCameraFrame(const QImage& source, QRectF crop, QImage& target) {
    const auto destination=fit(crop.size(),target.size());
    if (destination.size()!=QSizeF(target.size())) target.fill(Qt::black);
    QPainter painter(&target);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.translate(0,target.height());
    painter.scale(1,-1);
    painter.drawImage(destination,source,crop);
}
}
