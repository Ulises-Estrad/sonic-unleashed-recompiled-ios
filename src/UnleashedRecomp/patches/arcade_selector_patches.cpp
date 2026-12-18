#include <api/SWA.h>
#include <cpu/guest_stack_var.h>
#include <kernel/function.h>
#include <os/logger.h>
#include <ui/options_menu.h>
#include <user/paths.h>
#include <ui/arcade_country_caption.h>
#include "arcade_selector.h"
#include "arcade_music.h"
#include "arcade_native_catalog.h"
#include <vector>
#include <algorithm>

PPC_FUNC_IMPL(__imp__sub_8258B558);
PPC_FUNC_IMPL(__imp__sub_8256E9F0);
PPC_FUNC_IMPL(__imp__sub_82570610);
PPC_FUNC_IMPL(__imp__sub_82573F88);
PPC_FUNC_IMPL(__imp__sub_8251F900);
PPC_FUNC_IMPL(__imp__sub_82589AE0);
PPC_FUNC_IMPL(__imp__sub_82589670);
PPC_FUNC_IMPL(__imp__sub_8258AA08);
PPC_FUNC_IMPL(__imp__sub_82588948);
PPC_FUNC_IMPL(__imp__sub_8256F1A8);
PPC_FUNC_IMPL(__imp__sub_82588E78);
PPC_FUNC_IMPL(__imp__sub_82577010);
PPC_FUNC_IMPL(__imp__sub_82573AB8);
PPC_FUNC_IMPL(__imp__sub_82573C08);
PPC_FUNC_IMPL(__imp__sub_8252CCD8);
PPC_FUNC_IMPL(__imp__sub_82B4E608);
PPC_FUNC_IMPL(__imp__sub_8256D338);
PPC_FUNC_IMPL(__imp__sub_82486258);
PPC_FUNC_IMPL(__imp__sub_82573798);

// CWorldMapSun owns the original word_map_sun particle effect. Normal globe
// navigation positions it through 82573958 (called at 82583678); direct stage
// selection can bypass that first update. Initialize its native daytime pose
// once, without invoking the time-change state machine or allocating an overlay.
PPC_FUNC(sub_82573798)
{
    __imp__sub_82573798(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (ctx.r3.u32)
    {
        const PPCContext saved = ctx;
        guest_stack_var<std::array<uint32_t, 4>> rotation;
        rotation.get()->fill(0); // four big-endian float zeros
        ctx.r4.u32 = g_memory.MapVirtual(rotation.get());
        sub_82573958(ctx, base);
        ctx = saved;
        LOGN("Arcade native: initialized original background sun without time input");
    }
#endif
}

// CWorldMapCamera reads the separate raw pad (83361F5C), outside the stage
// list's cached-input scope. Its +E8 flag skips only joystick rotation
// (824862BC..82486350), preserving camera transitions, flags and starfield.
PPC_FUNC(sub_82486258)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const uint32_t camera = ctx.r3.u32;
    const uint8_t saved = base[camera + 0xE8];
    base[camera + 0xE8] = 1;
    __imp__sub_82486258(ctx, base);
    base[camera + 0xE8] = saved;
#else
    __imp__sub_82486258(ctx, base);
#endif
}

namespace
{
    // RTTI-identified planet/core initializers create globe decoration.
    // Keep their data/navigation objects alive but
    // do not register their meshes in the render groups. No GPU-wide state,
    // asset deletion, or gameplay draw filtering is involved.
    thread_local unsigned backdropInitializationDepth = 0;
    struct BackdropInitialization
    {
        BackdropInitialization() { ++backdropInitializationDepth; }
        ~BackdropInitialization() { --backdropInitializationDepth; }
    };
}

