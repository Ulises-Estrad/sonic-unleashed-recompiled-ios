#pragma once
#include <array>
#include <string_view>

namespace ArcadeNative
{
struct Stage
{
    unsigned country;
    unsigned order;
    std::string_view sequence;
    const char* label;
    const char* labelKey = "";
    bool allowAlternateMusic = true;
};
inline constexpr std::array<Stage, 55> stages{{
    {0, 0, "GoToMykonosTutorial", "Act 1", "", false},
    {0, 1, "GoToMykonosAction", "Act 2"},
    {0, 2, "PlayMykonosActionSub01", "Act 3"},
    {0, 3, "PlayMykonosActionSub02", "Act 4"},
    {0, 4, "GoToMykonosActionAct5", "Act 5", "Arcade_PlayAfricaActionSub04"},
    {0, 5, "PlayMykonosActionSub04", "Act 1 (Hard)"},
    {0, 6, "PlayMykonosActionSub05", "Act 2 (Hard)"},
    {3, 0, "GoToAfricaAction", "Act 1"},
    {3, 1, "PlayAfricaActionSub01", "Act 2"},
    {3, 2, "PlayAfricaActionSub03", "Act 3"},
    {3, 3, "PlayAfricaActionSub02", "Act 4"},
    {3, 4, "PlayAfricaActionSub04", "Act 5"},
    {3, 5, "PlayAfricaActionSub05", "Act 1 (Hard)"},
    {3, 6, "PlayAfricaActionSub06", "Act 3 (Hard)"},
    {3, 7, "GoToAfricaBoss", "Egg Beetle", nullptr, false},
    {1, 0, "GoToEUAction", "Act 1"},
    {1, 1, "PlayEUActionSub01", "Act 2"},
    {1, 2, "PlayEUActionSub02", "Act 3"},
    {1, 3, "PlayEUActionSub03", "Act 4"},
    {1, 4, "PlayEUActionSub04", "Act 5"},
    {1, 5, "PlayEUActionSub05", "Act 1 (Hard)"},
    {1, 6, "PlayEUActionSub06", "Act 2 (Hard)"},
    {1, 7, "GoToEUBoss", "Egg Devil Ray", nullptr, false},
    {2, 0, "GoToChinaAction", "Act 1"},
    {2, 1, "PlayChinaActionSub03", "Act 2"},
    {2, 2, "PlayChinaActionSub04", "Act 3"},
    {2, 3, "PlayChinaActionSub01", "Act 4"},
    {2, 4, "PlayChinaActionSub02", "Act 5"},
    {2, 5, "PlayChinaActionSub05", "Act 1 (Hard)"},
    {2, 6, "PlayChinaActionSub06", "Act 2 (Hard)"},
    {2, 7, "GoToChinaBoss", "Dark Gaia Phoenix", nullptr, false},
    {6, 0, "GoToBeachAction", "Act 1"},
    {6, 1, "PlayBeachActionSub02", "Act 2"},
    {6, 2, "PlayBeachActionSub04", "Act 3"},
    {6, 3, "PlayBeachActionSub01", "Act 4"},
    {6, 4, "PlayBeachActionSub03", "Act 5"},
    {6, 5, "PlayBeachActionSub05", "Act 1 (Hard)"},
    {6, 6, "GoToBeachBoss", "Egg Lancer", nullptr, false},
    {4, 0, "GoToSnowAction", "Act 1"},
    {4, 1, "PlaySnowActionSub01", "Act 2"},
    {4, 2, "PlaySnowActionSub02", "Act 3"},
    {4, 3, "PlaySnowActionSub03", "Act 4"},
    {4, 4, "PlaySnowActionSub04", "Act 1 (Hard)"},
    {4, 5, "PlaySnowActionSub05", "Act 2 (Hard)"},
    {5, 0, "GoToPetraAction", "Act 1"},
    {5, 1, "PlayPetraActionSub03", "Act 2"},
    {5, 2, "PlayPetraActionSub02", "Act 3"},
    {5, 3, "PlayPetraActionSub04", "Act 1 (Hard)"},
    {7, 0, "GoToNYAction", "Act 1"},
    {7, 1, "PlayNYActionSub01", "Act 2"},
    {7, 2, "PlayNYActionSub02", "Act 3"},
    {7, 3, "PlayNYActionSub03", "Act 1 (Hard)"},
    {8, 0, "GoToEggManLandAction", "Act 1"},
    {8, 1, "GoToDarkGaia", "Dark Gaia", nullptr, false},
    {8, 2, "GoToEggManLandBoss", "Egg Dragoon", nullptr, false},
}};

inline constexpr const Stage* FindStage(std::string_view sequence)
{
    for (const auto& stage : stages)
        if (stage.sequence == sequence)
            return &stage;
    return nullptr;
}

inline constexpr std::array<unsigned, 9> countryOrder{0, 3, 1, 2, 6, 4, 5, 7, 8};
inline constexpr std::array<const char*, 9> countryNames{"Apotos", "Spagonia", "Chun-Nan", "Mazuri", "Holoska", "Shamar", "Adabat", "Empire City", "Eggmanland"};
}

