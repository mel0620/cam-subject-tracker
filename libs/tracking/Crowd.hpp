#pragma once
#include "Tracking.hpp"

namespace cst {
// Follows every visible person so two people who cross keep their own identity.
// For each frame call update, then wanted, then learn for every index wanted returned.
class Crowd {
public:
    // Fills track, look, lookCount, doubtful and crowded for each detection.
    void update(std::vector<Detection>& people, TrackingClock::time_point now);
    // Indices of the people to describe next, most urgent first.
    std::vector<int> wanted(const std::vector<Detection>& people, const Attention& attention,
                            TrackingClock::time_point now, int limit) const;
    // Stores a new look for the person's track and settles any doubt about it.
    // A null look only records the attempt, so others get their turn.
    void learn(Detection& person, LookPtr look, TrackingClock::time_point now);
private:
    // Early enough to precede any real time, without overflowing when subtracted.
    static constexpr TrackingClock::time_point Never{TrackingClock::duration::min()/2};
    struct Track {
        int id{};
        QRectF box;   // Where the person was last seen.
        QRectF place; // Where the person is now. Predicted while unseen.
        QPointF velocity;
        std::optional<ClothingColors> clothing;
        TrackingClock::time_point seen{};
        TrackingClock::time_point described = Never;
        TrackingClock::time_point doubted = Never;   // When the current doubt began.
        TrackingClock::time_point contested = Never; // Latest moment the id could have switched.
        LookPtr look;
        int lookCount{};
        int sightings{};
        bool doubtful{}, crowded{};
        std::vector<int> near; // Whom this person touched when last seen, and while unseen since.
        void doubt(TrackingClock::time_point now);
    };
    const Track* find(int id) const;
    std::vector<Track> tracks_;
    TrackingClock::time_point last_ = Never;
    int nextId_ = 1;
};
}
