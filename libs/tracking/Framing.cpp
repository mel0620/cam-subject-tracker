#include "Tracking.hpp"
#include <algorithm>
#include <cmath>

namespace cst {
namespace {
double distance(QPointF a, QPointF b) { return std::hypot(a.x()-b.x(), a.y()-b.y()); }
double area(QRectF box) { return box.width()*box.height(); }
constexpr auto Hold = std::chrono::milliseconds(750);
constexpr auto ConfirmMovement = std::chrono::milliseconds(550);
constexpr auto ConfirmZoom = std::chrono::milliseconds(1100);

double sharedMovement(double nearEdge, double farEdge) {
    if (nearEdge > 0 && farEdge > 0) return std::min(nearEdge, farEdge);
    if (nearEdge < 0 && farEdge < 0) return std::max(nearEdge, farEdge);
    return 0;
}

void ease(double& value, double& velocity, double goal, double elapsed,
          double response, double maxSpeed, double acceleration) {
    const double error = goal - value;
    const double requested = std::clamp(error / response, -maxSpeed, maxSpeed);
    const double change = acceleration * elapsed;
    velocity += std::clamp(requested - velocity, -change, change);
    const double step = velocity * elapsed;
    if (step * error >= 0 && std::abs(step) >= std::abs(error)) {
        value = goal;
        velocity = 0;
    } else {
        value += step;
    }
}
}
void Framing::Goal::set(double next) {
    value = next;
    direction = 0;
}
bool Framing::Goal::update(double next, double deadZone, TrackingClock::time_point now,
                           std::chrono::milliseconds hold) {
    const double delta = next - value;
    const int nextDirection = delta > deadZone ? 1 : delta < -deadZone ? -1 : 0;
    if (direction != nextDirection) {
        direction = nextDirection;
        since = now;
    }
    if (direction == 0 || now - since < hold) return false;
    set(next);
    return true;
}
void Framing::reset() {
    person_ = {};
    lastSeen_ = {};
    manual_ = false;
    goalsSeeded_ = false;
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
        goalsSeeded_ = false;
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
QRectF Framing::crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now,
                    double movementThreshold, bool centerSubject) {
    using Seconds = std::chrono::duration<double>;
    const double dt = std::clamp(Seconds(now - lastFrame_).count(), 0.001, 0.10);
    lastFrame_ = now;
    if (!enabled) {
        x_ = y_ = 0.5;
        scale_ = 1;
        panVelocity_ = tiltVelocity_ = zoomVelocity_ = 0;
        goalsSeeded_ = false;
        return {0, 0, double(source.width()), double(source.height())};
    }
    double desiredX = 0.5, desiredY = 0.5, desiredScale = 1;
    if (hasTarget(now)) {
        const double subjectX = person_.center().x();
        const double subjectY = person_.top() + person_.height() * (centerSubject ? 0.5 : 0.42);
        // Hands often expand the detection sideways without the person getting closer.
        const double subjectScale = std::clamp(person_.height() * 1.12, 1.0 / zoom, 1.0);
        if (!goalsSeeded_ || centerSubject != previousCenterSubject_) {
            pan_.set(subjectX);
            tilt_.set(subjectY);
            if (!goalsSeeded_) zoom_.set(subjectScale);
            panReference_ = tiltReference_ = person_;
            goalsSeeded_ = true;
        } else if (lastSeen_ != lastGoalUpdate_) {
            // Reframe when the whole box shifts. A hand can move only one edge.
            const double dx = sharedMovement(person_.left() - panReference_.left(),
                                             person_.right() - panReference_.right());
            const double dy = sharedMovement(person_.top() - tiltReference_.top(),
                                             person_.bottom() - tiltReference_.bottom());
            if (pan_.update(pan_.value + dx, 0.10 * scale_ * movementThreshold, lastSeen_, ConfirmMovement)) {
                if (centerSubject) pan_.set(subjectX);
                panReference_ = person_;
            }
            if (tilt_.update(tilt_.value + dy, 0.12 * scale_ * movementThreshold, lastSeen_, ConfirmMovement)) {
                if (centerSubject) tilt_.set(subjectY);
                tiltReference_ = person_;
            }
            zoom_.update(subjectScale, 0.09 * movementThreshold, lastSeen_, ConfirmZoom);
        }
        if (zoom != previousZoom_) zoom_.set(subjectScale);
        lastGoalUpdate_ = lastSeen_;
        desiredX = pan_.value;
        desiredY = tilt_.value;
        desiredScale = zoom_.value;
    } else {
        goalsSeeded_ = false;
    }
    previousZoom_ = zoom;
    previousCenterSubject_ = centerSubject;
    ease(x_, panVelocity_, desiredX, dt, 0.56, 0.20, 0.45);
    ease(y_, tiltVelocity_, desiredY, dt, 0.65, 0.14, 0.35);
    ease(scale_, zoomVelocity_, desiredScale, dt, 0.76, 0.17, 0.32);
    const double scale = std::clamp(scale_, 0.5, 1.0);
    const auto limit = [scale](double center) { return std::clamp(center - scale/2, 0.0, 1.0 - scale); };
    return {limit(x_) * source.width(), limit(y_) * source.height(),
            scale * source.width(), scale * source.height()};
}
}
