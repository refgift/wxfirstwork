#include "gui/firstwork_dialog.hpp"
#include "version.hpp"

#include <wx/colour.h>
#include <wx/font.h>
#include <wx/sizer.h>
#include <wx/statbox.h>

#include <string_view>

namespace firstwork::gui {

wxDEFINE_EVENT(EVT_ENGINE_UPDATE, wxThreadEvent);

namespace {

[[nodiscard]] wxColour colour_for_log_kind(LogKind kind) noexcept {
    switch (kind) {
    case LogKind::Candlestick: return wxColour(180, 120, 0);
    case LogKind::Endangerment: return wxColour(195, 30, 30);
    case LogKind::Transmit: return wxColour(0, 115, 155);
    case LogKind::Reset: return wxColour(25, 130, 60);
    case LogKind::Info:
    case LogKind::Stopped:
        return wxColour(95, 100, 110);
    }
    return wxColour(60, 60, 60);
}

[[nodiscard]] wxString to_wx(std::string_view sv) {
    return wxString::FromUTF8(sv.data(), sv.size());
}

} // namespace

FirstWorkDialog::FirstWorkDialog(std::unique_ptr<Hardware> hardware, bool auto_start)
    : wxDialog(
          nullptr,
          wxID_ANY,
          "First Work",
          wxDefaultPosition,
          wxDefaultSize,
          wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMINIMIZE_BOX | wxMAXIMIZE_BOX
      ),
      refresh_timer_(this) {
    build_layout();
    bind_events();

    engine_ = std::make_unique<Engine>(
        std::move(hardware),
        [this]() noexcept { enqueue_update_from_worker(); }
    );

    refresh_from_engine();

    if (auto_start) {
        engine_->start();
        refresh_timer_.Start(100);
        refresh_from_engine();
    }
}

FirstWorkDialog::~FirstWorkDialog() {
    shutdown_engine();
}

void FirstWorkDialog::build_layout() {
    auto* root = new wxBoxSizer(wxVERTICAL);

    // --- Header subtitle ---
    std::string subtitle_utf8;
    subtitle_utf8.append(kAppName);
    subtitle_utf8.append(" v");
    subtitle_utf8.append(kVersion);
    subtitle_utf8.append("  \xe2\x80\x94  Golden Candlestick Protector (C++23 / x86 RDRAND)");
    auto* subtitle = new wxStaticText(this, wxID_ANY, to_wx(subtitle_utf8));
    subtitle->SetFont(wxFont(wxFontInfo(9).Italic()));
    subtitle->SetForegroundColour(wxColour(100, 105, 115));
    root->Add(subtitle, 0, wxLEFT | wxRIGHT | wxTOP | wxALIGN_CENTER_HORIZONTAL, 10);

    // --- Top controls row (preserves original Start / Stop layout + Reset & Clear Log) ---
    auto* button_row = new wxBoxSizer(wxHORIZONTAL);
    start_button_ = new wxButton(this, wxID_ANY, "START");
    stop_button_ = new wxButton(this, wxID_ANY, "stop");
    reset_button_ = new wxButton(this, wxID_ANY, "Reset");
    clear_log_button_ = new wxButton(this, wxID_ANY, "Clear Log");

    const auto add_btn = [button_row](wxButton* btn) {
        button_row->Add(btn, 0, wxALL, 4);
    };
    add_btn(start_button_);
    add_btn(stop_button_);
    button_row->AddSpacer(14);
    add_btn(reset_button_);
    add_btn(clear_log_button_);

    root->Add(button_row, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 6);

    // --- Status Banner ---
    status_panel_ = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 46), wxBORDER_SIMPLE);
    auto* status_sizer = new wxBoxSizer(wxHORIZONTAL);
    status_label_ = new wxStaticText(
        status_panel_,
        wxID_ANY,
        "first work stopped",
        wxDefaultPosition,
        wxDefaultSize,
        wxALIGN_CENTRE_HORIZONTAL | wxST_NO_AUTORESIZE
    );
    status_label_->SetFont(wxFont(wxFontInfo(12).Bold()));
    status_sizer->Add(status_label_, 1, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 12);
    status_panel_->SetSizer(status_sizer);
    root->Add(status_panel_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // --- State Machine Sequence Panel ---
    auto* seq_box = new wxStaticBoxSizer(wxVERTICAL, this, "Detector State Machine (RDRAND -> mod-9)");
    wxWindow* const seq_parent = seq_box->GetStaticBox();
    auto* seq_grid = new wxFlexGridSizer(2, 3, 8, 10);
    seq_grid->AddGrowableCol(2, 1);

    const auto make_pill_row = [seq_parent](const std::array<const char*, 3>& digits,
                                            std::array<DigitPill, 3>& out_pills) {
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        for (std::size_t i = 0; i < 3; ++i) {
            if (i > 0) {
                auto* arrow = new wxStaticText(seq_parent, wxID_ANY, "->");
                arrow->SetForegroundColour(wxColour(120, 125, 135));
                row->Add(arrow, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, 4);
            }
            auto* box = new wxPanel(seq_parent, wxID_ANY, wxDefaultPosition, wxSize(34, 28), wxBORDER_SIMPLE);
            auto* sizer = new wxBoxSizer(wxHORIZONTAL);
            auto* lbl = new wxStaticText(
                box,
                wxID_ANY,
                digits[i],
                wxDefaultPosition,
                wxDefaultSize,
                wxALIGN_CENTRE_HORIZONTAL
            );
            lbl->SetFont(wxFont(wxFontInfo(11).Bold()));
            sizer->Add(lbl, 1, wxALIGN_CENTER_VERTICAL);
            box->SetSizer(sizer);
            row->Add(box, 0, wxALIGN_CENTER_VERTICAL);
            out_pills[i] = DigitPill{box, lbl};
        }
        return row;
    };

    auto* cs_title = new wxStaticText(seq_parent, wxID_ANY, "Candlestick (2-6-8):");
    cs_title->SetFont(wxFont(wxFontInfo(10).Bold()));
    candlestick_phase_label_ = new wxStaticText(
        seq_parent,
        wxID_ANY,
        "WatchC1 (need 2)",
        wxDefaultPosition,
        wxDefaultSize,
        wxST_ELLIPSIZE_END
    );
    candlestick_phase_label_->SetFont(wxFont(wxFontInfo(10).Bold()));
    seq_grid->Add(cs_title, 0, wxALIGN_CENTER_VERTICAL);
    seq_grid->Add(make_pill_row({"2", "6", "8"}, candlestick_pills_), 0, wxALIGN_CENTER_VERTICAL);
    seq_grid->Add(candlestick_phase_label_, 1, wxALIGN_CENTER_VERTICAL | wxEXPAND);

    auto* en_title = new wxStaticText(seq_parent, wxID_ANY, "Endangerment (1-8-6):");
    en_title->SetFont(wxFont(wxFontInfo(10).Bold()));
    endangerment_phase_label_ = new wxStaticText(
        seq_parent,
        wxID_ANY,
        "WAITING FOR CANDLESTICK",
        wxDefaultPosition,
        wxDefaultSize,
        wxST_ELLIPSIZE_END
    );
    endangerment_phase_label_->SetFont(wxFont(wxFontInfo(10).Bold()));
    seq_grid->Add(en_title, 0, wxALIGN_CENTER_VERTICAL);
    seq_grid->Add(make_pill_row({"1", "8", "6"}, endangerment_pills_), 0, wxALIGN_CENTER_VERTICAL);
    seq_grid->Add(endangerment_phase_label_, 1, wxALIGN_CENTER_VERTICAL | wxEXPAND);

    seq_box->Add(seq_grid, 1, wxEXPAND | wxALL, 8);
    root->Add(seq_box, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // --- Live Telemetry Metrics ---
    auto* metrics_box = new wxStaticBoxSizer(wxVERTICAL, this, "Live Telemetry");
    wxWindow* const metrics_parent = metrics_box->GetStaticBox();
    auto* metrics_grid = new wxFlexGridSizer(2, 6, 4, 16);
    for (int c = 0; c < 6; ++c) {
        metrics_grid->AddGrowableCol(c, 1);
    }

    const auto add_metric_header = [metrics_parent, metrics_grid](const char* title) {
        auto* lbl = new wxStaticText(metrics_parent, wxID_ANY, title);
        lbl->SetFont(wxFont(wxFontInfo(8).Bold()));
        lbl->SetForegroundColour(wxColour(105, 110, 120));
        metrics_grid->Add(lbl, 0, wxALIGN_CENTER_HORIZONTAL);
    };
    const auto add_metric_value = [metrics_parent, metrics_grid](const char* init) -> wxStaticText* {
        auto* lbl = new wxStaticText(metrics_parent, wxID_ANY, init);
        lbl->SetFont(wxFont(wxFontInfo(11).Bold().Family(wxFONTFAMILY_TELETYPE)));
        metrics_grid->Add(lbl, 0, wxALIGN_CENTER_HORIZONTAL);
        return lbl;
    };

    add_metric_header("SAMPLES");
    add_metric_header("CANDLESTICKS");
    add_metric_header("ENDANGERMENTS");
    add_metric_header("IRON (71) OUTS");
    add_metric_header("LAST DIGIT");
    add_metric_header("UPTIME");

    samples_value_ = add_metric_value("0");
    candlesticks_value_ = add_metric_value("0");
    endangerments_value_ = add_metric_value("0");
    transmits_value_ = add_metric_value("0");
    last_digit_value_ = add_metric_value("-");
    uptime_value_ = add_metric_value("00:00:00");

    metrics_box->Add(metrics_grid, 1, wxEXPAND | wxALL, 8);
    root->Add(metrics_box, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // --- Timestamped Event Log ---
    auto* log_box = new wxStaticBoxSizer(wxVERTICAL, this, "Event Log (max 500 entries)");
    log_list_ = new wxListCtrl(
        log_box->GetStaticBox(),
        wxID_ANY,
        wxDefaultPosition,
        wxDefaultSize,
        wxLC_REPORT | wxLC_SINGLE_SEL | wxLC_HRULES
    );
    log_list_->SetMinSize(wxSize(420, 140));
    log_list_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    log_list_->InsertColumn(0, "Time", wxLIST_FORMAT_LEFT, preferred_log_cols_[0]);
    log_list_->InsertColumn(1, "#", wxLIST_FORMAT_RIGHT, preferred_log_cols_[1]);
    log_list_->InsertColumn(2, "Event", wxLIST_FORMAT_LEFT, preferred_log_cols_[2]);
    log_list_->InsertColumn(3, "Sample", wxLIST_FORMAT_RIGHT, preferred_log_cols_[3]);
    log_list_->InsertColumn(4, "Details", wxLIST_FORMAT_LEFT, 370);

    log_box->Add(log_list_, 1, wxEXPAND | wxALL, 6);
    root->Add(log_box, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 10);

    // --- Shortcut hint footer ---
    auto* footer = new wxStaticText(
        this,
        wxID_ANY,
        "Shortcuts: [Space/S] Start/Stop   [R] Reset   [C] Clear Log   [Esc/Q] Quit"
    );
    footer->SetFont(wxFont(wxFontInfo(8)));
    footer->SetForegroundColour(wxColour(110, 115, 125));
    root->Add(footer, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxALIGN_CENTER_HORIZONTAL, 8);

    SetSizer(root);
    SetMinSize(wxSize(560, 440));
    SetClientSize(wxSize(820, 560));
    Layout();
    CentreOnScreen();
}

void FirstWorkDialog::bind_events() {
    start_button_->Bind(wxEVT_BUTTON, &FirstWorkDialog::on_start, this);
    stop_button_->Bind(wxEVT_BUTTON, &FirstWorkDialog::on_stop, this);
    reset_button_->Bind(wxEVT_BUTTON, &FirstWorkDialog::on_reset, this);
    clear_log_button_->Bind(wxEVT_BUTTON, &FirstWorkDialog::on_clear_log, this);

    log_list_->Bind(wxEVT_SIZE, &FirstWorkDialog::on_log_size, this);
    log_list_->Bind(wxEVT_LIST_COL_END_DRAG, &FirstWorkDialog::on_log_col_end_drag, this);

    Bind(EVT_ENGINE_UPDATE, &FirstWorkDialog::on_engine_update, this);
    Bind(wxEVT_TIMER, &FirstWorkDialog::on_timer, this, refresh_timer_.GetId());
    Bind(wxEVT_CHAR_HOOK, &FirstWorkDialog::on_char_hook, this);
    Bind(wxEVT_CLOSE_WINDOW, &FirstWorkDialog::on_close, this);

    CallAfter([this]() { resize_log_columns(); });
}

void FirstWorkDialog::enqueue_update_from_worker() noexcept {
    if (closing_.load(std::memory_order_acquire)) {
        return;
    }
    // Coalesce bursts so rapid RDRAND transitions never flood the wxWidgets event queue.
    if (!update_pending_.exchange(true, std::memory_order_acq_rel)) {
        // Ownership of the heap-allocated wxThreadEvent transfers to wxQueueEvent.
        wxQueueEvent(this, new wxThreadEvent(EVT_ENGINE_UPDATE));
    }
}

void FirstWorkDialog::refresh_from_engine() {
    if (!engine_) {
        return;
    }
    const EngineSnapshot snap = engine_->snapshot();
    const UiPresentation ui = build_presentation(snap);

    start_button_->SetLabel(to_wx(ui.start_label));
    stop_button_->SetLabel(to_wx(ui.stop_label));
    if (ui.start_is_default) {
        start_button_->SetDefault();
    } else {
        stop_button_->SetDefault();
    }

    apply_banner(ui.banner_tone, ui.status_text);

    for (std::size_t i = 0; i < 3; ++i) {
        apply_pill(candlestick_pills_[i], ui.candlestick_badges[i], false);
        apply_pill(endangerment_pills_[i], ui.endangerment_badges[i], true);
    }

    candlestick_phase_label_->SetLabel(to_wx(ui.candlestick_phase));
    candlestick_phase_label_->SetForegroundColour(
        is_candlestick_locked(snap.state) ? wxColour(175, 115, 0) : wxColour(100, 105, 115)
    );

    endangerment_phase_label_->SetLabel(to_wx(ui.endangerment_phase));
    if (snap.transmitting) {
        endangerment_phase_label_->SetForegroundColour(wxColour(0, 115, 160));
    } else if (ui.banner_tone == BannerTone::Endangerment) {
        endangerment_phase_label_->SetForegroundColour(wxColour(190, 30, 30));
    } else if (is_candlestick_locked(snap.state)) {
        endangerment_phase_label_->SetForegroundColour(wxColour(25, 125, 80));
    } else {
        endangerment_phase_label_->SetForegroundColour(wxColour(110, 115, 125));
    }

    samples_value_->SetLabel(to_wx(ui.samples_text));
    candlesticks_value_->SetLabel(to_wx(ui.candlesticks_text));
    endangerments_value_->SetLabel(to_wx(ui.endangerments_text));
    transmits_value_->SetLabel(to_wx(ui.transmits_text));
    last_digit_value_->SetLabel(to_wx(ui.last_digit_text));
    uptime_value_->SetLabel(to_wx(ui.uptime_text));

    sync_log_list(snap.logs);

    if (snap.running && !refresh_timer_.IsRunning()) {
        refresh_timer_.Start(100);
    } else if (!snap.running && refresh_timer_.IsRunning()) {
        refresh_timer_.Stop();
    }

    Layout();
}

void FirstWorkDialog::apply_banner(BannerTone tone, const std::string& status_text) {
    wxColour bg;
    wxColour fg;

    switch (tone) {
    case BannerTone::Transmitting:
    case BannerTone::Endangerment:
        bg = wxColour(185, 32, 32);
        fg = wxColour(255, 255, 255);
        break;
    case BannerTone::Candlestick:
        bg = wxColour(235, 185, 35);
        fg = wxColour(25, 20, 5);
        break;
    case BannerTone::Watching:
        bg = wxColour(32, 118, 70);
        fg = wxColour(255, 255, 255);
        break;
    case BannerTone::Stopped:
        bg = wxColour(62, 68, 78);
        fg = wxColour(235, 238, 242);
        break;
    }

    status_panel_->SetBackgroundColour(bg);
    status_label_->SetForegroundColour(fg);
    status_label_->SetLabel(to_wx(status_text));
    status_panel_->Refresh();
}

void FirstWorkDialog::apply_pill(const DigitPill& pill, BadgeState state, bool danger_palette) {
    wxColour bg;
    wxColour fg;

    switch (state) {
    case BadgeState::Matched:
        bg = danger_palette ? wxColour(195, 35, 35) : wxColour(225, 170, 25);
        fg = danger_palette ? wxColour(255, 255, 255) : wxColour(25, 20, 5);
        break;
    case BadgeState::Active:
        bg = wxColour(45, 95, 165);
        fg = wxColour(255, 255, 255);
        break;
    case BadgeState::Idle:
        bg = wxColour(220, 224, 230);
        fg = wxColour(105, 110, 120);
        break;
    }

    pill.box->SetBackgroundColour(bg);
    pill.label->SetForegroundColour(fg);
    pill.box->Refresh();
}

void FirstWorkDialog::sync_log_list(const std::vector<LogEntry>& logs) {
    if (logs.empty()) {
        if (log_list_->GetItemCount() > 0) {
            log_list_->DeleteAllItems();
        }
        first_rendered_seq_ = 0;
        last_rendered_seq_ = 0;
        return;
    }

    const bool needs_full_rebuild =
        last_rendered_seq_ == 0 ||
        logs.back().seq < last_rendered_seq_ ||
        logs.front().seq < first_rendered_seq_;

    if (needs_full_rebuild) {
        log_list_->Freeze();
        log_list_->DeleteAllItems();
        for (const auto& entry : logs) {
            const long idx = log_list_->InsertItem(log_list_->GetItemCount(), to_wx(entry.timestamp));
            log_list_->SetItem(idx, 1, to_wx(std::to_string(entry.seq)));
            log_list_->SetItem(idx, 2, to_wx(log_kind_label(entry.kind)));
            log_list_->SetItem(idx, 3, to_wx(format_u64_commas(entry.sample_index)));
            log_list_->SetItem(idx, 4, to_wx(entry.message));
            log_list_->SetItemTextColour(idx, colour_for_log_kind(entry.kind));
        }
        log_list_->Thaw();
        first_rendered_seq_ = logs.front().seq;
        last_rendered_seq_ = logs.back().seq;
        if (log_list_->GetItemCount() > 0) {
            log_list_->EnsureVisible(log_list_->GetItemCount() - 1);
        }
        return;
    }

    bool appended = false;
    log_list_->Freeze();

    // Trim top rows if the engine ring buffer evicted older entries.
    while (first_rendered_seq_ < logs.front().seq && log_list_->GetItemCount() > 0) {
        log_list_->DeleteItem(0);
        ++first_rendered_seq_;
    }

    for (const auto& entry : logs) {
        if (entry.seq <= last_rendered_seq_) {
            continue;
        }
        const long idx = log_list_->InsertItem(log_list_->GetItemCount(), to_wx(entry.timestamp));
        log_list_->SetItem(idx, 1, to_wx(std::to_string(entry.seq)));
        log_list_->SetItem(idx, 2, to_wx(log_kind_label(entry.kind)));
        log_list_->SetItem(idx, 3, to_wx(format_u64_commas(entry.sample_index)));
        log_list_->SetItem(idx, 4, to_wx(entry.message));
        log_list_->SetItemTextColour(idx, colour_for_log_kind(entry.kind));
        last_rendered_seq_ = entry.seq;
        appended = true;
    }

    log_list_->Thaw();

    if (appended && log_list_->GetItemCount() > 0) {
        log_list_->EnsureVisible(log_list_->GetItemCount() - 1);
        resize_log_columns();
    }
}

void FirstWorkDialog::resize_log_columns() {
    if (closing_.load(std::memory_order_acquire) || resizing_columns_ || !log_list_) {
        return;
    }
    const int client_w = log_list_->GetClientSize().GetWidth();
    if (client_w <= 0) {
        return;
    }

    resizing_columns_ = true;
    const std::array<int, 5> widths = compute_log_column_widths(preferred_log_cols_, client_w);
    for (int col = 0; col < 5; ++col) {
        const int target = widths[static_cast<std::size_t>(col)];
        if (log_list_->GetColumnWidth(col) != target) {
            log_list_->SetColumnWidth(col, target);
        }
    }
    resizing_columns_ = false;
}

void FirstWorkDialog::shutdown_engine() noexcept {
    closing_.store(true, std::memory_order_release);
    if (refresh_timer_.IsRunning()) {
        refresh_timer_.Stop();
    }
    if (engine_) {
        engine_->stop();
    }
}

void FirstWorkDialog::on_start(wxCommandEvent& /*event*/) {
    if (engine_) {
        engine_->start();
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_stop(wxCommandEvent& /*event*/) {
    if (engine_) {
        engine_->stop();
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_reset(wxCommandEvent& /*event*/) {
    if (engine_) {
        engine_->reset();
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_clear_log(wxCommandEvent& /*event*/) {
    if (engine_) {
        engine_->clear_log();
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_engine_update(wxThreadEvent& /*event*/) {
    update_pending_.store(false, std::memory_order_release);
    if (!closing_.load(std::memory_order_acquire)) {
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_timer(wxTimerEvent& /*event*/) {
    if (!closing_.load(std::memory_order_acquire)) {
        refresh_from_engine();
    }
}

void FirstWorkDialog::on_char_hook(wxKeyEvent& event) {
    const int code = event.GetKeyCode();
    if (code == WXK_SPACE || code == 's' || code == 'S') {
        if (engine_) {
            engine_->toggle();
            refresh_from_engine();
        }
        return;
    }
    if (code == 'r' || code == 'R') {
        if (engine_) {
            engine_->reset();
            refresh_from_engine();
        }
        return;
    }
    if (code == 'c' || code == 'C') {
        if (engine_) {
            engine_->clear_log();
            refresh_from_engine();
        }
        return;
    }
    if (code == WXK_ESCAPE || code == 'q' || code == 'Q') {
        Close();
        return;
    }
    event.Skip();
}

void FirstWorkDialog::on_close(wxCloseEvent& /*event*/) {
    shutdown_engine();
    Destroy();
}

void FirstWorkDialog::on_log_size(wxSizeEvent& event) {
    event.Skip();
    CallAfter([this]() { resize_log_columns(); });
}

void FirstWorkDialog::on_log_col_end_drag(wxListEvent& event) {
    event.Skip();
    const int col = event.GetColumn();
    if (col >= 0 && col < 4 && log_list_) {
        preferred_log_cols_[static_cast<std::size_t>(col)] = log_list_->GetColumnWidth(col);
        CallAfter([this]() { resize_log_columns(); });
    }
}

} // namespace firstwork::gui
