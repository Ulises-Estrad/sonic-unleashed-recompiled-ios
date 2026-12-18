#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace PhoenixRoute
{
inline constexpr char resultBank[] = "bgm_sys_result";

// Only the courtyard is visible on this route. These emitters belong to
// the shield arena that supplies the player, clock and Results director.
inline constexpr bool hiddenArenaEffect(std::string_view name)
{
    return name.starts_with("boss_dg1_map_") || name == "boss_dg2_barrier_open" ||
           name == "boss_dg2_barrier_close";
}

// The sound manager owns two vectors of guest shared_ptrs. The package
// and its cue sheet must both still be registered on this stage. A retry
// may rebuild either vector, so never retain a pointer across frames.
inline bool hasResultBank(std::uint32_t manager, const auto &read, const auto &matches)
{
    auto contains = [&](std::uint32_t table, std::uint32_t nameOffset) {
        if (!table)
            return false;
        auto first = read(table + 16), last = read(table + 20);
        if (!first || last < first || (last - first) % 8 != 0)
            return false;
        for (auto slot = first; slot != last; slot += 8)
            if (auto entry = read(slot); entry && matches(read(entry + nameOffset)))
                return true;
        return false;
    };
    return contains(manager, 4) && contains(read(manager + 4), 16);
}

// The native Results row shows hundredths, truncating the fraction.
// Each listed last hundredth belongs to the faster rank. Keep the cut
// at the next displayed step (e.g. 1:30.01 is A).
inline constexpr std::uint32_t timeRank(float seconds)
{
    constexpr float nextGrade[] = {90.01f, 105.01f, 125.01f, 150.01f, 180.01f};
    std::uint32_t grade = 0;
    for (float limit : nextGrade)
    {
        if (seconds < limit)
            break;
        ++grade;
    }
    return grade;
}
inline constexpr std::string_view sequence = "GoToChinaBoss";
// Suppress the host perspective while the first Phoenix frame is loading.
// Selection persists through Results, but this flag ends with the handoff.
inline std::atomic_bool awaitingScene{false};
// The native time_count scene is submitted by the game thread. The video
// thread draws both gauges later in the same frame.
enum class Hud { Intro, AwaitTimer, Visible };
inline std::atomic<Hud> hud{Hud::Intro};
inline std::atomic_bool selected{false}, catalogReady{false}, sequenceReady{false};

// SceneEffect belongs to the guest's post-processing pipeline. Cache the
// compact Chun-Nan settings at catalog validation, before the loader thread
// opens the Super Sonic host archive.
inline std::mutex profileLock;
inline std::string sceneProfile;

// Only edit the resident XML. Keep the slot size, archive offsets and original data on disk.
inline bool replace(char *address, size_t size, std::string_view value)
{
    if (value.size() > size)
        return false;
    std::memcpy(address, value.data(), value.size());
    std::memset(address + value.size(), ' ', size - value.size());
    return true;
}
inline void prepare(std::string_view filename, char *bytes, size_t size)
{
    const std::string_view xml(bytes, size);
    if (filename == "SceneEffect.prm.xml" && selected &&
        xml.find("<ms_FocusNearFarRange.z>2100</ms_FocusNearFarRange.z>") != xml.npos &&
        xml.find("<ms_BloomScale>0.8</ms_BloomScale>") != xml.npos &&
        xml.find("<ms_FarNearScale.x>8000</ms_FarNearScale.x>") != xml.npos)
    {
        std::lock_guard lock(profileLock);
        if (!sceneProfile.empty())
            replace(bytes, size, sceneProfile);
        return;
    }
    if (filename == "StageList.xml")
    {
        auto china = xml.find("<China>");
        if (china == xml.npos)
            return;
        auto end = xml.find("</China>", china);
        auto day = xml.find("<day>", china), stop = xml.find("</day>", china);
        auto first = xml.find("</day1>", china);
        if (day >= first || first >= stop || stop >= end || end == xml.npos)
            return;
        auto original = xml.substr(day, stop - day);
        if (original.find("GoToChinaAction") == xml.npos || original.find("GoToChinaBoss") != xml.npos)
            return;
        if (xml.substr(stop, end - stop).find("<GroupId>M_China_B1</GroupId>") == xml.npos)
            return;
        // The Arcade list always asks for daytime. Retain all acts, time trials and DLC
        // identifiers, and add a sibling dayBoss with the original localized Phoenix key.
        constexpr std::string_view row =
            "<dayBoss><main><SeqId>GoToChinaBoss</SeqId><GroupId>M_China_B1</GroupId>"
            "<PicIndex>8</PicIndex><ClearFlag>bFlag_StgClear_China_B1</ClearFlag>"
            "<AreaNo>8</AreaNo><MissionNo>0</MissionNo><MaxSunMedalNum>0</MaxSunMedalNum>"
            "<MaxMoonMedalNum>0</MaxMoonMedalNum></main></dayBoss>";
        std::string compact;
        for (size_t i = 0; i < original.size();)
        {
            char c = original[i++];
            compact += c;
            if (c != '>')
                continue;
            if (day + i == first + 7)
                compact += row;
            auto next = original.find_first_not_of(" \r\n\t", i);
            if (next != original.npos && original[next] == '<')
                i = next;
        }
        if (compact.find(row) != compact.npos && replace(bytes + day, original.size(), compact))
            catalogReady = true;
    }
    if (filename == "GoToChinaBoss.seq.xml" && xml.find("SR_Usual_ChinaNightBoss") != xml.npos)
    {
        // The existing Super Sonic document supplies the timer, pause, retry and native
        // results dispatch. No night stage, Werehog scripts or story clear/autosave.
        constexpr std::string_view route =
            "<?xml version=\"1.0\" encoding=\"utf-8\"?><MicroSequence>"
            "<SequenceUnit><type>MicroSequence</type><param><FileName>SR_EnterDarkGaia2nd</FileName></"
            "param></SequenceUnit>"
            "<SequenceUnit><type>RegisterClearFlag</type><param><FlagName /></param></SequenceUnit>"
            "<SequenceUnit><type>WaitStageEnd</type><param><WhenTerminate>GoToWorldMap</WhenTerminate>"
            "<WhenAbort>GoToWorldMap</WhenAbort></param></SequenceUnit>"
            "<SequenceUnit><type>MicroSequence</type><param><FileName>GoToWorldMap</FileName></param></"
            "SequenceUnit>"
            "</MicroSequence>";
        if (replace(bytes, size, route))
            sequenceReady = true;
    }
}
inline bool available(const std::filesystem::path &root)
{
    if (!catalogReady || !sequenceReady)
        return false;
    std::ifstream file(root / "SoloGaia" / "Phoenix.bin", std::ios::binary);
    char magic[4]{};
    uint32_t size = 0;
    if (!file.read(magic, 4) || std::memcmp(magic, "PHX8", 4) != 0 ||
        !file.read(reinterpret_cast<char *>(&size), 4) || size == 0 || size > 11347)
        return false;
    std::string profile(size, 0);
    if (!file.read(profile.data(), size) || profile.find("<SceneEffect.prm.xml>") == profile.npos ||
        !profile.ends_with("</SceneEffect.prm.xml>"))
        return false;
    std::lock_guard lock(profileLock);
    sceneProfile = std::move(profile);
    return true;
}
} // namespace PhoenixRoute
