// Included within TitanNative. The guest still owns stage time, pause, checkpoint
// requests and the Results event. The frame snapshot has no guest memory pointers.
static void clearPlayerDraws();
namespace PhoenixArcade
{
struct Runtime
{
    Phoenix::Data data{GetGamePath() / "SoloGaia" / "Phoenix.bin"};
    Phoenix::Audio audio{data};
    Phoenix::Scene scene{data};
    std::mutex lock;
    Phoenix::Session session, snapshot;
    std::chrono::steady_clock::time_point last;
    Rig phoenix;
    M camera, projection;
    V player;
    // Render-thread state from the same pose that populated the world.
    V emitterChest;
    float emitterTime = 0, emitterSize = 0;
    M strokeOrientation;
    int strokeTick = -1;
    float strokeScale = 1;
    V strokeCenter;
    Runtime()
    {
        File f("SoloGaia/Phoenix.bin");
        f.seekg(data.rigOffset);
        phoenix.read(f);
        phoenix.readClips(f);
        if (phoenix.N != 218 || !phoenix.id.contains("Hip") || !phoenix.clips.contains("dead") ||
            !phoenix.clips.contains("landing_storm") || !phoenix.clips.contains("storm"))
            throw runtime_error("Incomplete Phoenix skeleton");
    }
    Phoenix::Fight state()
    {
        lock_guard guard(lock);
        return snapshot.fight;
    }
};
static bool pendingWorld = false, drawingPlayer = false;
static bool stageTarget();
static void prepareAssets();
static void resolveStroke();
static Runtime *runtime = nullptr; // Same lifetime as the shared Titan stage bank.
static atomic<bool> active{false}, renderError{false}, ready{false}, holdResults{false};
// Owned by the video thread. The director acknowledges Cleared on a later
// update, so the reveal begins only after TitanOnResults becomes true.
static std::uint64_t rankStart = 0;
// Exclude the shield director's last idle frame before the fly-in.
static bool resultEntered = false;
#if defined(_WIN32)
// Request the CPU-only bank as soon as the stage is selected. Opening the
// files on the first update instead would leave the GPU idle throughout
// both the read and the subsequent device upload. Only step() consumes
// the future and publishes the initialized runtime to the mixer and renderer.
static auto &stageLoad()
{
    static auto bank = std::async([] { return std::make_unique<Runtime>(); });
    return bank;
}

static bool paceFrames()
{
    return (active || holdResults) && ready && !PhoenixRoute::awaitingScene && !App::s_isLoading;
}

// Only for the 60 Hz, unsynced presentation path. Avoid yielding the
// last few milliseconds of every frame to another thread. A relative
// timer leaves a short guard for wake-up jitter, without changing the
// system timer period, boosting priority or spinning for the full wait.
static bool waitForFrame(std::chrono::steady_clock::time_point deadline)
{
    using namespace std::chrono;
    struct Timer
    {
        HANDLE handle = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                               TIMER_MODIFY_STATE | SYNCHRONIZE);
        ~Timer()
        {
            if (handle)
                CloseHandle(handle);
        }
    };
    static thread_local Timer timer;
    if (!timer.handle)
        return false;
    auto delay = deadline - steady_clock::now() - microseconds(800);
    if (delay >= microseconds(1))
    {
        LARGE_INTEGER due;
        due.QuadPart = -duration_cast<nanoseconds>(delay).count() / 100;
        if (!SetWaitableTimer(timer.handle, &due, 0, nullptr, nullptr, FALSE))
            return false;
        WaitForSingleObject(timer.handle, INFINITE);
    }
    while (steady_clock::now() < deadline)
        YieldProcessor();
    return true;
}
#endif
static bool visible()
{
    if (!PhoenixRoute::selected || (App::s_isLoading && !TitanOnResults()))
        holdResults = false;
    return active || holdResults;
}

