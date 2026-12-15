// Diagnostic-only counters shared by the Metal backend and its host.
#pragma once

#include <atomic>
#include <cstdint>

namespace plume::performance {
    // The host sets these once, before device creation or renderer threads start.
    // Do not mutate them while a device is alive.
    inline bool enabled = false;
    inline bool cacheClearState = false;

    // Cumulative process-local counts. Read with relaxed ordering and compare
    // deltas within one process; snapshots are not atomic across all fields.
    inline std::atomic<uint64_t> fullColorClears{0};
    inline std::atomic<uint64_t> partialColorClears{0};
    inline std::atomic<uint64_t> partialColorClearsWithDepth{0};
    inline std::atomic<uint64_t> fullDepthStencilClears{0};
    inline std::atomic<uint64_t> partialDepthStencilClears{0};
    inline std::atomic<uint64_t> cachedClearStateUses{0};
    // These creation/release counters cover the color-clear no-write state only,
    // not all pipeline depth/stencil states in the renderer.
    inline std::atomic<uint64_t> clearDepthStateCreations{0};
    inline std::atomic<uint64_t> clearDepthStateReleases{0};
    // Creation wall-time sampled at indices 0,64,128,...; not exclusive CPU time.
    inline std::atomic<uint64_t> clearDepthStateCreateSamples{0};
    inline std::atomic<uint64_t> clearDepthStateCreateNanoseconds{0};
    // Total includes acquire, present, queue wait, and ordinary command lists.
    inline std::atomic<uint64_t> commandBufferCommits{0};
    inline std::atomic<uint64_t> acquireCommandBufferCommits{0};
    inline std::atomic<uint64_t> presentCommandBufferCommits{0};
    inline std::atomic<uint64_t> queueWaitCommandBufferCommits{0};
    inline std::atomic<uint64_t> renderEncoderStarts{0};
    inline std::atomic<uint64_t> residencyAdds{0};
    inline std::atomic<uint64_t> residencyRemoves{0};
    inline std::atomic<uint64_t> residencyCommits{0};

    inline void count(std::atomic<uint64_t>& counter, uint64_t amount = 1) {
        if (enabled) {
            counter.fetch_add(amount, std::memory_order_relaxed);
        }
    }
}
