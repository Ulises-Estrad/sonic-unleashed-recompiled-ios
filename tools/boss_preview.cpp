// Build the two native BC1 payloads from RGBA frame exports.
// Use the pinned engine's thirdparty/stb include path.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#define STB_DXT_IMPLEMENTATION
#include <stb_dxt.h>

// The original Chun-Nan and Eggmanland textures have the LCD treatment
// baked into the background. The game animates a separate 340 x 460
// tutorial at the right. Leave the foreground, including its icons, alone.
static void loadingScreen(std::vector<unsigned char> &pixels)
{
    constexpr int width = 924;
    for (int y = 0; y < 520; ++y)
    {
        auto row = pixels.data() + y * width * 4;
        for (int x = 0; x < width; ++x)
        {
            // Reframe the boss in the visible left-hand part of the screen.
            // Keep scenery across the thin bands above and below the panel.
            int sx = x + (x < 550 ? 152 : 152 * (width - 1 - x) / (width - 1 - 550));
            const int fade = y >= 30 && y < 490 ? std::clamp(594 - x, 0, 28) : 28;
            for (int c = 0; c < 3; ++c)
            {
                const int level = (row[4 * sx + c] * 44 + 50) / 100 + (y % 3 == 2 ? 13 : 0);
                row[4 * x + c] = static_cast<unsigned char>((level * fade + 14) / 28);
            }
        }
    }
}

static bool encode(const char *src, const char *dest, int w, int h)
{
    std::vector<unsigned char> rgba(w * h * 4);
    std::ifstream in(src, std::ios::binary);
    if (!in.read(reinterpret_cast<char *>(rgba.data()), rgba.size()) || in.peek() != EOF)
        return false;
    std::ofstream out(dest, std::ios::binary);
    if (w == 924)
    {
        loadingScreen(rgba);
        // Desktop and Metal both consume the guest's 924 x 520 loading image.
        std::uint32_t dds[32] = {0x20534444,124,0x81007,std::uint32_t(h),std::uint32_t(w),std::uint32_t(w*h/2)};
        dds[19] = 32;
        dds[20] = 4;
        dds[21] = 0x31545844;
        dds[27] = 0x1000;
        out.write(reinterpret_cast<const char *>(dds), sizeof(dds));
    }
    for (int y = 0; y < h; y += 4)
        for (int x = 0; x < w; x += 4)
        {
            unsigned char block[64], encoded[8];
            for (int j = 0; j < 4; ++j)
                std::memcpy(block + j*16, rgba.data() + ((y+j)*w+x)*4, 16);
            stb_compress_dxt_block(encoded,block,0,STB_DXT_HIGHQUAL);
            out.write(reinterpret_cast<const char *>(encoded),sizeof(encoded));
        }
    out.close();
    return bool(out);
}

int main(int argc, char **argv)
{
    if (argc != 5)
    {
        std::fprintf(stderr,"boss_preview full.rgba load.dds tile.rgba map.bc1\n");
        return 2;
    }
    return encode(argv[1],argv[2],924,520) && encode(argv[3],argv[4],272,136) ? 0 : 1;
}
