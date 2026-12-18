#include <kernel/xam.h>
#include <cpu/guest_stack_var.h>
#include <patches/phoenix_route.h>
#include <patches/dragoon_route.h>
#include <patches/arcade_music.h>
#include "gpu/titan_flight.h"
#include <os/logger.h>
#include <array>
#include <atomic>
// The guest director requests entry and consumes the result on its own update thread.
enum class TitanPhase : unsigned
{
    Idle,
    Pending,
    Fighting,
    Cleared,
    Ranked
};
static std::atomic<TitanPhase> titanPhase{TitanPhase::Idle};
static std::atomic<unsigned> titanDirector{0};
static std::atomic<bool> titanResults{false};
extern bool TitanFinishing();
static std::atomic<float> titanFinishTime{-1.f};
bool TitanOnResults()
{
    return titanResults.load();
}

// The guest dispatches particle births synchronously inside the effect
// update. Keep the update itself, including its lifetime and cleanup, and
// let existing particles expire. No changes to shared particle archives.
static thread_local bool skipArenaBirths = false;
PPC_FUNC_IMPL(__imp__sub_82E8A838);
PPC_FUNC(sub_82E8A838)
{
    const bool previous = skipArenaBirths;
    // CEffect stores its shared name at +0x60.
    const auto name = PhoenixRoute::selected ? PPC_LOAD_U32(ctx.r3.u32 + 0x60) : 0u;
    skipArenaBirths = name && PhoenixRoute::hiddenArenaEffect(reinterpret_cast<const char *>(base + name));
    __imp__sub_82E8A838(ctx, base);
    skipArenaBirths = previous;
}

PPC_FUNC_IMPL(__imp__sub_82E92108);
PPC_FUNC(sub_82E92108)
{
    if (!skipArenaBirths)
        __imp__sub_82E92108(ctx, base);
}

// Loading a bank polls the CRI worker until the package and cue sheet are
// ready. Register the results music for both bosses alongside the clear jingle
// during stage loading. The original director still owns playback and teardown.
PPC_FUNC_IMPL(__imp__sub_82E5B7C8);
PPC_FUNC(sub_82E5B7C8)
{
    if ((PhoenixRoute::selected || DragoonRoute::selected) && ctx.r5.u32 && !ctx.r6.u32)
    {
        const auto name = reinterpret_cast<const char *>(base + ctx.r5.u32);
        const bool preload = std::strcmp(name, "bgm_jingle_bossclear") == 0;
        const bool results = TitanOnResults() && std::strcmp(name, PhoenixRoute::resultBank) == 0;
        if (preload || results)
        {
            const auto owner = ctx.r3.u32, device = ctx.r4.u32;
            auto read = [&](uint32_t p) { return PPC_LOAD_U32(p); };
            auto matches = [&](uint32_t p) {
                return p && std::strcmp(reinterpret_cast<const char *>(base + p), PhoenixRoute::resultBank) == 0;
            };
            if (preload)
                __imp__sub_82E5B7C8(ctx, base);
            if (PhoenixRoute::hasResultBank(read(owner), read, matches))
                return;
            if (preload)
            {
                guest_stack_var<std::array<char, 16>> bank;
                static_assert(sizeof(PhoenixRoute::resultBank) <= sizeof(*bank));
                std::memcpy(bank->data(), PhoenixRoute::resultBank, sizeof(PhoenixRoute::resultBank));
                GuestToHostFunction<void>(__imp__sub_82E5B7C8, owner, device, bank->data(), 0u);
                return;
            }
        }
    }
    __imp__sub_82E5B7C8(ctx, base);
}

