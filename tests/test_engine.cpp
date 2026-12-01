#include "test_framework.hpp"

#include "core/engine.hpp"
#include "core/hardware.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <vector>

namespace {

using namespace firstwork;

struct MockTrace {
    std::mutex mtx;
    std::condition_variable cv;
    std::vector<std::string> ops;
    std::vector<int> transmitted_values;
    std::atomic<int> transmit_calls{0};
    std::atomic<int> post_pause_calls{0};
    bool block_in_transmit = false;

    void record(std::string op) {
        {
            std::lock_guard lock(mtx);
            ops.push_back(std::move(op));
        }
        cv.notify_all();
    }
};

class ScriptedHardware final : public Hardware {
public:
    ScriptedHardware(std::vector<std::uint64_t> stream, std::shared_ptr<MockTrace> trace)
        : stream_(std::move(stream)), trace_(std::move(trace)) {}

    std::uint64_t next_raw(std::stop_token stop) noexcept override {
        if (idx_ < stream_.size()) {
            return stream_[idx_++];
        }
        // Exhausted scripted stream: sleep cleanly until stopped.
        std::mutex m;
        std::condition_variable_any cv;
        std::unique_lock lock(m);
        cv.wait(lock, stop, [&stop]() noexcept { return stop.stop_requested(); });
        return 0;
    }

    void pause_cpu() noexcept override {
        trace_->record("pause");
    }

    bool transmit(int value, std::stop_token stop) noexcept override {
        {
            std::lock_guard lock(trace_->mtx);
            trace_->transmitted_values.push_back(value);
            trace_->ops.push_back("transmit:" + std::to_string(value));
        }
        trace_->transmit_calls.fetch_add(1, std::memory_order_release);
        trace_->cv.notify_all();

        if (trace_->block_in_transmit) {
            std::mutex m;
            std::condition_variable_any cv;
            std::unique_lock lock(m);
            const bool stopped = cv.wait_for(
                lock,
                stop,
                std::chrono::seconds(5),
                [&stop]() noexcept { return stop.stop_requested(); }
            );
            return !stopped && !stop.stop_requested();
        }
        return !stop.stop_requested();
    }

    bool post_transmit_pause(std::stop_token stop) noexcept override {
        trace_->post_pause_calls.fetch_add(1, std::memory_order_release);
        trace_->record("post_pause");
        return !stop.stop_requested();
    }

private:
    std::vector<std::uint64_t> stream_;
    std::size_t idx_ = 0;
    std::shared_ptr<MockTrace> trace_;
};

FW_TEST(engine, detects_candlestick_and_transmits_iron_in_order) {
    auto trace = std::make_shared<MockTrace>();
    // 2, 6, 8 -> Candlestick; 1, 8, 6 -> Endangerment #1; 1, 8, 6 -> Endangerment #2
    std::vector<std::uint64_t> stream = {2, 6, 8, 1, 8, 6, 1, 8, 6};

    std::atomic<int> wakeups{0};
    Engine engine(
        std::make_unique<ScriptedHardware>(stream, trace),
        [&]() { wakeups.fetch_add(1, std::memory_order_relaxed); }
    );

    engine.start();

    {
        std::unique_lock lock(trace->mtx);
        const bool ok = trace->cv.wait_for(lock, std::chrono::seconds(2), [&]() {
            return trace->post_pause_calls.load(std::memory_order_acquire) >= 2;
        });
        EXPECT_TRUE(ok);
    }

    // Give worker a brief moment to clear status text after 2nd post_pause.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (std::chrono::steady_clock::now() < deadline) {
        if (engine.snapshot().status_text.empty()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    const EngineSnapshot mid = engine.snapshot();
    EXPECT_TRUE(mid.running);
    EXPECT_EQ(mid.candlestick_count, std::uint64_t{1});
    EXPECT_EQ(mid.endangerment_count, std::uint64_t{2});
    EXPECT_EQ(mid.transmit_count, std::uint64_t{2});
    EXPECT_EQ(mid.total_samples, std::uint64_t{9});
    EXPECT_EQ(mid.status_text, std::string(""));
    EXPECT_TRUE(wakeups.load(std::memory_order_relaxed) >= 4);

    engine.stop();
    const EngineSnapshot after = engine.snapshot();
    EXPECT_FALSE(after.running);
    EXPECT_EQ(after.status_text, std::string("first work stopped"));

    std::lock_guard lock(trace->mtx);
    EXPECT_EQ(trace->transmitted_values.size(), std::size_t{2});
    EXPECT_EQ(trace->transmitted_values[0], kIron);
    EXPECT_EQ(trace->transmitted_values[1], kIron);
}

FW_TEST(engine, stop_interrupts_transmit_cooldown_promptly) {
    auto trace = std::make_shared<MockTrace>();
    trace->block_in_transmit = true;
    std::vector<std::uint64_t> stream = {2, 6, 8, 1, 8, 6};

    Engine engine(std::make_unique<ScriptedHardware>(stream, trace));
    engine.start();

    {
        std::unique_lock lock(trace->mtx);
        const bool ok = trace->cv.wait_for(lock, std::chrono::seconds(2), [&]() {
            return trace->transmit_calls.load(std::memory_order_acquire) >= 1;
        });
        EXPECT_TRUE(ok);
    }

    const auto t0 = std::chrono::steady_clock::now();
    engine.stop();
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0
    );

    // Must stop almost immediately rather than blocking for the 5s mock wait.
    EXPECT_TRUE(elapsed.count() < 1000);
    EXPECT_FALSE(engine.is_running());
}

FW_TEST(engine, idempotent_start_stop_and_reset_and_log_cap) {
    auto trace = std::make_shared<MockTrace>();
    std::vector<std::uint64_t> stream;
    stream.insert(stream.end(), {2, 6, 8});
    for (int i = 0; i < 6; ++i) {
        stream.insert(stream.end(), {1, 8, 6});
    }

    // Small log cap of 5 entries to test ring-buffer eviction.
    Engine engine(std::make_unique<ScriptedHardware>(stream, trace), {}, 5);
    engine.stop(); // safe when not running
    engine.start();
    engine.start(); // idempotent

    {
        std::unique_lock lock(trace->mtx);
        const bool ok = trace->cv.wait_for(lock, std::chrono::seconds(2), [&]() {
            return trace->post_pause_calls.load(std::memory_order_acquire) >= 6;
        });
        EXPECT_TRUE(ok);
    }

    const EngineSnapshot snap = engine.snapshot();
    EXPECT_TRUE(snap.logs.size() <= 5);
    EXPECT_EQ(snap.endangerment_count, std::uint64_t{6});

    engine.stop();
    engine.reset();
    const EngineSnapshot cleared = engine.snapshot();
    EXPECT_FALSE(cleared.running);
    EXPECT_EQ(cleared.state, State::WatchC1);
    EXPECT_EQ(cleared.total_samples, std::uint64_t{0});
    EXPECT_EQ(cleared.candlestick_count, std::uint64_t{0});
    EXPECT_EQ(cleared.endangerment_count, std::uint64_t{0});
    EXPECT_EQ(cleared.transmit_count, std::uint64_t{0});
    EXPECT_EQ(cleared.logs.size(), std::size_t{1});

    engine.clear_log();
    EXPECT_TRUE(engine.snapshot().logs.empty());
}

} // namespace
