#include "gui/app.hpp"
#include "gui/firstwork_dialog.hpp"

#include <utility>

#include <wx/app.h>

namespace firstwork::gui {
namespace {

struct LaunchConfig {
    std::unique_ptr<Hardware> hardware;
    bool auto_start = false;
};

LaunchConfig& pending_launch() noexcept {
    static LaunchConfig cfg;
    return cfg;
}

class FirstWorkApp final : public wxApp {
public:
    bool OnInit() override {
        auto& cfg = pending_launch();
        if (!cfg.hardware) {
            return false;
        }
        // Top-level wxDialog self-deletes when Destroy() is called in on_close().
        auto* dialog = new FirstWorkDialog(std::move(cfg.hardware), cfg.auto_start);
        SetTopWindow(dialog);
        dialog->Show(true);
        return true;
    }
};

} // namespace

int run_gui(int argc, char* argv[], std::unique_ptr<Hardware> hardware, bool auto_start) {
    auto& cfg = pending_launch();
    cfg.hardware = std::move(hardware);
    cfg.auto_start = auto_start;

    wxApp::SetInstance(new FirstWorkApp());
    // Pass only argv[0] to wxEntry so custom CLI flags (--start) are not rejected by wxAppBase.
    int wx_argc = argc > 0 ? 1 : 0;
    char* wx_argv_buf[2] = {argc > 0 ? argv[0] : nullptr, nullptr};
    return wxEntry(wx_argc, wx_argv_buf);
}

} // namespace firstwork::gui
