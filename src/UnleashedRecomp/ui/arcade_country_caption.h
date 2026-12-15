#pragma once
#include <atomic>
struct ArcadeCountryCaption
{
    static inline std::atomic<unsigned> country{0};
    static void SetVisible(bool visible);
    static void Queue(float left, float top, float right, float bottom, unsigned alpha);
    static void Draw();
};
