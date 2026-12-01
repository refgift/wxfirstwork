#include "core/engine.hpp"
#include "core/hardware.hpp"
#include "gui/app.hpp"
#include "version.hpp"

#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdint>
#include <expected>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace {

using namespace firstwork;

struct CliOptions {
    bool auto_start = false;
    bool headless = false;
    bool show_help = false;
    bool show_version = false;
    std::optional<std::uint64_t> max_transmits;
};

void print_usage(std::ostream& os) {
    os << kAppName << " " << kVersion << " — Golden Candlestick Protector (C++23 + wxWidgets)\n"
       << "\n"
       << "Usage:\n"
       << "  " << kAppName << " [options]\n"
       << "\n"
       << "Options:\n"
       << "  -s, --start        Start the RDRAND detector immediately when the GUI opens\n"
       << "  -H, --headless     Run without GUI, printing timestamped events to stdout\n"
       << "  -n, --count N      In headless mode, exit cleanly after N IRON (71) transmits\n"
       << "  -v, --version      Print version and exit\n"
       << "  -h, --help         Show this help message and exit\n"
       << "\n"
       << "GUI Shortcuts:\n"
       << "  Space / S          Start or stop the detector\n"
       << "  R                  Reset detector to Candlestick search (2-6-8) and clear counters\n"
       << "  C                  Clear event log\n"
       << "  Esc / Q            Stop detector and close\n";
}

[[nodiscard]] std::expected<CliOptions, std::string> parse_args(int argc, char* argv[]) {
    CliOptions opts;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            opts.show_help = true;
        } else if (arg == "-v" || arg == "--version") {
            opts.show_version = true;
        } else if (arg == "-s" || arg == "--start") {
            opts.auto_start = true;
        } else if (arg == "-H" || arg == "--headless") {
            opts.headless = true;
        } else if (arg == "-n" || arg == "--count") {
            if (i + 1 >= argc) {
                return std::unexpected("missing numeric argument for " + std::string(arg));
            }
            const std::string_view val = argv[++i];
            std::uint64_t parsed = 0;
            const auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), parsed);
            if (ec != std::errc{} || ptr != val.data() + val.size() || parsed == 0) {
                return std::unexpected("invalid positive integer for --count: " + std::string(val));
            }
            opts.max_transmits = parsed;
        } else {
            return std::unexpected("unknown option: " + std::string(arg));
        }
    }
    if (opts.max_transmits.has_value() && !opts.headless) {
        return std::unexpected("--count requires --headless");
    }
    return opts;
}

std::atomic<bool> g_headless_stop{false};

void handle_headless_signal(int) noexcept {
    g_headless_stop.store(true, std::memory_order_relaxed);
}

int run_headless(std::unique_ptr<Hardware> hw, std::optional<std::uint64_t> max_transmits) {
    g_headless_stop.store(false, std::memory_order_relaxed);

    struct sigaction sa{};
    sa.sa_handler = handle_headless_signal;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGINT, &sa, nullptr);
    ::sigaction(SIGTERM, &sa, nullptr);
    ::sigaction(SIGHUP, &sa, nullptr);

    std::mutex wake_mtx;
    std::condition_variable wake_cv;
    bool notified = false;

    Engine engine(std::move(hw), [&]() {
        {
            std::lock_guard lock(wake_mtx);
            notified = true;
        }
        wake_cv.notify_one();
    });

    engine.start();

    std::uint64_t last_printed_seq = 0;
    while (!g_headless_stop.load(std::memory_order_relaxed)) {
        const EngineSnapshot snap = engine.snapshot();
        for (const auto& entry : snap.logs) {
            if (entry.seq > last_printed_seq) {
                std::cout << entry.timestamp << " [#" << entry.seq << "] "
                          << entry.message << " (sample " << entry.sample_index << ")\n";
                last_printed_seq = entry.seq;
            }
        }
        std::cout.flush();

        if (max_transmits.has_value() && snap.transmit_count >= *max_transmits) {
            break;
        }

        std::unique_lock lock(wake_mtx);
        wake_cv.wait_for(lock, std::chrono::milliseconds(100), [&]() {
            return notified || g_headless_stop.load(std::memory_order_relaxed);
        });
        notified = false;
    }

    engine.stop();
    const EngineSnapshot final_snap = engine.snapshot();
    for (const auto& entry : final_snap.logs) {
        if (entry.seq > last_printed_seq) {
            std::cout << entry.timestamp << " [#" << entry.seq << "] "
                      << entry.message << " (sample " << entry.sample_index << ")\n";
            last_printed_seq = entry.seq;
        }
    }
    std::cout << "Summary: samples=" << final_snap.total_samples
              << " candlesticks=" << final_snap.candlestick_count
              << " endangerments=" << final_snap.endangerment_count
              << " transmits=" << final_snap.transmit_count << "\n";
    std::cout.flush();
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    const auto opts_res = parse_args(argc, argv);
    if (!opts_res) {
        std::cerr << firstwork::kAppName << ": " << opts_res.error() << "\n"
                  << "Try '" << firstwork::kAppName << " --help' for usage.\n";
        return 2;
    }

    const CliOptions& opts = *opts_res;
    if (opts.show_help) {
        print_usage(std::cout);
        return 0;
    }
    if (opts.show_version) {
        std::cout << firstwork::kAppName << " " << firstwork::kVersion << "\n";
        return 0;
    }

    auto hw_res = firstwork::X86Hardware::create();
    if (!hw_res) {
        std::cerr << firstwork::kAppName << ": " << hw_res.error() << "\n";
        return 1;
    }

    if (opts.headless) {
        return run_headless(std::move(*hw_res), opts.max_transmits);
    }
    return firstwork::gui::run_gui(argc, argv, std::move(*hw_res), opts.auto_start);
}
