#pragma once
#include "SubjectMemory.hpp"
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <chrono>
#include <memory>
#include <optional>
#include <vector>
#include <array>
#include <unordered_map>

namespace cst {
using TrackingClock = std::chrono::steady_clock;
using ClothingColors = std::array<float,64>;
inline constexpr float SelectableConfidence = 0.44f;
inline constexpr int MaxPeople = 24;
struct Detection {
    QRectF box;
    float confidence;
    std::optional<ClothingColors> clothing;
    int track = -1;        // Crowd's id for this person, or -1 before assignment.
    LookPtr look;          // The track's latest clean look, or null.
    int lookCount = 0;     // Rises each time the track gets a new look.
    bool doubtful = false; // Met another person since the last look, so the id may have switched.
    bool crowded = false;  // Overlaps another person now. A look taken here would mix both.
};
// Who the framing needs looks of. The detector uses it to choose whom to describe first.
struct Attention {
    int subject = -1;       // Track being followed, or -1.
    bool searching = false; // The subject is lost and every visible person is a candidate.
};
struct TrackingResult {
    TrackingClock::time_point time{};
    std::vector<Detection> people;
    QString error;
    bool recognizing = false; // The recognition model is loaded.
};

// Finds and identifies the people in one frame. Frames must arrive in time order.
class PeopleFinder {
public:
    // The folder holds person.onnx and subject.onnx. Works without the second, using clothing colors only.
    explicit PeopleFinder(const QString& modelFolder);
    ~PeopleFinder();
    TrackingResult find(const QImage& source, const Attention& attention, TrackingClock::time_point time);
private:
    struct Models;
    std::unique_ptr<Models> models_;
};

// Runs PeopleFinder on its own thread and keeps only the newest frame waiting.
class PersonDetector {
public:
    explicit PersonDetector(const QString& modelFolder);
    ~PersonDetector();
    void submit(const QImage& source, const Attention& attention = {});
    std::optional<TrackingResult> take();
private:
    struct Worker;
    std::unique_ptr<Worker> worker;
};

class Framing {
public:
    void update(const TrackingResult& result);
    void lock(const Detection& detection, TrackingClock::time_point time);
    void restoreLock(const Detection& detection, TrackingClock::time_point now, std::vector<LookPtr> views = {});
    void reset();
    QRectF crop(QSize source, double zoom, bool enabled, TrackingClock::time_point now,
                double movementThreshold = 1.0, bool centerSubject = false,
                std::optional<QRectF> fixedShot = {}, bool hold = false);
    QRectF target() const { return person_; }
    bool hasTarget(TrackingClock::time_point now) const;
    bool manual() const { return manual_; }
    std::optional<Detection> lockReference() const;
    // Whom the detector should describe next.
    Attention attention() const { return {subjectTrack_, searching_}; }
    const SubjectMemory& memory() const { return memory_; }
    // The remembered subject is out of sight and will be recognised when they return.
    bool remembering() const { return searching_ && !memory_.empty(); }
private:
    static constexpr auto Hold = std::chrono::milliseconds(750);
    // Without a memory the subject is followed by position and clothing. Both return the subject when found.
    const Detection* updateAutomatic(const TrackingResult& result);
    const Detection* updateLocked(const TrackingResult& result);
    // With a memory the subject is followed by track and recognised by look. See Following.cpp.
    struct Person {
        TrackingClock::time_point seen{}, firstLook{}, lastLook{};
        std::vector<double> matches; // Recent looks since the last doubt, newest last.
        int lookCount{};
        bool newLook{};
        bool stranger{};  // Was seen beside the verified subject, so is someone else.
        bool contender{}; // Met the subject and may have switched ids with them.
        double match() const;
    };
    struct Since { int track = -1; TrackingClock::time_point time{}; };
    void trackSubject(const Detection& subject);
    void forgetPeople();
    void updateRemembered(const TrackingResult& result);
    void observe(const TrackingResult& result);
    void follow(const TrackingResult& result);
    void verify(const TrackingResult& result, const Detection& subject);
    void learn(const Detection& subject);
    void search(const TrackingResult& result);
    void adoptLoneSpeaker(const TrackingResult& result);
    void take(const Detection& person, TrackingClock::time_point time);
    void lose();
    struct Goal {
        double value{};
        int direction{};
        TrackingClock::time_point since{};
        void set(double next);
        bool update(double next, double deadZone, TrackingClock::time_point now,
                    std::chrono::milliseconds hold);
    };
    SubjectMemory memory_;
    int subjectTrack_ = -1;
    bool searching_{};
    bool unverified_{};                     // The subject's id may have switched. A new look must confirm it.
    TrackingClock::time_point separated_{}; // When an unverified subject could first be described.
    int trust_{};                           // Good looks since the subject was last in question.
    std::vector<LookPtr> unfamiliar_;       // Consecutive poor matches on a trusted track.
    std::unordered_map<int,Person> people_;
    Since waiting_, alone_;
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
