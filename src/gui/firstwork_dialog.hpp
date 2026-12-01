#pragma once

#include "core/engine.hpp"
#include "core/hardware.hpp"
#include "gui/view_model.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/event.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/timer.h>

namespace firstwork::gui {

wxDECLARE_EVENT(EVT_ENGINE_UPDATE, wxThreadEvent);

// Modern C++23 wxWidgets dialog preserving the original "First Work" design.
// Ownership:
//   - Child wxWindow controls and sizers are owned by wxWidgets parent-child hierarchy.
//   - `engine_` is exclusively owned via std::unique_ptr and deterministically stopped
//     in on_close() and ~FirstWorkDialog() before any child widgets are destroyed.
class FirstWorkDialog final : public wxDialog {
public:
    explicit FirstWorkDialog(std::unique_ptr<Hardware> hardware, bool auto_start);
    ~FirstWorkDialog() override;

    FirstWorkDialog(const FirstWorkDialog&) = delete;
    FirstWorkDialog& operator=(const FirstWorkDialog&) = delete;

private:
    struct DigitPill {
        wxPanel* box = nullptr;
        wxStaticText* label = nullptr;
    };

    void build_layout();
    void bind_events();
    void enqueue_update_from_worker() noexcept;
    void refresh_from_engine();
    void apply_banner(BannerTone tone, const std::string& status_text);
    void apply_pill(const DigitPill& pill, BadgeState state, bool danger_palette);
    void sync_log_list(const std::vector<LogEntry>& logs);
    void resize_log_columns();
    void shutdown_engine() noexcept;

    void on_start(wxCommandEvent& event);
    void on_stop(wxCommandEvent& event);
    void on_reset(wxCommandEvent& event);
    void on_clear_log(wxCommandEvent& event);
    void on_engine_update(wxThreadEvent& event);
    void on_timer(wxTimerEvent& event);
    void on_char_hook(wxKeyEvent& event);
    void on_close(wxCloseEvent& event);
    void on_log_size(wxSizeEvent& event);
    void on_log_col_end_drag(wxListEvent& event);

    // Worker notification guards (checked lock-free before posting wxThreadEvent).
    std::atomic<bool> closing_{false};
    std::atomic<bool> update_pending_{false};

    // Core engine (constructed after widgets, stopped before destruction).
    std::unique_ptr<Engine> engine_;
    wxTimer refresh_timer_;

    // Non-owning observers of wxWidgets-owned child controls.
    wxButton* start_button_ = nullptr;
    wxButton* stop_button_ = nullptr;
    wxButton* reset_button_ = nullptr;
    wxButton* clear_log_button_ = nullptr;

    wxPanel* status_panel_ = nullptr;
    wxStaticText* status_label_ = nullptr;

    std::array<DigitPill, 3> candlestick_pills_{};
    wxStaticText* candlestick_phase_label_ = nullptr;

    std::array<DigitPill, 3> endangerment_pills_{};
    wxStaticText* endangerment_phase_label_ = nullptr;

    wxStaticText* samples_value_ = nullptr;
    wxStaticText* candlesticks_value_ = nullptr;
    wxStaticText* endangerments_value_ = nullptr;
    wxStaticText* transmits_value_ = nullptr;
    wxStaticText* last_digit_value_ = nullptr;
    wxStaticText* uptime_value_ = nullptr;

    wxListCtrl* log_list_ = nullptr;
    std::array<int, 4> preferred_log_cols_{105, 50, 120, 95};
    bool resizing_columns_ = false;
    std::uint64_t last_rendered_seq_ = 0;
    std::uint64_t first_rendered_seq_ = 0;
};

} // namespace firstwork::gui
