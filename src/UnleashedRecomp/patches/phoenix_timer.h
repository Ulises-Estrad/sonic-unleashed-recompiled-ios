#pragma once
#include <algorithm>
#include <cstddef>

namespace PhoenixRoute
{
// ui_result/main/result_num_1/num/position_1/time_num in the original
// 1280 x 720 CSD space. Keep the game's digits, UVs, animation and opacity.
// Correct the numeric cast before the viewport and safe-area transforms.
template <class Position> void fitResultTime(std::size_t count, Position vertex)
{
    if (count < 4)
        return;
    float left = vertex(0)[0], right = left, top = vertex(0)[1], bottom = top;
    for (std::size_t i = 1; i < count; ++i)
    {
        auto v = vertex(i);
        left = std::min(left, float(v[0]));
        right = std::max(right, float(v[0]));
        top = std::min(top, float(v[1]));
        bottom = std::max(bottom, float(v[1]));
    }
    // Ignore the entrance slide and degenerate draws. The tag ends at
    // x=830. The visible panel interior runs from y=187 to y=231.
    if (left >= 1280 || right <= 830 || bottom <= top || right <= left)
        return;
    float height = std::min(29.f, bottom - top);
    float width = std::min(360.f, right - left);
    float x = std::clamp(left, 840.f, 1200.f - width);
    float y = top < 191 || bottom > 227 ? 209.f - height * .5f : top;
    if (x != left || y != top || width < right - left || height < bottom - top)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            auto v = vertex(i);
            v[0] = x + (float(v[0]) - left) * (width / (right - left));
            v[1] = y + (float(v[1]) - top) * (height / (bottom - top));
        }
    }

    // mat_comon_num_001 cell 10 is 14 x 29 at x=295. Fitting it to a
    // whole digit turns its dots into bars. Handle both single sprites and
    // batches without assuming a particular quad index order.
    auto colon = [&](std::size_t i) {
        float u = float(vertex(i)[3]) * 512.f;
        return u >= 294.f && u <= 310.f;
    };
    for (std::size_t i = 0; i < count;)
    {
        if (!colon(i))
        {
            ++i;
            continue;
        }
        std::size_t first = i;
        float a = vertex(i)[0], b = a;
        do
        {
            a = std::min(a, float(vertex(i)[0]));
            b = std::max(b, float(vertex(i)[0]));
            ++i;
        } while (i < count && colon(i));
        float limit = height * (10.f / 29.f);
        if (b - a > limit)
            for (std::size_t j = first; j < i; ++j)
                vertex(j)[0] = (a + b) * .5f + (float(vertex(j)[0]) - (a + b) * .5f) * (limit / (b - a));
    }
}
} // namespace PhoenixRoute
