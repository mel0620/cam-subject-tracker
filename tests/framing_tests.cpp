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
    for (int i=1; i<=100; ++i) {
        const auto time = start + 33ms*i;
        framing.update({time,{{QRectF(0.76,0.20,0.14,0.50),0.95f}},{}});
        crop = framing.crop(source,1.65,true,time);
        EXPECT_TRUE(wide.contains(crop));
    }
    EXPECT_GT(crop.center().x(),wide.center().x()+200);
    EXPECT_LT(crop.width(),1300);
    EXPECT_NEAR(crop.width()/crop.height(),16.0/9.0,0.001);
    for (int i=101; i<430; ++i) {
        crop = framing.crop(source,1.65,true,start+33ms*i);
        EXPECT_TRUE(wide.contains(crop));
    }
    EXPECT_NEAR(crop.width(),wide.width(),1.0);
    EXPECT_EQ(framing.crop(source,1.65,false,start+15s),wide);
}
TEST(Framing, DisablingTrackingEasesFromTheCurrentShotToWide) {
    const auto start=cst::TrackingClock::now();
    const QSize size(1920,1080);
    const QRectF wide(0,0,size.width(),size.height());
    cst::Framing framing;
    QRectF cropped;
    for (int i=0;i<190;++i) {
        const auto time=start+i*33ms;
        if (i%4==0) framing.update({time,{{QRectF(0.68,0.25,0.17,0.45),0.96f}},{}});
        cropped=framing.crop(size,1.65,true,time);
    }
    ASSERT_LT(cropped.width(),1300);
    auto previous=framing.crop(size,1.65,false,start+190*33ms);
    EXPECT_GT(previous.width(),cropped.width());
    EXPECT_LT(previous.width()-cropped.width(),2);
    for (int i=191;i<550;++i) {
        const auto frame=framing.crop(size,1.65,false,start+i*33ms);
        EXPECT_GE(frame.width(),previous.width());
        EXPECT_LE(frame.width()-previous.width(),size.width()*0.17*0.033+0.30);
        previous=frame;
    }
    EXPECT_EQ(previous,wide);
}
TEST(Framing, HoldsTheShotThroughHandGestures) {
    const auto start = cst::TrackingClock::now();
    cst::Framing framing;
    const QSize source(1920,1080);
    const QRectF standing(0.39,0.23,0.22,0.48);
    const auto sample = [&](int i, QRectF box) {
        const auto time = start + i*33ms;
        if (i%4 == 0) framing.update({time,{{box,0.95f}},{}});
        return framing.crop(source,1.65,true,time);
    };
    QRectF settled;
    for (int i=0; i<240; ++i) settled = sample(i,standing);
    // A hand extends sideways for over a second. It changes box width and center.
    for (int i=240; i<284; ++i) {
        const auto crop = sample(i,QRectF(0.39,0.23,0.40,0.48));
        EXPECT_NEAR(crop.center().x(),settled.center().x(),1.0);
        EXPECT_NEAR(crop.width(),settled.width(),1.0);
    }
    // A short overhead gesture makes the whole box taller.
    for (int i=284; i<312; ++i) {
        const auto crop = sample(i,QRectF(0.39,0.08,0.22,0.63));
        EXPECT_NEAR(crop.center().y(),settled.center().y(),1.0);
        EXPECT_NEAR(crop.width(),settled.width(),1.0);
    }
}
TEST(Framing, ReframesSustainedWalkingWithLimitedSpeed) {
    const auto start=cst::TrackingClock::now();
    cst::Framing framing;
    const QSize source(1920,1080);
    QRectF previous;
    double settledX{};
    for (int i=0; i<375; ++i) {
        const auto time=start+i*33ms;
        const double progress=std::clamp((i-220)/85.0,0.0,1.0);
        const QRectF body(0.37+progress*0.23,0.25-progress*0.10,0.19,0.43+progress*0.32);
        if (i%4==0) framing.update({time,{{body,0.95f}},{}});
        const auto crop=framing.crop(source,1.65,true,time);
        if (i==219) settledX=crop.center().x();
        if (i>220) {
            EXPECT_LE(std::abs((crop.width()-previous.width())/source.width()),0.17*0.033+1e-6);
            EXPECT_LE(std::abs((crop.center().x()-previous.center().x())/source.width()),0.20*0.033+1e-6);
        }
        previous=crop;
    }
    // Zooming out as the subject approaches also constrains how far the crop can pan.
    EXPECT_GT(previous.center().x(),settledX+190);
    EXPECT_GT(previous.width(),1500);
}
TEST(Framing, HighThresholdHoldsOnSmallChangesInStance) {
    const auto start = cst::TrackingClock::now();
    cst::Framing low, high;
    const QSize source(1920,1080);
    QRectF lowCrop, highCrop;
    for (int i=0; i<360; ++i) {
        const auto time = start + i*33ms;
        const QRectF box(i<220 ? 0.39 : 0.455,0.23,0.22,0.48);
        if (i%4 == 0) {
            const cst::TrackingResult sample{time,{{box,0.95f}},{}};
            low.update(sample);
            high.update(sample);
        }
        lowCrop = low.crop(source,1.65,true,time,0.65);
        highCrop = high.crop(source,1.65,true,time,1.40);
    }
    EXPECT_NEAR(highCrop.center().x(),960.0,1.0);
    EXPECT_GT(lowCrop.center().x(),1060.0);
}
TEST(Framing, CenterSubjectRecentersTheLockedPersonSmoothly) {
    const QSize source(1920,1080);
    const cst::Detection person{{0.50,0.38,0.20,0.40},0.95f};
    const auto start = cst::TrackingClock::now();
    cst::Framing framing;
    QRectF previous, original;
    for (int i=0; i<320; ++i) {
        const auto time = start + i*33ms;
        if (i%4 == 0) {
            const cst::TrackingResult sample{time,{person},{}};
            if (i==0) framing.lock(person,time);
            else framing.update(sample);
        }
        const auto crop = framing.crop(source,1.65,true,time,1.0,i>=220);
        if (i==219) original=crop;
        if (i>=220) {
            EXPECT_LE(std::abs(crop.center().y()-previous.center().y()),0.14*0.033*source.height()+0.01);
            EXPECT_NEAR(crop.width(),original.width(),1.0);
        }
        previous=crop;
    }
    EXPECT_TRUE(framing.manual());
    EXPECT_NEAR(original.center().y(),(0.38+0.40*0.42)*source.height(),1.0);
    EXPECT_NEAR(previous.center().x(),person.box.center().x()*source.width(),1.0);
    EXPECT_NEAR(previous.center().y(),person.box.center().y()*source.height(),1.0);
}
TEST(Framing, CenterSubjectRespectsTheSourceEdges) {
    const auto start = cst::TrackingClock::now();
    const QSize source(1920,1080);
    const QRectF fullFrame(QPointF(0,0),QSizeF(source));
    const cst::Detection person{{0.86,0.75,0.12,0.20},0.95f};
    cst::Framing framing;
    QRectF crop;
    for (int i=0; i<240; ++i) {
        const auto time = start + i*33ms;
        if (i%4 == 0) framing.update({time,{person},{}});
        crop = framing.crop(source,2.0,true,time,1.0,true);
        EXPECT_TRUE(fullFrame.contains(crop));
    }
    EXPECT_NEAR(crop.right(),source.width(),1.0);
    EXPECT_NEAR(crop.bottom(),source.height(),1.0);
}
TEST(Framing, ManualLockDoesNotTransferToAnotherPerson) {
    const auto start = cst::TrackingClock::now();
    const cst::Detection left{{0.15,0.20,0.17,0.48},0.89f};
    const cst::Detection right{{0.68,0.20,0.17,0.48},0.98f};
    cst::Framing framing;
    framing.update({start,{left,right},{}});
    EXPECT_TRUE(framing.target().isEmpty());
    framing.lock(left,start);
    EXPECT_EQ(framing.target(),left.box);
    EXPECT_TRUE(framing.manual());
    framing.update({start+200ms,{right},{}});
    EXPECT_EQ(framing.target(),left.box);
    framing.update({start+3s,{right},{}});
    EXPECT_FALSE(framing.hasTarget(start+3s));
    EXPECT_EQ(framing.target(),left.box);
}
TEST(Framing, LockedSubjectCanReappearAmongPeopleWithoutTakingOverAnotherTrack) {
    const auto start = cst::TrackingClock::now();
    cst::ClothingColors blue{}, orange{};
    blue[3]=1;
    orange[52]=1;
    const cst::Detection locked{{0.35,0.20,0.18,0.45},0.8f,blue};
    const cst::Detection occluder{locked.box,0.98f,orange};
    const cst::Detection reappeared{{0.46,0.20,0.18,0.45},0.8f,blue};
    cst::Framing framing;
    framing.lock(locked,start);
    framing.update({start+200ms,{occluder},{}});
    EXPECT_EQ(framing.target(),locked.box);
    EXPECT_FALSE(framing.hasTarget(start+900ms));
    framing.update({start+1000ms,{occluder,reappeared},{}});
    EXPECT_FALSE(framing.hasTarget(start+1000ms));
    framing.update({start+1250ms,{occluder,reappeared},{}});
    EXPECT_FALSE(framing.hasTarget(start+1250ms));
    framing.update({start+1400ms,{occluder,reappeared},{}});
    EXPECT_TRUE(framing.hasTarget(start+1400ms));
    EXPECT_EQ(framing.target(),reappeared.box);
}
TEST(Framing, AmbiguousReappearanceKeepsTheOriginalLockLost) {
    const auto start = cst::TrackingClock::now();
    cst::ClothingColors clothes{};
    clothes.front()=1;
    const cst::Detection locked{{0.41,0.20,0.16,0.45},0.85f,clothes};
    const cst::Detection left{{0.31,0.20,0.16,0.45},0.95f,clothes};
    const cst::Detection right{{0.51,0.20,0.16,0.45},0.95f,clothes};
    cst::Framing framing;
    framing.lock(locked,start);
    framing.update({start+1s,{left,right},{}});
    framing.update({start+2s,{left,right},{}});
    EXPECT_FALSE(framing.hasTarget(start+2s));
    EXPECT_TRUE(framing.manual());
    EXPECT_EQ(framing.target(),locked.box);
}
TEST(Framing, RemembersSelectedPersonAcrossLongerOcclusionAndStageMovement) {
    const auto start = cst::TrackingClock::now();
    cst::ClothingColors selectedColors{}, differentColors{};
    selectedColors[16]=1;
    differentColors[21]=1;
    const cst::Detection selected{{0.14,0.22,0.14,0.43},0.96f,selectedColors};
    const cst::Detection distractor{{0.19,0.22,0.14,0.43},0.98f,differentColors};
    const cst::Detection returns{{0.63,0.21,0.14,0.43},0.79f,selectedColors};
    cst::Framing framing;
    framing.lock(selected,start);
    for (auto t : {1s,5s,10s}) framing.update({start+t,{distractor},{}});
    EXPECT_TRUE(framing.manual());
    EXPECT_FALSE(framing.hasTarget(start+10s));
    for (int i=0; i<4; ++i)
        framing.update({start+11s+i*200ms,{distractor,returns},{}});
    EXPECT_FALSE(framing.hasTarget(start+11600ms));
    framing.update({start+11800ms,{distractor,returns},{}});
    EXPECT_TRUE(framing.hasTarget(start+11800ms));
    EXPECT_EQ(framing.target(),returns.box);
}
TEST(Framing, HoldsTheLockedShotAndFollowsWeakConsistentDetections) {
    const auto start = cst::TrackingClock::now();
    cst::ClothingColors clothing{};
    clothing[0]=1;
    const cst::Detection selected{{0.22,0.26,0.15,0.42},0.92f,clothing};
    const cst::Detection partlyHidden{{0.25,0.24,0.15,0.44},0.33f,clothing};
    cst::Framing framing;
    framing.lock(selected,start);
    const QSize size(1920,1080);
    for (int i=0; i<100; ++i) {
        const auto now=start+i*33ms;
        if (i%4==0) framing.update({now,{i<35 ? selected : partlyHidden},{}});
        framing.crop(size,1.65,true,now);
    }
    EXPECT_TRUE(framing.hasTarget(start+3300ms));
    EXPECT_EQ(framing.target(),partlyHidden.box);
    QRectF held;
    for (int i=100; i<160; ++i) {
        const auto crop = framing.crop(size,1.65,true,start+i*33ms);
        if (i==122) held=crop;
        if (i>122) EXPECT_EQ(crop,held);
    }
    EXPECT_FALSE(framing.hasTarget(start+5s));
    EXPECT_TRUE(framing.manual());
}
TEST(Framing, AReconnectedLockStaysWideUntilTheSubjectIsConfirmed) {
    const auto start=cst::TrackingClock::now();
    cst::ClothingColors colors{}, otherColors{};
    colors[20]=1;
    otherColors[25]=1;
    const cst::Detection saved{{0.13,0.25,0.13,0.41},0.90f,colors};
    const cst::Detection distractor{saved.box,0.99f,otherColors};
    const cst::Detection returning{{0.65,0.24,0.13,0.42},0.90f,colors};
    const QSize source(1920,1080);
    cst::Framing framing;
    framing.restoreLock(saved,start);
    framing.update({start+150ms,{distractor},{}});
    EXPECT_FALSE(framing.hasTarget(start+150ms));
    EXPECT_EQ(framing.crop(source,1.65,true,start+150ms),QRectF(0,0,1920,1080));
    for (int i=0;i<=4;++i)
        framing.update({start+400ms+i*200ms,{distractor,returning},{}});
    EXPECT_TRUE(framing.hasTarget(start+1200ms));
    EXPECT_EQ(framing.target(),returning.box);
}
TEST(Framing, ManualPresetsEaseAndHoldFreezesTheExactCrop) {
    const auto start=cst::TrackingClock::now();
    const QSize source(1920,1080);
    cst::Framing framing;
    const QRectF preset(0.16,0.12,0.62,0.62);
    QRectF crop;
    for (int i=0;i<260;++i)
        crop=framing.crop(source,1.65,false,start+i*33ms,1.0,false,preset);
    EXPECT_NEAR(crop.x(),preset.x()*source.width(),1);
    EXPECT_NEAR(crop.width(),preset.width()*source.width(),1);
    const QRectF frozen(crop.x()/source.width(),crop.y()/source.height(),
                        crop.width()/source.width(),crop.height()/source.height());
    EXPECT_EQ(framing.crop(source,1.65,true,start+9s,1.0,false,frozen,true),crop);
    EXPECT_EQ(framing.crop(source,2.0,true,start+12s,0.65,true,frozen,true),crop);
}
}
