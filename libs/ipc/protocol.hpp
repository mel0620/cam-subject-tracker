#pragma once
#include "frames.hpp"
#include <windows.h>
#include <cstddef>

namespace cst::protocol {
inline constexpr DWORD Magic = 0x31545343, Version = 1, Slots = 3;
struct Slot {
    DWORD magic, version, width, height, stride, bitCount, bytes, producerPid;
    FrameInfo info;
    Pixel image[Pixels];
};
struct Ring {
    alignas(8) LONG64 latest; // one-based sequence, zero means no committed frame
    Slot slots[Slots];
};
static_assert(sizeof(Pixel) == 4 && sizeof(FrameInfo) == 24 && offsetof(Slot, image) == 56);
std::wstring objectPrefix(const std::wstring& channel);
}
