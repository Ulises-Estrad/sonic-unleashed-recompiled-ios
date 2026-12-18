#pragma once
#include "titan_flight.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Phoenix
{
constexpr float Pi = 3.14159265f;
inline float sat(float x)
{
    return std::clamp(x, 0.f, 1.f);
}
inline float ease(float x)
{
    x = sat(x);
    return x * x * (3 - 2 * x);
}
struct Vec
{
    float x = 0, y = 0, z = 0;
    Vec operator+(Vec b) const
    {
        return {x + b.x, y + b.y, z + b.z};
    }
    Vec operator-(Vec b) const
    {
        return {x - b.x, y - b.y, z - b.z};
    }
    Vec operator-() const
    {
        return {-x, -y, -z};
    }
    Vec operator*(float f) const
    {
        return {x * f, y * f, z * f};
    }
    Vec &operator+=(Vec b)
    {
        return *this = *this + b;
    }
};
constexpr Vec Y{0, 1, 0}, Z{0, 0, 1};
inline float dot(Vec a, Vec b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec cross(Vec a, Vec b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float len(Vec v)
{
    return std::sqrt(dot(v, v));
}
inline Vec unit(Vec v, Vec fallback = Z)
{
    float l = len(v);
    return l > .0001f ? v * (1 / l) : fallback;
}
inline Vec flat(Vec v)
{
    return {v.x, 0, v.z};
}
inline Vec lerp(Vec a, Vec b, float t)
{
    return a + (b - a) * sat(t);
}
inline Vec radial(float angle)
{
    return {std::sin(angle), 0, std::cos(angle)};
}
inline bool swept(Vec a, Vec b, float radius)
{
    Vec d = b - a;
    return len(a + d * sat(-dot(a, d) / std::max(.00001f, dot(d, d)))) <= radius;
}
inline Vec limit(Vec p, float radius = 60.f)
{
    float r = len(flat(p));
    return flat(p) * std::min(1.f, radius / std::max(r, .01f)) + Y * std::clamp(p.y, 4.5f, 32.f);
}

// Index the solid Chun-Nan triangles once, before their CPU vertex buffers
// are released. Projectiles can fly beyond Sonic's movement boundary.
class ArenaCollision
{
    struct Triangle
    {
        Vec origin, ab, ac;
    };
    static constexpr int Cells = 48;
    std::vector<Triangle> triangles;
    std::vector<std::vector<uint32_t>> grid{Cells * Cells};
    static int cell(float x)
    {
        return std::clamp(int(std::floor(x / 12.f)) + Cells / 2, 0, Cells - 1);
    }

  public:
    static constexpr size_t TowerCount = 3;
    std::array<Vec, TowerCount> towers{};
    // Tower bodies follow the permanent faces in the index. Broken
    // sections fall away from the arena before the next volley starts.
    size_t permanent = ~size_t(0);
    void beginTowers()
    {
        permanent = triangles.size();
    }
    void add(Vec a, Vec b, Vec c)
    {
        uint32_t index = uint32_t(triangles.size());
        triangles.push_back({a, b - a, c - a});
        for (int z = cell(std::min({a.z, b.z, c.z})); z <= cell(std::max({a.z, b.z, c.z})); ++z)
            for (int x = cell(std::min({a.x, b.x, c.x})); x <= cell(std::max({a.x, b.x, c.x})); ++x)
                grid[z * Cells + x].push_back(index);
    }
    // The footprint is small enough for foliage to fall between individual
    // rays. Clip every nearby triangle to the landing square, including
    // leaves and stair edges, and keep the highest point inside the square.
    float surfaceTop(Vec at, float radius) const
    {
        float top = -2;
        for (int z = cell(at.z - radius); z <= cell(at.z + radius); ++z)
            for (int x = cell(at.x - radius); x <= cell(at.x + radius); ++x)
                for (auto i : grid[z * Cells + x])
                {
                    auto &tri = triangles[i];
                    Vec a = tri.origin, b = a + tri.ab, c = a + tri.ac;
                    if (std::max({a.y, b.y, c.y}) <= top || std::min({a.y, b.y, c.y}) > 2.f)
                        continue;
                    std::array<Vec, 8> polygon{a, b, c}, clipped;
                    int n = 3;
                    for (Vec plane : {Vec{1, 0, 0}, Vec{-1, 0, 0}, Z, -Z})
                    {
                        if (!n)
                            break;
                        int m = 0;
                        Vec prev = polygon[n - 1];
                        float d = dot(prev - at, plane) - radius;
                        for (int j = 0; j < n; ++j)
                        {
                            Vec p = polygon[j];
                            float e = dot(p - at, plane) - radius;
                            if ((d > 0) != (e > 0))
                                clipped[m++] = lerp(prev, p, d / (d - e));
                            if (e <= 0)
                                clipped[m++] = p;
                            prev = p;
                            d = e;
                        }
                        n = m;
                        std::copy_n(clipped.begin(), n, polygon.begin());
                    }
                    for (int j = 0; j < n; ++j)
                        top = std::max(top, polygon[j].y);
                }
        return top;
    }
    // Test both faces and choose the first surface crossed by the moving tip.
    float contact(Vec a, Vec b, bool intact = true) const
    {
        Vec d = b - a;
        float first = 2.f;
        for (int z = cell(std::min(a.z, b.z)); z <= cell(std::max(a.z, b.z)); ++z)
            for (int x = cell(std::min(a.x, b.x)); x <= cell(std::max(a.x, b.x)); ++x)
                for (auto index : grid[z * Cells + x])
                {
                    if (!intact && index >= permanent)
                        continue;
                    const auto &tri = triangles[index];
                    Vec p = cross(d, tri.ac);
                    float det = dot(tri.ab, p);
                    if (std::abs(det) < 1e-7f)
                        continue;
                    Vec v = a - tri.origin;
                    float u = dot(v, p) / det;
                    if (u < 0 || u > 1)
                        continue;
                    Vec q = cross(v, tri.ab);
                    float w = dot(d, q) / det;
                    if (w < 0 || w + u > 1)
                        continue;
                    float t = dot(tri.ac, q) / det;
                    if (t >= 0 && t <= 1)
                        first = std::min(first, t);
                }
        return first;
    }
};

enum class Phase
{
    Arrival,
    Ignite,
    Orbit,
    Bank,
    Dive,
    Turn,
    Recoil,
    Collapse,
    Exposed,
    Rush,
    Down,
    Fall,
    Results
};
enum Buttons : unsigned
{
    Cross = 1,
    Circle = 2,
    Triangle = 4,
    Guard = 8,
    Boost = 16,
    Recenter = 32,
    Blur = 128
};
struct Pad
{
    float x = 0, y = 0, yaw = 0, pitch = 0;
    unsigned held = 0, tap = 0;
};
// Follow the Phoenix until the player steers. Once engaged the camera
// holds a world-space heading, independent of the next dive or flyby.
struct FlightView
{
    float yaw = 0, pitch = 0, turn = 0, tilt = 0, blend = 0;
    bool manual = false, centering = false;
    Vec velocity{};
    Vec forward() const
    {
        return -radial(yaw) * std::cos(pitch) + Y * std::sin(pitch);
    }
    Vec right() const
    {
        return {std::cos(yaw), 0, -std::sin(yaw)};
    }
    void update(Pad pad, Vec aim)
    {
        TitanFlight::stick(pad.yaw, pad.pitch);
        bool stick = pad.yaw != 0 || pad.pitch != 0;
        if ((pad.tap | pad.held) & Recenter)
        {
            manual = false;
            centering = true;
            turn = tilt = 0;
            velocity = {};
        }
        else if (!stick)
            centering = false;
        if (!manual && stick && !centering)
        {
            if (blend <= 0)
            {
                yaw = std::atan2(-aim.x, -aim.z);
                pitch = std::atan2(aim.y, std::hypot(aim.x, aim.z));
            }
            manual = true;
        }
        if (manual)
            TitanFlight::steer(pad.yaw, pad.pitch, yaw, pitch, turn, tilt);
        blend = sat(blend + (manual ? 1.f / 12 : -1.f / 18));
    }
};
struct Feather
{
    Vec p{}, velocity{};
    int age = -1, wing = 1;
    static constexpr int Fuse = 148;
    int fuse = Fuse;
    float speed = 1.f, turn = .08f, lead = 0, lateral = 0, lift = 0, seed = 0;
    enum class Kind
    {
        Flat,
        Corkscrew
    };
    Kind kind = Kind::Corkscrew;
    bool coasting = false;
    bool flatVane() const
    {
        return kind == Kind::Flat;
    }
    Vec across{}, right{}, bend{};
    // World-space samples for the tapered wake, independent of render rate.
    std::array<Vec, 19> path{};
    // Roll about a transported axis. Both the visible tip and collision
    // follow the helix, with a gentle ramp as it detaches from the wing.
    Vec spin() const
    {
        float angle =
            seed + wing * (age * (.345f + .054f * std::sin(seed)) + .24f * std::sin(seed + age * .13f));
        return right * std::cos(angle) + cross(unit(velocity), right) * std::sin(angle);
    }
    Vec position() const
    {
        if (flatVane())
            return p;
        return p + spin() * ((.52f + .09f * std::cos(seed)) * ease(age / 9.f));
    }
    Vec past(int ticks) const
    {
        return path[std::max(0, age - ticks) % path.size()];
    }
    Vec forward() const
    {
        return unit(past(0) - past(1), unit(velocity));
    }
    Vec tip() const
    {
        return position() + forward() * (flatVane() ? 1.20f : 1.95f);
    }
    void steer(Vec aim)
    {
        Vec forward = unit(velocity);
        Vec tangent = aim - forward * dot(aim, forward);
        float angle = std::atan2(len(tangent), dot(aim, forward));
        float step = std::min(angle * .19f, turn);
        Vec next = forward * std::cos(step) + unit(tangent, right) * std::sin(step);
        // Transport the feather's transverse axis through vertical turns.
        // The vane lags the shaft as the flight direction changes.
        right = unit(right - next * dot(right, next), right);
        bend = lerp(bend, forward - next, .32f);
        velocity = next * (speed * (.64f + .36f * ease(age / 23.f)));
    }
};
struct Effect
{
    enum Type
    {
        Hit,
        Parry,
        Detonate,
        Wave,
        Hurt,
        Flare,
        Landing
    };
    Type type = Hit;
    Vec p{};
    int tick = -100;
};
struct Sound
{
    std::string_view name;
    float level;
};

// One clock drives both the target and the articulated tired-flight pose.
// The stroke runs faster on the way down, with an uneven pause on recovery.
struct Hover
{
    float weight = 0, stroke = 0, effort = 0, lift = 0, roll = 0, pitch = 0, sway = 0;
    float nod = 0, neckSway = 0, tailLift = 0, tailSway = 0, lag = 0, flinch = 0, damageKey = 0;

    static Hover sample(int time, float weight, float sinceHit, float power)
    {
        Hover h;
        // An early hit can interrupt the burnout before the airborne
        // tired pose contributes any weight.
        h.flinch = power * ease((sinceHit + 1.f) / 4) * (1 - ease((sinceHit - 4.f) / 8));
        h.damageKey = std::min(42.f, sinceHit * 1.6f);
        if (weight <= 0)
            return h;
        float t = float(time);
        float breath = std::sin(t * .043f - 1.6f);
        float fatigue = std::sin(t * .022f + .9f);
        float beat = (t - 28) * (2 * Pi / 110) + .47f * std::sin(t * .027f);
        beat += .22f * std::sin(beat - 1.32f);
        // The original fly_tired_l_A cycle has 66 intervals at 30 Hz.
        float cycle = beat / (2 * Pi);
        h.weight = weight;
        h.stroke = (cycle - std::floor(cycle)) * 66;
        h.effort = .49f + .115f * std::cos(beat) + .085f * fatigue;
        h.lift = weight * (-(.71f + .14f * fatigue) * std::cos(beat - 1.16f) + .11f * breath -
                           .09f * std::sin(2 * beat));
        h.roll = weight * (.058f * std::sin(t * .031f) + .025f * std::sin(beat - .9f));
        h.pitch = weight * (-.081f + .054f * breath - .048f * std::cos(beat - 1.81f));
        h.sway = weight * (.38f * std::sin(t * .031f - 1) + .10f * std::sin(beat));
        h.nod = -.22f - .43f * std::cos(beat - 2.28f) + .18f * breath;
        h.neckSway = .23f * std::sin(t * .031f - 1.4f);
        h.tailLift = .46f + .38f * std::cos(beat - 2.24f) + .16f * std::sin(t * .047f);
        h.tailSway = .52f * std::sin(t * .031f - 2.1f);
        h.lag = .36f * std::sin(beat - .65f) + .20f * fatigue;
        return h;
    }
};

struct Fight
{
    // The Phoenix entry spans 110 intervals at 30 Hz. Its name scene
    // runs at 60 Hz. Give the camera time to come back over Sonic's shoulder.
    static constexpr int IntroClip = 220, NameStart = 72, NameTime = 180, IntroTime = IntroClip + 36;
    // start_game holds the beak open on keys 50 to 55. The original
    // cry has a 100 ms intake before the first hard attack.
    static constexpr int Roar = 104, RoarLead = 6, PulseLife = 33;
    static constexpr std::array<int, 4> Pulses{0, 10, 21, 34};
    int roarAge() const
    {
        return phase == Phase::Arrival ? frame - Roar : -1;
    }
    static constexpr int Rounds = 3;
    static constexpr int ClimbOut = 58, BankTime = 36, Impact = 66, CameraLead = 19;
    static constexpr int IgniteTime = 84;
    static constexpr int Land = 54, RetryFade = Land + 34, RetryTime = RetryFade + 32;
    static constexpr int ParryTicks = 15, ComboEnd = 90;
    static constexpr int BurnoutTicks = TitanFlight::OpeningTicks, BodyDamage = 12;
    static constexpr float Entry = .68f;
    static constexpr int PassStart = 18, PassTicks = 9, Passes = 6, Climb = PassStart + PassTicks * Passes;
    static constexpr int Apex = Climb + 26, Strike = Apex + 12, Slam = Strike + 8;
    static constexpr int RiseStart = 42, Recover = RiseStart + 48, Knockout = 156;
    static constexpr float HoverClearance = 13.f;
    // Height of the Chun-Nan paving, medallion, recessed mosaic and its rim.
    // Bridge the sharp lip gradually so the primaries can settle across it.
    static float ground(Vec p)
    {
        float radius = len(flat(p));
        if (radius < 12)
            return .14f - .96f * ease((radius - 7.85f) / 4);
        if (radius < 17.6f)
            return -.82f;
        if (radius < 21.05f)
            return -.82f + .32f * ((radius - 17.6f) / 3.45f);
        if (radius < 23.72f)
            return -.50f + .64f * ((radius - 21.05f) / 2.67f);
        return radius < 34 ? .14f : .11f;
    }
    // Pick the closest heading that leaves room for a local approach near the
    // arena wall. Only the player's position and the shot direction can turn.
    static Vec approach(Vec at, Vec preferred, float distance, float boundary)
    {
        Vec dir = unit(flat(preferred));
        Vec offset = flat(at);
        float r = len(offset);
        if (r < .001f || len(offset + dir * distance) <= boundary)
            return dir;
        Vec out = offset * (1 / r), lateral = cross(Y, out);
        float c =
            std::clamp((boundary * boundary - r * r - distance * distance) / (2 * r * distance), -1.f, 1.f);
        float sign = dot(dir, lateral) < 0 ? -1.f : 1.f;
        return out * c + lateral * (sign * std::sqrt(std::max(0.f, 1 - c * c)));
    }
    static constexpr float Rim = 56.f, Reach = 15.f;
    Phase phase = Phase::Arrival;
    int frame = 0, tick = 0, finishTime = 0, round = 0, health = 100, dives = 0, guards = 0, charges = 0;
    float gold = 0;
    int comboDamage = 0, passHits = 0; // Combo damage is a percentage of this round's health.
    bool timedRecovery = false;
    static constexpr int HurtTicks = 46, RecoilTime = 62, CollapseTime = 50;
    static constexpr int FlyPast = 54, Inverted = FlyPast + 50, TurnTime = Inverted + 36;
    // The glide clip places the head 5.4 metres ahead of the hip.
    static constexpr float Contact = 6.25f, Run = Contact + 108.f, LoopRadius = 22.f;
    int turnIn = 0;
    float bankSpeed = 0, extension = 0, extensionRate = 0;
    float airspeed = 0, airspeedAtContact = 0, featherPhase = 0;
    // History is advanced by the simulation, including when a draw is skipped.
    // A contact hold freezes both the player motion and the plumage.
    std::array<Vec, 16> airflow{};
    Vec previousHeading(int age) const
    {
        Vec direction = airflow[(tick - age) & 15];
        return dot(direction, direction) > .5f ? direction : look;
    }
    // The first expanding front fractures the towers. The second only
    // pushes the player. Use stage time so hit stops freeze the fragments.
    static constexpr float WaveSpeed = 3.45f;
    static constexpr int Burst = 6;
    int waveTick = -1, breakTick = -1;
    Vec waveOrigin{}, breakOrigin{};
    int waveAge() const
    {
        return waveTick < 0 ? -1 : tick - waveTick;
    }
    int towerAge(Vec center) const
    {
        return breakTick < 0
                   ? -1
                   : tick - breakTick - int(std::ceil(len(flat(center - breakOrigin)) / WaveSpeed));
    }
    int pushAge() const
    {
        return waveAge() - int(std::ceil(len(flat(heroStart - waveOrigin)) / WaveSpeed));
    }
    void spinWave(const ArenaCollision *arena)
    {
        if (frame == Burst)
        {
            waveTick = tick;
            waveOrigin = bird;
            if (breakTick < 0)
            {
                breakTick = tick;
                breakOrigin = waveOrigin;
            }
        }
        if (waveTick < 0 || frame < Burst)
            return;
        int age = pushAge();
        if (age >= 0 && age <= 35)
        {
            Vec before = sonic;
            // A short recoil with its own recovery. It costs no rings and
            // never changes guard timing, health or invulnerability.
            float t = sat(age / 18.f);
            float kick = 1 - (1 - t) * (1 - t) * (1 - t);
            float drift = ease((age - 18.f) / 17);
            Vec away = unit(flat(heroStart - waveOrigin), face);
            sonic = limit(heroStart + away * (4.2f * kick - .62f * drift) +
                          Y * (1.2f * kick * (1 - ease((age - 8.f) / 21))));
            travel = sonic - before;
        }
        if (age >= 0)
            heading = unit(bird - sonic);
        if (arena && breakTick == waveTick)
            for (Vec p : arena->towers)
                if (towerAge(p) == 0)
                {
                    // Adjacent arrivals share a single crack on this tick.
                    cue("bird/towerbreak", .4f);
                    break;
                }
    }
    int tiredStart = 0, staggerTick = -60;
    float staggerPower = 0, hoverHeight = HoverClearance;
    int boostStart = -1, boostEnd = -100, parrySide = 1, contactStop = 0, parried = 0;
    float ascend = 0, boostWeight = 0, flightYaw = 0, flightPitch = 0;
    int trailStarts[3] = {-1, -1, -1};
    int releasing = -1, releaseTicks = 0;
    int parry = 0, recover = 0, parryAnim = 0, invulnerable = 0, hurt = 0, hitFlash = 0;
    int pose = -1, links = 0, buffered = 0, wait = 0, voice = 0;
    bool boosted = false, hitsValid = false;
    bool queuedCross = false;
    FlightView view;
    float bank = 0, speed = 0, passSide = 1;
    Vec bird{0, 15.5f, 0}, sonic{0, 9, 28}, look = Z, heading = -Z, knock{}, start{}, origin{}, target{},
                                            axis = Z;
    Vec heroStart{}, side{}, face = Z;
    // Three complete volleys fit even if no feathers hit their target.
    std::array<Feather, 30> feathers{};
    Vec playerVelocity{};
    int lastExplosion = -100;
    std::array<Effect, 48> effects{};
    std::array<Sound, 12> sounds{};
    int effectIndex = 0, soundCount = 0;
    void cue(std::string_view name, float gain = .55f)
    {
        if (soundCount < int(sounds.size()))
            sounds[soundCount++] = {name, gain};
    }
    void fx(Effect::Type type, Vec pos)
    {
        effects[effectIndex++ % effects.size()] = {type, pos, tick};
    }
    float distance() const
    {
        return len(sonic - bird);
    }
    int nameFrame() const
    {
        int age = frame - NameStart;
        return phase == Phase::Arrival && age >= 0 && age < NameTime ? age : -1;
    }
    bool finalRound() const
    {
        return round == Rounds - 1;
    }
    float bossHealth() const
    {
        if (finishTime)
            return 0.f;
        constexpr float slice = 100.f / Rounds;
        float floor = (Rounds - 1 - round) * slice;
        if (phase == Phase::Down)
            return floor;
        // A missed window resets the input requirement without restoring HP.
        // Regular attacks can never take the last point. Split the remaining
        // round health equally between the six contacts together and the slam.
        float left = std::max(1.f, (1.f - .01f * comboDamage) * slice);
        return floor + left * (1.f - .5f * passHits / Passes);
    }
    float eyeClosure() const
    {
        if (phase != Phase::Down && phase != Phase::Results)
            return 0;
        const int age = slamAge();
        return ease((age + 1.f) / 9.f) * (1 - recovery(age));
    }
    float whiteout() const
    {
        // Show the crush and shockwave first. Finish the fade before the
        // director switches to the game's own rank presentation.
        if (!finishTime || (phase != Phase::Down && phase != Phase::Results))
            return 0;
        return ease((slamAge() - 64.f) / (Knockout - 78));
    }
    static float revealRank(float elapsed)
    {
        // Match the hold and reveal on the Dark Gaia result entrance.
        return 1 - ease((elapsed - .42f) / .83f);
    }
    bool lastParry() const
    {
        return dives == 3 && guards == 3;
    }
    bool vulnerable() const
    {
        return phase == Phase::Collapse || phase == Phase::Exposed;
    }
    bool flaming() const
    {
        return phase == Phase::Ignite || phase == Phase::Orbit || phase == Phase::Bank ||
               phase == Phase::Dive || phase == Phase::Turn || phase == Phase::Recoil;
    }
    float fireStrength() const
    {
        if (phase == Phase::Ignite)
            return ease(frame / 18.f);
        if (phase == Phase::Recoil)
            return 1 - ease((frame - 19.f) / (RecoilTime - 19));
        return flaming() ? 1.f : 0.f;
    }
    int untilDive() const
    {
        return phase == Phase::Dive ? diveTime() - frame : 1000;
    }
    bool close() const
    {
        return distance() <= Reach;
    }
    Hover hover() const
    {
        float weight = phase == Phase::Collapse  ? ease((frame - 16.f) / 29)
                       : phase == Phase::Exposed ? 1.f
                       : phase == Phase::Rush    ? 1 - ease((frame - 8.f) / (Apex - 8.f))
                                                 : 0.f;
        // The six rapid passes are closer together than normal combo hits.
        float age = float(tick - staggerTick);
        if (phase == Phase::Rush && frame >= PassStart)
            age *= 1.5f;
        return Hover::sample(tick - tiredStart, weight, age,
                             staggerPower * (phase == Phase::Collapse ? 1.f : weight));
    }
    // Ease Sonic away from contact in an arc so the rim cannot push him
    // through the Phoenix. Keep the boss over the same patch of ground.
    void stepBack(float w, float distance, float level)
    {
        Vec from = unit(flat(heroStart - bird), unit(flat(face)));
        float yaw = std::atan2(dot(cross(from, axis), Y), dot(from, axis)) * w;
        Vec dir = from * std::cos(yaw) + cross(Y, from) * std::sin(yaw);
        float radius = len(flat(heroStart - bird));
        sonic = limit(flat(bird) + dir * (radius + (distance - radius) * w) +
                      Y * (heroStart.y + (level - heroStart.y) * w));
        look = unit(lerp(look, dir, w));
        heading = unit(bird - sonic, -dir);
    }
    int diveTime() const
    {
        return Impact - 6 * round;
    }
    float orbitRate() const
    {
        return .017f + .0035f * round;
    }
    // One flight cycle has 54 source intervals. The sweep releases a pair
    // every three source keys, from the inner feathers toward the tips.
    int pairInterval() const
    {
        return 6 - round;
    }
    int wingPeriod() const
    {
        return 18 * pairInterval();
    }
    int volleys() const
    {
        return 4 + round;
    }
    int orbitTime() const
    {
        return volleys() * wingPeriod() + pairInterval();
    }
    float wingKey() const
    {
        // Lift the wings before the backward push. Reach the next upstroke
        // at orbit entry and keep the same clock until the glide takes over.
        if (phase == Phase::Ignite)
            return 162.f + (launchTime() - IgniteTime) * .75f;
        int elapsed = phase == Phase::Bank ? orbitTime() + frame : frame;
        return float(elapsed % wingPeriod()) * 3 / pairInterval();
    }
    float wingTilt() const
    {
        return .32f * ease(frame / 16.f);
    }
    float orbitHeight(float t) const
    {
        float beat = 2 * Pi * t / wingPeriod();
        return 29.f + 2 * round + 3.6f * std::sin(t * orbitRate() * 1.65f) - .68f * std::cos(beat - .78f);
    }
    float entrySpeed() const
    {
        return std::max(.46f, (distance() - Contact) * Entry / diveTime());
    }
    // Widen the orbit under power. Keep circling if Sonic is on this side
    // of the courtyard, then bank into the attack without a stationary pose.
    void bankIn()
    {
        if (!turnIn)
        {
            float u = ease(frame / float(ClimbOut));
            float yaw = std::atan2(origin.x, origin.z) + orbitRate() * frame;
            float radius = len(flat(start)) + (92 - len(flat(start))) * u;
            // At the near rim an orbit of fixed radius can bring the
            // Phoenix right back over Sonic. Continue spiralling outward.
            radius += 62 * ease((frame - ClimbOut) / 78.f);
            Vec out = radial(yaw);
            float lift = orbitHeight(float(orbitTime() + frame));
            Vec next = out * radius + Y * (lift + (54 - lift) * u);
            float follow = .23f + .77f * ease((frame - ClimbOut + 12.f) / 12);
            look = unit(lerp(look, unit(next - bird), follow));
            bankSpeed = frame <= ClimbOut ? 92 * orbitRate() : len(next - bird);
            bird = next;
            if (frame >= ClimbOut && distance() >= 94)
            {
                turnIn = frame;
                face = look;
            }
            return;
        }
        float u = ease((frame - turnIn) / float(BankTime));
        Vec to = unit(sonic - bird);
        Vec tangent = unit(flat(face));
        float yaw = std::atan2(dot(cross(tangent, to), Y), dot(tangent, to)) * u;
        float pitch =
            std::asin(std::clamp(face.y, -1.f, 1.f)) * (1 - u) + std::asin(std::clamp(to.y, -1.f, 1.f)) * u;
        look = (tangent * std::cos(yaw) + cross(Y, tangent) * std::sin(yaw)) * std::cos(pitch) +
               Y * std::sin(pitch);
        bird += look * (bankSpeed * (1 - u) + entrySpeed() * u);
        if (frame - turnIn >= BankTime)
            enter(Phase::Dive);
    }
    void turn(Vec travelStep)
    {
        float arcSpeed = Pi * LoopRadius / (Inverted - FlyPast);
        if (frame <= FlyPast)
        {
            // Carry the beak, then the hip, through the same point. Let the
            // outbound leg cross the arena rim and meet the loop tangentially.
            float u = frame / float(FlyPast);
            float s = Run * u +
                      u * (1 - u) *
                          ((airspeedAtContact * FlyPast - Run) * (1 - u) + (Run - arcSpeed * FlyPast) * u);
            float d = s - Contact;
            float pull = ease(d / 23.f);
            float rise = ease(d / (Run - Contact));
            // If Sonic boosts after the bird, carry the half-loop farther
            // out as well. Taper this correction before the pull-up.
            float chase = std::max(0.f, dot(travelStep, axis));
            extensionRate += (chase - extensionRate) * .18f;
            extension += 1.65f * extensionRate * ease((frame - 4.f) / 10) *
                         (1 - ease((frame - FlyPast + 12.f) / 12));
            Vec level = heroStart + axis * (d + extension) + Y * ((target.y - heroStart.y) * rise);
            bird = lerp(start + face * s, level, pull);
            bird.y = std::max(bird.y, start.y + (6.4f - start.y) * ease(frame / 4.f));
            float slope = (target.y - heroStart.y) * 6 * sat(d / (Run - Contact)) *
                          (1 - sat(d / (Run - Contact))) / (Run - Contact);
            look = unit(lerp(face, unit(axis + Y * slope), pull));
        }
        else if (frame <= Inverted)
        {
            float angle = Pi * (frame - FlyPast) / (Inverted - FlyPast);
            bird = target + axis * extension +
                   (axis * std::sin(angle) + Y * (1 - std::cos(angle))) * LoopRadius;
            look = axis * std::cos(angle) + Y * std::sin(angle);
        }
        else
        {
            // The wings roll while the beak turns down onto the next line.
            float u = (frame - Inverted) / float(TurnTime - Inverted);
            Vec aim = unit(sonic - bird, -axis);
            look = unit(lerp(-axis, aim, 1.f - (1 - u) * (1 - u) * (1 - u)));
            bird += look * (arcSpeed + (entrySpeed() - arcSpeed) * ease(u));
        }
        if (frame == FlyPast)
            cue("bird/flap1", .33f);
        if (frame >= TurnTime)
        {
            // A failed set rolls directly into the first dive of a fresh set.
            if (dives == 3)
                dives = guards = 0;
            enter(Phase::Dive);
        }
    }
    void clearCombo()
    {
        if (pose >= 0 && pose < ComboEnd && vulnerable())
        {
            releasing = pose;
            releaseTicks = std::min(6, ComboEnd - pose);
        }
        pose = -1;
        links = buffered = wait = 0;
        hitsValid = false;
    }
    void enter(Phase next)
    {
        timedRecovery = next == Phase::Ignite && vulnerable();
        phase = next;
        frame = 0;
        start = bird;
        heroStart = sonic;
        if (next != Phase::Exposed)
            clearCombo();
        switch (next)
        {
        case Phase::Ignite:
            view = {};
            if (!timedRecovery)
                comboDamage = 0;
            if (timedRecovery)
            {
                cue("bird/storm1", .51f);
                if (boosted)
                    boostEnd = tick;
                boosted = false;
            }
            passHits = charges = guards = dives = 0;
            playerVelocity = {};
            face = unit(flat(look));
            origin = -face;
            // Near a wall, turn the exit along the rim so the power stroke
            // still has room to carry the Phoenix away from its takeoff point.
            if (len(flat(start) - origin * Rim) < 36)
                origin = unit(origin + cross(Y, origin) * 1.3f);
            cue("bird/fire");
            cue("bird/barrier", .36f);
            fx(Effect::Flare, bird);
            break;
        case Phase::Orbit:
            origin = unit(flat(bird), -Z);
            break;
        case Phase::Bank:
            turnIn = 0;
            origin = unit(flat(bird), -Z);
            break;
        case Phase::Dive:
            cue("bird/attack", .72f);
            cue("bird/glide", .4f);
            break;
        case Phase::Turn: {
            face = look;
            axis = unit(flat(face));
            side = cross(Y, axis);
            target = heroStart + axis * (Run - Contact) + Y * 7.f;
            extension = extensionRate = 0;
            airspeedAtContact = std::clamp(airspeed + .14f, 1.25f, 2.85f);
            break;
        }
        case Phase::Recoil:
            queuedCross = false;
            view.velocity = {};
            face = unit(flat(look));
            target = limit(bird - face * 3.9f, std::max(65.f, len(flat(bird)) + 1.4f));
            target.y = std::max(HoverClearance, bird.y);
            axis = approach(target, face, 10, 59);
            cue("bird/damage2", .74f);
            break;
        case Phase::Collapse:
            charges = 0;
            tiredStart = tick;
            staggerPower = 0;
            feathers = {};
            cue("bird/breath", .4f);
            // The short knockback ends at the hover anchor, even by the rim.
            hoverHeight = std::max(HoverClearance, bird.y);
            face = unit(flat(sonic - bird), unit(flat(look)));
            axis = approach(bird, face, 12, 58);
            parry = 0;
            break;
        case Phase::Rush:
            passHits = 0;
            axis = unit(flat(sonic - bird), axis);
            side = cross(Y, axis);
            origin = bird;
            view.manual = false;
            view.velocity = {};
            cue(round % 2 ? "triangle_growl" : "triangle", .7f);
            cue("triangle_fx", .44f);
            break;
        case Phase::Down:
            cue("slam", .74f);
            cue("shockwave", .52f);
            cue(finalRound() ? "bird/dead2" : "bird/damage2", .67f);
            fx(Effect::Wave, flat(bird) + Y * ground(bird));
            break;
        case Phase::Fall:
            cue("hurt2");
            axis = unit(flat(heading), -Z);
            side = cross(Y, axis);
            target = flat(limit(heroStart + flat(knock) * 3.8f, 58.f));
            target.y = ground(target);
            parry = parryAnim = parried = 0;
            boosted = false;
            feathers = {};
            break;
        default:
            break;
        }
    }
    void damage(int amount, Vec from)
    {
        if (amount <= 0 || !health || invulnerable || phase == Phase::Fall)
            return;
        health = std::max(0, health - amount);
        invulnerable = HurtTicks + 32;
        hurt = HurtTicks;
        parry = parryAnim = 0;
        if (boosted)
            boostEnd = tick;
        boosted = false;
        cue("rings", .38f);
        knock = unit(sonic - from) * .95f;
        fx(Effect::Hurt, sonic);
        if (!health)
            enter(Phase::Fall);
        else
            cue((voice++ % 2) ? "hurt1" : "hurt2", .62f);
    }
    float wingFlex(float span, float sign) const
    {
        float phase = featherPhase * 2 - 3.1f * span + sign * .32f;
        return (.082f + .09f * span) * (std::sin(phase) + .31f * std::sin(phase * 2 + span));
    }
    // FxD1 moves with Thumb2. Apply the same roll and pitch as the posed
    // wing to the two outer release points before advancing any projectiles.
    Vec launchPoint(int pair, int wing) const
    {
        // Hip-relative FxB1 through FxD1, measured at fly_l_A keys
        // 6, 9, 12, 15 and 18. Interleave the spans between sockets.
        // Simulation owns the launches even when rendering skips a frame.
        static constexpr Vec sockets[] = {{3.70f, 2.08f, 2.09f},
                                          {5.52f, 2.03f, 2.38f},
                                          {7.33f, .55f, 3.09f},
                                          {8.15f, -2.54f, 4.39f},
                                          {6.60f, -7.04f, 5.52f}};
        Vec p = sockets[pair];
        p.x *= wing;
        if (pair < 3)
            return p;
        Vec pivot = pair == 3 ? Vec{6.45f, -2.16f, 3.70f} : Vec{4.40f, -4.42f, 4.04f};
        pivot.x *= wing;
        float pitch = wingFlex(1, float(wing)) * ease(airspeed / .92f);
        float roll = pitch * wing * .68f;
        Vec v = p - pivot;
        float y = v.x * std::sin(roll) + v.y * std::cos(roll);
        return pivot + Vec{v.x * std::cos(roll) - v.y * std::sin(roll),
                           y * std::cos(pitch) - v.z * std::sin(pitch),
                           y * std::sin(pitch) + v.z * std::cos(pitch)};
    }
    void fire(int pair, int volley, bool first)
    {
        Vec right = unit(cross(Y, look));
        float c = std::cos(wingTilt()), s = std::sin(wingTilt());
        for (int wing : {-1, 1})
        {
            auto it = std::find_if(feathers.begin(), feathers.end(), [](auto &f) { return f.age < 0; });
            if (it == feathers.end())
                return;
            auto &shot = *it;
            shot = {};
            shot.wing = wing;
            shot.age = 0;
            Vec local = launchPoint(pair, wing);
            shot.p = bird + right * (c * local.x - s * local.y) + Y * (s * local.x + c * local.y) +
                     look * local.z;
            shot.path.fill(shot.p);

            // Vary lead, line of approach and steering separately. Adjacent
            // feathers cross, climb and cut underneath each other. A stable
            // sequence makes a retry reproducible without a render-time RNG.
            int id = (volley * 5 + pair) * 2 + (wing > 0);
            shot.seed = (id + 1) * 2.399963f + round * 1.31f;
            float curve = std::sin(shot.seed), pace = std::cos(shot.seed * 1.73f);
            float bias = std::sin(shot.seed * .73f);
            // Mix both original silhouettes on each stroke and alternate
            // which wing leads with the faster, wider flat vanes.
            bool flat = ((pair + volley + (wing > 0)) & 1) != 0;
            shot.kind = flat ? Feather::Kind::Flat : Feather::Kind::Corkscrew;
            shot.lateral = wing * (12.f + 3.5f * pair + 5.f * bias) * (flat ? 1.28f : 1.f);
            shot.lift = 15.f * curve + 4.f * pace;
            shot.turn = (flat ? .056f : .078f) + .018f * curve + .004f * round;
            shot.speed = (flat ? 1.25f : 1.11f) + .12f * pace + .085f * round;
            shot.lead = flat ? .95f + .24f * bias : .67f + .46f * bias;
            shot.fuse = (flat ? 130 : 148) - 7 * round + int(10 * pace);
            Vec to = unit(sonic - shot.p);
            shot.across = unit(cross(Y, to), right);
            Vec cast =
                unit(to * .72f + shot.across * (shot.lateral * .035f) + Y * (shot.lift * .046f + .18f));
            shot.velocity = cast * (.64f * shot.speed);
            shot.right = unit(cross(Y, cast), right);
        }
        if (first)
            cue("bird/homing", .44f);
    }
    void projectiles(Vec old, const ArenaCollision *arena)
    {
        playerVelocity = lerp(playerVelocity, sonic - old, .25f);
        for (auto &shot : feathers)
        {
            if (shot.age < 0)
                continue;
            Vec before = shot.p;
            Vec previous = shot.tip();
            Vec to = sonic - before;
            float distance = len(to);
            // Commit the final stretch. A late direction or altitude change
            // beats a lead shot. A miss keeps moving until its own fuse expires.
            if (!shot.coasting &&
                ((shot.age > 15 && distance < (shot.flatVane() ? 17.f : 12.f) + 3.f * shot.lead &&
                  dot(to, shot.velocity) > 0) ||
                 shot.age >= shot.fuse - 10))
                shot.coasting = true;
            Vec aim = unit(shot.velocity);
            if (!shot.coasting)
            {
                float leadTime = std::min(40.f, distance / shot.speed) * shot.lead;
                Vec intercept = limit(sonic + playerVelocity * leadTime);
                float u = ease((distance - 14.f) / 38) * (1 - ease((shot.age - 21.f) / 50));
                float sweep = std::sin(shot.seed + shot.age * .092f);
                Vec offset = shot.across * (shot.lateral + 8 * sweep) +
                             Y * (shot.lift + 7 * std::cos(shot.seed + shot.age * .068f));
                Vec target = intercept + offset * u;
                target.y = std::max(4.5f, target.y);
                aim = unit(target - before, aim);
            }
            shot.steer(aim);
            shot.p += shot.velocity;
            ++shot.age;
            shot.path[shot.age % shot.path.size()] = shot.position();
            Vec tip = shot.tip();
            float surface = arena ? arena->contact(previous, tip, breakTick < 0) : 2.f;
            if (!arena && tip.y <= ground(tip))
                surface = 1;
            Vec at = lerp(previous, tip, surface);
            bool hit =
                swept(previous - old, at - lerp(old, sonic, surface), shot.flatVane() ? 1.13f : 1.38f);
            if (hit || surface <= 1 || shot.age >= shot.fuse)
            {
                fx(Effect::Detonate, at);
                if (tick - lastExplosion >= 5)
                {
                    cue("bird/explode", .30f);
                    lastExplosion = tick;
                }
                shot.age = -1;
                if (hit || len(at - sonic) < 4.8f)
                    damage(8, at);
                if (phase == Phase::Fall)
                    return;
            }
        }
    }
    void move(Pad p)
    {
        TitanFlight::stick(p.x, p.y);
        Vec f = view.manual ? view.forward() : unit(flat(bird - sonic), unit(flat(heading), -Z));
        Vec right = view.manual ? view.right() : cross(f, Y);
        if ((p.held & Boost) && std::hypot(p.x, p.y) < .15f && !parry && !hurt)
            p.y = 1;
        if (hurt)
        {
            view.velocity = {};
            sonic = limit(sonic + knock);
            knock = knock * .87f;
            heading = unit(bird - sonic, heading);
            return;
        }
        if (vulnerable() && pose >= 0)
        {
            p.x = 0;
            p.y = 0;
            view.velocity = {};
        }
        Vec input = f * p.y + right * p.x;
        if (len(input) > 1)
            input = unit(input);
        bool dash = (p.held & Boost) && len(input) > .1f && !parry;
        if (dash && !boosted)
        {
            cue("boost", .26f);
            boostStart = tick;
        }
        if (!dash && boosted)
            boostEnd = tick;
        boosted = dash;
        float level = vulnerable() ? bird.y : std::clamp(bird.y, 9.f, 19.f);
        if (view.manual)
        {
            // Same acceleration and boost ramp as the shield fight, at
            // the speed of this arena. Only movement or boost translates Sonic.
            float speed = .43f + .70f * (boostWeight + ((dash ? 1.f : 0.f) - boostWeight) * .18f);
            view.velocity += (input * speed - view.velocity) * .21f;
            Vec next = limit(sonic + view.velocity);
            view.velocity = next - sonic;
            sonic = next;
        }
        else
            sonic = limit(sonic + input * (dash ? 1.13f : .43f) + Y * ((level - sonic.y) * .032f));
        if (vulnerable() && distance() < 8.5f)
            sonic = bird + unit(sonic - bird, axis) * 8.5f;
        heading = unit(bird - sonic, heading);
        travel = input;
        if ((p.tap & Guard) && !recover && !dash && !vulnerable())
        {
            parrySide = (dives % 2) ? -1 : 1;
            parry = ParryTicks;
            parryAnim = 24;
            recover = 25;
            cue("swipe", .26f);
        }
    }
    // The first 90 D21 frames are X, X, spin kick and recovery. Buffer one full
    // chain, preserving order. Freeze at the two link poses for late follow-ups.
    void combo(Pad p)
    {
        if (charges == 3 && (p.tap & Triangle) && close())
        {
            enter(Phase::Rush);
            return;
        }
        if (boosted || !close())
        {
            clearCombo();
            return;
        }
        if (charges < 3 || finalRound())
        {
            if ((p.tap & Cross) && buffered < 2)
                ++buffered;
            else if ((p.tap & Circle) && buffered == 2)
                ++buffered;
        }
        auto startStrike = [&](int link) {
            links = link;
            wait = releaseTicks = 0;
            pose = (link - 1) * 16;
            if (link == 1)
                trailStarts[1] = trailStarts[2] = -1;
            trailStarts[link - 1] = tick;
            if (link == 1)
                hitsValid = true;
            cue(link == 3 ? ((voice++ % 2) ? "kick1" : "kick2") : link == 1 ? "punch1" : "punch2", .45f);
            cue("swipe", .33f);
        };
        if (pose < 0)
        {
            if (buffered)
                startStrike(1);
            return;
        }
        if (links < 3 && pose == links * 16 - 1)
        {
            if (buffered > links)
                startStrike(links + 1);
            else if (++wait > 26)
                clearCombo();
            return;
        }
        if (++pose >= ComboEnd)
        {
            clearCombo();
            return;
        }
        if (pose == 6 || pose == 20 || pose == 49 || pose == 61)
        {
            hitsValid = hitsValid && close() && vulnerable();
            if (!hitsValid)
                return;
            // Both punches and both Circle slashes land separately. A full
            // chain still takes 14% of the round, even across the collapse.
            comboDamage = std::min(100, comboDamage + (pose < 32 ? 3 : 4));
            hitFlash = 9;
            staggerTick = tick;
            staggerPower = pose < 32 ? .39f : .63f;
            cue(pose < 32 ? "impactS" : "impactL", .52f);
            if (pose == 49)
            {
                if (charges < 3)
                    ++charges;
                cue(charges == 3 ? "bird/damage2" : "bird/damage1", .53f);
            }
        }
    }
    Vec point(int i) const
    {
        float high = i % 2 ? 1.f : -1.f;
        float lane = std::sin(i * 2.0943951f + .6f);
        return origin + (side * lane + axis * std::sqrt(1.f - lane * lane)) * (-high * 13.f) +
               Y * (high * 6.6f);
    }
    bool finisher() const
    {
        return phase == Phase::Rush || phase == Phase::Down || phase == Phase::Results;
    }
    int slamAge() const
    {
        return phase == Phase::Rush ? frame - Slam : phase == Phase::Results ? Knockout : frame;
    }
    // landing_storm ends exactly where storm begins. Use the original
    // grounded wind-up and all four turns before the next flying stroke.
    int stormTime() const
    {
        return round == 0 && !timedRecovery ? 0 : (finalRound() ? 72 : 80);
    }
    int launchTime() const
    {
        return frame - std::max(0, stormTime() - 12);
    }
    float recovery(int age) const
    {
        return finalRound() ? 0.f : ease((age - RiseStart + 6.f) / 16);
    }
    // Compress the chest for a few frames. Release with a short, damped rebound
    // as the wings hit. The hip and chest scale share the same ground anchor.
    static float chest(int age)
    {
        float squash = ease((age + 3.f) / 4) * (1 - ease((age - 4.f) / 9));
        float settle = ease((age - 12.f) / 6) * (1 - ease((age - 18.f) / 10));
        return 1 - .29f * squash - .065f * settle;
    }
    Vec slamBird(int age) const
    {
        const float drop = sat(1 + age / float(Slam - Strike));
        float bounce = ease((age - 5.f) / 6) * (1 - ease((age - 11.f) / 7));
        float y = ground(origin) + 1.26f * chest(age) + .27f * bounce;
        if (!finalRound())
        {
            // Lift the chest first, then let the tail uncoil through the
            // vertical part of landing_storm without dragging on the floor.
            y += 3.1f * ease((age - RiseStart + 5.f) / 14) +
                 (14.64f - ground(origin)) * ease((age - RiseStart - 8.f) / 30);
        }
        return lerp(origin, flat(origin) + Y * y, drop * (.72f + .28f * drop));
    }
    Vec slamHero(int age) const
    {
        float drive = ease(1 + age / float(Slam - Strike));
        Vec onBack = slamBird(age) + axis * 1.58f + Y * (1.25f + (1.45f - .4f * drive) * chest(age));
        if (finalRound())
        {
            // Rise off the shoulder, arc around the fallen bird and coast
            // through the white fade. The arc starts at the planted glove.
            Vec exit = approach(origin, axis * 4.5f + side * 7.6f, 8.83f, 61.f);
            float t = std::max(0.f, age - 11.f) / 18.f;
            float glide = 1 - (1 + t) * std::exp(-t);
            float yaw = std::atan2(dot(exit, side), dot(exit, axis)) * glide;
            Vec out = axis * std::cos(yaw) + side * std::sin(yaw);
            float radius = 1.58f + (8.83f - 1.58f) * glide;

            // Let the first lift overshoot, sink, then catch the next
            // hover beat. Start it at the crest so the velocities match.
            float lift = ease((age - 6.f) / 28.f);
            float air = std::max(0.f, age - 34.f);
            float height = 8.f + (.4f + .42f * (1 - ease(air / 40))) * std::cos(air * .092f);
            return flat(origin) + out * radius +
                   Y * (onBack.y + (height - onBack.y) * lift + .4f * std::sin(Pi * lift));
        }
        float lift = ease((age - 6.f) / 26);
        float away = ease((age - 15.f) / 65.f);
        Vec exit = approach(origin, axis, 27.2f, 59.f) * 23.f;
        return lerp(flat(onBack), flat(origin) + exit, away) +
               Y * (onBack.y + (12.f - onBack.y) * lift + 2.7f * std::sin(Pi * lift));
    }
    Vec rushPos(int t) const
    {
        if (t < PassStart)
            return lerp(heroStart, point(0), ease(t / float(PassStart)));
        if (t < Climb)
        {
            int a = (t - PassStart) / PassTicks;
            float q = float((t - PassStart) % PassTicks) / PassTicks;
            Vec delta = point(a + 1) - point(a);
            // Each diagonal cuts the center, with a short banking turn at either end.
            Vec pivot = (point(a + 1) + point(a)) * .5f;
            return pivot - delta * (.5f * std::cos(Pi * q)) + (origin - pivot) * std::sin(Pi * q);
        }
        if (t < Apex)
            return lerp(point(Passes), origin + Y * 26.f, ease(float(t - Climb) / (Apex - Climb))) +
                   side * (6 * std::sin((t - Climb) * Pi / (Apex - Climb)));
        if (t < Strike)
        {
            float q = float(t - Apex) / (Strike - Apex);
            return lerp(origin + Y * 26.f, slamHero(Strike - Slam), q * q);
        }
        return slamHero(t - Slam);
    }
    void rush()
    {
        sonic = rushPos(frame);
        heading = unit(rushPos(frame + 1) - rushPos(frame - 1), -Y);
        if (frame >= PassStart && frame < Climb)
        {
            int local = (frame - PassStart) % PassTicks;
            if (!local)
                cue("bird/whoosh", .35f);
            if (local == PassTicks / 2)
            {
                ++passHits;
                fx(Effect::Hit, origin);
                hitFlash = 5;
                staggerTick = tick;
                staggerPower = .43f;
                cue("impactL", .47f);
            }
        }
        if (frame == Apex - 9)
            cue("triangle_fx", .49f);
        if (frame >= Apex)
            look = unit(lerp(look, axis, ease(float(frame - Apex) / (Strike - Apex))));
        if (frame == Strike)
            cue("impactXL", .58f);
        if (frame >= Strike)
            bird = slamBird(frame - Slam);
        if (frame == Slam)
        {
            if (finalRound())
                finishTime = tick;
            enter(Phase::Down);
            hitFlash = 4;
        }
    }
    void down()
    {
        bird = slamBird(frame);
        sonic = slamHero(frame);
        heading = unit(lerp(-Y, unit(bird - sonic), ease((frame - 6.f) / 21)));
        if (frame == 2)
            contactStop = 2;
        if (!finalRound() && frame == RiseStart + 8)
            cue("bird/storm1", .51f);
        if (!finalRound() && frame >= Recover)
        {
            ++round;
            heading = -axis;
            enter(Phase::Ignite);
        }
        else if (finishTime && frame >= Knockout)
            enter(Phase::Results);
    }
    // Prefer a nearby patch of level paving when the knockback would
    // put Sonic astride the step around the recessed mosaic.
    void findLanding(const ArenaCollision &arena)
    {
        auto height = [&](Vec p) {
            float t = arena.contact(flat(p) + Y * 2.f, flat(p) - Y * 2.f);
            return t <= 1 ? 2.f - 4.f * t : ground(p);
        };
        Vec center = flat(target);
        Vec radialDir = unit(center);
        float best = 1.e6f;
        for (float offset : {0.f, -1.5f, 1.5f, -3.f, 3.f, -4.5f, 4.5f, -6.f, 6.f})
        {
            Vec p = center + radialDir * offset;
            if (len(p) > 59.f)
                continue;
            float low = height(p), high = std::max(low, arena.surfaceTop(p, 1.12f));
            for (int i = 0; i < 12; i++)
            {
                float y = height(p + radial(i * Pi / 6) * 1.22f);
                high = std::max(high, y);
                low = std::min(low, y);
            }
            float cost = high - low + .0015f * std::abs(offset);
            if (cost < best)
            {
                best = cost;
                target = p + Y * high;
            }
            if (best < .009f)
                break;
        }
    }
    float retryFade() const
    {
        return phase == Phase::Fall ? ease((frame - RetryFade) / 29.f) : 0.f;
    }
    void fall(const ArenaCollision *arena)
    {
        if (frame == 1 && arena)
            findLanding(*arena);
        float age = float(frame - Land);
        float u = sat(frame / float(Land));
        // Accelerate to impact, carry a little sideways momentum into
        // the landing, and dissipate the rebound before the retry fade.
        float slide = sat(frame / float(Land + 9));
        sonic = lerp(flat(heroStart), flat(target), 1 - (1 - slide) * (1 - slide));
        float bounce = ease((age - 2) / 4) * (1 - ease((age - 6) / 6));
        sonic.y = target.y + .23f + (heroStart.y - target.y - .23f) * (1 - u * u) + .13f * bounce;
        if (frame == Land)
        {
            fx(Effect::Landing, flat(sonic) + Y * target.y);
            cue("impactL", .40f);
            contactStop = 2;
        }
        if (frame >= RetryTime)
            *this = Fight{};
    }
    Vec travel{};
    void updateAnimation()
    {
        float planar = std::hypot(heading.x, heading.z);
        TitanFlight::turn(tick, std::atan2(-heading.x, -heading.z), std::atan2(heading.y, planar), planar,
                          flightYaw, flightPitch);
        Vec right{std::cos(flightYaw), 0, -std::sin(flightYaw)};
        Vec front = cross(Y, right);
        Vec forward = front * std::cos(flightPitch) + Y * std::sin(flightPitch);
        TitanFlight::weights(dot(travel, right), dot(travel, cross(right, forward)), dot(travel, forward),
                             bank, ascend, speed);
        TitanFlight::boost(boosted, boostWeight);
    }
    // Sweep both moving actors. The breast, head and inner wing flames
    // hurt on contact. The dive and its fly-through own a separate parry hit.
    void orbitContact(Vec oldPlayer, Vec oldBird, Vec oldLook)
    {
        Vec a = oldPlayer - oldBird, b = sonic - bird;
        auto touch = [&](Vec from, Vec to, float radius) { return swept(a - from, b - to, radius); };
        if (touch({}, {}, 5.5f) || touch(oldLook * 4.8f, look * 4.8f, 2.85f))
            damage(BodyDamage, bird);
        else
            for (float sign : {-1.f, 1.f})
            {
                auto wing = [&](Vec forward) { return cross(Y, forward) * (4.2f * sign) + Y + forward; };
                if (touch(wing(oldLook), wing(look), 2.7f))
                {
                    damage(BodyDamage, bird + wing(look));
                    break;
                }
            }
    }
    void advance(Pad p, const ArenaCollision *arena = nullptr)
    {
        soundCount = 0;
        if (phase == Phase::Results)
            return;
        if (contactStop)
        {
            --contactStop;
            return;
        }
        if (releaseTicks)
            --releaseTicks;
        if (parried)
            --parried;
        travel = {};
        ++tick;
        ++frame;
        for (auto *v : {&parry, &parryAnim, &recover, &invulnerable, &hurt, &hitFlash})
            if (*v)
                --*v;
        Vec old = sonic, oldBird = bird, oldLook = look;
        bool flying = phase == Phase::Orbit || phase == Phase::Bank || phase == Phase::Dive ||
                      phase == Phase::Turn || vulnerable();
        if (flying || phase == Phase::Recoil)
            view.update(p, unit(bird - sonic, heading));
        if (flying)
            move(p);
        else
            boosted = false;
        bool circling = phase == Phase::Orbit || phase == Phase::Bank;
        if (circling)
            projectiles(old, arena);
        switch (phase)
        {
        case Phase::Arrival:
            if (frame == 14)
                cue("bird/flap2", .22f);
            if (frame == 52)
                cue("bird/whoosh", .31f);
            if (frame == Roar - RoarLead)
                cue("bird/roar", 1.12f);
            if (frame == Roar)
                cue("shockwave", .72f);
            if (frame >= IntroTime)
                enter(Phase::Ignite);
            break;
        case Phase::Ignite: {
            // Start the retreat on the downstroke. Let the motion turn into
            // the tangent of the orbit without stopping or flipping the body.
            int launch = launchTime();
            float t = float(launch - IgniteTime);
            float progress = ease((launch - 22.f) / (IgniteTime - 22));
            float yaw = orbitRate() * t * progress;
            Vec out = origin * std::cos(yaw) + cross(Y, origin) * std::sin(yaw);
            float height = orbitHeight(t) + 5.f * std::sin(progress * Pi);
            bird = lerp(start, out * Rim + Y * height, progress);
            if (stormTime())
            {
                float key = 50.f * frame / stormTime();
                bird += Y * (5.6f * ease(key / 31.f) * (1 - ease((key - 34.f) / 16)));
            }
            if (stormTime())
                spinWave(arena);
            Vec exit = unit(cross(Y, origin) - origin * .33f);
            float angle = std::atan2(dot(cross(face, exit), Y), dot(face, exit));
            float turn = angle * ease((launch - 33.f) / (IgniteTime - 33)) + yaw;
            look = face * std::cos(turn) + cross(Y, face) * std::sin(turn);
            if (launch == 27)
                cue("bird/flap1");
            if (launch >= IgniteTime)
                enter(Phase::Orbit);
            break;
        }
        case Phase::Orbit: {
            float yaw = std::atan2(origin.x, origin.z) + frame * orbitRate();
            Vec out = radial(yaw);
            bird = out * Rim + Y * orbitHeight(float(frame));
            look = unit(cross(Y, out) - out * .33f);
            if (frame >= orbitTime())
                enter(Phase::Bank);
            break;
        }
        case Phase::Bank:
            bankIn();
            break;
        case Phase::Dive: {
            float f = frame / float(diveTime());
            // Contact is at the front of the model. Reach it continuously
            // instead of warping the body backwards on the impact frame.
            look = unit(sonic - start, look);
            bird = lerp(start, sonic - look * Contact, f * (Entry + (1 - Entry) * f * f));
            if (frame == diveTime() - CameraLead)
            {
                // Pick the open side before the camera starts moving.
                passSide = dot(cross(Y, look), flat(sonic)) < 0 ? -1.f : 1.f;
            }
            if (frame == diveTime())
            {
                ++dives;
                if (parry)
                {
                    ++guards;
                    cue("parry", .74f);
                    fx(Effect::Parry, sonic);
                    parry = 0;
                    parried = 24;
                    contactStop = 3;
                }
                else
                    damage(22, bird - look);
                if (phase != Phase::Fall)
                    enter(lastParry() ? Phase::Recoil : Phase::Turn);
            }
            break;
        }
        case Phase::Turn:
            turn(sonic - old);
            break;
        case Phase::Recoil: {
            // The counter checks the chest first. The wings flare as the
            // remaining lift carries the Phoenix up and the fire dies out.
            float push = 1 - ease(1 - frame / 17.f);
            float rise = ease(frame / 16.f) * (1 - ease((frame - 16.f) / (RecoilTime - 16)));
            bird = lerp(start, target, push) + Y * (2.6f * rise);
            stepBack(ease(frame / 26.f), 10, target.y);
            // Allow a slightly early press. A held button from the dive
            // cannot attack, and the shield must be completely out first.
            if (frame >= RecoilTime - 6 && (p.tap & Cross))
                queuedCross = true;
            if (frame >= RecoilTime)
            {
                enter(Phase::Collapse);
                if (queuedCross)
                    p.tap |= Cross;
                queuedCross = false;
                combo(p);
            }
            break;
        }
        case Phase::Collapse:
        case Phase::Exposed:
            // The window starts when the flames go out. A launched
            // Triangle commits before this deadline and always plays out.
            if (tick - tiredStart >= BurnoutTicks)
            {
                enter(Phase::Ignite);
                break;
            }
            // The collapse is a pose transition. Player control, combo
            // timing and earned charges continue across its final frame.
            if (phase == Phase::Collapse && frame >= CollapseTime)
                enter(Phase::Exposed);
            bird.y = hoverHeight + hover().lift;
            look = unit(lerp(look, unit(flat(sonic - bird)), .055f));
            combo(p);
            break;
        case Phase::Rush:
            rush();
            break;
        case Phase::Down:
            down();
            break;
        case Phase::Fall:
            fall(arena);
            break;
        case Phase::Results:
            break;
        }
        if (circling && phase != Phase::Fall)
            orbitContact(old, oldBird, oldLook);
        airspeed += (len(bird - oldBird) - airspeed) * .18f;
        featherPhase = std::fmod(featherPhase + .088f + .05f * std::min(airspeed, 2.5f), 2 * Pi);
        airflow[tick & 15] = look;
        if (phase == Phase::Orbit)
        {
            int stroke = frame % wingPeriod();
            if (stroke == 2 * pairInterval())
                cue("bird/flap2", .31f);
            if (frame / wingPeriod() < volleys() && stroke % pairInterval() == 0)
            {
                int pair = stroke / pairInterval() - 2;
                int first = finalRound() ? 0 : 1;
                if (pair >= first && pair < first + 3 + round)
                    fire(pair, frame / wingPeriod(), pair == first);
            }
        }
        // Advance once per simulation tick, including the first connected
        // slash. Triangle spends the glow immediately, as in the shield fight.
        gold = vulnerable() ? TitanFlight::readyGlow(gold, charges >= 3) : 0.f;
        updateAnimation();
    }
};

struct Session
{
    Fight fight{};
    unsigned previous = 0, edges = 0;
    static constexpr double HalfTick = .5 * TitanFlight::StepWindow::Tick;
    double accumulator = HalfTick;
    bool japanese = false;
    void suspend(unsigned buttons)
    {
        previous = buttons;
        edges = 0;
        accumulator = HalfTick;
    }
    template <class Audio>
    void update(Pad pad, double dt, Audio &audio, const ArenaCollision *arena = nullptr)
    {
        if ((pad.held & Blur) || fight.phase == Phase::Results)
        {
            suspend(pad.held);
            return;
        }
        edges |= pad.held & ~previous;
        previous = pad.held;
        const double elapsed = std::clamp(dt, 0., .1);
        accumulator += elapsed;
        const TitanFlight::StepWindow window(elapsed);
        double due = window.first();
        while (accumulator >= due)
        {
            due = window.next();
            pad.tap = edges;
            edges = 0;
            fight.advance(pad, arena);
            if (!fight.tick)
                audio.reset();
            for (int i = 0; i < fight.soundCount; i++)
                audio.play(fight.sounds[i], japanese);
            accumulator -= TitanFlight::StepWindow::Tick;
        }
    }
};
} // namespace Phoenix
