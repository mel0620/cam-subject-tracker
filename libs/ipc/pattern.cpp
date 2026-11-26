#include "frames.hpp"
#include <algorithm>
#include <array>

namespace cst {
void pattern(std::span<Pixel> frame, std::uint64_t number) {
    if (frame.size() != Pixels) return;
    constexpr std::array<Pixel, 8> bars{0xffdddddd, 0xffd4c32d, 0xff58c5c1, 0xff5cad6a,
                                       0xffb767af, 0xffd16755, 0xff4c65af, 0xff303638};
    auto row = frame.first(Width);
    for (unsigned i = 0; i < bars.size(); ++i)
        std::fill_n(row.begin() + i * Width / bars.size(), Width / bars.size(), bars[i]);
    for (unsigned y = Height / 6; y < Height; ++y)
        std::copy(row.begin(), row.end(), frame.begin() + y * Width);
    const unsigned cursor = static_cast<unsigned>((number % Width) * 12 % Width);
    std::fill(row.begin(), row.end(), 0xff202a2c);
    std::fill(row.begin() + cursor, row.begin() + std::min(Width, cursor + 40), 0xffdfefe6);
    for (unsigned y = 1; y < Height / 6; ++y)
        std::copy(row.begin(), row.end(), frame.begin() + y * Width);
}
void standby(std::span<Pixel> frame) {
    if (frame.size() != Pixels) return;
    std::fill(frame.begin(), frame.end(), StandbyColor);
    // Three short horizontal marks remain legible on a projector.
    for (unsigned y = Height/2 - 6; y < Height/2 + 6; ++y)
        for (unsigned i = 0; i < 3; ++i)
            std::fill_n(frame.begin() + y * Width + Width/2 - 57 + i*42, 30, 0xff79a99e);
}
}
