#pragma once
#include <array>
#include <cstddef>
#include <memory>

namespace cst {
// Overall appearance of one person from the recognition model, scaled to unit length.
using Look = std::array<float,768>;
using LookPtr = std::shared_ptr<const Look>;
inline double similarity(const Look& a, const Look& b) {
    double sum = 0;
    for (size_t i=0; i<a.size(); ++i) sum += double(a[i])*b[i];
    return sum;
}
}
