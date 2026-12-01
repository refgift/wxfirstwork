#include "test_framework.hpp"

#include "gui/view_model.hpp"

#include <chrono>
#include <string>

namespace {

using namespace firstwork;
using namespace firstwork::gui;

FW_TEST(view_model, formatting_helpers) {
    EXPECT_EQ(format_u64_commas(0), std::string("0"));
    EXPECT_EQ(format_u64_commas(999), std::string("999"));
    EXPECT_EQ(format_u64_commas(1000), std::string("1,000"));
    EXPECT_EQ(format_u64_commas(1234567890ULL), std::string("1,234,567,890"));

    EXPECT_EQ(format_duration(std::chrono::milliseconds(0)), std::string("00:00:00"));
    EXPECT_EQ(format_duration(std::chrono::milliseconds(3661500)), std::string("01:01:01"));
    EXPECT_EQ(log_kind_label(LogKind::Candlestick), std::string_view("CANDLESTICK"));
    EXPECT_EQ(log_kind_label(LogKind::Endangerment), std::string_view("ENDANGERMENT"));
}

FW_TEST(view_model, stopped_state_preserves_original_button_labels) {
    EngineSnapshot snap;
    snap.running = false;
    snap.state = State::WatchC1;
    snap.status_text = "first work stopped";

    const UiPresentation ui = build_presentation(snap);
    EXPECT_EQ(ui.banner_tone, BannerTone::Stopped);
    EXPECT_EQ(ui.status_text, std::string("first work stopped"));
    EXPECT_EQ(ui.start_label, std::string("START"));
    EXPECT_EQ(ui.stop_label, std::string("stop"));
    EXPECT_TRUE(ui.start_is_default);
    EXPECT_EQ(ui.candlestick_badges[0], BadgeState::Active);
    EXPECT_EQ(ui.candlestick_badges[1], BadgeState::Idle);
    EXPECT_EQ(ui.candlestick_badges[2], BadgeState::Idle);
    EXPECT_EQ(ui.endangerment_badges[0], BadgeState::Idle);
    EXPECT_EQ(ui.last_digit_text, std::string("-"));
}

FW_TEST(view_model, candlestick_locked_state_and_running_labels) {
    EngineSnapshot snap;
    snap.running = true;
    snap.state = State::WatchE2;
    snap.status_text = "CANDLESTICK";
    snap.total_samples = 1234;
    snap.candlestick_count = 1;
    snap.last_digit = 1;

    const UiPresentation ui = build_presentation(snap);
    EXPECT_EQ(ui.banner_tone, BannerTone::Candlestick);
    EXPECT_EQ(ui.status_text, std::string("CANDLESTICK"));
    EXPECT_EQ(ui.start_label, std::string("start"));
    EXPECT_EQ(ui.stop_label, std::string("STOP"));
    EXPECT_FALSE(ui.start_is_default);

    EXPECT_EQ(ui.candlestick_badges[0], BadgeState::Matched);
    EXPECT_EQ(ui.candlestick_badges[1], BadgeState::Matched);
    EXPECT_EQ(ui.candlestick_badges[2], BadgeState::Matched);
    EXPECT_EQ(ui.candlestick_phase, std::string("LOCKED"));

    EXPECT_EQ(ui.endangerment_badges[0], BadgeState::Matched);
    EXPECT_EQ(ui.endangerment_badges[1], BadgeState::Active);
    EXPECT_EQ(ui.endangerment_badges[2], BadgeState::Idle);
    EXPECT_EQ(ui.endangerment_phase, std::string("ARMED (IRON = 71)"));
    EXPECT_EQ(ui.samples_text, std::string("1,234"));
    EXPECT_EQ(ui.last_digit_text, std::string("1"));
}

FW_TEST(view_model, endangerment_transmitting_and_post_pause_states) {
    EngineSnapshot snap;
    snap.running = true;
    snap.transmitting = true;
    snap.state = State::WatchE1;
    snap.status_text = "ENDANGERMENT";
    snap.endangerment_count = 3;
    snap.transmit_count = 2;

    const UiPresentation tx_ui = build_presentation(snap);
    EXPECT_EQ(tx_ui.banner_tone, BannerTone::Transmitting);
    EXPECT_EQ(tx_ui.status_text, std::string("ENDANGERMENT — TRANSMITTING IRON (71)"));
    EXPECT_EQ(tx_ui.endangerment_badges[0], BadgeState::Matched);
    EXPECT_EQ(tx_ui.endangerment_badges[1], BadgeState::Matched);
    EXPECT_EQ(tx_ui.endangerment_badges[2], BadgeState::Matched);
    EXPECT_TRUE(tx_ui.endangerment_phase.find("TX IRON (71)") != std::string::npos);

    // Post-transmit 1s pause (status still ENDANGERMENT, transmitting now false)
    snap.transmitting = false;
    snap.transmit_count = 3;
    const UiPresentation pause_ui = build_presentation(snap);
    EXPECT_EQ(pause_ui.banner_tone, BannerTone::Endangerment);
    EXPECT_EQ(pause_ui.status_text, std::string("ENDANGERMENT"));
    EXPECT_EQ(pause_ui.endangerment_phase, std::string("POST-TRANSMIT PAUSE (1s)"));

    // Cleared status after post-transmit pause
    snap.status_text.clear();
    const UiPresentation watch_ui = build_presentation(snap);
    EXPECT_EQ(watch_ui.banner_tone, BannerTone::Watching);
    EXPECT_EQ(watch_ui.status_text, std::string(""));
}

FW_TEST(view_model, log_column_widths_expand_and_shrink_without_losing_details) {
    const std::array<int, 4> leading{105, 50, 120, 95}; // sum = 370

    // Wide window: leading columns keep preferred widths and Details fills remaining space.
    const auto wide = compute_log_column_widths(leading, 1000);
    EXPECT_EQ(wide[0], 105);
    EXPECT_EQ(wide[1], 50);
    EXPECT_EQ(wide[2], 120);
    EXPECT_EQ(wide[3], 95);
    EXPECT_EQ(wide[4], 1000 - 4 - 370);

    // Narrow window: leading columns compress smoothly so Details stays >= 140px and fits.
    const auto narrow = compute_log_column_widths(leading, 460);
    const int narrow_sum = narrow[0] + narrow[1] + narrow[2] + narrow[3] + narrow[4];
    EXPECT_TRUE(narrow[4] >= 140);
    EXPECT_TRUE(narrow_sum <= 460 - 4);
    EXPECT_TRUE(narrow[0] >= 70 && narrow[1] >= 36 && narrow[2] >= 80 && narrow[3] >= 60);

    // User dragged leading columns huge then shrunk window: Details still stays reachable.
    const std::array<int, 4> huge_leading{300, 150, 300, 200};
    const auto shrunk = compute_log_column_widths(huge_leading, 500);
    const int shrunk_sum = shrunk[0] + shrunk[1] + shrunk[2] + shrunk[3] + shrunk[4];
    EXPECT_TRUE(shrunk[4] >= 140);
    EXPECT_TRUE(shrunk_sum <= 500 - 4);
}

} // namespace