extern "C" void SoloTitanBegin(unsigned owner)
{
    titanFinishTime = -1.f;
    DragoonRoute::clearTicks = -1;
    titanResults = false;
    titanDirector = owner;
    titanPhase = TitanPhase::Pending;
}
extern "C" int SoloTitanState(unsigned owner)
{
    if (titanDirector != owner)
        return 0;
    auto state = titanPhase.load();
    if (state == TitanPhase::Cleared)
    {
        titanResults = true;
        titanPhase = TitanPhase::Ranked;
        return 2;
    }
    return state == TitanPhase::Idle ? 0 : 1;
}
static unsigned TitanInput(float *x, float *y, float *yaw, float *pitch)
{
    XAMINPUT_STATE input{};
    XamInputGetState(0, 0x5449544e, &input);
    auto &g = input.Gamepad;
    ByteSwapInplace(g.wButtons);
    ByteSwapInplace(g.sThumbLX);
    ByteSwapInplace(g.sThumbLY);
    *x = g.sThumbLX / 32768.f;
    *y = g.sThumbLY / 32768.f;
    ByteSwapInplace(g.sThumbRX);
    ByteSwapInplace(g.sThumbRY);
    // The native input path has already resolved keyboard bindings, focus and
    // gamepad restrictions. Invert only the manual view, never stick movement.
    *yaw = g.sThumbRX / (Config::HorizontalCamera == ECameraRotationMode::Reverse ? -32768.f : 32768.f);
    *pitch = g.sThumbRY / (Config::VerticalCamera == ECameraRotationMode::Reverse ? -32768.f : 32768.f);
    const auto btn = g.wButtons;
    unsigned result = 0;
    if (btn & XAMINPUT_GAMEPAD_A)
        result |= 1;
    constexpr auto shoulders = XAMINPUT_GAMEPAD_LEFT_SHOULDER | XAMINPUT_GAMEPAD_RIGHT_SHOULDER;
    if ((btn & shoulders) == shoulders)
        result |= 8;
    if (btn & XAMINPUT_GAMEPAD_B)
        result |= 2;
    if (btn & XAMINPUT_GAMEPAD_Y)
        result |= 4;
    if ((btn & XAMINPUT_GAMEPAD_X) || g.bRightTrigger > 30)
        result |= 16;
    if ((PhoenixRoute::selected || DragoonRoute::selected) && (btn & XAMINPUT_GAMEPAD_RIGHT_THUMB))
        result |= TitanFlight::Recenter;
    if (!GameWindow::s_isFocused)
        result |= 128;
    return result;
}
static unsigned practiceOwner = 0, practiceFrames = 0;
static bool CheckTitan()
{
    extern bool StepBattle(bool, unsigned (*)(float *, float *, float *, float *), float);
    extern bool TitanMenuActive();
    extern bool TitanAborted();
    auto state = titanPhase.load();
    if (state == TitanPhase::Ranked)
    {
        practiceFrames = 0;
        if (App::s_isLoading)
        {
            titanDirector = 0;
            titanPhase = TitanPhase::Idle;
        }
        return false;
    }
    // Keep the shield scene hidden until the results wipe finishes. The first
    // loading frame still contains its gauge and the departing stage camera.
    if (state == TitanPhase::Idle && titanResults.load() &&
        (!App::s_isLoading || !ArcadeMusic::superGaia.load()))
        titanResults = false;
    if (state != TitanPhase::Fighting && state != TitanPhase::Pending)
        return false;
    const bool start = state == TitanPhase::Pending;
    if (start)
    {
        LOGN("Titan: starting battle on the game thread.");
        titanPhase = TitanPhase::Fighting;
        practiceFrames = 0;
    }
    // RequestStartLoading starts the arrow wipe. Its uncovered pixels still
    // belong to the outgoing stage until the game releases that document.
    extern void TitanUpdateExit(bool, const void *);
    auto *scene = SWA::CGameDocument::GetInstance();
    TitanUpdateExit(App::s_isLoading, scene);
    if (StepBattle(start, TitanInput, Config::EffectsVolume))
    {
        // The live document continues animating throughout M8_11_1. Snapshot
        // the stage clock once, on the frame that the last strike connects.
        if (DragoonRoute::selected && DragoonRoute::clearTicks.load() >= 0)
            titanFinishTime = DragoonRoute::clearTicks.load() / 60.f;
        else if (TitanFinishing() && titanFinishTime.load() < 0 && scene && scene->m_pMember)
        {
            auto *member = reinterpret_cast<const uint8_t *>(scene->m_pMember.operator->());
            be<float> seconds;
            memcpy(&seconds, member + 0x5c, sizeof(seconds)); // sub_8250C740
            titanFinishTime = seconds;
        }
        return !TitanMenuActive();
    }
    if (TitanAborted())
    {
        titanDirector = 0;
        titanPhase = TitanPhase::Idle;
    }
    else
        titanPhase = TitanPhase::Cleared;
    return false;
}
extern "C" bool PracticeTitan(unsigned owner)
{
    static bool practice = std::getenv("ARCADE_TITAN_PRACTICE") != nullptr;
    if (PhoenixRoute::selected || DragoonRoute::selected)
        return titanPhase == TitanPhase::Idle && !titanResults.load();
    if (!practice || titanPhase != TitanPhase::Idle)
        return false;
    if (owner != practiceOwner)
    {
        practiceOwner = owner;
        practiceFrames = 0;
    }
    return ++practiceFrames >= 520;
}
