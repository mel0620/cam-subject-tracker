#pragma once
#include "Look.hpp"
#include <vector>

namespace cst {
// Remembers several views of one person, such as front, back and different lighting.
class SubjectMemory {
public:
    static constexpr size_t Capacity = 12;
    void clear();
    bool empty() const { return views_.empty(); }
    // Adds a view when it shows something new. The first view is never replaced.
    void remember(LookPtr look);
    void restore(std::vector<LookPtr> views);
    // How well a look matches the remembered person, from about 0 to 1.
    double match(const Look& look) const;
    const std::vector<LookPtr>& views() const { return views_; }
    int revision() const { return revision_; } // Changes whenever views change.
private:
    std::vector<LookPtr> views_;
    int revision_{};
};
}
