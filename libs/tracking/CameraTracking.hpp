#pragma once
#include "Tracking.hpp"
#include "VideoQuality.hpp"
#include <QJsonObject>
#include <deque>

namespace cst {
class CameraTracking {
public:
    explicit CameraTracking(QString controls);
    QRectF process(const QImage& source);
    QJsonObject report(const QRectF& crop, QSize source, QSize output) const;
    // Views of a manually locked subject to hand to a replacement worker. Empty until they change.
    std::optional<QJsonArray> takeViews();
    void restoreViews(std::vector<LookPtr> views) { restoredViews_=std::move(views); }
    bool picking() const { return picking_; }
    const VideoQuality& quality() const { return quality_; }
private:
    void readControls();
    QString controls_, error_;
    std::unique_ptr<PersonDetector> detector_;
    Framing framing_;
    std::optional<TrackingResult> result_;
    struct SelectionSnapshot {
        int frame;
        TrackingClock::time_point time;
        std::vector<Detection> people;
    };
    std::deque<SelectionSnapshot> snapshots_;
    std::vector<LookPtr> restoredViews_;
    int sentViews_=-1;
    QRectF zone_{0,0,1,1};
    std::optional<QRectF> fixedShot_, lastCrop_;
    QString shotMode_;
    VideoQuality quality_;
    TrackingClock::time_point nextSample_{};
    int revision_=-1, selection_=-1, selectionFrame_{};
    bool enabled_{}, centerSubject_{}, picking_{}, selectionAccepted_{};
    double zoom_=1.65, movementThreshold_=1.0;
};
void renderCameraFrame(const QImage& source, QRectF crop, QImage& target);
}
