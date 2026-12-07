#include "core/hardware.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <mutex>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#endif

namespace firstwork {

bool cpu_supports_rdrand() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    unsigned int eax = 0;
    unsigned int ebx = 0;
    unsigned int ecx = 0;
    unsigned int edx = 0;
    if (__get_cpuid(1, &eax, &ebx, &ecx, &edx) == 0) {
        return false;
    }
    constexpr unsigned int kCpuidRdrandBit = 1u << 30;
    return (ecx & kCpuidRdrandBit) != 0;
#else
    return false;
#endif
}

std::uint64_t rdrand_u64() noexcept {
#if defined(__x86_64__)
    std::uint64_t a = 0;
    // Exact instruction sequence preserved from original wxfirstwork.cpp:
    // retries with PAUSE until Carry Flag (CF) == 1 (jae branches when CF == 0).
    asm volatile("1:\n\t"
                 "pause\n\t"
                 "rdrand %0\n\t"
                 "jae 1b\n\t"
                 : "=r"(a)
                 :
                 : "cc");
    return a;
#elif defined(__i386__)
    std::uint32_t lo = 0;
    std::uint32_t hi = 0;
    asm volatile("1:\n\t"
                 "pause\n\t"
                 "rdrand %0\n\t"
                 "jae 1b\n\t"
                 : "=r"(lo)
                 :
                 : "cc");
    asm volatile("1:\n\t"
                 "pause\n\t"
                 "rdrand %0\n\t"
                 "jae 1b\n\t"
                 : "=r"(hi)
                 :
                 : "cc");
    return (static_cast<std::uint64_t>(hi) << 32) | static_cast<std::uint64_t>(lo);
#else
    return 0;
#endif
}

void cpu_pause_instruction() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    asm volatile("pause" ::: "memory");
#else
    std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
}

void sleep_110us() noexcept {
    timespec req{};
    req.tv_sec = 0;
    req.tv_nsec = 110'000'000'000; // 110 milliseconds
    timespec rem{};
    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
}

bool sleep_1s_interruptible(std::stop_token stop) noexcept {
    if (stop.stop_requested()) {
        return false;
    }
    std::mutex mtx;
    std::condition_variable_any cv;
    std::unique_lock lock(mtx);
    const bool stopped = cv.wait_for(
        lock,
        stop,
        std::chrono::seconds(1),
        [&stop]() noexcept { return stop.stop_requested(); }
    );
    return !stopped && !stop.stop_requested();
}

bool transmit_pulse(int value, std::stop_token stop) noexcept {
    // volatile + compiler fence ensures every store (0 -> value -> 0) is emitted
    // verbatim even under -O2 / -O3.
    [[maybe_unused]] static volatile int A = 0;

    A = 0;
    std::atomic_signal_fence(std::memory_order_seq_cst);
    sleep_110us();

    A = value;
    std::atomic_signal_fence(std::memory_order_seq_cst);
    sleep_110us();

    A = 0;
    std::atomic_signal_fence(std::memory_order_seq_cst);

    return sleep_1s_interruptible(stop);
}

std::expected<std::unique_ptr<Hardware>, std::string> X86Hardware::create() {
    if (!cpu_supports_rdrand()) {
        return std::unexpected(
            "CPU does not support the x86 RDRAND instruction required by wxfirstwork."
        );
    }
    return std::unique_ptr<Hardware>(new X86Hardware());
}

std::uint64_t X86Hardware::next_raw(std::stop_token /*stop*/) noexcept {
    return rdrand_u64();
}

void X86Hardware::pause_cpu() noexcept {
    cpu_pause_instruction();
}

bool X86Hardware::transmit(int value, std::stop_token stop) noexcept {
    return transmit_pulse(value, stop);
}

bool X86Hardware::post_transmit_pause(std::stop_token stop) noexcept {
    return sleep_1s_interruptible(stop);
}

} // namespace firstwork
