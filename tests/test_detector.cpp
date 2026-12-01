#include "test_framework.hpp"

#include "core/detector.hpp"
#include "core/hardware.hpp"

#include <cstdint>
#include <limits>
#include <vector>

namespace {

using namespace firstwork;

FW_TEST(detector, reduce_exact_mod9_semantics) {
    EXPECT_EQ(reduce(0), 0);
    EXPECT_EQ(reduce(1), 1);
    EXPECT_EQ(reduce(2), 2);
    EXPECT_EQ(reduce(6), 6);
    EXPECT_EQ(reduce(8), 8);
    EXPECT_EQ(reduce(9), 9);
    EXPECT_EQ(reduce(10), 1);
    EXPECT_EQ(reduce(18), 9);
    EXPECT_EQ(reduce(19), 1);
    EXPECT_EQ(reduce(268), 7);
    EXPECT_EQ(reduce(186), 6);
    // UINT64_MAX = 18446744073709551615; sum of digits = 87 -> 8+7 = 15 -> 6
    EXPECT_EQ(reduce(std::numeric_limits<std::uint64_t>::max()), 6);
}

FW_TEST(detector, candlestick_and_endangerment_contiguous) {
    Detector d;
    EXPECT_EQ(d.state(), State::WatchC1);
    EXPECT_FALSE(d.candlestick_locked());

    EXPECT_EQ(d.feed_digit(2), DetectionEvent::None);
    EXPECT_EQ(d.state(), State::WatchC2);

    EXPECT_EQ(d.feed_digit(6), DetectionEvent::None);
    EXPECT_EQ(d.state(), State::WatchC3);

    EXPECT_EQ(d.feed_digit(8), DetectionEvent::Candlestick);
    EXPECT_EQ(d.state(), State::WatchE1);
    EXPECT_TRUE(d.candlestick_locked());

    EXPECT_EQ(d.feed_digit(1), DetectionEvent::None);
    EXPECT_EQ(d.state(), State::WatchE2);

    EXPECT_EQ(d.feed_digit(8), DetectionEvent::None);
    EXPECT_EQ(d.state(), State::WatchE3);

    EXPECT_EQ(d.feed_digit(6), DetectionEvent::Endangerment);
    // Returns to WatchE1 (state 3), staying locked on candlestick.
    EXPECT_EQ(d.state(), State::WatchE1);
    EXPECT_TRUE(d.candlestick_locked());
    EXPECT_EQ(d.samples(), std::uint64_t{6});
}

FW_TEST(detector, non_contiguous_noise_preserves_progress) {
    Detector d;
    // Noise digits including 0 (from raw == 0) must not reset partial sequence progress.
    const std::vector<int> stream = {
        0, 9, 1, 2,          // matches '2' -> WatchC2
        0, 2, 3, 4, 5, 6,    // matches '6' -> WatchC3
        1, 6, 7, 9, 8,       // matches '8' -> Candlestick, WatchE1
        2, 6, 8, 0, 1,       // matches '1' -> WatchE2
        1, 2, 3, 8,          // matches '8' -> WatchE3
        9, 8, 7, 6,          // matches '6' -> Endangerment, WatchE1
        1, 8, 6              // second Endangerment without re-matching Candlestick
    };

    int candlesticks = 0;
    int endangerments = 0;
    for (int digit : stream) {
        const auto ev = d.feed_digit(digit);
        if (ev == DetectionEvent::Candlestick) ++candlesticks;
        if (ev == DetectionEvent::Endangerment) ++endangerments;
    }

    EXPECT_EQ(candlesticks, 1);
    EXPECT_EQ(endangerments, 2);
    EXPECT_EQ(d.state(), State::WatchE1);
    EXPECT_EQ(d.samples(), static_cast<std::uint64_t>(stream.size()));
}

FW_TEST(detector, feed_raw_uses_reduce_and_reset_clears_state) {
    Detector d;
    // Raw values whose mod-9 reductions are 2, 6, 8, 1, 8, 6:
    EXPECT_EQ(d.feed_raw(11), DetectionEvent::None);           // 11 -> 2
    EXPECT_EQ(d.feed_raw(15), DetectionEvent::None);           // 15 -> 6
    EXPECT_EQ(d.feed_raw(17), DetectionEvent::Candlestick);    // 17 -> 8
    EXPECT_EQ(d.feed_raw(10), DetectionEvent::None);           // 10 -> 1
    EXPECT_EQ(d.feed_raw(26), DetectionEvent::None);           // 26 -> 8
    EXPECT_EQ(d.feed_raw(24), DetectionEvent::Endangerment);   // 24 -> 6

    d.reset();
    EXPECT_EQ(d.state(), State::WatchC1);
    EXPECT_EQ(d.samples(), std::uint64_t{0});
    EXPECT_EQ(d.last_digit(), 0);
    EXPECT_FALSE(d.candlestick_locked());
}

FW_TEST(hardware, rdrand_smoke_if_supported) {
    if (!cpu_supports_rdrand()) {
        return;
    }
    const std::uint64_t a = rdrand_u64();
    const std::uint64_t b = rdrand_u64();
    const std::uint64_t c = rdrand_u64();
    // Over 3 independent 64-bit hardware draws, all three being equal is ~2^-128.
    EXPECT_FALSE(a == b && b == c);
    const int r = reduce(a);
    EXPECT_TRUE(r >= 0 && r <= 9);
}

} // namespace
