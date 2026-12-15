#pragma once
constexpr bool ShouldBackOffPipelineRetry(bool enabled, bool allHandled, bool madeProgress)
{
    return enabled && !allHandled && !madeProgress;
}
