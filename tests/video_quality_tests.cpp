#include "VideoQuality.hpp"
#include <gtest/gtest.h>
#include <array>

namespace {
constexpr std::uint32_t gray(int level) { return 0xff000000u | std::uint32_t(level)*0x00010101u; }
TEST(VideoQuality, NeutralAndBypassedSettingsPreserveTheSource) {
    cst::VideoQualityFilter filter;
    const std::array<std::uint32_t,4> source{0xff1c3255,0xffab9dc3,0xff00fe20,0xff08034a};
    auto pixels=source;
    filter.apply(pixels,{2,2},{0,0,2,2},{});
    EXPECT_EQ(pixels,source);
    cst::VideoQuality quality;
    quality.enabled=false;
    quality.brightness=75;
    quality.noiseReduction=80;
    filter.apply(pixels,{2,2},{0,0,2,2},quality);
    EXPECT_EQ(pixels,source);
}
TEST(VideoQuality, ContrastAndSaturationChangeOnlyPicturePixels) {
    cst::VideoQualityFilter filter;
    auto pixels=std::array<std::uint32_t,8>{gray(0),gray(96),gray(160),gray(0),
                                           gray(0),0xffc05818,0xff50a029,gray(0)};
    cst::VideoQuality quality;
    quality.contrast=65;
    quality.saturation=-100;
    filter.apply(pixels,{4,2},{0,0,2,2},quality);
    EXPECT_LT(pixels[1]&255,96u);
    EXPECT_GT(pixels[2]&255,160u);
    EXPECT_EQ((pixels[5]>>16)&255,pixels[5]&255);
    for (const auto edge : {0,3,4,7}) EXPECT_EQ(pixels[edge],gray(0));
}
TEST(VideoQuality, WarmthAndSharpnessKeepBlackAndWhiteClamped) {
    cst::VideoQualityFilter filter;
    auto pixels=std::array<std::uint32_t,9>{
        gray(90),gray(90),gray(160),
        gray(90),gray(100),gray(160),
        gray(90),gray(90),gray(160),
    };
    cst::VideoQuality quality;
    quality.warmth=50;
    quality.sharpness=70;
    filter.apply(pixels,{3,3},{0,0,3,3},quality);
    EXPECT_GT((pixels[4]>>16)&255,pixels[4]&255);
    EXPECT_LT((pixels[4]>>8)&255,100u);
    EXPECT_EQ(pixels[4]>>24,255u);
}
TEST(VideoQuality, NoiseReductionLeavesMotionAndCropChangesUntouched) {
    cst::VideoQualityFilter filter;
    cst::VideoQuality quality;
    quality.noiseReduction=100;
    auto pixels=std::array<std::uint32_t,2>{gray(100),gray(100)};
    filter.apply(pixels,{2,1},{0,0,200,100},quality);
    pixels={gray(104),gray(180)};
    filter.apply(pixels,{2,1},{0,0,200,100},quality);
    EXPECT_EQ(pixels[0],gray(102));
    EXPECT_EQ(pixels[1],gray(180));
    pixels={gray(104),gray(184)};
    filter.apply(pixels,{2,1},{5,0,200,100},quality);
    EXPECT_EQ(pixels[0],gray(104));
    EXPECT_EQ(pixels[1],gray(184));
}
}
