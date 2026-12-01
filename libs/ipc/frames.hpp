#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace cst {
inline constexpr unsigned Width = 1920, Height = 1080, Fps = 30;
inline constexpr unsigned Pixels = Width * Height, FrameBytes = Pixels * 4;
inline constexpr unsigned FreshMs = 1000;
using Pixel = std::uint32_t; // bottom-up DIB, B,G,R,X bytes
using Frame = std::vector<Pixel>;
struct FrameInfo {
    std::uint64_t epoch, sequence, tick;
};
enum class ReadResult { live, unavailable, busy };
void pattern(std::span<Pixel> frame, std::uint64_t number);
void standby(std::span<Pixel> frame);
inline constexpr Pixel StandbyColor = 0xff17252a;

class Publisher final {
public:
    explicit Publisher(const std::wstring& channel = L"Program");
    ~Publisher();
    bool publish(std::span<const Pixel> pixels);
    Publisher(const Publisher&) = delete;
    Publisher& operator=(const Publisher&) = delete;
private:
    struct State;
    std::unique_ptr<State> s;
};
class Reader final {
public:
    explicit Reader(const std::wstring& channel = L"Program");
    ~Reader();
    ReadResult read(std::span<Pixel> pixels, FrameInfo& info);
    Reader(const Reader&) = delete;
    Reader& operator=(const Reader&) = delete;
private:
    struct State;
    std::unique_ptr<State> s;
};

// Smooth brief producer gaps without replaying stale video after a real loss.
class ProgramFrames final {
public:
    explicit ProgramFrames(const std::wstring& channel);
    void copyTo(std::span<Pixel> pixels);
private:
    Reader reader_;
    Frame last_;
    FrameInfo info_{};
    bool hasFrame_{};
};

// Receivers report recent sample requests on the same channel as the video.
class ConsumerActivity final {
public:
    enum class Role { Watch, Report };
    ConsumerActivity(const std::wstring& channel, Role role);
    ~ConsumerActivity();
    bool connected();
    void reportFrame();
private:
    struct State;
    std::unique_ptr<State> s;
};
}
