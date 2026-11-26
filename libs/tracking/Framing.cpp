#include "Tracking.hpp"
#include <algorithm>
#include <cmath>

namespace cst {
namespace {
double distance(QPointF a, QPointF b) { return std::hypot(a.x()-b.x(), a.y()-b.y()); }
double area(QRectF box) { return box.width()*box.height(); }
constexpr auto Hold = std::chrono::milliseconds(750);
}
void Framing::reset() {
    person_ = {};
    lastSeen_ = {};
    manual_ = false;
}
bool Framing::hasTarget(TrackingClock::time_point now) const {
    return !person_.isEmpty() && now - lastSeen_ <= Hold;
}
void Framing::update(const TrackingResult& result, std::optional<QPointF> lock) {
    const Detection* best{};
    double score = -1;
    double second = -1;
    if (lock) {
        for (const auto& detection : result.people) {
            if (detection.box.contains(*lock) && (!best || area(detection.box) < area(best->box))) best = &detection;
        }
        if (!best) return;
        manual_ = true;
    } else if (!person_.isEmpty()) {
        const auto age = result.time - lastSeen_;
        for (const auto& detection : result.people) {
            const double overlap = area(person_.intersected(detection.box));
            const double iou = overlap / (area(person_) + area(detection.box) - overlap);
            const double movement = distance(detection.box.center(), person_.center());
            // After a long occlusion, a different person standing nearby is ambiguous.
            if (age > Hold || (iou < 0.12 && movement > 0.075)) continue;
            const double rank = iou - movement;
            if (rank > score) { second = score; score = rank; best = &detection; }
            else if (rank > second) second = rank;
        }
        if (second > -1 && score - second < 0.13) return;
        if (!best && !manual_ && age > std::chrono::seconds(3)) person_ = {};
    }
    if (!best && person_.isEmpty() && !manual_ && result.people.size() == 1) best = &result.people.front();
    if (best) {
        person_ = best->box;
        lastSeen_ = result.time;
    }
}
QRectF Framing::crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now) {
    using Seconds = std::chrono::duration<double>;
    const double dt = std::clamp(Seconds(now - lastFrame_).count(), 0.001, 0.10);
    lastFrame_ = now;
    if (!enabled) {
        center_ = {0.5, 0.5};
        scale_ = 1;
        return {0, 0, double(source.width()), double(source.height())};
    }
    QPointF desired(0.5, 0.5);
    double scale = 1;
    if (hasTarget(now)) {
        desired = person_.center();
        if (std::abs(desired.x() - center_.x()) < 0.025) desired.setX(center_.x());
        if (std::abs(desired.y() - center_.y()) < 0.025) desired.setY(center_.y());
        scale = std::clamp(std::max(person_.height() * 1.10, person_.width() * 1.35), 1.0 / zoom, 1.0);
    }
    center_ += (desired - center_) * (1 - std::exp(-dt / 0.24));
    scale_ += (scale - scale_) * (1 - std::exp(-dt / 0.38));
    const auto limit = [this](double v) { return std::clamp(v - scale_/2, 0.0, 1.0 - scale_); };
    return {limit(center_.x()) * source.width(), limit(center_.y()) * source.height(),
            scale_ * source.width(), scale_ * source.height()};
}
}
