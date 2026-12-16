#pragma once
#include "Tracking.hpp"

namespace cst {
// Follows every visible person so two people who cross keep their own identity.
class Crowd {
public:
    // Fills track, look, lookCount, doubtful and crowded for each detection.
    void update(std::vector<Detection>& people, TrackingClock::time_point now);
    // Indices of the people to describe next, most urgent first.
    std::vector<int> wanted(const std::vector<Detection>& people, const Attention& attention,
                            TrackingClock::time_point now, int limit) const;
    // Stores a new look for the person's track and settles any doubt about it.
    void learn(Detection& person, LookPtr look, TrackingClock::time_point now);
};
}
