#pragma once

#include "arcade_native_catalog.h"
#include <atomic>
#include <filesystem>
#include <random>
#include <string_view>

namespace ArcadeMusic
{
enum class CrossWorldsBank { None, WindmillIsle, RooftopRun, DragonRoad };
inline std::atomic_bool soloGaia{false};
inline std::atomic_bool superGaia{false};
inline std::atomic<CrossWorldsBank> chosenBank{CrossWorldsBank::None};

// A replay, practice shortcut or stage transition can bypass the original
// map confirmation. Re-establish the route as soon as the stage archive
// opens, before either the shared boss models or the voice banks are read.
inline void ObserveBossArchive(std::string_view name)
{
    const bool stage = name.starts_with('#');
    if (stage) name.remove_prefix(1);
    const auto dot = name.find('.');
    if (dot == name.npos) return;
    const auto ext = name.substr(dot);
    if (ext != ".arl" && !(ext.size()==6 && ext.starts_with(".ar.") &&
        ext[4]>='0' && ext[4]<='9' && ext[5]>='0' && ext[5]<='9')) return;
    name = name.substr(0,dot);
    const bool shield = name == "BossFinalDarkGaia";
    const bool run = name == "BossDarkGaia1_1Run" || name == "BossDarkGaia1_2Run" ||
                     name == "BossDarkGaia1_3Run" || name == "BossDarkGaia1_1Air";
    if (shield || run || name=="Cmn_BossDarkGaia" || name=="BossDarkGaiaMoray")
    {
        chosenBank.store(CrossWorldsBank::None, std::memory_order_relaxed);
        if (shield || run) superGaia.store(shield,std::memory_order_relaxed);
        soloGaia.store(true, std::memory_order_release);
    }
    // BossHydra is also loaded for the shield heads. Only a different
    // stage's own placement archive can override the active route.
    else if (stage && (name=="BossEggBeetle" || name=="BossEggLancer" || name=="BossEggRayBird"))
    {
        superGaia.store(false,std::memory_order_relaxed);
        soloGaia.store(false,std::memory_order_release);
    }
}

inline constexpr CrossWorldsBank BankForStage(const ArcadeNative::Stage* stage)
{
    if (!stage || !stage->allowAlternateMusic)
        return CrossWorldsBank::None;

    switch (stage->country)
    {
        case 0: return CrossWorldsBank::WindmillIsle;
        case 1: return CrossWorldsBank::RooftopRun;
        case 2: return CrossWorldsBank::DragonRoad;
        default: return CrossWorldsBank::None;
    }
}

inline bool BeginStage(const ArcadeNative::Stage* stage)
{
    superGaia.store(false, std::memory_order_relaxed);
    soloGaia.store(stage && stage->sequence == "GoToDarkGaia", std::memory_order_relaxed);
    auto bank = BankForStage(stage);
    if (bank != CrossWorldsBank::None)
    {
        static thread_local std::mt19937 random{std::random_device{}()};
        if (!std::bernoulli_distribution{}(random))
            bank = CrossWorldsBank::None;
    }
    chosenBank.store(bank, std::memory_order_relaxed);
    return bank != CrossWorldsBank::None;
}

inline constexpr bool MatchesCue(CrossWorldsBank bank, std::string_view cue)
{
    switch (bank)
    {
        case CrossWorldsBank::WindmillIsle: return cue == "bgm_stg_myk.csb" || cue == "bgm_stg_myk_act1.csb";
        case CrossWorldsBank::RooftopRun: return cue == "bgm_stg_euc.csb";
        case CrossWorldsBank::DragonRoad: return cue == "bgm_stg_chn.csb";
        default: return false;
    }
}

inline std::filesystem::path AlternateBank(
    const std::filesystem::path& original, const auto& gameData)
{
    const auto bank = chosenBank.load(std::memory_order_relaxed);
    if (bank == CrossWorldsBank::None || original.parent_path().filename() != "Sound")
        return original;

    const auto cue = original.filename();
    if (!MatchesCue(bank, cue.string()))
        return original;

    const auto alternate = gameData() / "ArcadeMusic" / cue;
    std::error_code error;
    return std::filesystem::is_regular_file(alternate, error) ? alternate : original;
}
}
