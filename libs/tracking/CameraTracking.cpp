#include "CameraTracking.hpp"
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
    if (revision==revision_) return;
    revision_=revision;
    const bool enabled = data["enabled"].toBool();
    if (!enabled && enabled_) { framing_.reset(); result_.reset(); click_.reset(); }
    enabled_=enabled;
    zoom_=std::clamp(data["zoom"].toDouble(1.65),1.0,2.0);
    movementThreshold_=std::clamp(data["movementThreshold"].toDouble(1.0),0.65,1.40);
    centerSubject_=data["centerSubject"].toBool();
    const int selection = data["selection"].toInt(-1);
    if (selection==selection_) return;
    selection_=selection;
    const auto x=data["x"].toDouble(-1), y=data["y"].toDouble(-1);
    if (x>=0 && x<=1 && y>=0 && y<=1) click_=QPointF(x,y);
    else { click_.reset(); framing_.reset(); }
}
QRectF CameraTracking::process(const QImage& source) {
    const auto now=TrackingClock::now();
    if (now>=nextSample_) {
        nextSample_=now+std::chrono::milliseconds(125);
        readControls();
        if (enabled_ && error_.isEmpty()) {
            if (!detector_) detector_=std::make_unique<PersonDetector>(QCoreApplication::applicationDirPath()+"/person.onnx");
            detector_->submit(source);
        }
    }
    if (enabled_ && detector_) {
        if (auto fresh=detector_->take()) {
            if (!fresh->error.isEmpty()) error_=fresh->error;
            result_=std::move(*fresh);
            framing_.update(*result_,std::nullopt);
        }
        if (click_ && result_ && now-result_->time<std::chrono::milliseconds(800))
            framing_.update(*result_,click_);
        click_.reset();
    }
    return framing_.crop(source.size(),zoom_,enabled_,now,movementThreshold_,centerSubject_);
}
QJsonObject CameraTracking::report(const QRectF& crop, QSize source, QSize output) const {
    const auto now=TrackingClock::now();
    const auto target = fit(crop.size(), output);
    const auto chosen = framing_.target();
    const bool following = framing_.hasTarget(now);
    QJsonArray boxes;
    if (enabled_ && error_.isEmpty() && result_ && now-result_->time<std::chrono::milliseconds(800)) {
        for (const auto& detection : result_->people) {
            auto box=detection.box;
            QRectF raw(box.x()*source.width(),box.y()*source.height(),box.width()*source.width(),box.height()*source.height());
            const auto clipped=raw.intersected(crop);
            if (clipped.isEmpty()) continue;
            boxes.append(QJsonObject{
                {"x",(target.x()+(clipped.x()-crop.x())/crop.width()*target.width())/output.width()},
                {"y",(target.y()+(clipped.y()-crop.y())/crop.height()*target.height())/output.height()},
                {"w",clipped.width()/crop.width()*target.width()/output.width()},
                {"h",clipped.height()/crop.height()*target.height()/output.height()},
                {"sourceX",box.center().x()}, {"sourceY",box.center().y()},
                {"current",following && box==chosen}
            });
        }
    }
    QString status;
    if (!enabled_) status="Wide shot";
    else if (!error_.isEmpty()) status="Detector unavailable · wide shot";
    else if (!result_) status="Starting person detection";
    else if (following) status=framing_.manual() ? "Subject locked" : "Following person";
    else if (framing_.manual()) status="Subject lost · select a person";
    else if (boxes.size()>1) status="Select a person in the preview";
    else status="Looking for a person";
    return {{"trackingStatus",status},{"trackingError",enabled_ ? error_ : QString{}},{"boxes",boxes},{"zoom",source.width()/crop.width()}};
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
