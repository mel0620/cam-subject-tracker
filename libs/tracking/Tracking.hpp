#pragma once
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>
#include <array>

namespace cst {
using TrackingClock = std::chrono::steady_clock;
using ClothingColors = std::array<float,64>;
inline constexpr float SelectableConfidence = 0.44f;
inline constexpr int MaxPeople = 24;
struct Detection { QRectF box; float confidence; std::optional<ClothingColors> clothing; };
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
    void update(const TrackingResult& result);
    void lock(const Detection& detection, TrackingClock::time_point time);
    void restoreLock(const Detection& detection, TrackingClock::time_point now);
    void reset();
    QRectF crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now,
                double movementThreshold = 1.0, bool centerSubject = false,
                std::optional<QRectF> fixedShot = {}, bool hold = false);
    QRectF target() const { return person_; }
    bool hasTarget(TrackingClock::time_point now) const;
    bool manual() const { return manual_; }
    std::optional<Detection> lockReference() const;
private:
    void updateLocked(const TrackingResult& result);
    struct Goal {
        double value{};
        int direction{};
        TrackingClock::time_point since{};
        void set(double next);
        bool update(double next, double deadZone, TrackingClock::time_point now,
                    std::chrono::milliseconds hold);
    };
    QRectF person_;
    QRectF reacquiring_;
    TrackingClock::time_point reacquireSince_{}, lastReacquireSeen_{};
    std::optional<ClothingColors> lockedClothing_, recentClothing_;
    QPointF velocity_;
    QRectF panReference_, tiltReference_;
    TrackingClock::time_point lastSeen_{}, lastFrame_{}, lastGoalUpdate_{};
    double x_ = 0.5, y_ = 0.5, scale_ = 1;
    double panVelocity_{}, tiltVelocity_{}, zoomVelocity_{};
    Goal pan_, tilt_, zoom_;
    double previousZoom_{};
    bool manual_{}, goalsSeeded_{}, previousCenterSubject_{};
};
}
