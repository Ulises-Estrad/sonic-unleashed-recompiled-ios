#pragma once
#include "phoenix_assets.h"
#include <algorithm>

namespace Phoenix
{
// The English Super Sonic gauge is a single sprite. Reuse its RGBA cells,
// including their per-row opacity, rather than scaling the two-line intro card.
inline Image gaugeName(const std::vector<uint32_t> &sonic, int width, int height)
{
    if (width < 181 || height != 16 || sonic.size() != std::size_t(width) * 16)
        throw std::runtime_error("Invalid Super Sonic HUD sprite");
    struct Cell
    {
        char letter;
        int start, width;
    };
    constexpr Cell cells[] = {
        {'D', 0, 17},   {'A', 0, 17},  {'R', 74, 17},  {'K', 0, 17},  {' ', 0, 6},   {'G', 0, 17},
        {'A', 0, 17},   {'I', 156, 6}, {'A', 0, 17},   {' ', 0, 6},   {'P', 40, 17}, {'H', 0, 17},
        {'O', 119, 17}, {'E', 58, 15}, {'N', 137, 18}, {'I', 156, 6}, {'X', 0, 17},
    };
    Image label{2, 16, {}};
    for (auto cell : cells)
        label.w += cell.width + 2;
    label.pixels.resize(label.w * label.h);

    // Complete the missing letters on the same twelve ink rows. D and A
    // use O's round shoulder, H uses the E crossbar, G extends C, and the
    // two diagonals follow N's five-pixel stroke and one-pixel soft edge.
    constexpr int diagonal[12] = {0, 1, 2, 3, 4, 6, 6, 4, 3, 2, 1, 0};
    const auto black = sonic[159];
    int pen = 2;
    for (auto cell : cells)
    {
        if (cell.letter == ' ')
        {
            pen += cell.width + 2;
            continue;
        }
        for (int y = 2; y < 14; ++y)
        {
            auto src = [&](int x) { return sonic[y * width + x]; };
            auto stem = [&](int x) { return src(157 + x); };
            auto ink = [&](int x) -> uint32_t {
                if (cell.start)
                    return src(cell.start + x);
                bool left = x < 5, right = x >= 12;
                switch (cell.letter)
                {
                case 'D':
                    return left ? src(58 + x) : src(119 + x);
                case 'A':
                    if (y < 8)
                        return src(119 + x);
                    if (y == 8 || y == 9)
                        return src(159);
                    break;
                case 'G':
                    if (y < 7 || x < 10)
                        return src(164 + x);
                    if (y > 10)
                        return src(119 + x);
                    if (y <= 8 || right)
                        return src(159);
                    return black;
                case 'H':
                    if (y == 7 || y == 8)
                        return src(58 + (x < 15 ? x : 14));
                    break;
                case 'K':
                case 'X': {
                    int offset = diagonal[y - 2];
                    int first = cell.letter == 'K' ? 0 : offset;
                    int last = 12 - offset;
                    if (x >= first && x < first + 5)
                        return stem(x - first);
                    if (x >= last && x < last + 5)
                        return stem(x - last);
                    if (x == first + 5 || x == last - 1)
                        return src(141);
                    return 0;
                }
                }
                return left ? stem(x) : right ? stem(x - 12) : 0;
            };
            for (int x = 0; x < cell.width; ++x)
            {
                auto pixel = ink(x);
                if (!(pixel >> 24))
                    continue;
                int i = y * int(label.w) + pen + x;
                if ((pixel & 0xff00) > 0x5000)
                {
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx)
                        {
                            auto &edge = label.pixels[i + dy * int(label.w) + dx];
                            if (dx * dx + dy * dy <= 5 && !edge)
                                edge = black;
                        }
                }
                label.pixels[i] = pixel;
            }
        }
        pen += cell.width + 2;
    }
    // Restore every texel of each original letter, including transparent
    // counters and the compressed anti-aliased outline on the top and bottom.
    pen = 2;
    for (auto cell : cells)
    {
        if (cell.start)
            for (int y = 0; y < height; ++y)
                std::copy_n(sonic.begin() + y * width + cell.start, cell.width,
                            label.pixels.begin() + y * label.w + pen);
        pen += cell.width + 2;
    }
    return label;
}
} // namespace Phoenix
