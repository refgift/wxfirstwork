#pragma once

#include <cstdint>
#include <string_view>

namespace firstwork {

// Value transmitted during endangerment mitigation (preserved from original IRON macro).
inline constexpr int kIron = 71;

// Exact mod-9 digital root reduction preserved from original wxfirstwork.cpp:
//   0 -> 0
//   n > 0 -> (n % 9 == 0) ? 9 : (n % 9)
[[nodiscard]] constexpr int reduce(std::uint64_t value) noexcept {
    if (value == 0) {
        return 0;
    }
    const std::uint64_t rem = value % 9;
    return rem == 0 ? 9 : static_cast<int>(rem);
}

// State machine watching 2-6-8 (Candlestick) then repeating 1-8-6 (Endangerment).
enum class State : std::uint8_t {
    WatchC1 = 0, // awaiting '2'
    WatchC2 = 1, // awaiting '6'
    WatchC3 = 2, // awaiting '8' -> CANDLESTICK
    WatchE1 = 3, // awaiting '1'
    WatchE2 = 4, // awaiting '8'
    WatchE3 = 5, // awaiting '6' -> ENDANGERMENT
};

enum class DetectionEvent : std::uint8_t {
    None = 0,
    Candlestick,
    Endangerment,
};

[[nodiscard]] constexpr std::string_view state_name(State s) noexcept {
    switch (s) {
    case State::WatchC1: return "WatchC1 (need 2)";
    case State::WatchC2: return "WatchC2 (need 6)";
    case State::WatchC3: return "WatchC3 (need 8)";
    case State::WatchE1: return "WatchE1 (need 1)";
    case State::WatchE2: return "WatchE2 (need 8)";
    case State::WatchE3: return "WatchE3 (need 6)";
    }
    return "Unknown";
}

[[nodiscard]] constexpr int expected_digit(State s) noexcept {
    switch (s) {
    case State::WatchC1: return 2;
    case State::WatchC2: return 6;
    case State::WatchC3: return 8;
    case State::WatchE1: return 1;
    case State::WatchE2: return 8;
    case State::WatchE3: return 6;
    }
    return 0;
}

[[nodiscard]] constexpr bool is_candlestick_locked(State s) noexcept {
    return static_cast<std::uint8_t>(s) >= static_cast<std::uint8_t>(State::WatchE1);
}

// Pure, deterministic detector value type. No I/O, no locks, no hidden state.
class Detector {
public:
    Detector() noexcept = default;

    // Reduce raw 64-bit hardware value and feed the resulting digit.
    [[nodiscard]] DetectionEvent feed_raw(std::uint64_t raw) noexcept;

    // Feed an already-reduced digit (0..9) through the 2-6-8 / 1-8-6 state machine.
    [[nodiscard]] DetectionEvent feed_digit(int digit) noexcept;

    // Reset back to WatchC1 and clear sample count / last digit.
    void reset() noexcept;

    [[nodiscard]] State state() const noexcept { return state_; }
    [[nodiscard]] std::uint64_t samples() const noexcept { return samples_; }
    [[nodiscard]] int last_digit() const noexcept { return last_digit_; }
    [[nodiscard]] int next_expected_digit() const noexcept { return expected_digit(state_); }
    [[nodiscard]] bool candlestick_locked() const noexcept { return is_candlestick_locked(state_); }

private:
    State state_ = State::WatchC1;
    std::uint64_t samples_ = 0;
    int last_digit_ = 0;
};

} // namespace firstwork
