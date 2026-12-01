#pragma once

#include "core/hardware.hpp"

#include <memory>

namespace firstwork::gui {

// Launches the wxWidgets 3.4 GUI event loop, transferring exclusive ownership of
// `hardware` to the main FirstWorkDialog.
[[nodiscard]] int run_gui(
    int argc,
    char* argv[],
    std::unique_ptr<Hardware> hardware,
    bool auto_start
);

} // namespace firstwork::gui
