#pragma once
#ifdef UNLEASHED_RECOMP_IOS
#include "performance_profile.h"
#include <plume_performance.h>
#include <os/logger.h>
#include <user/paths.h>
#include <CoreFoundation/CoreFoundation.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

namespace IOSPerformance
{
inline constexpr const char* Build = "shader-warmup-1.0.17";
struct Config
{
    bool retryBackoff = false;
    bool clearStateCache = false;
    bool limiterSleep = false;
    std::string profile = "baseline";
    bool valid = true;
    bool defaulted = false;
};

inline const Config& GetConfig()
{
    // Read once, before creating renderer/worker threads. Relaunch to switch;
    // changing a Metal resource's ownership policy mid-command is not safe.
    static const Config config = [] {
        Config c;
        const auto path = GetUserPath() / "performance-profile.txt";
        std::error_code ec;
        const bool exists = std::filesystem::exists(path, ec);
        std::string name;
        if (!exists && !ec)
        {
            // Prior experiments did not establish a throughput improvement.
            // Keep their policies off by default in the shader-fix candidate;
            // an explicit existing profile still selects the requested flags.
            name = "baseline";
            c.defaulted = true;
        }
        else
        {
            std::ifstream input(path);
            char contents[65]{};
            input.read(contents, 64);
            name.assign(contents, static_cast<size_t>(input.gcount()));
            if (input.bad() || !input.eof() || ec)
                name.clear(); // Unreadable/oversized input fails closed.
            const auto first = name.find_first_not_of(" \t\r\n");
            const auto last = name.find_last_not_of(" \t\r\n");
            name = first == std::string::npos ? "" : name.substr(first, last - first + 1);
        }
        const auto choice = ParseProfile(name);
        c.valid = choice.valid;
        c.profile = choice.valid ? name : "baseline";
        c.retryBackoff = choice.retryBackoff;
        c.clearStateCache = choice.clearStateCache;
        c.limiterSleep = choice.limiterSleep;
        return c;
    }();
    return config;
}

inline std::mutex recordMutex;
inline FILE* recordFile = nullptr;
inline size_t recordBytes = 0;
inline constexpr size_t RecordLimit = 8 * 1024 * 1024;
inline std::string session = "uninitialized";
inline std::string stage = "unknown";
inline std::atomic<bool> loading{true}, paused{false}, suspended{false};
inline std::atomic<uint64_t> stageEpoch{0};
inline bool IsLoading() { return loading.load(std::memory_order_acquire); }
inline bool IsPaused() { return paused.load(std::memory_order_acquire); }
inline bool IsSuspended() { return suspended.load(std::memory_order_acquire); }
inline uint64_t GetStageEpoch() { return stageEpoch.load(std::memory_order_acquire); }

inline std::string SafeToken(std::string text)
{
    if (text.empty()) return "unknown";
    if (text.size() > 128) text.resize(128);
    for (char& c : text)
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && c != '-' && c != '_' && c != '.') c = '_';
    return text;
}

inline void Record(const std::string& message)
{
    std::string line;
    {
        std::lock_guard lock(recordMutex);
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        line = fmt::format("IOS-LAB v1 build={} session={} profile={} monotonic_ms={} stage={} paused={} loading={} suspended={} {}",
            Build, session, GetConfig().profile, now, stage, IsPaused(), IsLoading(), IsSuspended(), message);
        if (recordFile && recordBytes + line.size() + 1 <= RecordLimit)
        {
            const auto bytes = std::fwrite(line.data(), 1, line.size(), recordFile);
            std::fputc('\n', recordFile);
            recordBytes += bytes + 1;
            std::fflush(recordFile); // Survives app termination; only periodic samples/transitions.
        }
    }
    LOGFN("{}", line);
}

inline void SetPaused(bool value)
{
    if (paused.exchange(value, std::memory_order_acq_rel) != value)
    {
        stageEpoch.fetch_add(1, std::memory_order_acq_rel);
        Record("IOS-LAB-PHASE v1 event=pause");
    }
}
inline void SetLoading(bool value)
{
    if (loading.exchange(value, std::memory_order_acq_rel) != value)
    {
        stageEpoch.fetch_add(1, std::memory_order_acq_rel);
        if (value) SetPaused(false);
        Record("IOS-LAB-PHASE v1 event=loading");
    }
}
inline void SetSuspended(bool value)
{
    if (suspended.exchange(value, std::memory_order_acq_rel) != value)
    {
        stageEpoch.fetch_add(1, std::memory_order_acq_rel);
        Record("IOS-LAB-PHASE v1 event=suspended");
    }
}
inline void ObserveStage(const char* name)
{
    const std::string next = SafeToken(name ? name : "unknown");
    {
        std::lock_guard lock(recordMutex);
        if (next == stage) return;
        stage = next;
        stageEpoch.fetch_add(1, std::memory_order_acq_rel);
    }
    SetPaused(false);
    Record("IOS-LAB-PHASE v1 event=stage");
}

inline std::string BundleString(CFStringRef key)
{
    const auto value = CFBundleGetValueForInfoDictionaryKey(CFBundleGetMainBundle(), key);
    char result[256]{};
    return value && CFGetTypeID(value) == CFStringGetTypeID() &&
        CFStringGetCString(static_cast<CFStringRef>(value), result, sizeof(result), kCFStringEncodingUTF8)
        ? SafeToken(result) : "unknown";
}

inline void Initialize()
{
    static std::once_flag once;
    std::call_once(once, [] {
        const auto& config = GetConfig();
        plume::performance::enabled = true;
        plume::performance::cacheClearState = config.clearStateCache;
        session = std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
        std::error_code ec;
        const auto directory = GetUserPath() / "PerformanceLab";
        std::filesystem::create_directories(directory, ec);
        if (!ec)
            recordFile = std::fopen((directory / ("session-" + session + ".log")).c_str(), "wx");
        Record(fmt::format("IOS-LAB-CONFIG v1 retry={} clear_cache={} limiter={} valid={} defaulted={} persistent={} bundle_version={} source={} legacy_retry_marker_ignored=true",
            config.retryBackoff, config.clearStateCache, config.limiterSleep, config.valid,
            config.defaulted, recordFile != nullptr, BundleString(CFSTR("CFBundleVersion")),
            BundleString(CFSTR("PerformanceLabSourceSHA"))));
    });
}

inline void ReportBackendCounters()
{
    using namespace plume::performance;
    const auto read = [](const std::atomic<uint64_t>& counter) { return counter.load(std::memory_order_relaxed); };
    Record(fmt::format("IOS-METAL-COUNTERS v1 partial_color={} partial_color_depth={} cache_uses={} state_created={} state_released={} full_color={} partial_depth={} full_depth={} command_commits={} acquire_commits={} present_commits={} wait_commits={} render_encoders={} residency_adds={} residency_removes={} residency_commits={} create_samples={} create_sample_ns={}",
        read(partialColorClears), read(partialColorClearsWithDepth), read(cachedClearStateUses),
        read(clearDepthStateCreations), read(clearDepthStateReleases), read(fullColorClears),
        read(partialDepthStencilClears), read(fullDepthStencilClears), read(commandBufferCommits),
        read(acquireCommandBufferCommits), read(presentCommandBufferCommits), read(queueWaitCommandBufferCommits),
        read(renderEncoderStarts), read(residencyAdds), read(residencyRemoves), read(residencyCommits),
        read(clearDepthStateCreateSamples), read(clearDepthStateCreateNanoseconds)));
}
}
#endif
