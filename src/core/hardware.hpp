#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <stop_token>
#include <string>

namespace firstwork {

// Returns true if the current CPU supports the x86 RDRAND instruction.
[[nodiscard]] bool cpu_supports_rdrand() noexcept;

// Executes hardware RDRAND retry loop: `1: pause; rdrand %0; jae 1b`.
// Precondition: cpu_supports_rdrand() is true.
[[nodiscard]] std::uint64_t rdrand_u64() noexcept;

// Executes an x86 PAUSE hint instruction (never eliminated by the optimizer).
void cpu_pause_instruction() noexcept;

// Uninterruptible 110-microsecond sleep for exact transmit pulse width.
void sleep_110us() noexcept;

// Interruptible 1-second sleep; returns true if the full 1s elapsed, false if stopped early.
[[nodiscard]] bool sleep_1s_interruptible(std::stop_token stop) noexcept;

// Performs the exact transmit sequence using volatile writes + compiler fences
// so optimizing compilers (-O2/-O3) cannot elide or reorder stores to A:
//   A = 0; pause110(); A = value; pause110(); A = 0; pause1s();
// Returns true if the trailing 1s cooldown completed, false if interrupted by stop.
[[nodiscard]] bool transmit_pulse(int value, std::stop_token stop) noexcept;

// Hardware boundary interface allowing deterministic injection in headless unit tests
// while keeping production execution bound directly to x86 RDRAND / PAUSE / transmit.
class Hardware {
public:
    virtual ~Hardware() = default;

    Hardware(const Hardware&) = delete;
    Hardware& operator=(const Hardware&) = delete;

    [[nodiscard]] virtual std::uint64_t next_raw(std::stop_token stop) noexcept = 0;
    virtual void pause_cpu() noexcept = 0;
    [[nodiscard]] virtual bool transmit(int value, std::stop_token stop) noexcept = 0;
    [[nodiscard]] virtual bool post_transmit_pause(std::stop_token stop) noexcept = 0;

protected:
    Hardware() = default;
};

// Production x86-64 hardware backend using real RDRAND, PAUSE, and volatile transmit timing.
class X86Hardware final : public Hardware {
public:
    [[nodiscard]] static std::expected<std::unique_ptr<Hardware>, std::string> create();

    [[nodiscard]] std::uint64_t next_raw(std::stop_token stop) noexcept override;
    void pause_cpu() noexcept override;
    [[nodiscard]] bool transmit(int value, std::stop_token stop) noexcept override;
    [[nodiscard]] bool post_transmit_pause(std::stop_token stop) noexcept override;

private:
    X86Hardware() noexcept = default;
};

} // namespace firstwork