PPC_FUNC(sub_82577010)
{
    const uint32_t planet = ctx.r3.u32;
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const BackdropInitialization scope;
    LOGN("Arcade native: isolated globe decoration from stage rendering");
#endif
    __imp__sub_82577010(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    // The main globe is also a CRenderable base embedded at +E4, separately
    // from the extra meshes registered in this initializer. Its enable byte
    // is checked by 82E1A4F8. RTTI identifies this exact planet subobject.
    if (PPC_LOAD_U32(planet + 0xE4) == 0x8203898C)
        base[planet + 0xE8] = 0;
#endif
}
PPC_FUNC(sub_82573AB8)
{
    // Restore the native starfield; only planet/core decoration is suppressed.
    __imp__sub_82573AB8(ctx, base);
}
PPC_FUNC(sub_82573C08)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const BackdropInitialization scope;
#endif
    __imp__sub_82573C08(ctx, base);
}
// CWorld::AddRenderable(group, shared_ptr<CRenderable>), borrowed arguments.
PPC_FUNC(sub_8252CCD8)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (backdropInitializationDepth != 0) return;
#endif
    __imp__sub_8252CCD8(ctx, base);
}

PPC_FUNC(sub_8256F1A8)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    // The retail refresh appends integer metadata without clearing it. It was
    // only expected to run once per open; country switching reuses this widget.
    PPC_STORE_U32(ctx.r3.u32 + 0xF4, PPC_LOAD_U32(ctx.r3.u32 + 0xF0));
#endif
    __imp__sub_8256F1A8(ctx, base);
}

PPC_FUNC(sub_8258AA08)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    ArcadeCountryCaption::SetVisible(false);
#endif
    __imp__sub_8258AA08(ctx, base);
}

PPC_FUNC(sub_82588948)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    ArcadeCountryCaption::SetVisible(false);
#endif
    __imp__sub_82588948(ctx, base);
}

namespace
{
    unsigned countryIndex = 0;
    bool insideWorldMap = false;
    uint32_t currentCore = 0;
    bool isolateWorldMapInput = false;
    bool insideNativeStageList = false;
    struct CachedInputSnapshot { uint32_t address; std::array<uint8_t, 0x30> bytes; };
    std::vector<CachedInputSnapshot> cachedInputs;
    SWA::SPadState nativeListPad{};

    const char* GuestString(uint8_t* base, uint32_t field)
    {
        const uint32_t address = PPC_LOAD_U32(field);
        return address ? reinterpret_cast<const char*>(base + address) : nullptr;
    }

    // Retail list vector at +0x100: 0x3C-byte rows, display string at +0,
    // launch sequence at +4. Confirmed by 82570818/40/68 and 8256DC98.
    void ApplyCatalog(PPCContext& ctx, uint8_t* base, uint32_t owner, unsigned country)
    {
        const uint32_t begin = PPC_LOAD_U32(owner + 0x104);
        const uint32_t end = PPC_LOAD_U32(owner + 0x108);
        if (!begin || end < begin || (end - begin) % 0x3C || end - begin > 256 * 0x3C)
        {
            LOGFN("Arcade native: invalid list for country {}", country);
            return;
        }
        uint32_t kept = 0;
        for (const auto& stage : ArcadeNative::stages)
        {
            if (stage.country != country)
                continue;
            if (stage.sequence == PhoenixRoute::sequence && !PhoenixRoute::available(GetGamePath()))
                continue;
            if (stage.sequence == DragoonRoute::sequence && !DragoonRoute::available(GetGamePath()))
            {
                LOGN("Arcade: Egg Dragoon route or asset pack missing.");
                continue;
            }
            uint32_t found = end;
            for (uint32_t entry = begin + kept * 0x3C; entry < end; entry += 0x3C)
            {
                const char* sequence = GuestString(base, entry + 4);
                if (sequence && stage.sequence == sequence) { found = entry; break; }
            }
            if (found == end)
            {
                LOGFN("Arcade native: missing sequence {}", stage.sequence);
                continue;
            }
            const uint32_t target = begin + kept++ * 0x3C;
            if (found != target)
            {
                std::array<uint8_t, 0x3C> temporary;
                memcpy(temporary.data(), base + target, temporary.size());
                memcpy(base + target, base + found, temporary.size());
                memcpy(base + found, temporary.data(), temporary.size());
            }
            // Bosses already have their own localized names in the retail list.
            if (!stage.labelKey)
                continue;
            const PPCContext saved = ctx;
            {
                const std::string resourceKey = *stage.labelKey
                    ? stage.labelKey : "Arcade_" + std::string(stage.sequence);
                guest_stack_var<Hedgehog::Base::CSharedString> label(resourceKey.c_str());
                ctx.r3.u32 = target;
                ctx.r4.u32 = g_memory.MapVirtual(label.get());
                sub_82DFB8F0(ctx, base);
            }
            ctx = saved;
        }
        if (kept == 0)
        {
            LOGFN("Arcade native: no catalog matches for country {}; retaining daytime list for diagnosis", country);
            return;
        }
        // Native vector erase releases rejected bosses/missions properly.
        if (begin + kept * 0x3C != end)
        {
            const PPCContext saved = ctx;
            {
                guest_stack_var<uint32_t> iterator;
                ctx.r3.u32 = g_memory.MapVirtual(iterator.get());
                ctx.r4.u32 = owner + 0x100;
                ctx.r5.u32 = begin + kept * 0x3C;
                ctx.r6.u32 = end;
                sub_8256DC98(ctx, base);
            }
            ctx = saved;
        }
        PPC_STORE_U32(owner + 0x1C, 0);
        PPC_STORE_U32(owner + 0x20, 0);
        PPC_STORE_U32(owner + 0x30, kept);
        // Open() rebuilds the backing vector but does not refresh an already
        // visible list. Clear every text box (including the selected marquee),
        // then run the native display/cache builder against the filtered rows.
        // Otherwise the old country's seven labels and launch cache survive.
        const PPCContext saved = ctx;
        for (unsigned slot = 0; slot < 8; ++slot)
        {
            const uint32_t text = PPC_LOAD_U32(owner + (slot < 7 ? 0x80 + slot * 8 : 0xB8));
            if (text) { ctx.r3.u32 = text; sub_82B51758(ctx, base); }
        }
        ctx.r3.u32 = owner;
        sub_8256F1A8(ctx, base);
        ctx = saved;
        LOGFN("Arcade native: country {} contains {} day acts", country, kept);
    }
}

