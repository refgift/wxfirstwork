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

} // namespace
