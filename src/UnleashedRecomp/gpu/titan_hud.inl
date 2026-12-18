// 720p CSD coordinates. The label has a two-pixel black keyline and twelve
// rows of metallic type, with the same stroke widths as mat_playscreen_en_005.
// P/E/R/C/I use the shield glyph spans. Complete the missing letters on that grid.
static vector<unsigned> bossName(int &w, int &h, const string &title = "PERFECT DARK GAIA")
{
    auto advance = [](char c)
    {
        return c == ' '                                                   ? 7
               : c == 'I'                                                 ? 7
               : c == 'E' || c == 'F'                                     ? 17
               : c == 'P' || c == 'A' || c == 'D' || c == 'K' || c == 'G' ? 19
                                                                          : 18;
    };
    w = 2;
    h = 16;
    for (char c : title)
        w += advance(c);
    vector<unsigned> p(w * h, 0);
    const unsigned row[12] = {0xfffff5, 0xe2e2d7, 0xddddb8, 0xd6d4b1, 0xd4d4b1, 0xd4d4af,
                              0xcfd0a8, 0xbfbfa0, 0xb4b497, 0xd2d1ad, 0xb7b294, 0xdedbb0};
    int x = 2;
    for (char c : title)
    {
        for (int y = 0; y < 12; y++)
        {
            bool top = y < 3, mid = y == 5 || y == 6, base = y >= 9;
            auto bar = [&](int l, int r)
            {
                for (int i = l; i <= r; i++)
                {
                    int center = (y + 2) * w + x + i;
                    for (int dy = -2; dy <= 2; dy++)
                        for (int dx = -2; dx <= 2; dx++)
                            if (dx * dx + dy * dy <= 5 && !p[center + dy * w + dx])
                                p[center + dy * w + dx] = 0xff080408;
                    auto rgb = row[y];
                    p[center] = 0xff000000 | (rgb >> 16) | (rgb & 0xff00) | ((rgb & 255) << 16);
                }
            };
            switch (c)
            {
                case 'P':
                    bar(0, 4);
                    if (top || mid || y == 7)
                        bar(4, y == 0 || y == 7 ? 15 : 16);
                    else if (y < 5)
                        bar(11, 16);
                    break;
                case 'E':
                case 'F':
                    bar(0, 4);
                    if (top || mid || (base && c == 'E'))
                        bar(4, 14);
                    break;
                case 'R':
                    bar(0, 3);
                    if (top || mid)
                        bar(3, y == 0 || mid ? 14 : 15);
                    else
                        bar(y == 7 ? 11 : 12, 15);
                    break;
                case 'C':
                case 'G':
                    if (top || base)
                        bar(y == 0 || y == 11 ? 2 : 0, c == 'G' ? 16 : 15);
                    else
                        bar(0, 4);
                    if (c == 'G')
                    {
                        if (mid)
                            bar(8, 16);
                        if (y >= 6)
                            bar(12, 16);
                    }
                    break;
                case 'T':
                    if (top)
                        bar(0, 15);
                    else
                        bar(6, 10);
                    break;
                case 'D':
                    bar(0, 4);
                    if (top || base)
                        bar(4, 16 - (y == 0 || y == 11 ? 2 : y == 1 || y == 10 ? 1 : 0));
                    else
                        bar(12, 16);
                    break;
                case 'A':
                    if (top)
                        bar(y == 0 ? 2 : 0, y == 0 ? 14 : 16);
                    else
                    {
                        bar(0, 4);
                        bar(12, 16);
                        if (y == 6 || y == 7)
                            bar(4, 12);
                    }
                    break;
                case 'K':
                {
                    bar(0, 4);
                    int l = 5 + abs(y * 2 - 11) * 6 / 11;
                    bar(l, l + 5);
                    if (mid)
                        bar(4, 8);
                    break;
                }
                case 'O':
                    if (top || base)
                        bar(y == 0 || y == 11 ? 2 : 0, y == 0 || y == 11 ? 13 : 15);
                    else
                    {
                        bar(0, 4);
                        bar(11, 15);
                    }
                    break;
                case 'N':
                    bar(0, 3);
                    bar(12, 15);
                    bar(y, y + 4);
                    break;
                case 'I':
                    bar(0, 4);
                    break;
            }
        }
        x += advance(c);
    }
    // Match the coverage falloff of the scaled native lettering at 720p.
    auto original = p;
    for (int y = 1; y < h - 1; y++)
        for (int x = 1; x < w - 1; x++)
        {
            int i = y * w + x;
            if (!(original[i] >> 24))
                continue;
            unsigned result = 0xff000000;
            for (int bit = 0; bit < 24; bit += 8)
            {
                auto intensity = [&](int n) { return (original[n] >> bit) & 255u; };
                unsigned total = 20 * intensity(i) + intensity(i - 1) + intensity(i + 1) + intensity(i - w) +
                                 intensity(i + w);
                result |= (total / 24) << bit;
            }
            p[i] = result;
        }
    return p;
}
void shieldGauge(bool player, float health, int maxHealth, const char *label, float slide=0.f,
                 float fromBottom=137.f, bool narrowTip=false)
{
    const string a = "mat_playscreen_902";
    auto size = ImGui::GetIO().DisplaySize;
    auto dl = ImGui::GetForegroundDrawList();
    // Apply the game's gameplay UI scale and alignment, once per gauge. Use
    // whole-pixel origins so the two sets of rounded rows have the same phase.
    float s = g_aspectRatioScale * g_aspectRatioGameplayScale;
    if (!(s > 0.f))
        return;
    float margin = Config::UIAlignmentMode == EUIAlignmentMode::Centre ? max(0.f, g_aspectRatioOffsetX) : 0.f;
    float x0 = roundf(player ? margin + 110.f * s : size.x - (margin + 572.f * s) * (1.f-slide));
    float y0 = roundf(player ? size.y - fromBottom * s : 54.f * s);
    auto point = [&](float x, float y) { return ImVec2(x0 + x * s, y0 + y * s); };
    auto screen = [&](float x, float y) { return ImVec2(x0 + roundf(x * s), y0 + roundf(y * s)); };
    auto underlay = [&](float x, float y, float w, float h, float opacity) {
        dl->AddRectFilled(screen(x, y), screen(x + w, y + h), rgba(0x0d0703, opacity));
    };
    auto sprite = [&](const S &name, float x, float y, float w, float h, float l, float t, float r, float b) {
        auto &img = hudImages.at(name);
        dl->AddImage((ImTextureID)img.get(), point(x, y), point(x + w, y + h),
                     {l / img->width, t / img->height}, {r / img->width, b / img->height}, IM_COL32_WHITE);
    };
    // 515 pixels between tips, 475 in the inner channel.
    // A continuous underlay extends beneath both end caps. Round row boundaries
    // once per display pixel to avoid a gap at non-integer UI scales.
    underlay(20, 8, 479, 14, .80f);
    for (int i = 0; i < 12; i++)
    {
        float inset = i == 0 || i == 11 ? 3 : i == 1 || i == 10 ? 1 : 0;
        float l = 21 + inset, r = 498 - inset, top = 9 + i;
        underlay(l, top, r - l, 1, .42f);
        if (!health || i == 0 || i == 11)
            continue;
        // The last barrage removes about one UI pixel per jab. Contract
        // its end caps instead of pinning the gauge at seven pixels.
        float span = 475.f * health / float(maxHealth);
        if (!narrowTip) span = max(7.f,span);
        int red = min(255, 79 + 32 * i);
        // One coverage pixel on either side of the rounded caps stays under the rim.
        int insetPixels[10] = {4, 2, 2, 1, 1, 1, 1, 2, 2, 4};
        float edgeAlpha[10] = {.45f, .29f, .91f, .17f, .39f, .42f, .23f, .89f, .45f, .55f};
        float round = float(insetPixels[i - 1]);
        if (narrowTip) round *= min(1.f,span/10.f);
        l = 22 + round;
        r = 22 + span - round;
        if (r <= l)
            continue;
        auto c = [&](float g) { return IM_COL32(red, int(red * .758f * max(0.f, g - 2) / 473 + .5f), 0, 255); };
        dl->AddRectFilledMultiColor(screen(l, top), screen(r, top + 1), c(round), c(span - round),
                                    c(span - round), c(round));
        auto soften = [&](float z, float g)
        {
            unsigned col = (c(g) & 0xffffff) | (unsigned(255 * edgeAlpha[i - 1]) << 24);
            dl->AddRectFilled(screen(z, top), screen(z + 1, top + 1), col);
        };
        soften(l - 1, round);
        soften(r, span - round);
    }
    sprite(a, 28, 0, 461, 36, 222, 218, 223, 254);
    sprite(a, 0, 0, 29, 36, 194, 218, 223, 254);
    sprite(a, 488, 0, 32, 36, 223, 218, 255, 254);
    auto width = hudImages.at(label)->width;
    sprite(label, 29.15f, 17.18f, width, 16, 0, 0, width, 16);
}
