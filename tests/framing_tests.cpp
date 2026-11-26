#include "Tracking.hpp"
#include <gtest/gtest.h>

namespace {
using namespace std::chrono_literals;
TEST(Framing, SinglePersonDrivesSmoothBoundedPanAndReturnsWide) {
    const auto start = cst::TrackingClock::now();
    const QSize source(1920,1080);
    cst::Framing framing;
    auto wide = framing.crop(source,1.65,true,start);
    EXPECT_EQ(wide,QRectF(0,0,1920,1080));
    QRectF crop;
    for (int i=1; i<=30; ++i) {
        const auto time = start + 33ms*i;
        framing.update({time,{{QRectF(0.76,0.20,0.14,0.50),0.95f}},{}},std::nullopt);
        crop = framing.crop(source,1.65,true,time);
        EXPECT_TRUE(wide.contains(crop));
    }
    EXPECT_GT(crop.center().x(),wide.center().x()+200);
    EXPECT_LT(crop.width(),1300);
    EXPECT_NEAR(crop.width()/crop.height(),16.0/9.0,0.001);
    for (int i=31; i<155; ++i) {
        crop = framing.crop(source,1.65,true,start+33ms*i);
        EXPECT_TRUE(wide.contains(crop));
    }
    EXPECT_NEAR(crop.width(),wide.width(),1.0);
    EXPECT_EQ(framing.crop(source,1.65,false,start+6s),wide);
}
TEST(Framing, ManualLockDoesNotTransferToAnotherPerson) {
    const auto start = cst::TrackingClock::now();
    const cst::Detection left{{0.15,0.20,0.17,0.48},0.89f};
    const cst::Detection right{{0.68,0.20,0.17,0.48},0.98f};
    cst::Framing framing;
    framing.update({start,{left,right},{}},std::nullopt);
    EXPECT_TRUE(framing.target().isEmpty());
    framing.update({start,{left,right},{}},left.box.center());
    EXPECT_EQ(framing.target(),left.box);
    EXPECT_TRUE(framing.manual());
    framing.update({start+200ms,{right},{}},std::nullopt);
    EXPECT_EQ(framing.target(),left.box);
    framing.update({start+3s,{right},{}},std::nullopt);
    EXPECT_FALSE(framing.hasTarget(start+3s));
    EXPECT_EQ(framing.target(),left.box);
}
}
