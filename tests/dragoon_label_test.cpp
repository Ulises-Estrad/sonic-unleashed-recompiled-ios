#include "dragoon_label.h"
#include <cassert>

int main()
{
    // Encode each source pixel as its address to detect any resampling,
    // substitution or off-by-one column on the shared letters.
    std::vector<unsigned> sheet(256*16);
    for (unsigned i=0;i<sheet.size();++i) sheet[i]=i;
    int w=0,h=0;
    auto name=Dragoon::gaugeLabel(sheet,w,h);
    assert(w==198 && h==16 && name.size()==static_cast<unsigned>(w*h));
    for (int y=0;y<h;++y)
    {
        auto row=name.data()+y*w;
        auto same=[&](int dst,int src,int width) {
            for (int x=0;x<width;++x) assert(row[dst+x]==sheet[y*256+src+x]);
        };
        same(2,58,15);  // E
        same(83,74,18); // R
        same(140,118,18);
        same(159,118,18);
        same(178,137,18);
        for (int x=0;x<18;++x)
            assert(row[18+x]==row[37+x] && row[18+x]==row[121+x]);
    }
    bool rejected=false;
    try { Dragoon::gaugeLabel({},w,h); }
    catch (const std::runtime_error &) { rejected=true; }
    assert(rejected);
}
