#include "core/engine.hpp"

#include <cassert>
#include <cstdio>
#include <ctime>
#include <utility>

namespace firstwork {
namespace {

[[nodiscard]] std::string format_local_timestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t tt = system_clock::to_time_t(now);

    std::tm tm_local{};
    localtime_r(&tt, &tm_local);

    char buf[32];
    std::snprintf(
        buf,
        sizeof(buf),
        "%02d:%02d:%02d.%03d",
        tm_local.tm_hour,
        tm_local.tm_min,
        tm_local.tm_sec,
        static_cast<int>(ms.count() < 0 ? 0 : ms.count())
    );
    return std::string(buf);
}

} // namespace

Engine::Engine(
    std::unique_ptr<Hardware> hardware,
    std::function<void()> on_update,
    std::size_t max_log_entries
)
    : hardware_(std::move(hardware)),
      on_update_(std::move(on_update)),
      max_log_entries_(max_log_entries == 0 ? 1 : max_log_entries) {
    assert(hardware_ != nullptr && "Engine requires a non-null Hardware backend");
}

Engine::~Engine() {
    stop();
}

void Engine::start() {
    {
        std::lock_guard lifecycle_lock(lifecycle_mutex_);
        if (worker_.joinable()) {
            return;
        }
        {
            std::lock_guard data_lock(data_mutex_);
            status_text_ = "first work started";
            run_started_at_ = std::chrono::steady_clock::now();
            append_log_locked(LogKind::Info, detector_.samples(), "first work started");
        }
        running_.store(true, std::memory_order_release);
        worker_ = std::jthread([this](std::stop_token stop) { worker_main(stop); });
    }
    notify_update();
}

void Engine::stop() {
    bool was_running = false;
    {
        std::lock_guard lifecycle_lock(lifecycle_mutex_);
        if (worker_.joinable()) {
            was_running = true;
            worker_.request_stop();
            worker_.join();
            const auto now = std::chrono::steady_clock::now();
            running_.store(false, std::memory_order_release);
            transmitting_.store(false, std::memory_order_release);
            {
                std::lock_guard data_lock(data_mutex_);
                accumulated_runtime_ += std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - run_started_at_
                );
                status_text_ = "first work stopped";
                append_log_locked(LogKind::Stopped, detector_.samples(), "first work stopped");
            }
        }
    }
    if (was_running) {
        notify_update();
    }
}

void Engine::toggle() {
    if (is_running()) {
        stop();
    } else {
        start();
    }
}

void Engine::reset() {
    bool restart = false;
    {
        std::lock_guard lifecycle_lock(lifecycle_mutex_);
        if (worker_.joinable()) {
            restart = true;
            worker_.request_stop();
            worker_.join();
            running_.store(false, std::memory_order_release);
            transmitting_.store(false, std::memory_order_release);
        }

        detector_.reset();
        live_state_.store(static_cast<std::uint8_t>(detector_.state()), std::memory_order_relaxed);
        live_samples_.store(0, std::memory_order_relaxed);
        live_last_digit_.store(0, std::memory_order_relaxed);

        {
            std::lock_guard data_lock(data_mutex_);
            candlestick_count_ = 0;
            endangerment_count_ = 0;
            transmit_count_ = 0;
            accumulated_runtime_ = std::chrono::milliseconds{0};
            logs_.clear();
            next_log_seq_ = 1;
            status_text_ = restart ? "first work started" : "first work stopped";
            append_log_locked(LogKind::Reset, 0, "Detector reset to WatchC1 (searching 2-6-8)");
            if (restart) {
                run_started_at_ = std::chrono::steady_clock::now();
            }
        }

        if (restart) {
            running_.store(true, std::memory_order_release);
            worker_ = std::jthread([this](std::stop_token stop) { worker_main(stop); });
        }
    }
    notify_update();
}

void Engine::clear_log() {
    {
        std::lock_guard data_lock(data_mutex_);
        logs_.clear();
    }
    notify_update();
}

bool Engine::is_running() const noexcept {
    return running_.load(std::memory_order_acquire);
}

