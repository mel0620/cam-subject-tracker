#include "Crowd.hpp"

namespace cst {
void Crowd::update(std::vector<Detection>&, TrackingClock::time_point) {}
std::vector<int> Crowd::wanted(const std::vector<Detection>&, const Attention&, TrackingClock::time_point, int) const { return {}; }
void Crowd::learn(Detection&, LookPtr, TrackingClock::time_point) {}
}
