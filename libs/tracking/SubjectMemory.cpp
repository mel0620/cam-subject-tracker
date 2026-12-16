#include "SubjectMemory.hpp"
#include <algorithm>

namespace cst {
namespace {
constexpr double NearDuplicate = 0.92;

// Mean of the best two similarities, or the only one. Leaves out the view at `skip`.
double bestTwo(const std::vector<LookPtr>& views, const Look& look, size_t skip) {
    double best = -1, second = -1;
    int compared{};
    for (size_t i=0; i<views.size(); ++i) {
        if (i==skip) continue;
        const double value = similarity(*views[i],look);
        ++compared;
        if (value > best) { second = best; best = value; }
        else second = std::max(second,value);
    }
    return compared==0 ? 0 : compared==1 ? best : (best+second)/2;
}
}
void SubjectMemory::clear() {
    if (views_.empty()) return;
    views_.clear();
    ++revision_;
}
void SubjectMemory::remember(LookPtr look) {
    if (!look || std::any_of(views_.begin(),views_.end(),[&look](const auto& view) {
        return similarity(*view,*look) >= NearDuplicate;
    })) return;
    views_.push_back(look);
    if (views_.size() > Capacity) {
        // Drop the view the others describe best, which may be the new one.
        size_t redundant = 1;
        double highest = -1;
        for (size_t i=1; i<views_.size(); ++i) {
            const double covered = bestTwo(views_,*views_[i],i);
            if (covered > highest) { highest = covered; redundant = i; }
        }
        views_.erase(views_.begin()+static_cast<std::ptrdiff_t>(redundant));
        if (views_.back()!=look) return;
    }
    ++revision_;
}
void SubjectMemory::restore(std::vector<LookPtr> views) {
    std::erase(views,nullptr);
    if (views.size() > Capacity) views.resize(Capacity);
    if (views==views_) return;
    views_ = std::move(views);
    ++revision_;
}
double SubjectMemory::match(const Look& look) const { return bestTwo(views_,look,views_.size()); }
}
