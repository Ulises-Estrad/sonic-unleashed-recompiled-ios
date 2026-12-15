#pragma once
#include <atomic>

namespace ArcadeMenu
{
    inline std::atomic<bool> visible{false};
    inline std::atomic<int> selection{0};
    inline std::atomic<int> requestedChoice{-1};
    inline std::atomic<bool> resetTitle{false};
    void Draw();
}
