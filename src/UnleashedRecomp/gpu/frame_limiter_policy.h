#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Keep the same deadline and frame interval. Only the amount of time spent
// sleeping versus yielding changes. Baseline mirrors the old whole-ms sleep.
constexpr int64_t FrameLimiterSleepNanoseconds(bool finerSleep, int64_t remainingNs)
{
    const int64_t guardNs = finerSleep ? 500000 : 2000000;
    if (remainingNs <= guardNs)
        return 0;
    const int64_t sleepNs = remainingNs - guardNs;
    return finerSleep ? sleepNs : sleepNs / 1000000 * 1000000;
}

// Bounded, allocation-free per-frame collection. Percentiles are upper bounds
// of 0.5-ms buckets; values over 1000 ms use the measured maximum instead.
struct FrameIntervalHistogram
{
    std::array<uint64_t, 2002> buckets{};
    uint64_t count = 0;
    uint64_t over33ms = 0, over50ms = 0, over1000ms = 0;
    int64_t sumNs = 0, maxNs = 0;

    void Add(int64_t elapsedNs)
    {
        if (elapsedNs < 0)
            return;
        const uint64_t bucket = static_cast<uint64_t>(elapsedNs / 500000 + (elapsedNs % 500000 != 0));
        ++buckets[bucket < buckets.size() ? bucket : buckets.size() - 1];
        ++count;
        sumNs += elapsedNs;
        if (elapsedNs > maxNs)
            maxNs = elapsedNs;
        over33ms += elapsedNs > 33333333;
        over50ms += elapsedNs > 50000000;
        over1000ms += elapsedNs > 1000000000;
    }

    double PercentileMs(unsigned percent) const
    {
        if (count == 0)
            return 0.0;
        const uint64_t rank = (count * percent + 99) / 100;
        uint64_t cumulative = 0;
        for (size_t i = 0; i < buckets.size(); ++i)
        {
            cumulative += buckets[i];
            if (cumulative >= rank)
                return i == buckets.size() - 1 ? double(maxNs) / 1000000.0 : double(i) * 0.5;
        }
        return double(maxNs) / 1000000.0;
    }
};
