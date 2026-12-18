#pragma once

#include "arcade_native_catalog.h"
#include "phoenix_route.h"
#include <algorithm>
#include <array>
#include "dragoon_route.h"
#include <atomic>
#include <cstring>
#include <filesystem>
#include <istream>
#include <random>
#include <string_view>

namespace ArcadeMusic
{
// The shield director keeps its music playing for a short time after
// handing off to Results. Keep its cue and loop timing intact while the
// courtyard supplies its own music. Never alter the installed sound bank.
class PhoenixBackingTrack
{
    struct Span { std::streamoff begin = 0, end = 0; };
    std::array<Span, 4> silence{};

public:
    bool inspect(std::istream &bank)
    {
        // Read only the directory and the two short header regions. Require
        // both stereo ADX streams before changing a single returned sample.
        constexpr unsigned char header[] = {0x80,0,0,36,3,18,4,2,0,0,0xbb,0x80};
        unsigned char bytes[4096];
        auto start = bank.tellg();
        bank.seekg(0, std::ios::end);
        auto length = std::streamoff(bank.tellg());
        std::streamoff offset = 0;
        int found = 0;
        for (; found < 2; ++found)
        {
            bank.seekg(offset);
            bank.read(reinterpret_cast<char *>(bytes), sizeof(bytes));
            const auto size = bank.gcount();
            bank.clear();
            if (!found && (size < 4 || std::memcmp(bytes, "@UTF", 4)))
                break;
            std::streamoff i = 0;
            while (i + 40 <= size && (std::memcmp(bytes + i, header, sizeof(header)) ||
                                       std::memcmp(bytes + i + 34, "(c)CRI", 6)))
                ++i;
            if (i + 40 > size)
                break;
            std::streamoff samples = 0;
            for (int j = 12; j < 16; ++j)
                samples = samples * 256 + bytes[i + j];
            const auto p = offset + i;
            offset = p + 40 + ((samples + 31) / 32) * 36;
            if (!samples || offset > length)
                break;
            silence[2 * found] = {p + 24, p + 32}; // ADX predictor histories
            silence[2 * found + 1] = {p + 40, offset};
        }
        bank.clear();
        bank.seekg(start);
        return found == 2 && bank.good();
    }

    void mute(char *buffer, std::streamoff position, std::streamsize size) const
    {
        for (const auto &span : silence)
        {
            auto first = std::max(position, span.begin);
            auto end = std::min(position + size, span.end);
            if (first < end)
                std::memset(buffer + (first - position), 0, size_t(end - first));
        }
    }
};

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
    // The outgoing document stays visible during the first part of the
    // arrow wipe. Its replacement opens the map placement archive under
    // the closed PDA, before the map's first perspective pass.
    if (stage && name == "WorldMap")
    {
        PhoenixRoute::selected = PhoenixRoute::awaitingScene = false;
        DragoonRoute::selected = false;
        superGaia = soloGaia = false;
        chosenBank = CrossWorldsBank::None;
        return;
    }
    if (run)
    {
        PhoenixRoute::selected = PhoenixRoute::awaitingScene = false;
        DragoonRoute::selected = false;
    }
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
        PhoenixRoute::selected = PhoenixRoute::awaitingScene = false;
        DragoonRoute::selected = false;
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
    PhoenixRoute::selected = stage && stage->sequence == PhoenixRoute::sequence;
    PhoenixRoute::awaitingScene = PhoenixRoute::selected.load();
    DragoonRoute::selected = stage && stage->sequence == DragoonRoute::sequence;
    soloGaia.store(PhoenixRoute::selected || DragoonRoute::selected ||
                   (stage && stage->sequence == "GoToDarkGaia"), std::memory_order_relaxed);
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
    if ((PhoenixRoute::selected || DragoonRoute::selected) &&
        original.filename() == "mat_loadinfo_bg_lb.dds" && original.parent_path().filename() == "Loading")
    {
        const auto preview = gameData() / "SoloGaia" /
            (PhoenixRoute::selected ? "PhoenixLoading.dds" : "DragoonLoading.dds");
        std::error_code ec;
        if (std::filesystem::is_regular_file(preview, ec))
            return preview;
    }
    const auto bank = chosenBank.load(std::memory_order_relaxed);
    if (DragoonRoute::selected && original.filename() == "bgm_boss_last2.csb" &&
        original.parent_path().filename() == "Sound")
        return gameData() / "SoloGaia/Dragoon" / original.filename();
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