PPC_FUNC(sub_82588E78)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    // The native confirmation copies the selected row's launch sequence to
    // the world-map owner at +0xA8 before entering this transition.
    const auto* sequence = GuestString(base, ctx.r3.u32 + 0xA8);
    const auto* stage = sequence ? ArcadeNative::FindStage(sequence) : nullptr;
    const bool alternate = ArcadeMusic::BeginStage(stage);
    if (stage)
        LOGFN("Arcade music: {} uses {}", stage->sequence,
              PhoenixRoute::selected ? "Dark Gaia Phoenix" : DragoonRoute::selected ? "Egg Dragoon" : alternate ? "CrossWorlds" : "original");
    ArcadeCountryCaption::SetVisible(false);
#endif
    __imp__sub_82588E78(ctx, base);
}

PPC_FUNC(sub_8256D338)
{
    const uint32_t owner = ctx.r3.u32;
    __imp__sub_8256D338(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const uint32_t begin = PPC_LOAD_U32(owner + 0x104);
    const uint32_t end = PPC_LOAD_U32(owner + 0x108);
    const uint64_t selected = uint64_t(PPC_LOAD_U32(owner + 0x1C)) + PPC_LOAD_U32(owner + 0x20);
    const uint32_t text = PPC_LOAD_U32(owner + 0xB8);
    if (!text || !begin || end < begin || selected >= (end - begin) / 0x3C) return;
    const uint32_t row = begin + uint32_t(selected) * 0x3C;
    const char* key = GuestString(base, row);
    if (!key || !std::string_view(key).starts_with("Arcade_")) return;
    const PPCContext saved = ctx;
    // 824CD6F8 consumes both string arguments. Clone into raw guest slots,
    // leaving the row's shared string and our RAII cell string owned normally.
    guest_stack_var<std::array<uint32_t, 2>> consumed;
    guest_stack_var<Hedgehog::Base::CSharedString> cell("NameTag");
    const auto strings = g_memory.MapVirtual(consumed.get());
    ctx.r3.u32 = strings; ctx.r4.u32 = row;
    sub_82DFB920(ctx, base);
    ctx.r3.u32 = strings + 4; ctx.r4.u32 = g_memory.MapVirtual(cell.get());
    sub_82DFB920(ctx, base);
    ctx.r3.u32 = text; ctx.r4.u32 = strings; ctx.r5.u32 = strings + 4;
    sub_824CD6F8(ctx, base);
    ctx = saved;
#endif
}

// Retail menu input is a second, cached ring buffer, not SWA::SPadState.
// Its five button masks precede the axes (8256D634 repeat / 82571540 tapped).
PPC_FUNC(sub_82B4E608)
{
    __imp__sub_82B4E608(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (!insideWorldMap || !ctx.r3.u32) return;
    static bool logged = false;
    if (!logged) { logged = true; LOGN("Arcade native: cached menu input isolated; Back and Pass Time disabled"); }
    const uint32_t address = ctx.r3.u32;
    auto entry = std::find_if(cachedInputs.begin(), cachedInputs.end(),
        [address](const auto& value) { return value.address == address; });
    if (entry == cachedInputs.end())
    {
        CachedInputSnapshot snapshot{address, {}};
        memcpy(snapshot.bytes.data(), base + address, snapshot.bytes.size());
        cachedInputs.push_back(snapshot);
        entry = cachedInputs.end() - 1;
    }
    memcpy(base + address, entry->bytes.data(), entry->bytes.size());
    if (isolateWorldMapInput && (!insideNativeStageList || OptionsMenu::s_isVisible))
        memset(base + address, 0, entry->bytes.size());
    else
        for (unsigned offset = 0; offset < 0x14; offset += 4)
            PPC_STORE_U32(address + offset, PPC_LOAD_U32(address + offset) & ~(isolateWorldMapInput ? 0xAu : 0x8u));
#endif
}

PPC_FUNC(sub_8251F900)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (const auto* sequence = GuestString(base, ctx.r3.u32); sequence && ArcadeNative::FindStage(sequence))
    {
        ctx.r3.u64 = 1;
        return;
    }
#endif
    __imp__sub_8251F900(ctx, base);
}

PPC_FUNC(sub_82570610)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    ctx.r5.u32 = 1; // Native CWorldMapMission::Open(country, daytime).
#endif
    __imp__sub_82570610(ctx, base);
}

