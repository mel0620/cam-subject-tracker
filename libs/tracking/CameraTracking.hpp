#pragma once
#include "Tracking.hpp"
#include <QJsonObject>

namespace cst {
class CameraTracking {
public:
    explicit CameraTracking(QString controls);
    QRectF process(const QImage& source);
    QJsonObject report(const QRectF& crop, QSize source, QSize output) const;
private:
    void readControls();
    QString controls_, error_;
    std::unique_ptr<PersonDetector> detector_;
    Framing framing_;
    std::optional<TrackingResult> result_;
    std::optional<QPointF> click_;
    TrackingClock::time_point nextSample_{};
    int revision_=-1, selection_=-1;
    bool enabled_{}, centerSubject_{};
    double zoom_=1.65, movementThreshold_=1.0;
};
void renderCameraFrame(const QImage& source, QRectF crop, QImage& target);
}
