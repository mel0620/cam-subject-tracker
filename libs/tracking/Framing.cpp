#include "Tracking.hpp"
#include <algorithm>
#include <cmath>

namespace cst {
namespace {
double distance(QPointF a, QPointF b) { return std::hypot(a.x()-b.x(), a.y()-b.y()); }
double area(QRectF box) { return box.width()*box.height(); }
double overlapRatio(QRectF a, QRectF b) {
    const double overlap = area(a.intersected(b));
    return overlap / (area(a) + area(b) - overlap);
}
double colorMatch(const std::optional<ClothingColors>& locked, const std::optional<ClothingColors>& candidate) {
    if (!locked || !candidate) return 0;
    double similarity = 0;
    for (size_t i=0; i<locked->size(); ++i) similarity += std::min((*locked)[i],(*candidate)[i]);
    return similarity;
}
constexpr auto LockedHold = std::chrono::milliseconds(2400);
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
    if (std::abs(error)<0.00015 && std::abs(velocity)<0.001) {
        value = goal;
        velocity = 0;
        return;
    }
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
    lockedClothing_.reset();
    recentClothing_.reset();
    velocity_ = {};
    reacquiring_ = {};
    memory_.clear();
    forgetPeople();
}
bool Framing::hasTarget(TrackingClock::time_point now) const {
    return !person_.isEmpty() && now - lastSeen_ <= Hold;
}
void Framing::lock(const Detection& detection, TrackingClock::time_point time) {
    person_ = detection.box;
    lastSeen_ = time;
    lockedClothing_ = detection.clothing;
    recentClothing_ = detection.clothing;
    velocity_ = {};
    reacquiring_ = {};
    manual_ = true;
    goalsSeeded_ = false;
    memory_.clear();
    forgetPeople();
    trackSubject(detection);
}
void Framing::restoreLock(const Detection& detection, TrackingClock::time_point now, std::vector<LookPtr> views) {
    // A new capture session must confirm the subject from fresh frames.
    lock(detection,now-std::chrono::seconds(5));
    std::erase(views,nullptr);
    if (views.empty()) return;
    memory_.restore(std::move(views));
    // Track numbers from the previous session mean nothing now.
    forgetPeople();
    searching_ = true;
}
std::optional<Detection> Framing::lockReference() const {
    if (!manual_ || !lockedClothing_) return std::nullopt;
    return Detection{person_,1.0f,lockedClothing_};
}
void Framing::update(const TrackingResult& result) {
    if (!memory_.empty()) { updateRemembered(result); return; }
    const auto tracked = std::find_if(result.people.begin(),result.people.end(),[this](const auto& person) {
        return person.track>=0 && person.track==subjectTrack_ && !person.doubtful && !person.crowded;
    });
    // Crowd is sure of this person, even when their box or colors changed too much for the rules below.
    if (tracked!=result.people.end()) { acceptTrack(result,*tracked); return; }
    if (const auto* subject = manual_ ? updateLocked(result) : updateAutomatic(result)) trackSubject(*subject);
    else if (person_.isEmpty()) subjectTrack_ = -1;
}
void Framing::acceptTrack(const TrackingResult& result, const Detection& subject) {
    if (result.time <= lastSeen_) return;
    const bool found = result.time-lastSeen_ > Hold;
    if (subject.clothing && subject.confidence >= SelectableConfidence &&
        std::max(colorMatch(lockedClothing_,subject.clothing),0.92*colorMatch(recentClothing_,subject.clothing)) >= 0.73)
        learnClothing(*subject.clothing);
    place(subject.box,result.time,found);
    trackSubject(subject);
}
void Framing::learnClothing(const ClothingColors& clothing) {
    if (!recentClothing_) return;
    for (size_t i=0; i<clothing.size(); ++i)
        (*recentClothing_)[i] = 0.86f*(*recentClothing_)[i] + 0.14f*clothing[i];
}
// Moves the subject, keeping their speed for the next prediction unless they were just found again.
void Framing::place(QRectF box, TrackingClock::time_point time, bool found) {
    const double elapsed = std::chrono::duration<double>(time-lastSeen_).count();
    const auto movement = (box.center()-person_.center())/elapsed;
    velocity_ = found ? QPointF{} : velocity_*0.65 + movement*0.35;
    velocity_.setX(std::clamp(velocity_.x(),-0.65,0.65));
    velocity_.setY(std::clamp(velocity_.y(),-0.65,0.65));
    if (found) goalsSeeded_ = false;
    person_ = box;
    lastSeen_ = time;
    reacquiring_ = {};
}
const Detection* Framing::updateAutomatic(const TrackingResult& result) {
    const Detection* best{};
    double score = -1;
    double second = -1;
    const auto age = result.time - lastSeen_;
    const Detection* onlyPerson{};
    int visiblePeople{};
    for (const auto& detection : result.people) {
        if (detection.confidence < SelectableConfidence) continue;
        onlyPerson = &detection;
        ++visiblePeople;
    }
    if (!person_.isEmpty()) {
        for (const auto& detection : result.people) {
            if (detection.confidence < SelectableConfidence) continue;
            const double iou = overlapRatio(person_, detection.box);
            const double movement = distance(detection.box.center(), person_.center());
            if (age > Hold || (iou < 0.12 && movement > 0.075)) continue;
            const double rank = iou - movement;
            if (rank > score) { second = score; score = rank; best = &detection; }
            else if (rank > second) second = rank;
        }
        if (second > -1 && score - second < 0.13) best = nullptr;
        if (!best && age > std::chrono::seconds(3)) person_ = {};
    }
    if (!best && person_.isEmpty() && visiblePeople == 1) best = onlyPerson;
    if (best) {
        person_ = best->box;
        lastSeen_ = result.time;
    }
    return best;
}
const Detection* Framing::updateLocked(const TrackingResult& result) {
    using Seconds = std::chrono::duration<double>;
    if (result.time <= lastSeen_) return nullptr;
    const auto age = result.time - lastSeen_;
    const double elapsed = Seconds(age).count();
    const bool searching = age > Hold;
    const QPointF displacement = velocity_ * std::clamp(elapsed,0.0,0.6);
    const auto predicted = person_.translated(displacement);
    const Detection* best{};
    double bestScore = -1, runnerUp = -1, bestSimilarity = 0, bestDistance = 0;
    for (const auto& candidate : result.people) {
        const double movement = distance(candidate.box.center(),predicted.center());
        const double overlap = overlapRatio(predicted,candidate.box);
        const double original = colorMatch(lockedClothing_,candidate.clothing);
        const double similarity = std::max(original,0.92*colorMatch(recentClothing_,candidate.clothing));
        const bool weakDetection = candidate.confidence < SelectableConfidence;
        const bool extendedSearch = age > std::chrono::seconds(4) || movement > 0.20;
        if (searching) {
            if (weakDetection || similarity < (extendedSearch ? 0.83 : 0.69)) continue;
        } else {
            if (overlap < 0.10 && movement > 0.125) continue;
            if (lockedClothing_ && similarity < (weakDetection ? 0.76 : 0.48)) continue;
            if (weakDetection && (!lockedClothing_ || movement > 0.07)) continue;
        }
        const double scale = std::abs(std::log(candidate.box.height()/person_.height()));
        if (scale > (searching ? 0.92 : 0.70)) continue;
        const double score = searching
            ? similarity - 0.20*movement - 0.12*scale
            : 0.62*overlap + 0.90*similarity - 0.75*movement - 0.18*scale;
        if (score > bestScore) {
            runnerUp = bestScore;
            bestScore = score;
            best = &candidate;
            bestSimilarity = similarity;
            bestDistance = movement;
        } else {
            runnerUp = std::max(runnerUp,score);
        }
    }
    if (!best || (runnerUp >= 0 && bestScore-runnerUp < (searching ? 0.15 : 0.12))) {
        reacquiring_ = {};
        return nullptr;
    }
    if (searching) {
        if (reacquiring_.isEmpty() || result.time-lastReacquireSeen_>std::chrono::milliseconds(550) ||
            overlapRatio(reacquiring_,best->box) < 0.22) reacquireSince_=result.time;
        reacquiring_=best->box;
        lastReacquireSeen_=result.time;
        const auto confirmation = age > std::chrono::seconds(4) || bestDistance > 0.20
            ? std::chrono::milliseconds(750) : std::chrono::milliseconds(350);
        if (result.time-reacquireSince_ < confirmation) return nullptr;
    }
    // Adapt only on clear, uncontested frames and retain the original selection
    // as a reference. An occluder or marginal detection cannot retrain the lock.
    if (!searching && recentClothing_ && bestSimilarity >= 0.73 &&
        best->confidence >= SelectableConfidence && bestScore-runnerUp >= 0.22 &&
        best->clothing && overlapRatio(predicted,best->box) >= 0.35 &&
        std::none_of(result.people.begin(),result.people.end(),[best](const auto& other) {
            return &other!=best && other.confidence>=SelectableConfidence && overlapRatio(other.box,best->box)>0.25;
        })) learnClothing(*best->clothing);
    place(best->box,result.time,searching);
    return best;
}
QRectF Framing::crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now,
                    double movementThreshold, bool centerSubject,
                    std::optional<QRectF> fixedShot, bool hold) {
    using Seconds = std::chrono::duration<double>;
    const double dt = std::clamp(Seconds(now - lastFrame_).count(), 0.001, 0.10);
    lastFrame_ = now;
    double desiredX = 0.5, desiredY = 0.5, desiredScale = 1;
    if (fixedShot) {
        desiredX = fixedShot->center().x();
        desiredY = fixedShot->center().y();
        desiredScale = fixedShot->width();
        goalsSeeded_ = false;
        if (hold) {
            x_ = desiredX;
            y_ = desiredY;
            scale_ = desiredScale;
            panVelocity_ = tiltVelocity_ = zoomVelocity_ = 0;
        }
    } else if (enabled && hasTarget(now)) {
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
    } else if (enabled && manual_ && goalsSeeded_ && now-lastSeen_ <= LockedHold) {
        desiredX = x_;
        desiredY = y_;
        desiredScale = scale_;
        panVelocity_ = tiltVelocity_ = zoomVelocity_ = 0;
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
