#include "gui/view_model.hpp"

#include <cstdio>

namespace firstwork::gui {

std::string format_duration(std::chrono::milliseconds ms) {
    const auto clamped = ms.count() < 0 ? 0LL : static_cast<long long>(ms.count());
    const auto total_sec = clamped / 1000;
    const auto hrs = total_sec / 3600;
    const auto mins = (total_sec % 3600) / 60;
    const auto secs = total_sec % 60;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", hrs, mins, secs);
    return std::string(buf);
}

std::string format_u64_commas(std::uint64_t value) {
    const std::string raw = std::to_string(value);
    std::string out;
    out.reserve(raw.size() + raw.size() / 3);
    const std::size_t n = raw.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) {
            out.push_back(',');
        }
        out.push_back(raw[i]);
    }
    return out;
}

std::string_view log_kind_label(LogKind kind) noexcept {
    switch (kind) {
    case LogKind::Info: return "INFO";
    case LogKind::Candlestick: return "CANDLESTICK";
    case LogKind::Endangerment: return "ENDANGERMENT";
    case LogKind::Transmit: return "TRANSMIT";
    case LogKind::Reset: return "RESET";
    case LogKind::Stopped: return "STOPPED";
    }
    return "EVENT";
}

UiPresentation build_presentation(const EngineSnapshot& snap) {
    UiPresentation ui;

    // Preserves original Start/STOP capitalization & default-button toggling.
    if (snap.running) {
        ui.start_label = "start";
        ui.stop_label = "STOP";
        ui.start_is_default = false;
    } else {
        ui.start_label = "START";
        ui.stop_label = "stop";
        ui.start_is_default = true;
    }

    const bool is_tx = snap.transmitting;
    const bool is_endangerment = is_tx || snap.status_text == "ENDANGERMENT";
    const bool is_candlestick = snap.status_text == "CANDLESTICK";

    if (is_tx) {
        ui.banner_tone = BannerTone::Transmitting;
        ui.status_text = "ENDANGERMENT — TRANSMITTING IRON (71)";
    } else if (is_endangerment) {
        ui.banner_tone = BannerTone::Endangerment;
        ui.status_text = "ENDANGERMENT";
    } else if (is_candlestick) {
        ui.banner_tone = BannerTone::Candlestick;
        ui.status_text = "CANDLESTICK";
    } else if (snap.running) {
        ui.banner_tone = BannerTone::Watching;
        ui.status_text = snap.status_text; // preserves "" after transmit clear & "Thread Started"
    } else {
        ui.banner_tone = BannerTone::Stopped;
        ui.status_text = snap.status_text.empty() ? "first work stopped" : snap.status_text;
    }

    const bool locked = is_candlestick_locked(snap.state);
    const int st = static_cast<int>(snap.state);

    // Stage 1: Candlestick (2 -> 6 -> 8)
    ui.candlestick_badges[0] = (locked || st >= 1) ? BadgeState::Matched
                                                   : (st == 0 ? BadgeState::Active : BadgeState::Idle);
    ui.candlestick_badges[1] = (locked || st >= 2) ? BadgeState::Matched
                                                   : (st == 1 ? BadgeState::Active : BadgeState::Idle);
    ui.candlestick_badges[2] = locked ? BadgeState::Matched
                                      : (st == 2 ? BadgeState::Active : BadgeState::Idle);
    ui.candlestick_phase = locked ? "LOCKED" : std::string(state_name(snap.state));

    // Stage 2: Endangerment (1 -> 8 -> 6)
    ui.endangerment_badges[0] = is_endangerment
        ? BadgeState::Matched
        : (locked && st >= 4 ? BadgeState::Matched
                             : (locked && st == 3 ? BadgeState::Active : BadgeState::Idle));
    ui.endangerment_badges[1] = is_endangerment
        ? BadgeState::Matched
        : (locked && st >= 5 ? BadgeState::Matched
                             : (locked && st == 4 ? BadgeState::Active : BadgeState::Idle));
    ui.endangerment_badges[2] = is_endangerment
        ? BadgeState::Matched
        : (locked && st == 5 ? BadgeState::Active : BadgeState::Idle);

    if (is_tx) {
        ui.endangerment_phase = "TX IRON (71)  0 -> 110us -> 71 -> 110us -> 0 -> 1s";
    } else if (is_endangerment) {
        ui.endangerment_phase = "POST-TRANSMIT PAUSE (1s)";
    } else if (locked) {
        ui.endangerment_phase = "ARMED (IRON = 71)";
    } else {
        ui.endangerment_phase = "WAITING FOR CANDLESTICK";
    }

    ui.samples_text = format_u64_commas(snap.total_samples);
    ui.candlesticks_text = std::to_string(snap.candlestick_count);
    ui.endangerments_text = std::to_string(snap.endangerment_count);
    ui.transmits_text = std::to_string(snap.transmit_count);
    ui.last_digit_text = snap.total_samples > 0 ? std::to_string(snap.last_digit) : "-";
    ui.uptime_text = format_duration(snap.elapsed_running);

    return ui;
}

std::array<int, 5> compute_log_column_widths(
    const std::array<int, 4>& preferred_leading,
    int client_width,
    int min_details_width
) noexcept {
    constexpr std::array<int, 4> kMinLeading{70, 36, 80, 60};
    constexpr int kRightMargin = 4;

    std::array<int, 5> out{};
    int leading_sum = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        out[i] = preferred_leading[i] < kMinLeading[i] ? kMinLeading[i] : preferred_leading[i];
        leading_sum += out[i];
    }

    const int usable = client_width > kRightMargin ? client_width - kRightMargin : 0;
    const int min_details = min_details_width < 60 ? 60 : min_details_width;

    if (usable <= 0) {
        out[4] = min_details;
        return out;
    }

    if (leading_sum + min_details <= usable) {
        out[4] = usable - leading_sum;
        return out;
    }

    // Window shrunk tighter than leading + min_details: proportionally compress leading
    // columns down toward kMinLeading so Details and its resize handle stay visible.
    const int target_leading = usable > min_details ? usable - min_details : 0;
    int min_leading_sum = 0;
    for (int w : kMinLeading) {
        min_leading_sum += w;
    }

    if (target_leading <= min_leading_sum) {
        for (std::size_t i = 0; i < 4; ++i) {
            out[i] = kMinLeading[i];
        }
        const int rem = usable - min_leading_sum;
        out[4] = rem > 60 ? rem : 60;
        return out;
    }

    const int excess = leading_sum - min_leading_sum;
    const int allowed_excess = target_leading - min_leading_sum;
    int adjusted_sum = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const int col_excess = out[i] - kMinLeading[i];
        const int scaled = excess > 0 ? (col_excess * allowed_excess) / excess : 0;
        out[i] = kMinLeading[i] + scaled;
        adjusted_sum += out[i];
    }

    const int rem = usable - adjusted_sum;
    out[4] = rem > min_details ? rem : min_details;
    return out;
}

} // namespace firstwork::gui