PPC_FUNC(sub_8256E9F0)
{
    const uint32_t owner = ctx.r3.u32;
    const unsigned country = ctx.r4.u32;
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    ctx.r5.u32 = 1;
#endif
    __imp__sub_8256E9F0(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (country < 9) ApplyCatalog(ctx, base, owner, country);
    if (country < 9) ArcadeCountryCaption::country.store(country);
#endif
}

PPC_FUNC(sub_82573F88)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    if (insideWorldMap && ctx.r3.u32 == currentCore)
    {
        ctx.r3.u64 = ArcadeNative::countryOrder[countryIndex];
        return;
    }
#endif
    __imp__sub_82573F88(ctx, base);
}

void ArcadeWorldMapUpdate(PPCContext& ctx, uint8_t* base)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const uint32_t owner = ctx.r3.u32;
    auto* input = SWA::CInputState::GetInstance();
    auto* pad = input ? &const_cast<SWA::SPadState&>(input->GetPadState()) : nullptr;
    const SWA::SPadState savedPad = pad ? *pad : SWA::SPadState{};
    // Square is never a time-change command in the arcade world map, even
    // during entry/exit transitions. Restore the original pad after this frame
    // so this does not disable Square's normal gameplay actions.
    if (pad)
    {
        pad->TappedState = uint32_t(pad->TappedState) & ~uint32_t(SWA::eKeyState_X);
        pad->DownState = uint32_t(pad->DownState) & ~uint32_t(SWA::eKeyState_X);
        pad->ReleasedState = uint32_t(pad->ReleasedState) & ~uint32_t(SWA::eKeyState_X);
        pad->UpState = uint32_t(pad->UpState) | uint32_t(SWA::eKeyState_X);
    }
    const uint32_t state = PPC_LOAD_U32(owner + 0x94);
    const uint32_t mission = PPC_LOAD_U32(owner + 0x80);
    if (const auto cursor = PPC_LOAD_U32(owner + 0x60))
    {
        PPC_STORE_U32(cursor + 0x34, 0);
        PPC_STORE_U32(cursor + 0x38, 0);
        base[cursor + 0x3C] = 0;
    }
    if (state == 3 && mission && pad)
    {
        {
            const bool previous = pad->IsTapped(SWA::eKeyState_LeftBumper);
            const bool next = pad->IsTapped(SWA::eKeyState_RightBumper);
            if (previous || next)
            {
                countryIndex = (countryIndex + (previous ? 8 : 1)) % 9;
                const unsigned country = ArcadeNative::countryOrder[countryIndex];
                PPC_STORE_U32(owner + 0xBC, country);
                PPC_STORE_U32(owner + 0xA4, country);
                const PPCContext saved = ctx;
                ctx.r3.u32 = mission;
                ctx.r4.u32 = country;
                ctx.r5.u32 = 1;
                sub_82570610(ctx, base);
                ctx = saved;
                *pad = {};
            }
            pad->TappedState = uint32_t(pad->TappedState) & ~uint32_t(SWA::eKeyState_B);
            pad->DownState = uint32_t(pad->DownState) & ~uint32_t(SWA::eKeyState_B);
            pad->ReleasedState = uint32_t(pad->ReleasedState) & ~uint32_t(SWA::eKeyState_B);
            pad->UpState = uint32_t(pad->UpState) | uint32_t(SWA::eKeyState_B);
        }
    }
    // Only the native stage-list state may consume navigation. The rest of the
    // world-map frame continues animating but cannot rotate/pick the globe.
    nativeListPad = pad ? *pad : SWA::SPadState{};
    isolateWorldMapInput = state <= 3;
    if (pad && isolateWorldMapInput) *pad = {};
    insideWorldMap = true;
    __imp__sub_8258B558(ctx, base);
    for (const auto& entry : cachedInputs)
        memcpy(base + entry.address, entry.bytes.data(), entry.bytes.size());
    cachedInputs.clear();
    insideWorldMap = false;
    isolateWorldMapInput = false;
    if (pad) *pad = savedPad;

    // Wait for the retail resources before using its own Select Stage transition.
    const PPCContext saved = ctx;
    ctx.r3.u32 = owner;
    sub_8315CF68(ctx, base);
    const uint32_t context = ctx.r3.u32;
    currentCore = context ? PPC_LOAD_U32(context + 0x178) : 0;
    if (currentCore && PPC_LOAD_U32(owner + 0x60) && PPC_LOAD_U32(owner + 0x68) &&
        PPC_LOAD_U32(owner + 0x80) && PPC_LOAD_U32(owner + 0x94) == 1)
    {
        const unsigned country = ArcadeNative::countryOrder[countryIndex];
        PPC_STORE_U32(owner + 0xBC, country);
        PPC_STORE_U32(owner + 0xA4, country);
        ctx.r3.u32 = owner;
        ctx.r4.u32 = 0;
        sub_82588A08(ctx, base);
        ctx.r3.u32 = owner;
        ctx.r4.u32 = 3;
        sub_82589670(ctx, base);
        LOGFN("Arcade native: opened country {} directly", country);
    }
    ctx = saved;
