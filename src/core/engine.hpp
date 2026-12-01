#pragma once

#include "core/detector.hpp"
#include "core/hardware.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace firstwork {

enum class LogKind : std::uint8_t {
    Info = 0,
    Candlestick,
    Endangerment,
    Transmit,
    Reset,
    Stopped,
};

struct LogEntry {
    std::uint64_t seq = 0;
    std::string timestamp; // HH:MM:SS.mmm local time
    LogKind kind = LogKind::Info;
    std::uint64_t sample_index = 0;
    std::string message;
};

struct EngineSnapshot {
    bool running = false;
    bool transmitting = false;
    State state = State::WatchC1;
    std::string status_text;
    std::uint64_t total_samples = 0;
    std::uint64_t candlestick_count = 0;
    std::uint64_t endangerment_count = 0;
    std::uint64_t transmit_count = 0;
    int last_digit = 0;
    std::chrono::milliseconds elapsed_running{0};
    std::vector<LogEntry> logs;
};

// Owns the detector worker thread, hardware backend, telemetry counters, and bounded log.
// Strictly lexical lifetime: destructor deterministically stops and joins the worker thread.
class Engine {
public:
    explicit Engine(
        std::unique_ptr<Hardware> hardware,
        std::function<void()> on_update = {},
        std::size_t max_log_entries = 500
    );
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    // Start the background detector thread. Idempotent if already running.
    void start();

    // Stop and synchronously join the background detector thread. Idempotent if stopped.
    void stop();

    // Toggle between running and stopped.
    void toggle();

    // Reset detector back to WatchC1 (searching for Candlestick 2-6-8), zero counters, clear log.
    // Preserves running/stopped state cleanly without races.
    void reset();

    // Clear only the event log (keeps detector state and counters intact).
    void clear_log();

    [[nodiscard]] bool is_running() const noexcept;
    [[nodiscard]] EngineSnapshot snapshot() const;

private:
    void worker_main(std::stop_token stop);
    void append_log_locked(LogKind kind, std::uint64_t sample_index, std::string message);
    void notify_update() const noexcept;

    std::unique_ptr<Hardware> hardware_;
    std::function<void()> on_update_;
    std::size_t max_log_entries_ = 500;

    // Owned by worker_ while running; guarded by lifecycle_mutex_ across start/stop/reset.
    Detector detector_;

    mutable std::mutex lifecycle_mutex_;
    std::jthread worker_;

    // Fast lock-free live counters updated by the worker loop.
    std::atomic<bool> running_{false};
    std::atomic<bool> transmitting_{false};
    std::atomic<std::uint8_t> live_state_{static_cast<std::uint8_t>(State::WatchC1)};
    std::atomic<std::uint64_t> live_samples_{0};
    std::atomic<int> live_last_digit_{0};

    // Guarded by data_mutex_.
    mutable std::mutex data_mutex_;
    std::string status_text_{"first work stopped"};
    std::uint64_t candlestick_count_ = 0;
    std::uint64_t endangerment_count_ = 0;
    std::uint64_t transmit_count_ = 0;
    std::uint64_t next_log_seq_ = 1;
    std::deque<LogEntry> logs_;
    std::chrono::milliseconds accumulated_runtime_{0};
    std::chrono::steady_clock::time_point run_started_at_{};
};

} // namespace firstwork