EngineSnapshot Engine::snapshot() const {
    EngineSnapshot snap;
    snap.running = running_.load(std::memory_order_acquire);
    snap.transmitting = transmitting_.load(std::memory_order_acquire);
    snap.state = static_cast<State>(live_state_.load(std::memory_order_relaxed));
    snap.total_samples = live_samples_.load(std::memory_order_relaxed);
    snap.last_digit = live_last_digit_.load(std::memory_order_relaxed);

    std::lock_guard data_lock(data_mutex_);
    snap.status_text = status_text_;
    snap.candlestick_count = candlestick_count_;
    snap.endangerment_count = endangerment_count_;
    snap.transmit_count = transmit_count_;
    snap.elapsed_running = accumulated_runtime_;
    if (snap.running) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= run_started_at_) {
            snap.elapsed_running += std::chrono::duration_cast<std::chrono::milliseconds>(
                now - run_started_at_
            );
        }
    }
    snap.logs.assign(logs_.begin(), logs_.end());
    return snap;
}

void Engine::worker_main(std::stop_token stop) {
    {
        std::lock_guard data_lock(data_mutex_);
        status_text_ = "Thread Started";
        append_log_locked(LogKind::Info, detector_.samples(), "Thread Started");
    }
    notify_update();

    std::uint64_t unsynced = 0;

    while (!stop.stop_requested()) {
        hardware_->pause_cpu();
        const std::uint64_t raw = hardware_->next_raw(stop);
        if (stop.stop_requested()) {
            break;
        }

        const State prev_state = detector_.state();
        const DetectionEvent ev = detector_.feed_raw(raw);
        ++unsynced;

        if (ev != DetectionEvent::None || detector_.state() != prev_state || unsynced >= 64) {
            live_samples_.store(detector_.samples(), std::memory_order_relaxed);
            live_last_digit_.store(detector_.last_digit(), std::memory_order_relaxed);
            live_state_.store(
                static_cast<std::uint8_t>(detector_.state()),
                std::memory_order_relaxed
            );
            unsynced = 0;
        }

        if (ev == DetectionEvent::Candlestick) {
            {
                std::lock_guard data_lock(data_mutex_);
                ++candlestick_count_;
                status_text_ = "CANDLESTICK";
                append_log_locked(
                    LogKind::Candlestick,
                    detector_.samples(),
                    "CANDLESTICK detected (2-6-8); watching endangerment (1-8-6)"
                );
            }
            notify_update();
            hardware_->pause_cpu();
        } else if (ev == DetectionEvent::Endangerment) {
            const std::uint64_t sample_idx = detector_.samples();
            transmitting_.store(true, std::memory_order_release);
            {
                std::lock_guard data_lock(data_mutex_);
                ++endangerment_count_;
                status_text_ = "ENDANGERMENT";
                append_log_locked(
                    LogKind::Endangerment,
                    sample_idx,
                    "ENDANGERMENT detected (1-8-6); transmitting IRON (71)"
                );
            }
            notify_update();

            hardware_->pause_cpu();
            const bool tx_completed = hardware_->transmit(kIron, stop);
            transmitting_.store(false, std::memory_order_release);
            {
                std::lock_guard data_lock(data_mutex_);
                ++transmit_count_;
                append_log_locked(
                    LogKind::Transmit,
                    sample_idx,
                    tx_completed
                        ? "IRON (71) transmitted (0 -> 110us -> 71 -> 110us -> 0 -> 1s)"
                        : "IRON (71) pulse sent (cooldown stopped early)"
                );
            }
            notify_update();

            if (!tx_completed || stop.stop_requested()) {
                break;
            }

            const bool pause_completed = hardware_->post_transmit_pause(stop);
            if (!pause_completed || stop.stop_requested()) {
                break;
            }

            {
                std::lock_guard data_lock(data_mutex_);
                status_text_.clear();
            }
            notify_update();
        }
    }

    // Flush final telemetry before exit.
    live_samples_.store(detector_.samples(), std::memory_order_relaxed);
    live_last_digit_.store(detector_.last_digit(), std::memory_order_relaxed);
    live_state_.store(static_cast<std::uint8_t>(detector_.state()), std::memory_order_relaxed);
    transmitting_.store(false, std::memory_order_release);
}

void Engine::append_log_locked(LogKind kind, std::uint64_t sample_index, std::string message) {
    while (logs_.size() >= max_log_entries_) {
        logs_.pop_front();
    }
    logs_.push_back(LogEntry{
        .seq = next_log_seq_++,
        .timestamp = format_local_timestamp(),
        .kind = kind,
        .sample_index = sample_index,
        .message = std::move(message),
    });
}

void Engine::notify_update() const noexcept {
    if (on_update_) {
        try {
            on_update_();
        } catch (...) {
            // Wakeup callbacks must never break the worker loop.
        }
    }
}

} // namespace firstwork
