#pragma once
#include <vector>
#include <stdexcept>
namespace Dragoon
{
// Sample the actual 256 x 16 Super Sonic label before GPU upload. Reuse
// whole RGBA pixels including the hand-antialiased stroke and metal bands.
// Columns are inclusive in mat_playscreen_en_005, E 58..72, R 74..91,
// O 118..135, N 137..154. Build G, D and A on the same sixteen rows.
inline std::vector<unsigned> gaugeLabel(const std::vector<unsigned> &source, int &w, int &h)
{
    if (source.size()!=256*16) throw std::runtime_error("Unexpected Super Sonic gauge texture");
    w=2+16+9*19+8+1;
    h=16;
    std::vector<unsigned> pixels(w*h);
    for (int y=0;y<h;++y)
    {
        auto at=[&](int x) { return source[256*y+x]; };
        int pen=2;
        auto glyph=[&](char letter) {
            const int width=letter=='E' ? 15 : 18;
            for (int x=0;x<width;++x)
            {
                unsigned rgba=at(118+x);
                switch (letter)
                {
                case 'E': rgba=at(58+x); break;
                case 'R': rgba=at(74+x); break;
                case 'N': rgba=at(137+x); break;
                case 'G':
                    // Open the bowl above the short crossbar.
                    if (y>=4 && y<=6 && x>=9) rgba=at(163+x);
                    if (y>=7 && y<=8 && x>=9 && x<13) rgba=at(58+x);
                    if (y==9 && x>=9 && x<12) rgba=at(58+x);
                    break;
                case 'D':
                    if (x<5) rgba=at(58+x);
                    break;
                case 'A':
                    if (y>=7 && y<=8 && x>=5 && x<=12) rgba=at(58+x);
                    if (y>=10 && x>=5 && x<=12)
                        rgba=(x<7 || x>10) ? 0xff050405u : 0u;
                    if (y>=10 && (x<5 || x>12)) rgba=at(137+x);
                    break;
                }
                pixels[y*w+pen+x]=rgba;
            }
            pen+=width+1;
        };
        // One dark separator pixel between letters, two at the word ends.
        for (int x=0;x<w;++x)
            pixels[y*w+x]=at(73);
        glyph('E'); glyph('G'); glyph('G');
        for (int x=0;x<8;++x) pixels[y*w+pen+x]=(x==0 || x==7) ? at(92) : 0;
        pen+=8;
        glyph('D'); glyph('R'); glyph('A'); glyph('G');
        glyph('O'); glyph('O'); glyph('N');
        pixels[y*w+pen]=at(155);
    }
    return pixels;
}
}
