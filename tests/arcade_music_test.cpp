#include "arcade_music.h"

#include <cassert>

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
static_assert(BankForStage(FindStage("unknown")) == CrossWorldsBank::None);
static_assert(MatchesCue(CrossWorldsBank::WindmillIsle, "bgm_stg_myk_act1.csb"));
static_assert(!MatchesCue(CrossWorldsBank::WindmillIsle, "bgm_stg_euc.csb"));
static_assert(!MatchesCue(CrossWorldsBank::RooftopRun, "bgm_stg_chn.csb"));
static_assert(!MatchesCue(CrossWorldsBank::DragonRoad, "bgm_stg_myk.csb"));
static_assert(!MatchesCue(CrossWorldsBank::None, "bgm_stg_myk_act1.csb"));

int main()
{
    ArcadeMusic::chosenBank.store(CrossWorldsBank::RooftopRun);
    assert(!ArcadeMusic::BeginStage(FindStage("GoToEUBoss")));
    assert(ArcadeMusic::chosenBank.load() == CrossWorldsBank::None);

    using namespace ArcadeMusic;
    for (const auto& stage : ArcadeNative::stages)
    {
        BeginStage(&stage);
        assert(!superGaia.load());
        assert(soloGaia.load() == (stage.sequence == "GoToDarkGaia"));
        ObserveBossArchive("#BossDarkGaia1_1Run.arl");
        assert(soloGaia.load() && !superGaia.load());
        assert(chosenBank.load() == CrossWorldsBank::None);
        ObserveBossArchive("BossFinalDarkGaia.ar.03");
        ObserveBossArchive("#BossHydra.arl");
        assert(soloGaia.load() && superGaia.load());
        ObserveBossArchive("BossEggBeetle.ar.00");
        assert(soloGaia.load() && superGaia.load());
        ObserveBossArchive("#BossEggBeetle.arl");
        assert(!soloGaia.load() && !superGaia.load());
    }
    ObserveBossArchive("#BossFinalDarkGaia.ar.XX");
    assert(!soloGaia.load() && !superGaia.load());
    ObserveBossArchive("#BossFinalDarkGaia.arl");
    assert(soloGaia.load() && superGaia.load());
    BeginStage(nullptr);
    assert(!soloGaia.load() && !superGaia.load());
}
