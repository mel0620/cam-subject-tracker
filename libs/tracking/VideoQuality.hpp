#pragma once

#include <QJsonObject>
#include <QRectF>
#include <array>
#include <chrono>
#include <cstdint>
#include <span>
#include <vector>

namespace cst {
struct VideoQuality {
    bool enabled = true;
    int brightness{}, contrast{}, saturation{}, warmth{}, noiseReduction{}, sharpness{};
    bool operator==(const VideoQuality&) const = default;

    static VideoQuality read(const QJsonValue& settings);
    QJsonObject write() const;
};

class VideoQualityFilter {
public:
    void apply(std::span<std::uint32_t> pixels, QSize size, const QRectF& crop, const VideoQuality& quality);
private:
    void configure(const VideoQuality& quality);
    void reduceNoise(std::span<std::uint32_t> pixels, int stride, const QRect& area, const QRectF& crop);
    void collectLuma(std::span<const std::uint32_t> pixels, int stride, const QRect& area);

    VideoQuality quality_;
    std::array<std::array<int,256>,3> tones_{};
    std::array<int,256> noiseWeights_{};
    bool toneActive_{}, hasHistory_{};
    QRectF previousCrop_;
    QRect previousArea_;
    std::chrono::steady_clock::time_point previousFrame_{};
    std::vector<std::uint32_t> history_;
    std::vector<unsigned char> luma_;
};
}
