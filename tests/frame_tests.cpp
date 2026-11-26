#include "frames.hpp"
#include "protocol.hpp"
#include <gtest/gtest.h>
#include <windows.h>
#include <stdexcept>

namespace {
std::wstring channel() { return L"Unit." + std::to_wstring(GetCurrentProcessId()); }
TEST(Pattern, BottomUpBarsAndMarkerMove) {
    cst::Frame a(cst::Pixels), b(cst::Pixels);
    cst::pattern(a, 0); cst::pattern(b, 10);
    EXPECT_NE(a[0], b[0]);
    EXPECT_EQ(a.back(), b.back());
    EXPECT_NE(a.back(), a[a.size() - cst::Width]);
    cst::standby(b);
    EXPECT_EQ(b[0], cst::StandbyColor);
    EXPECT_EQ(b.back(), cst::StandbyColor);
}
TEST(Ipc, LatestCompleteFrameSurvivesProducerReplacement) {
    cst::Frame frame(cst::Pixels, 17), out(cst::Pixels);
    cst::Reader reader(channel());
    cst::FrameInfo info{};
    std::uint64_t oldEpoch{};
    {
        cst::Publisher writer(channel());
        EXPECT_THROW((cst::Publisher(channel())), std::runtime_error);
        EXPECT_FALSE(writer.publish(std::span(frame).first(1)));
        for (unsigned seq = 1; seq <= 5; ++seq) {
            frame.front() = frame.back() = seq;
            ASSERT_TRUE(writer.publish(frame));
        }
        ASSERT_EQ(reader.read(out, info), cst::ReadResult::live);
        EXPECT_EQ(info.sequence, 5u);
        EXPECT_EQ(out, frame);
        oldEpoch = info.epoch;
    }
    EXPECT_EQ(reader.read(out, info), cst::ReadResult::unavailable);
    cst::Publisher writer(channel());
    ASSERT_TRUE(writer.publish(frame));
    ASSERT_EQ(reader.read(out, info), cst::ReadResult::live);
    EXPECT_NE(info.epoch, oldEpoch);
    EXPECT_EQ(info.sequence, 1u);
}
TEST(Ipc, MissingStaleAndUndersizedSamples) {
    cst::Frame frame(cst::Pixels);
    cst::FrameInfo info{};
    cst::Reader absent(channel() + L".absent");
    EXPECT_EQ(absent.read(frame, info), cst::ReadResult::unavailable);
    cst::Publisher writer(channel()); cst::Reader reader(channel());
    ASSERT_TRUE(writer.publish(frame));
    EXPECT_EQ(reader.read(std::span(frame).first(3), info), cst::ReadResult::unavailable);
    Sleep(cst::FreshMs + 60);
    EXPECT_EQ(reader.read(frame, info), cst::ReadResult::unavailable);
}
TEST(Ipc, RejectsCorruptMetadataBeforeCopyingPixels) {
    using namespace cst::protocol;
    const auto id = channel() + L".corrupt";
    cst::Publisher writer(id);
    cst::Reader reader(id);
    cst::Frame source(cst::Pixels, 10), destination(cst::Pixels, 99);
    ASSERT_TRUE(writer.publish(source));
    HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, (objectPrefix(id) + L".Frames").c_str());
    ASSERT_NE(mapping, nullptr);
    auto* ring = static_cast<Ring*>(MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Ring)));
    ASSERT_NE(ring, nullptr);
    // A single test thread owns all publication and consumption in this fixture.
    auto& slot = ring->slots[ring->latest % Slots];
    cst::FrameInfo info{};
    for (auto field : {&Slot::magic, &Slot::version, &Slot::width, &Slot::height,
                       &Slot::stride, &Slot::bitCount, &Slot::bytes}) {
        const auto saved = slot.*field;
        slot.*field = 0xffffffff;
        EXPECT_EQ(reader.read(destination, info), cst::ReadResult::unavailable);
        EXPECT_EQ(destination.front(), 99u);
        slot.*field = saved;
    }
    EXPECT_EQ(reader.read(destination, info), cst::ReadResult::live);
    EXPECT_EQ(destination.back(), 10u);
    UnmapViewOfFile(ring);
    CloseHandle(mapping);
}
}
