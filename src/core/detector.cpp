#include "core/detector.hpp"

namespace firstwork {

DetectionEvent Detector::feed_raw(std::uint64_t raw) noexcept {
    return feed_digit(reduce(raw));
}

DetectionEvent Detector::feed_digit(int digit) noexcept {
    ++samples_;
    last_digit_ = digit;

    switch (state_) {
    case State::WatchC1:
        if (digit == 2) {
            state_ = State::WatchC2;
        }
        return DetectionEvent::None;

    case State::WatchC2:
        if (digit == 6) {
            state_ = State::WatchC3;
        }
        return DetectionEvent::None;

    case State::WatchC3:
        if (digit == 8) {
            state_ = State::WatchE1;
            return DetectionEvent::Candlestick;
        }
        return DetectionEvent::None;

    case State::WatchE1:
        if (digit == 1) {
            state_ = State::WatchE2;
        }
        return DetectionEvent::None;

    case State::WatchE2:
        if (digit == 8) {
            state_ = State::WatchE3;
        }
        return DetectionEvent::None;

    case State::WatchE3:
        if (digit == 6) {
            state_ = State::WatchE1;
            return DetectionEvent::Endangerment;
        }
        return DetectionEvent::None;
    }

    return DetectionEvent::None;
}

void Detector::reset() noexcept {
    state_ = State::WatchC1;
    samples_ = 0;
    last_digit_ = 0;
}

} // namespace firstwork