#else
    __imp__sub_8258B558(ctx, base);
#endif
}

PPC_FUNC(sub_82589AE0)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    auto* input = SWA::CInputState::GetInstance();
    auto* pad = input ? &const_cast<SWA::SPadState&>(input->GetPadState()) : nullptr;
    const auto saved = pad ? *pad : SWA::SPadState{};
    if (pad && isolateWorldMapInput) *pad = nativeListPad;
    insideNativeStageList = true;
    __imp__sub_82589AE0(ctx, base);
    insideNativeStageList = false;
    if (pad) *pad = saved;
#else
    __imp__sub_82589AE0(ctx, base);
#endif
}

// Redirect the native transition before a globe-selection frame is interactive.
PPC_FUNC(sub_82589670)
{
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    const uint32_t owner = ctx.r3.u32;
    if (ctx.r4.u32 == 1 && PPC_LOAD_U32(owner + 0x94) != 3 && PPC_LOAD_U32(owner + 0x60) &&
        PPC_LOAD_U32(owner + 0x68) && PPC_LOAD_U32(owner + 0x80))
    {
        const unsigned country = ArcadeNative::countryOrder[countryIndex];
        PPC_STORE_U32(owner + 0xBC, country);
        PPC_STORE_U32(owner + 0xA4, country);
        ctx.r4.u32 = 3;
    }
#endif
    __imp__sub_82589670(ctx, base);
#if defined(UNLEASHED_RECOMP_DAY_STAGE_ARCADE)
    ArcadeCountryCaption::SetVisible(PPC_LOAD_U32(owner + 0x94) == 3);
#endif
}
