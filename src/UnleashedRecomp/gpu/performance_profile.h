#pragma once
#include <string_view>

namespace IOSPerformance
{
struct ProfileSelection
{
    bool valid;
    bool retryBackoff;
    bool clearStateCache;
    bool limiterSleep;
};

// Exact named profiles make ablation comparisons reproducible. Unknown input
// must never silently enable experimental behavior.
constexpr ProfileSelection ParseProfile(std::string_view name)
{
    if (name == "baseline") return {true, false, false, false};
    if (name == "retry") return {true, true, false, false};
    if (name == "clear-cache") return {true, false, true, false};
    if (name == "limiter") return {true, false, false, true};
    if (name == "all") return {true, true, true, true};
    if (name == "all-no-retry") return {true, false, true, true};
    if (name == "all-no-clear-cache") return {true, true, false, true};
    if (name == "all-no-limiter") return {true, true, true, false};
    return {false, false, false, false};
}
}
