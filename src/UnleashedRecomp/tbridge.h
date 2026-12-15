#include <kernel/xam.h>
#include <os/logger.h>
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
extern "C" void SoloTitanBegin(unsigned owner)
{
    titanFinishTime = -1.f;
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
    if (state == TitanPhase::Idle && !App::s_isLoading && titanResults.load())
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
        if (TitanFinishing() && titanFinishTime.load() < 0 && scene && scene->m_pMember)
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
    if (!practice || titanPhase != TitanPhase::Idle)
        return false;
    if (owner != practiceOwner)
    {
        practiceOwner = owner;
        practiceFrames = 0;
    }
    return ++practiceFrames >= 520;
}
