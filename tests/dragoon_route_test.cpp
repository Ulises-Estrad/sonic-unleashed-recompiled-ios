#include "arcade_music.h"
#include <cassert>
#include <string>

int main()
{
    using namespace DragoonRoute;
    using namespace ArcadeMusic;
    using namespace std::string_literals;
    selected=true;
    assert(resultPoints(1729)==1729);
    for (int i=1;i<=6;++i)
    {
        bool skip=i>=2 && i<=5;
        for (auto prefix:{"ui_result/main/result_num_", "ui_result_ex/main/number/result_num_1/position_"})
        {
            auto key=prefix+std::to_string(i);
            assert(unusedResultRow(key)==skip);
            assert(unusedResultRow(key+"/num_bg/position_2/center_1/h_light")==skip);
            assert(unusedResultRow(key+"/tag/txt")==skip);
            assert(!unusedResultRow(key+"0"));
        }
    }
    assert(!unusedResultRow("ui_result/rank/result_rank_A"));
    const int limits[]={90,105,125,150,180};
    static_assert(DragoonRoute::score(83*60)==100777);
    static_assert(DragoonRoute::score(90*60)==100000);
    static_assert(DragoonRoute::score(90*60+1)<100000);
    unsigned threshold=100000;
    for (int seconds:limits)
    {
        clearTicks=seconds*60;
        assert(resultPoints(0)==threshold);
        assert(DragoonRoute::score(clearTicks-1)>=threshold);
        assert(DragoonRoute::score(clearTicks+1)<threshold);
        threshold-=10000;
    }
    for (int t=1;t<360*60;++t) assert(DragoonRoute::score(t)<=DragoonRoute::score(t-1));
    assert(DragoonRoute::score(360*60)==0);
    selected=false;
    assert(resultPoints(1729)==1729);
    clearTicks=-1;
    auto apply=[](const char *name,std::string &xml) { prepare(name,xml.data(),xml.size()); };
    // The aerial fight shares the Titan player's post-processing.
    selected=true;
    const std::string titan="<SceneEffect.prm.xml><ms_FocusNearFarRange.z>2100</ms_FocusNearFarRange.z>"
                            "<ms_BloomScale>0.8</ms_BloomScale><ms_FarNearScale.x>8000</ms_FarNearScale.x>"
                            "</SceneEffect.prm.xml>";
    auto profile=titan;
    apply("SceneEffect.prm.xml",profile);
    assert(profile==titan);
    selected=false;
    std::string other="<boss_darkgaia><main><EnableFlag flag=\"keep\" /></main></boss_darkgaia>";
    std::string row="<boss_eggmanland><main><SeqId>GoToEggManLandBoss</SeqId>"
                    "<EnableFlag flag=\"bFlag_Event_M8_16\" /></main>";
    const std::string tail="<Hard><EnableFlag flag=\"keep\" /></Hard></boss_eggmanland>";
    auto list=other+row+tail;
    apply("StageList.xml",list);
    assert(list.starts_with(other) && list.ends_with(tail));
    assert(list.size()==other.size()+row.size()+tail.size());
    assert(list.find("bFlag_Event_M8_16")==list.npos);
    std::string name="SR_EnterEggManLandBoss"s;
    apply("SR_Usual_EggManLandBoss.seq.xml",name);
    assert(!routeLoaded && name=="SR_EnterEggManLandBoss");
    name.resize(900,' ');
    apply("GoToDarkGaia.seq.xml",name);
    assert(!routeLoaded && name.starts_with("SR_EnterEggManLandBoss"));
    apply("SR_Usual_EggManLandBoss.seq.xml",name);
    assert(routeLoaded && name.size()==900 && !available("no-such-stage"));
    assert(name.find("SR_EnterDarkGaia2nd")!=name.npos);
    assert(name.find("AutoSave")==name.npos && name.find("bFlag_StgClear")==name.npos);
    assert(name.find("<WhenAbort>GoToWorldMap</WhenAbort>")!=name.npos);
    assert(name.find("<WhenTerminate>GoToWorldMap</WhenTerminate>")!=name.npos);
    const auto first=name;
    apply("SR_Usual_EggManLandBoss.seq.xml",name);
    assert(name==first);
    const auto original=std::filesystem::path("game/Sound/bgm_boss_last2.csb");
    const auto data=[] {return std::filesystem::path("GameData");};
    assert(!BeginStage(ArcadeNative::FindStage(sequence)));
    const auto theme=data()/"SoloGaia/Dragoon/bgm_boss_last2.csb";
    assert(AlternateBank(original,data)==theme);
    ObserveBossArchive("#BossFinalDarkGaia.arl");
    ObserveBossArchive("#BossFinalDarkGaia.ar.00");
    ObserveBossArchive("Cmn_BossDarkGaia.ar.00");
    ObserveBossArchive("#BossHydra.arl");
    assert(selected && soloGaia && superGaia);
    assert(AlternateBank(original,data)==theme);
    const auto unrelated=std::filesystem::path("game/Other")/original.filename();
    assert(AlternateBank(unrelated,data)==unrelated);
    assert(AlternateBank("game/Sound/bgm_stg_chn.csb",data)=="game/Sound/bgm_stg_chn.csb");
    BeginStage(ArcadeNative::FindStage("GoToDarkGaia"));
    ObserveBossArchive("#BossFinalDarkGaia.arl");
    assert(!selected && AlternateBank(original,data)==original);
    BeginStage(ArcadeNative::FindStage(sequence));
    assert(AlternateBank(original,data)==theme);
    ObserveBossArchive("#BossDarkGaia1_1Run.arl");
    assert(!selected && AlternateBank(original,data)==original);
}
