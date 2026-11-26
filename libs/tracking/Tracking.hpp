#pragma once
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>

namespace cst {
using TrackingClock = std::chrono::steady_clock;
struct Detection { QRectF box; float confidence; };
struct TrackingResult {
    TrackingClock::time_point time{};
    std::vector<Detection> people;
    QString error;
};

class PersonDetector {
public:
    explicit PersonDetector(const QString& modelPath);
    ~PersonDetector();
    void submit(const QImage& source);
    std::optional<TrackingResult> take();
private:
    struct Worker;
    std::unique_ptr<Worker> worker;
};

class Framing {
public:
    void update(const TrackingResult& result, std::optional<QPointF> lock);
    void reset();
    QRectF crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now);
    QRectF target() const { return person_; }
    bool hasTarget(TrackingClock::time_point now) const;
    bool manual() const { return manual_; }
private:
    QRectF person_;
    TrackingClock::time_point lastSeen_{}, lastFrame_{};
    QPointF center_{0.5, 0.5};
    double scale_ = 1;
    bool manual_{};
};
}