static bool step(bool start, unsigned (*poll)(float *, float *, float *, float *), float effects)
{
    using Clock = std::chrono::steady_clock;
    if (start)
    {
        try
        {
            if (!current)
                current = new View;
            if (!runtime)
#if defined(_WIN32)
                runtime = stageLoad().valid() ? stageLoad().get().release() : new Runtime;
#else
                runtime = new Runtime;
#endif
        }
        catch (const std::exception &e)
        {
            PhoenixRoute::awaitingScene = false;
            LOGFN("Phoenix: failed to read stage data: {}", e.what());
            abandon = true;
            fighting = false;
            return false;
        }
        clearPlayerDraws();
        PhoenixRoute::hud = PhoenixRoute::Hud::Intro;
        holdResults = pendingWorld = false;
        composited = false;
        runtime->audio.reset();
        runtime->session = {};
        {
            lock_guard lock(runtime->lock);
            runtime->snapshot = runtime->session;
        }
        runtime->last = Clock::now();
        menu = leaving = abandon = false;
        retryRequested = renderError = finishing = blockPause = false;
        shieldGaugeBeforeEntry = 100.f;
        gauge = 100.f;
        resultFadeStart = 0;
        sharedGauge = ready.load();
        active = true;
        fighting = true;
    }
    auto &r = *runtime;
    auto &s = r.session;
    if (!active || abandon || renderError || s.fight.phase == Phoenix::Phase::Results)
    {
        if (renderError)
            abandon = true;
        PhoenixRoute::awaitingScene = false;
        holdResults = !abandon && s.fight.phase == Phoenix::Phase::Results;
        active = fighting = sharedGauge = blockPause = finishing = leaving = menu = false;
        gauge = -1.f;
        r.audio.suspended = true;
        return false;
    }
    sharedGauge = ready.load();
    Phoenix::Pad pad;
    pad.held = poll(&pad.x, &pad.y, &pad.yaw, &pad.pitch);
    // The first visible scene starts at key zero. Loading time and the
    // initial device-local transfer must never advance the animation.
    bool pause = menu || leaving || App::s_isLoading || (pad.held & Phoenix::Blur) || !ready || PhoenixRoute::awaitingScene;
    auto now = Clock::now();
    double dt = std::chrono::duration<double>(now - r.last).count();
    r.last = now;
    r.audio.effectsGain = effects;
    r.audio.musicGain = .64f * float(Config::MusicVolume);
    // Do not catch up the animation for time spent waiting on the first
    // scene or a paused frame. Keep the mouth, camera and audio in phase.
    if (r.audio.suspended.exchange(pause))
        dt = std::min(dt, 1. / 60.);
    if (pause)
    {
        s.suspend(pad.held);
        return true;
    }
    if (retryRequested.exchange(false))
    {
        s = {};
        s.previous = pad.held;
        r.audio.reset();
        dt = 0;
    }
    s.japanese = Config::VoiceLanguage.Value == EVoiceLanguage::Japanese;
    s.update(pad, dt, r.audio, &r.data.arena);
    r.audio.whiteout = s.fight.whiteout();
    // This also rearms the HUD after a fall or a checkpoint restart.
    if (s.fight.phase == Phoenix::Phase::Arrival)
        PhoenixRoute::hud = PhoenixRoute::Hud::Intro;
    else if (PhoenixRoute::hud == PhoenixRoute::Hud::Intro)
        PhoenixRoute::hud = PhoenixRoute::Hud::AwaitTimer;
    gauge = float(s.fight.health);
    finishing = s.fight.finishTime != 0;
    blockPause = finishing || s.fight.phase == Phoenix::Phase::Fall;
    {
        lock_guard lock(r.lock);
        r.snapshot = s;
    }
    return true;
}
static V vectorOf(Phoenix::Vec point)
{
    return v(point.x, point.y, point.z);
}
// The existing Titan HUD handles scale, safe area, alignment and both gauges.
static void paint()
{
    if (!visible() || !current || renderError || menu || leaving || !ready)
        return;
    if (holdResults)
    {
        if (!TitanOnResults())
        {
            current->box(0, 0, 1280, 720, 0xffffff);
            return;
        }
        auto now = titanMillis();
        if (!rankStart)
            rankStart = now;
        float white = Phoenix::Fight::revealRank(float(now - rankStart) * .001f);
        if (white > 0)
            current->box(0, 0, 1280, 720, 0xffffff, white);
        return;
    }
    rankStart = 0;
    auto b = runtime->state();
    using P = Phoenix::Phase;
    if (b.phase == P::Arrival)
        return;
    if ((b.phase == P::Down && b.finalRound()) || b.phase == P::Results)
    {
        if (float white = b.whiteout(); white > 0)
            current->box(0, 0, 1280, 720, 0xffffff, white);
        return;
    }
    if (PhoenixRoute::hud == PhoenixRoute::Hud::Visible)
    {
        current->shieldGauge(true, float(b.health), 100, "mat_playscreen_en_005");
        current->shieldGauge(false, b.bossHealth(), 100, "mat_phoenix_name");
    }
    if (b.phase == P::Fall)
        current->box(0, 0, 1280, 720, 0, b.retryFade());
}
} // namespace PhoenixArcade
