#pragma once

#include "core/engine.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

namespace firstwork::gui {

enum class BannerTone : std::uint8_t {
    Stopped = 0,
    Watching,
    Candlestick,
    Endangerment,
    Transmitting,
};

enum class BadgeState : std::uint8_t {
    Idle = 0,
    Active,
    Matched,
};

struct UiPresentation {
    BannerTone banner_tone = BannerTone::Stopped;
    std::string status_text;
    std::string start_label;
    std::string stop_label;
    bool start_is_default = true;

    std::array<BadgeState, 3> candlestick_badges{BadgeState::Active, BadgeState::Idle, BadgeState::Idle};
    std::string candlestick_phase;

    std::array<BadgeState, 3> endangerment_badges{BadgeState::Idle, BadgeState::Idle, BadgeState::Idle};
    std::string endangerment_phase;

    std::string samples_text;
    std::string candlesticks_text;
    std::string endangerments_text;
    std::string transmits_text;
    std::string last_digit_text;
    std::string uptime_text;
};

[[nodiscard]] std::string format_duration(std::chrono::milliseconds ms);
[[nodiscard]] std::string format_u64_commas(std::uint64_t value);
[[nodiscard]] std::string_view log_kind_label(LogKind kind) noexcept;

// Pure transformation from an immutable EngineSnapshot into UI presentation data.
// Zero wxWidgets dependencies so every state transition can be unit-tested headlessly.
[[nodiscard]] UiPresentation build_presentation(const EngineSnapshot& snap);

// Computes Event Log column widths (Time, #, Event, Sample, Details) so the Details
// column dynamically fills available space on window grow/shrink and leading columns
// never push Details or its resize handle off-screen when shrinking.
[[nodiscard]] std::array<int, 5> compute_log_column_widths(
    const std::array<int, 4>& preferred_leading,
    int client_width,
    int min_details_width = 140
) noexcept;

} // namespace firstwork::gui
