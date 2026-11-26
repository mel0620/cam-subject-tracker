#include "test_pattern.hpp"
#include "frames.hpp"
#include <algorithm>
#include <chrono>
#include <thread>

namespace cst {
void publishTestPattern(std::stop_token stop, const std::wstring& channel) {
    using namespace std::chrono;
    Publisher output(channel);
    Frame pixels(Pixels);
    const auto start = steady_clock::now();
    std::uint64_t number{};
    while (!stop.stop_requested()) {
        pattern(pixels, number);
        output.publish(pixels);
        const auto elapsed = duration_cast<microseconds>(steady_clock::now() - start).count();
        number = std::max<std::uint64_t>(number + 1, elapsed * Fps / 1000000 + 1);
        std::this_thread::sleep_until(start + microseconds(number * 1000000 / Fps));
    }
}
}
