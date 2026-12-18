#include "arcade_music.h"

#include <cassert>
#include <sstream>

using ArcadeMusic::BankForStage;
using ArcadeMusic::CrossWorldsBank;
using ArcadeMusic::MatchesCue;
using ArcadeNative::FindStage;

static_assert(BankForStage(FindStage("GoToMykonosTutorial")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToAfricaBoss")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToEUBoss")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToBeachBoss")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToMykonosActionAct5")) == CrossWorldsBank::WindmillIsle);
static_assert(BankForStage(FindStage("PlayMykonosActionSub04")) == CrossWorldsBank::WindmillIsle);
static_assert(BankForStage(FindStage("GoToEUAction")) == CrossWorldsBank::RooftopRun);
static_assert(BankForStage(FindStage("GoToChinaAction")) == CrossWorldsBank::DragonRoad);
static_assert(BankForStage(FindStage("GoToAfricaAction")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToSnowAction")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("GoToChinaBoss")) == CrossWorldsBank::None);
static_assert(BankForStage(FindStage("unknown")) == CrossWorldsBank::None);
static_assert(MatchesCue(CrossWorldsBank::WindmillIsle, "bgm_stg_myk_act1.csb"));
static_assert(!MatchesCue(CrossWorldsBank::WindmillIsle, "bgm_stg_euc.csb"));
static_assert(!MatchesCue(CrossWorldsBank::RooftopRun, "bgm_stg_chn.csb"));
static_assert(!MatchesCue(CrossWorldsBank::DragonRoad, "bgm_stg_myk.csb"));
static_assert(!MatchesCue(CrossWorldsBank::None, "bgm_stg_myk_act1.csb"));

static void testShieldMusic()
{
    // Two ADX streams, including a partial last block and bytes outside
    // either stream. Split reads inside both headers and sample blocks.
    std::string bank(312, 'x');
    bank.replace(0, 4, "@UTF");
    constexpr unsigned char header[] = {0x80,0,0,36,3,18,4,2,0,0,0xbb,0x80,0,0,0,33};
    for (int offset : {20, 156})
    {
        bank.replace(offset, sizeof(header), reinterpret_cast<const char *>(header), sizeof(header));
        bank.replace(offset + 34, 6, "(c)CRI");
    }
    ArcadeMusic::PhoenixBackingTrack track;
    std::istringstream input(bank);
    assert(track.inspect(input) && input.tellg() == 0);
    auto expected = bank;
    for (int offset : {20, 156})
    {
        expected.replace(offset + 24, 8, 8, 0);
        expected.replace(offset + 40, 72, 72, 0);
    }
    for (size_t chunk : {1, 13, 500})
    {
        auto copy = bank;
        for (size_t i = 0; i < copy.size(); i += chunk)
            track.mute(copy.data() + i, i, std::min(copy.size() - i, chunk));
        assert(copy == expected);
    }
    std::istringstream truncated(bank.substr(0, 267));
    assert(!track.inspect(truncated) && truncated.tellg() == 0);
}

int main()
{
    testShieldMusic();
    ArcadeMusic::chosenBank.store(CrossWorldsBank::RooftopRun);
    assert(!ArcadeMusic::BeginStage(FindStage("GoToEUBoss")));
    assert(ArcadeMusic::chosenBank.load() == CrossWorldsBank::None);

    using namespace ArcadeMusic;
    for (const auto& stage : ArcadeNative::stages)
    {
        BeginStage(&stage);
        assert(!superGaia.load());
        assert(PhoenixRoute::selected == (stage.sequence == "GoToChinaBoss"));
        assert(DragoonRoute::selected == (stage.sequence == DragoonRoute::sequence));
        assert(soloGaia.load() == (stage.sequence == "GoToDarkGaia" || PhoenixRoute::selected || DragoonRoute::selected));
        assert(PhoenixRoute::awaitingScene == PhoenixRoute::selected);
        ObserveBossArchive("#BossFinalDarkGaia.arl");
        assert(PhoenixRoute::selected == (stage.sequence == "GoToChinaBoss"));
        assert(DragoonRoute::selected == (stage.sequence == DragoonRoute::sequence));
        ObserveBossArchive("#BossDarkGaia1_1Run.arl");
        assert(soloGaia.load() && !superGaia.load());
        assert(chosenBank.load() == CrossWorldsBank::None);
        ObserveBossArchive("BossFinalDarkGaia.ar.03");
        ObserveBossArchive("#BossHydra.arl");
        assert(soloGaia.load() && superGaia.load());
        ObserveBossArchive("BossEggBeetle.ar.00");
        assert(soloGaia.load() && superGaia.load());
        ObserveBossArchive("#BossEggBeetle.arl");
        assert(!soloGaia.load() && !superGaia.load() && !PhoenixRoute::selected && !DragoonRoute::selected);
    }
    ObserveBossArchive("#BossFinalDarkGaia.ar.XX");
    assert(!soloGaia.load() && !superGaia.load());
    for (auto sequence : {PhoenixRoute::sequence, DragoonRoute::sequence})
    {
        BeginStage(FindStage(sequence));
        ObserveBossArchive("#BossFinalDarkGaia.arl");
        ObserveBossArchive("WorldMap.arl");
        assert(superGaia && (PhoenixRoute::selected || DragoonRoute::selected));
        ObserveBossArchive("#WorldMap.arl");
        assert(!superGaia && !soloGaia && !PhoenixRoute::selected && !DragoonRoute::selected);
        assert(!PhoenixRoute::awaitingScene);
    }
    ObserveBossArchive("#BossFinalDarkGaia.arl");
    assert(soloGaia.load() && superGaia.load());
    BeginStage(nullptr);
    assert(!soloGaia.load() && !superGaia.load());
}
