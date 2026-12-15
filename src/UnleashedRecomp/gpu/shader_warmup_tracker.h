#pragma once

#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <thread>
#include <utility>

// Counts the producer task as well as each unpublished result. A loading-thread
// waiter must not observe zero while the producer is still discovering work.
// Completion belongs to render-cache publication, not compiler completion.
class ShaderWarmupTracker
{
    std::atomic<uint32_t> outstanding{0};

public:
    void Acquire() { outstanding.fetch_add(1, std::memory_order_acq_rel); }
    void Release()
    {
        const uint32_t previous = outstanding.fetch_sub(1, std::memory_order_acq_rel);
        assert(previous != 0);
        if (previous == 1)
            outstanding.notify_all();
    }
    uint32_t Outstanding() const { return outstanding.load(std::memory_order_acquire); }
    void Wait() const
    {
        uint32_t value;
        while ((value = Outstanding()) != 0)
            outstanding.wait(value, std::memory_order_acquire);
    }
    bool WaitUntil(std::chrono::steady_clock::time_point deadline) const
    {
        // Atomic wait has no timeout in C++20. This bounded, sleeping wait is
        // only used by the guest/loading thread, never the render or UIKit thread.
        while (Outstanding() != 0)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now >= deadline)
                return false;
            const auto remaining = deadline - now;
            const auto interval = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::milliseconds(10));
            std::this_thread::sleep_for(remaining < interval ? remaining : interval);
        }
        return true;
    }
};

// Detach only after transferring the acknowledgement to a queue item. Adopt
// releases that acknowledgement on every consumer exit, including exceptions.
class ShaderWarmupTicket
{
    ShaderWarmupTracker* tracker = nullptr;
    explicit ShaderWarmupTicket(ShaderWarmupTracker* value, bool acquire) : tracker(value)
    {
        if (tracker != nullptr && acquire)
            tracker->Acquire();
    }

public:
    ShaderWarmupTicket() = default;
    explicit ShaderWarmupTicket(ShaderWarmupTracker* value) : ShaderWarmupTicket(value, true) {}
    static ShaderWarmupTicket Adopt(ShaderWarmupTracker* value) { return ShaderWarmupTicket(value, false); }
    ShaderWarmupTicket(const ShaderWarmupTicket&) = delete;
    ShaderWarmupTicket& operator=(const ShaderWarmupTicket&) = delete;
    ShaderWarmupTicket(ShaderWarmupTicket&& other) noexcept : tracker(std::exchange(other.tracker, nullptr)) {}
    ~ShaderWarmupTicket() { if (tracker != nullptr) tracker->Release(); }
    bool Active() const { return tracker != nullptr; }
    void Detach() { tracker = nullptr; }
};
