#include "titan_voice.h"
#include "titan_mix.h"
#include <cassert>

int main()
{
    using namespace TitanMix;
    Bank bank;
    for (const std::string key : {"punch1", "punch2", "kick1", "kick2",
                                  "hurt1", "hurt2", "triangle", "triangle_growl"})
    {
        const short id = static_cast<short>(bank.size()+1);
        bank[key] = {id, id};
        const auto fallback = selectCue(bank, key, true);
        assert(fallback.voice && fallback.samples == &bank.at(key));
        bank["ja/"+key] = {};
        assert(selectCue(bank, key, true).samples == &bank.at(key));
        bank["ja/"+key] = {short(-id), short(-id)};
        // Switching language must work without a bank reload.
        for (bool japanese : {false, true, false})
        {
            const auto cue = selectCue(bank, key, japanese);
            assert(cue.voice && cue.samples == &bank.at(japanese ? "ja/"+key : key));
            Bus bus;
            bus.trigger(*cue.samples, 1.f, 0.f, cue.voice);
            float out[2]{};
            bus.mix(out, 1, 2, 1.f);
            assert(out[0] == (japanese ? -id : id)/32768.f && out[1] == out[0]);
        }
    }
    for (const std::string key : {"triangle_fx", "boost", "damage", "rings", "parry", "impactXL"})
    {
        bank[key] = {1, 1};
        bank["ja/"+key] = {2, 2};
        const auto cue = selectCue(bank, key, true);
        assert(!cue.voice && cue.samples == &bank.at(key));
    }
    assert(!selectCue(bank, "unknown", true).samples);
}
