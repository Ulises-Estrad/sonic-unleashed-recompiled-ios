// Gameplay is simulated at 60 Hz in the actual shield scene's coordinate system.
static float length3(V a)
{
    return XMVectorGetX(XMVector3Length(a));
}
static float dot3(V a, V b)
{
    return XMVectorGetX(XMVector3Dot(a, b));
}
static V unit(V a)
{
    return XMVector3Normalize(a);
}
static bool sweep(V a, V b, V c, float r)
{
    V d = b - a;
    return length3(a + d * sat(dot3(c - a, d) / max(.000001f, dot3(d, d))) - c) <= r;
}
// Return distance along the projected limb's ray to the first surface it
// touches. The glove / boot grows between the two simulation samples.
static float strikeEntry(V start, V dir, float distance, V eye, float from, float to)
{
    V delta = start - eye;
    float c = dot3(delta, delta) - from * from;
    if (c <= 0)
        return 0.f;
    if (distance < .00001f)
        return FLT_MAX;
    float growth = (to - from) / distance;
    float a = 1.f - growth * growth, b = dot3(delta, dir) - from * growth;
    float discriminant = b * b - a * c;
    if (b >= 0 || discriminant < 0)
        return FLT_MAX;
    float d = c / (-b + sqrtf(discriminant));
    return d <= distance ? d : FLT_MAX;
}
static constexpr int MaxBoss = 9600, RequiredKicks = 3, ParryTicks = 15, BurstTicks = 148, LaunchTicks = 46, FallTicks = 112;
static constexpr int SwipeTicks = 12;
static constexpr int ResetOut = 30, ResetBlack = 44, ResetIn = 33;
static constexpr int WinFade = 44, WinHold = 40;
static constexpr int EventStart = 116 + WinFade + WinHold - BurstTicks;
// The Inspire scene runs from 0 through 254 at 30 Hz. Hold the last
// completely white frame briefly while passing control to stage success.
static constexpr int EventTicks = 254 * 2, WinRelease = EventStart + EventTicks + 12;
// The nearest farwall is 160.2 units from the eye. Reserve space for the
// backdrop and follow camera. Ceiling outcrops drop from 25 to 11 at the rim.
static constexpr float Edge = 136.f, Near = 23.f, PlayerRadius = .034f;
static constexpr float EyeRadius = 2.04f, LaserRadius = 1.4f, BeamReach = Edge + 8.f;
static constexpr int BeamTicks = 210; // 3.5 seconds at 60 simulation ticks/s
static constexpr float FlightSpeed=.176f, BoostSpeed=.569f, BeamSpeed=.454f;
static_assert(FlightSpeed < BeamSpeed && BeamSpeed < BoostSpeed);
#include "titan_terrain.inl"
static V insideStage(V origin, V at)
{
    V offset=at-origin;
    float planar=length3(XMVectorSetY(offset,0));
    float limit=21.f - 7.f*ease((planar-46.f)/18.f) - 8.f*ease((planar-100.f)/20.f);
    offset=XMVectorSetY(offset,clamp(XMVectorGetY(offset),-17.f,limit));
    float d=length3(offset);
    if(d<.001f) return origin+v(0,0,12.5f);
    return origin+offset*(clamp(d,12.5f,Edge)/d);
}
enum Attack
{
    Rest = -1,
    Claw = 0,
    Rocks = 6,
    Laser = 7,
    Roar = 11
};
struct Hit
{
    int age, length, impact, dmg, side;
    bool kick, big, landed;
    V start, dir, contact, across;
    float stopped = 1.f;
    int group = 0, jab = 0;
    bool credited = false;
    V surface = v();
    int connectedAt = -1;
    float reach() const { return kick ? 24.f : 21.f; }
    float progress(float tick) const
    {
        const float u = sat(tick/float(impact));
        // The first six source ticks of Sundial form the arc behind the player.
        return stopped * (kick ? sat((14*u-6.f)/8.f) : powf(u,2.12f));
    }
    V point(int tick) const { return landed ? contact : start + dir * (reach()*progress(tick)); }
    float size(float d) const { return (kick ? 1.65f : 1.1f) * (.052f + 1.02f*d); }
};
// A moving segment and a moving player are tested in the same relative frame.
// Claw tips can travel several body widths in one simulation tick.
struct ClawPose
{
    V joints[22]{}; // wrist, palm, five chains of four joints
    static int parent(int i) { return i < 2 ? 0 : (i - 2) % 4 == 0 ? 1 : i - 1; }
    static float radius(int i) { return i < 2 ? .94f : (i - 2) % 4 == 3 ? .20f : .36f; }
    bool touches(const ClawPose &prev, V before, V after) const
    {
        for (int i = 0; i < 22; i++)
        {
            int base = parent(i);
            float rad = radius(i) + PlayerRadius;
            for (int j = 0; j <= 5; j++)
            {
                float t = j * .2f;
                if (sweep(mix(prev.joints[base], prev.joints[i], t) - before,
                          mix(joints[base], joints[i], t) - after, v(), rad))
                    return true;
            }
        }
        return false;
    }
};
struct Rock
{
    V pos = v(), speed = v();
    float radius = 0;
    int age = 0, broken = 0;
    bool passed = false;
};
struct Seeker
{
    V pos, speed, trail;
    int age = 0;
    float radius = 2.68f * .049f;
    bool passed = false;
};
struct Battle
{
    struct Impact
    {
        V at = v(), dir = v(), right = v();
        int tick = -100, side = 1, jab = 0;
        bool kick = false, heavy = false, burst = false;
    };
    Impact impacts[10]{};
    unsigned impactCursor = 0;
    int t = 0, hp = 100, boss = MaxBoss, combo = 0, chain = 0, move = 0, counter = 0, parry = 0, pcd = 0,
        stun = 0, parried = 0, dead = 0, win = 0;
    float eventSubtick = 0;
    // Zero while playable. The world changes only beneath a fully black frame.
    int retryFrame = 0;
    void requestRetry() { if (!retryFrame && !dead && !win) retryFrame=1; }
    float blackout() const
    {
        if (dead) return ease((dead-(FallTicks-ResetOut))/float(ResetOut));
        if (!retryFrame) return 0.f;
        if (retryFrame<ResetOut) return ease(float(retryFrame)/ResetOut);
        return 1.f-ease((retryFrame-ResetOut-ResetBlack)/float(ResetIn));
    }
    int volley = 0, cooldown = 0, buffer = 0, beat = 0, kind = Rest, left = 0, duration = 0, idle = 46,
        freeze = 0, stagger = 0, flash = 0, flight = 0, contacts = 0, swings = 0;
    int closeTicks = 0, special = 0, charge = 0, swat = 0, armIndex = 0, throwCount = 0;
    int blockedAt = -100;
    bool wasClose = false;
    int closeMoves = 0;
    int voiceReady = 0;
    unsigned voiceCount[4]{};
    void landedSound(Audio &a, bool heavy, bool kick, int jab = 2)
    {
        // Save the largest transient for a connected spin or counter.
        if (!kick && jab < 3)
            a.play("impactS", jab ? .31f : .28f, jab ? .10f : -.10f);
        else if (heavy)
            a.play("impactXL", .49f);
        else
            a.play("impactL", kick ? .43f : .39f);
    }

    void voice(Audio &a, int group)
    {
        // Damage has its own bank and can interrupt an attack. Voice choices
        // never consume the random stream used for enemy moves.
        if (group < 2 && t < voiceReady)
            return;
        static constexpr const char *bank[3][2] = {
            {"punch1","punch2"}, {"kick1","kick2"}, {"hurt1","hurt2"}};
        a.play(bank[group][voiceCount[group]++ % 2], group == 2 ? .53f : .39f);
        // The longest punch grunt lasts 12 ticks. Leave four ticks of air
        // before the kick, even when both punches were already buffered.
        voiceReady = t + (group == 2 ? 42 : group == 0 ? Rig::KickStart : 30);
    }
    int links = 0, linkWait = 0, quick = 0, swatSide = 1;
    static constexpr int LinkWindow = 26, RepeatWindow = 14;
    float flightYaw = 0, flightPitch = 0, bossYawStep = 0;
    float facing = 0, angle = 0, pitch = 0, turn = 0, tilt = 0, ascend = 0, boost = 0, z = 18, lean = 0,
          zoom = 0, pan = 0, kickback = 0, thrust = 0, gold = 0;
    V lensOffset = v();
    int boostStart = -1, boostEnd = -100;
    bool spent = false, repelled = false, boosting = false, pendingParry = false;
    vector<Hit> hits;
    // Direct XXO. Stop at the end of each punch until the next input is accepted.
    // The visual release is independent of any projections already in flight.
    int poseTick = -1, releaseTicks = 0;
    // A held link pose must not keep a trail alive. Use the simulation
    // tick of each accepted strike, independent of the pose cursor.
    int trailStarts[3] = {-1, -1, -1};
    float poseWeight() const
    {
        if (poseTick < 0) return 0.f;
        if (releaseTicks) return ease(releaseTicks / 6.f);
        return ease((Rig::ComboFrames-poseTick)/6.f);
    }
    void cancelMotion()
    {
        if (poseTick >= 0 && !releaseTicks)
            releaseTicks = min(6,Rig::ComboFrames-poseTick);
        links=linkWait=buffer=0;
    }
    void tickMotion()
    {
        if (poseTick < 0) return;
        if (releaseTicks)
        {
            if (!--releaseTicks) poseTick=-1;
            return;
        }
        const int end=links==1 ? Rig::PunchFrames-1 : links==2 ? Rig::KickStart-1 : Rig::ComboFrames-1;
        if (poseTick < end) ++poseTick;
        else if (end==Rig::ComboFrames-1) poseTick=-1;
        else if (linkWait<=1 && !buffer) cancelMotion();
    }
    vector<Rock> stones;
    static constexpr int VolleyCount = 4, MinSpacing = 20, MaxSpacing = 34;
    int nextPair = 0, pairGap = 0, recover = 115;
    float nextRockRadius = 3.2f;
    V throwOrigin(int side = 1) const
    {
        V offset = v(side ? -2.f : 2.f, volley % 2 ? 2.f : -1.f, 3.8f);
        return hands[side] + XMVector3TransformNormal(offset, rot(0, facing, 0));
    }
    float stagedRadius() const
    {
        if (kind != Rocks || volley >= VolleyCount || z <= Near)
            return 0;
        float wind = volley ? ease((pairGap - (left + nextPair)) / (pairGap - 1.f))
                            : ease((duration - left) / 36.f);
        return nextRockRadius * wind * ease((z - Near) / 1.4f) * (1 - ease(special / 14.f));
    }
    V eye = v(0, 2.4f, -3), pos = eye + v(0, -.7f, 18), velocity = v(), forward = v(0, 0, -1),
      right = v(1, 0, 0), up = v(0, 1, 0);
    V target = v(), hand = v(), contact = v(), muzzle = v(), launchFrom = v(), launchTo = v(),
      burstStart = v(), burstDir = v(), burstRight = v();
    V eyes[7]{}, hands[6]{}, laserDirection = v();
    M bodyFrame = XMMatrixIdentity();
    ClawPose claw{};
    using PoseFn = void (*)(Battle &);
    PoseFn pose = nullptr;
    static constexpr int LooseCount = 126;
    bool shattered[LooseCount]{};
    float driftRadius(int j) const
    {
        return 1.38f + .22f * ((j * 7 + j / 18) % 8);
    }
    V drift(int j, int tick) const
    {
        // Offset successive rings so a straight path meets several different gaps.
        int layer = j / 18, k = j % 18;
        float phase = tick * .0025f + 1.71f * j;
        float a = XM_2PI * (k + .41f + layer * .382f) / 18 + .047f * sinf(phase);
        float r = 32.f + layer * 15.4f + 3.6f * cosf(phase);
        float height = ((k * 5 + layer * 3) % 9 - 3) * 3.34f + 2.18f * sinf(phase);
        height = min(height, 15.f - 9.5f * ease((r-99)/21));
        return eye + v(sinf(a) * r, height, cosf(a) * r);
    }
    V beamAxis() const
    {
        // The rendered cylinder and the damage sweep always use the same axis.
        if (kind == Laser && left <= 0 && dot3(laserDirection, laserDirection) > .5f)
            return laserDirection;
        V line = target - muzzle;
        return length3(line) > .1f ? unit(line) : v(sinf(facing), 0, cosf(facing));
    }
    V beamStart() const { return muzzle + beamAxis() * EyeRadius; }
    bool beamTouches(V prev, V now) const
    {
        // Clip the flight segment to the finite cylinder, then sweep in
        // the plane perpendicular to its axis. The dim outer glow is harmless.
        const float radius = beamRadius();
        if (radius <= .01f)
            return false;
        V axis = beamAxis(), p = prev - beamStart(), d = now - prev;
        float z = dot3(p, axis), dz = dot3(d, axis);
        float lo = 0.f, hi = 1.f;
        if (fabsf(dz) > .000001f)
        {
            float a = (-PlayerRadius - z) / dz, b = (BeamReach + PlayerRadius - z) / dz;
            lo = max(lo, min(a, b));
            hi = min(hi, max(a, b));
            if (lo > hi)
                return false;
        }
        else if (z < -PlayerRadius || z > BeamReach + PlayerRadius)
            return false;
        p -= axis * z;
        d -= axis * dz;
        float f = clamp(-dot3(p, d) / max(1.e-10f, dot3(d, d)), lo, hi);
        return length3(p + d * f) <= radius + PlayerRadius;
    }
    vector<Seeker> seekers;
    static constexpr int Heads = 7;
    int shots = 0, shotDelay = 0, fired = 0, headIndex = 0, spray = 0, safe = 0;
    int nextHiss = 0, nextStone = 0;
    int flare[Heads]{};
    float unfurl = 0;
    V hydra(int j) const
    {
        float phase = j * 1.83f + .031f * t;
        float a = (j - 3) * .605f;
        V tip = v(sinf(a) * (14.7f + .9f * cosf(phase)), 1.8f + 10.8f * cosf(a) + .9f * sinf(phase),
                  -1.8f + 1.6f * sinf(phase * .75f) - .9f * sinf(flare[j] * XM_PI / 14.f));
        V folded = v(2.5f * sinf(a), -5.8f, -5.f);
        return eye + XMVector3TransformNormal(mix(folded, tip, ease(unfurl)), rot(0,facing,0));
    }
    float beamRadius() const
    {
        return LaserRadius * ease((3 - left) / 4.f) * ease((left + BeamTicks) / 15.f);
    }
    int nearestArm() const
    {
        int best = 0;
        for (int i = 1; i < 6; ++i)
            if (length3(hands[i] - pos) < length3(hands[best] - pos))
                best = i;
        return best;
    }
    bool arriving = false;
    int approach = 0;
    float shieldFov = 0;
    float handoffFov(float target) const
    {
        // This is the vertical lens after aspect correction, as rendered on
        // entry. The homing camera opens to 70 degrees on the last head.
        if (!arriving || approach <= 0 || shieldFov <= 0 || fabsf(shieldFov-target)<.01f)
            return target;
        return std::lerp(shieldFov,target,ease(t/(.82f*approach)));
    }
    V from = v(), startView = v(0, 0, -1), startUp = v(0, 1, 0), approachEnd = v();
    V entryQ = XMQuaternionIdentity(), endQ = XMQuaternionIdentity();
    void enter(M world)
    {
        // Read the last shield follow camera before installing any combat matrices.
        V cam = XMVectorSetW((world.r[3] - v(0, 471, -940)) * .049f, 0);
        startView = unit(-world.r[2]);
        startUp = unit(world.r[1]);
        from = cam + startView * .294f - startUp * .046f;
        V delta = from - eye;
        if (!isfinite(length3(delta)) || length3(delta) < 2 || length3(delta) > 300)
        {
            approach = -1;
            return;
        }
        float yaw = atan2f(XMVectorGetX(delta), XMVectorGetZ(delta));
        angle = facing = flightYaw = yaw;
        approachEnd = eye + XMVector3TransformNormal(v(0, -.68f, 18), rot(0, yaw, 0));
        entryQ = XMQuaternionNormalize(XMQuaternionRotationMatrix(world));
        endQ = XMQuaternionRotationRollPitchYaw(0, yaw, 0);
        // Leave time to see the barrier draw inward. A longer approach
        // keeps the same gentle lift and landing even on the practice path.
        approach = clamp(118 + int(length3(approachEnd - from) * .58f), 132, 183);
        arriving = true;
        pos = from;
        forward = startView;
        up = startUp;
        right = unit(world.r[0]);
        boost = .42f;
    }
    float shieldHP = 100.f;
    // Keep the outgoing native debris timing independent of the shell.
    int clearTicks() const { return min(18, max(15, approach / 2)); }
    int shellTicks() const { return approach * 9 / 10; }
    float fieldGrowth(int index) const
    {
        if (!arriving || approach <= 0) return 1.f;
        int first = clearTicks();
        int span = max(1, approach - first);
        // Stagger neighbours without consuming attack RNG. The field is solid
        // by the first controllable tick, even for the shortest orbit entry.
        int delay = ((13 * index) % 17) * min(12, span / 4) / 16;
        return ease(float(t - first - delay) / max(1, span - delay - 3));
    }
    float healthDisplay(float previous) const
    {
        if (!approach)
            return shieldHP;
        if (arriving && approach > 0)
        {
            float u = ease(float(t-2) / max(1, shellTicks()-2));
            return std::lerp(shieldHP, 100.f, u);
        }
        return std::lerp(previous, float(hp), .24f);
    }
    void handoff()
    {
        const float progress = float(++t) / approach;
        // Ease acceleration into the flight path before passing near-camera debris.
        const float smooth = progress*progress*progress*(10+progress*(6*progress-15));
        const float u = std::lerp(ease(progress),smooth,.81f);
        auto rotation = XMMatrixRotationQuaternion(XMQuaternionSlerp(entryQ, endQ, ease(progress * 1.18f)));
        forward = -rotation.r[2];
        right = rotation.r[0];
        up = rotation.r[1];
        // Lift into the glide and settle into hover with zero end velocity.
        pos = mix(from, approachEnd, u) + v(0, 1.28f * u * (1 - u), 0);
        z = length3(pos - eye);
        boost = .42f * (1 - ease((progress - .22f) / .73f));
        if (t >= approach)
        {
            arriving = false;
            boost = 0;
        }
    }
    unsigned seed = 0;
    int random(int a, int b)
    {
        seed = 1664525u * seed + 1013904223u;
        return a + int((seed >> 8) % (b - a + 1));
    }

    void reset(Audio &a)
    {
        auto fn = pose;
        *this = Battle();
        pose = fn;
        seed = uint32_t(titanMillis()) | 1;
        a.clear();
    }
    void retry(Audio &a)
    {
        reset(a);
        approach = -1;
    }
    void damage(int amt, V where, bool finish = false, const Hit *hit = nullptr)
    {
        boss = max(finish ? 0 : 1, boss - amt);
        flash = 7;
        contact = where;
        // A second jab must not teleport the first jab's sparks to the
        // new contact. Keep a short independent, world-space history.
        Impact &fx = impacts[impactCursor++ % 10];
        if (hit)
            fx = {where, hit->dir, hit->across, t, hit->side, hit->jab,
                  hit->kick, hit->big && (hit->kick || hit->jab == 3), false};
        else
            fx = {where, forward, right, t, t % 3 ? -1 : 1, 2, false, true, special > 0};
    }
    void clearActions()
    {
        pendingParry = false;
        combo = chain = move = counter = buffer = parry = links = linkWait = quick =
            swat = 0;
        hits.clear();
        cancelMotion();
    }
    void orient()
    {
        M r = rot(pitch, angle, 0);
        forward = -r.r[2];
        right = r.r[0];
        up = r.r[1];
    }
    void fly(Audio &a, unsigned btn, float dx, float dy, float rx, float ry)
    {
        auto stick = [](float &x, float &y) {
            float n = hypotf(x, y), m = sat((n - .145f) / .855f) / max(.001f, n);
            x *= m;
            y *= m;
        };
        stick(dx, dy);
        stick(rx, ry);
        // Retain the chosen world-space aim on stick release. Nothing reads
        // the boss position into the attack or right-stick basis in free flight.
        turn += (rx * (.014f + .043f * fabsf(rx)) - turn) * .29f;
        tilt += (ry * (.011f + .030f * fabsf(ry)) - tilt) * .29f;
        angle -= turn;
        pitch = clamp(pitch + tilt, -1.545f, 1.545f);
        orient();
        bool fast = (btn & 16) && !stun && !parry;
        if (fast && !boosting)
        {
            boostStart = t;
            a.play("boost", .19f);
        }
        if (!fast && boosting)
            boostEnd = t;
        boosting = fast;
        boost += ((fast ? 1.f : 0.f) - boost) * .18f;
        if (fast && hypotf(dx, dy) < .15f)
            dy = 1;
        if (stun)
            dx = dy = 0;
        velocity += ((right * dx + forward * dy) * std::lerp(FlightSpeed,BoostSpeed,boost) - velocity) * .21f;
        V wanted = stun ? mix(launchFrom, launchTo, 1 - powf(float(stun - 1) / (LaunchTicks - 1), 2.24f))
                        : pos + velocity;
        V next = insideStage(eye,wanted);
        V slide = arenaTerrain.move(pos,next);
        if(!stun && length3(slide-next)>.0001f)
            velocity=slide-pos;
        pos = insideStage(eye,slide);
        V offset = pos - eye;
        z = length3(offset);
        float yaw = atan2f(XMVectorGetX(offset), XMVectorGetZ(offset));
        // Camera-relative controls stay untouched. Project the flight vector
        // into the radial, boss-facing frame for the six movement clips.
        float planar = hypotf(XMVectorGetX(offset), XMVectorGetZ(offset));
        if (!t || t == 1) flightYaw = yaw;
        else if (planar > .05f)
            flightYaw += clamp(remainderf(yaw-flightYaw, XM_2PI), -.13f, .13f);
        float elevation = atan2f(-XMVectorGetY(offset), planar);
        flightPitch = t <= 1 ? elevation : flightPitch+clamp(elevation-flightPitch, -.105f, .105f);
        M axes = rot(flightPitch, flightYaw, 0);
        V travel = right * dx + forward * dy;
        lean += clamp((dot3(travel,axes.r[0])-lean)*.17f, -.115f, .115f);
        ascend += (dot3(travel,axes.r[1])-ascend)*.15f;
        thrust += clamp((-dot3(travel,axes.r[2])-thrust)*.17f, -.125f, .125f);
        float yawStep = clamp(remainderf(yaw - facing, XM_2PI) * .089f, -.042f, .042f);
        if (kind == Laser && !special)
        {
            // Ease the body's turn into the firing line and back toward Sonic.
            // The beam itself keeps its independent tracking speed.
            V line = beamAxis();
            if (hypotf(XMVectorGetX(line), XMVectorGetZ(line)) > .001f)
            {
                float aimYaw = atan2f(XMVectorGetX(line), XMVectorGetZ(line));
                float aimStep = clamp(remainderf(aimYaw-facing, XM_2PI) * .089f, -.042f, .042f);
                float hold = ease((flight + 6 - left) / 14.f) * ease((left + BeamTicks) / 28.f);
                yawStep = std::lerp(yawStep, aimStep, hold);
            }
            float blend = ease((duration - left) / 15.f) * ease((left + BeamTicks) / 15.f);
            yawStep = std::lerp(yawStep, bossYawStep, .76f * blend);
        }
        bossYawStep = yawStep;
        facing += yawStep;
    }
    void push(Audio &a, int cost, bool fromSeeker = false)
    {
        if ((stun && cost != 0) || dead || special)
            return;
        hp = max(0, hp - cost);
        repelled = cost == 0;
        safe = LaunchTicks + 32;
        if (!fromSeeker && hp)
        {
            shots = repelled ? 28 : 10;
            spray = repelled ? 1 : 0;
            shotDelay = repelled ? 19 : 27;
            headIndex = random(0, Heads - 1);
            if (repelled)
                a.play("shockwave", .38f);
            a.play("unfurl", repelled ? .23f : .18f);
        }
        if (cost)
        {
            charge = 0;
            gold = 0;
            voice(a, 2);
            a.play("damage", .21f);
            a.play("rings", .50f);
        }
        clearActions();
        stun = LaunchTicks;
        kickback = 1.f;
        boosting = false;
        velocity = v();
        launchFrom = pos;
        V dir = unit(pos - eye);
        float y = clamp(XMVectorGetY(dir) * Edge, -13.f, 5.5f);
        V horizontal = XMVectorSetY(dir, 0);
        if (length3(horizontal) < .001f)
            horizontal = v(sinf(facing), 0, cosf(facing));
        launchTo = eye + unit(horizontal) * sqrtf(Edge * Edge - y * y) + v(0, y, 0);
        if (!hp)
        {
            dead = 1;
            shots = 0;
            seekers.clear();
            stones.clear();
            launchTo = XMVectorSetY(launchFrom + unit(horizontal) * 2.6f, -24.6f);
        }
    }
    bool parryClaw(Audio &a)
    {
        if (kind != Claw || !parry || stun)
            return false;
        parry = 0;
        counter = 64;
        parried = 24;
        stagger = 47;
        freeze = 3;
        kickback = .44f;
        // Preserve the swat phase on contact. Hit stop holds the actual pose.
        a.play("parry", .58f);
        return true;
    }
    // 10 s at full health, 8 s at half and 6 s on the final sliver.
    // Compare the bank against current HP after each landed hit.
    int roarLimit() const { return 360 + (240*boss + MaxBoss/2)/MaxBoss; }
    void schedule(Audio &a, int type)
    {
        kind = type;
        blockedAt = -100;
        spent = false;
        volley = nextPair = pairGap = 0;
        recover = 115;
        target = pos;
        laserDirection = v();
        armIndex = nearestArm();
        // The arm tracks through the wind-up and almost the entire sweep.
        // The eye locks its initial line early enough to dodge the first pulse.
        flight = kind == Laser ? 10 : kind == Claw ? 3 : 0;
        duration = left = kind == Laser   ? random(159, 193)
                          : kind == Rocks ? random(94, 123)
                          : kind == Roar  ? 28
                                          : random(65, 82);
        if (kind == Laser)
        {
            // Keep the third close attack eligible at the original 324 ticks.
            // Reserve full beam time and shorten only that crowded wind-up.
            if (z <= Near && closeTicks > 0)
                left = duration = min(duration, max(104, roarLimit() - BeamTicks - 10 - closeTicks));
            a.play("laser", .43f);
        }
        if (kind == Rocks)
        {
            nextRockRadius = 3.05f + random(0, 86) * .01f;
            a.play("wind", .24f);
        }
        if (kind == Claw)
            a.play("swipe", .31f);
        if (kind == Roar)
            a.play("roar", .45f);
    }
    void beginAttack(Audio &a)
    {
        bool distant = z > Near;
        // Close with the nearest hand. Leave enough time to finish the
        // motion before the cumulative repulsion takes priority.
        const int room = roarLimit() - closeTicks;
        bool laser = distant ? beat++ % 3 == 1 : (++closeMoves % 3 == 0 && room >= 114 + BeamTicks);
        if (!distant && room < 96)
        {
            idle = room + 1;
            return;
        }
        schedule(a, laser ? Laser : distant ? Rocks : Claw);
    }
    // Use the listener's basis, even if Sonic is looking away. Trigger
    // once on entry, with a shared limit per type for tightly grouped shots.
    void passBy(Audio &a, V old, V delta, float radius, bool &passed, bool rock)
    {
        if (passed || length3(delta) >= radius || dot3(delta, delta - old) >= 0.f)
            return;
        passed = true;
        int &next = rock ? nextStone : nextHiss;
        if (t < next)
            return;
        next = t + (rock ? 13 : 19);
        float balance = .75f * clamp(dot3(delta, right) / (radius * .53f), -1.f, 1.f);
        a.play(rock ? "stoneAir" : "hiss", rock ? .31f : .25f, balance);
    }
    void updateRocks(Audio &a, V prev)
    {
        for (auto &rock : stones)
        {
            if (rock.broken)
            {
                ++rock.broken;
                continue;
            }
            V p = rock.pos;
            rock.pos += rock.speed;
            ++rock.age;
            passBy(a, p - prev, rock.pos - pos, rock.radius + 9.f, rock.passed, true);
            if (!safe && sweep(p - prev, rock.pos - pos, v(), rock.radius + PlayerRadius))
            {
                rock.broken = 1;
                a.play("rock", .31f);
                push(a, 14);
            }
        }
        erase_if(stones, [](auto &r) { return r.broken > 21 || r.age > 268; });
        if (!stun && !safe)
            for (int j = 0; j < LooseCount; ++j)
                if (!shattered[j] &&
                    sweep(drift(j, t - 1) - prev, drift(j, t) - pos, v(), driftRadius(j) + PlayerRadius))
                {
                    // Retire both collidable and rendered instances for this
                    // attempt. The fragment actor is presentation only.
                    shattered[j] = true;
                    stones.push_back({drift(j, t), drift(j, t)-drift(j, t-1), driftRadius(j), 0, 1});
                    a.play("rock", .36f);
                    push(a, 11);
                    break;
                }
    }
    void updateHydras(Audio &a, V prev)
    {
        for (auto &f : flare)
            f = max(0, f - 1);
        bool active = shots || (kind == Roar && left >= 0);
        unfurl = clamp(unfurl + (active ? .047f : -.025f), 0.f, 1.f);
        if (shots && --shotDelay <= 0 && unfurl >= .98f)
        {
            int i = headIndex;
            headIndex = (i + 3) % Heads;
            --shots;
            ++fired;
            shotDelay = spray ? random(4, 7) : random(8, 12);
            flare[i] = 14;
            V start = hydra(i), dir = unit(pos - start);
            float pace = random(105, 147) * .01f;
            seekers.push_back({start, dir * pace, start});
            float pan = clamp(dot3(start - eye, right) * .05f, -.62f, .62f);
            a.play(fired & 1 ? "hydraA" : "hydraB", spray ? .165f : .20f, pan);
        }
        for (auto &shot : seekers)
        {
            V old = shot.pos;
            float speed = length3(shot.speed);
            V toward = pos - old;
            // Curve after launch. Limited turn rate lets a late cross dodge
            // clear the head without a U-turn back into the camera.
            if (length3(toward) > .01f)
            {
                V desired = unit(toward);
                float angle = acosf(clamp(dot3(shot.speed / speed, desired), -1.f, 1.f));
                float turnRate = .010f + .008f * ease(shot.age / 48.f);
                if (angle > .0001f)
                    shot.speed = XMVector3TransformNormal(shot.speed, aim(shot.speed, desired, turnRate / angle));
            }
            shot.trail = mix(shot.trail, old, .23f);
            shot.pos += shot.speed;
            ++shot.age;
            passBy(a, old - prev, shot.pos - pos, 12.f, shot.passed, false);
            if (sweep(old - prev, shot.pos - pos, v(), shot.radius + PlayerRadius))
            {
                shot.age = 240;
                if (!safe)
                {
                    a.play("flareHit", .27f);
                    push(a, 7, true);
                }
            }
        }
        erase_if(seekers, [&](auto &s) { return s.age >= 215 || length3(s.pos - eye) > Edge + 19.f; });
    }
    void incoming(Audio &a, V prev)
    {
        if (safe)
            --safe;
        // Bank each live tick in striking distance. Neither retreating nor
        // taking damage clears the bank. Once started the roar is committed.
        if (z <= Near && !stun && kind != Roar)
            closeTicks = min(600, closeTicks + 1);
        if (closeTicks >= roarLimit() && kind != Roar)
        {
            schedule(a, Roar);
        }
        const bool close = z <= Near;
        if (close && !wasClose && kind == Rest && idle < 500)
            idle = min(idle, 18);
        if (close && kind == Rocks)
        {
            // Finish the winding throw without stalling the next claw.
            volley = VolleyCount;
            recover = min(recover, max(34, 34-left));
            left = min(left,0);
        }
        wasClose = close;
        if (kind == Rest && !stagger && --idle <= 0)
            beginAttack(a);
        ClawPose previous = claw;
        if (kind != Rest)
            --left;
        if (left >= flight)
            target = kind == Claw ? pos + velocity * min(3.f, float(left)) : pos;
        // A retreat or rock impact can take Sonic out of reach mid-swipe.
        if (kind == Claw && length3(target - eye) > 48.f)
            target = eye + unit(target - eye) * 48.f;
        // Sample the current pupil before aiming. Rendering samples this
        // same simulation tick, including while the game is paused.
        if (pose)
            pose(*this);
        // Chase a world-space point, not a fixed angle. Near and far targets must
        // both maintain lateral speed. The pupil keeps moving under the same line.
        if (kind == Laser && left <= 0 && left > -BeamTicks)
        {
            V delta = pos - target;
            // The same pursuit limit applies regardless of player input.
            target += delta * min(1.f, BeamSpeed / max(.00001f,length3(delta)));
            V ray = target - muzzle;
            if(length3(ray)>.01f) laserDirection=unit(ray);
        }
        if (kind == Claw)
        {
            if (left == SwipeTicks)
                a.play("claw", .34f);
            if (!spent && left < SwipeTicks && left >= -10 && claw.touches(previous, prev, pos))
            {
                spent = true;
                if (parryClaw(a))
                    blockedAt = left;
                else
                {
                    if (!stun)
                        a.play("clawHit", .32f);
                    push(a, 16);
                }
            }
        }
        else if (kind == Laser)
        {
            if (left == 0)
                a.play("beam", .52f);
            if (!spent && left <= 1 && left > -BeamTicks && beamTouches(prev, pos))
            {
                spent = true;
                if (!stun)
                    a.play("beamHit", .34f);
                push(a, 23);
            }
        }
        else if (kind == Rocks && volley < VolleyCount && left <= -nextPair)
        {
            // Both palms release on the same tick. Speed and cadence vary,
            // while rocks keep their momentum once thrown.
            if (z > Near && stagedRadius() >= nextRockRadius * .98f)
            {
                for (int side = 0; side < 2; ++side)
                {
                    V launch = throwOrigin(side);
                    float speed = .79f + .01f * random(0, 63);
                    stones.push_back({launch, unit(pos - launch) * speed, nextRockRadius});
                    ++throwCount;
                }
                a.play("throw", .38f);
            }
            if (++volley < VolleyCount)
            {
                nextRockRadius = 3.05f + random(0, 86) * .01f;
                pairGap = random(MinSpacing, MaxSpacing);
                nextPair += pairGap;
                recover = max(115, nextPair + 33);
            }
        }
        else if (kind == Roar && left == 0)
        {
            push(a, 0);
            closeTicks = 0;
        }
        updateRocks(a, prev);
        updateHydras(a, prev);
        if (kind != Rest && left < -(kind == Rocks ? recover : kind == Laser ? BeamTicks : kind == Claw ? 38 : 36))
        {
            kind = Rest;
            idle = close ? random(17, 29) : random(111, 161) - (boss < MaxBoss / 2 ? 18 : 0);
        }
    }

    // The only correction to the player's view is physical lens clearance.
    // No yaw or pitch correction toward the boss, even during a claw wind-up.
    void guardView()
    {
        if (kind != Claw && length3(lensOffset) == 0)
            return;
        // A curled fingertip can still cross a steep flyby. Keep a soft margin
        // around the same capsules used for actual contact, then ease back.
        lensOffset *= .82f;
        if (length3(lensOffset) < .0001f)
            lensOffset = v();
        if (kind != Claw || left > 34 || left < -27)
            return;
        M r = rot(pitch, angle, 0);
        V origin = pos + r.r[2] * followDepth() + r.r[0] * (.012f * pan) + r.r[1] * (.046f + .384f * clawPull());
        for (int pass = 0; pass < 7; ++pass)
        {
            bool adjusted = false;
            for (int i = 0; i < 22; ++i)
            {
                V start = claw.joints[ClawPose::parent(i)], limb = claw.joints[i] - start;
                V d = origin + lensOffset - start;
                d -= limb * sat(dot3(d, limb) / max(.000001f, dot3(limb, limb)));
                float dist = length3(d), gap = dist - ClawPose::radius(i);
                if (gap < (pass ? .13f : .88f))
                {
                    float nudge = pass ? .13f - gap : max(.13f - gap, .22f * (.88f - gap) * (.88f - gap));
                    lensOffset += (dist > .0001f ? d / dist : r.r[2]) * nudge;
                    adjusted = true;
                }
            }
            if (!adjusted)
                break;
        }
    }
    float followDepth() const
    {
        return .294f + .052f * zoom + (arriving ? 0.f : .036f * boost) - .009f * pan +
               3.32f * clawPull();
    }
    float followFov() const
    {
        return 45 + 10 * zoom + (arriving ? 0.f : 7 * boost);
    }
    float burstOriginSize = 1.f;
    void startBurst(Audio &a)
    {
        // Capture the actual angular size before either camera starts moving.
        burstOriginSize = (1.f + 7.15f * clawPull()) /
                          (followDepth() * tanf(XMConvertToRadians(followFov()) * .5f));
        clearActions();
        charge = 0;
        gold = 0;
        freeze = 0;
        special = 1;
        burstStart = pos;
        burstDir = unit(pos - eye);
        burstRight = unit(XMVector3Cross(-burstDir, v(0, 1, 0)));
        if (length3(burstRight) < .5f)
            burstRight = right;
        velocity = v();
        cooldown = 0;
        boosting = false;
        // Triangle suspends all incoming damage immediately. Let the existing
        // debris animation finish instead of dropping the entire volley.
        for (auto &rock : stones)
            if (!rock.broken)
                rock.broken = 1;
        shots = 0;
        seekers.clear();
        a.play(voiceCount[3]++ % 2 ? "triangle_growl" : "triangle", .55f);
    }
    float clawPull() const
    {
        if (kind != Claw || arriving)
            return 0;
        // Give the fingers room to pass the lens. Hold through hit stop, then
        // settle back onto the regular orbit as the arm folds away.
        float release = dead ? 1 - ease((dead - 1.f) / 22.f) : special ? 1 - ease(special / 18.f) : 1;
        return ease((48 - left) / 39.f) * ease((left + 38) / 26.f) * release;
    }
    float burstPull() const
    {
        if (!special)
            return 0;
        // Ease sideways after launch and recenter before releasing the camera.
        return ease((special - 3) / 26.f) * ease((BurstTicks - special) / 25.f);
    }
    float burstBlend() const
    {
        return special ? ease(special / 25.f) * ease((BurstTicks - special) / 25.f) : 0;
    }
    V passPosition(float tick) const
    {
        // Successive diagonals share their endpoints, with zero velocity at the turnaround.
        V side = burstRight, upAxis = unit(XMVector3Cross(burstDir, side));
        V path[5] = {burstStart, eye - burstDir * 10 - side * 7 + upAxis * 6,
                     eye + burstDir * 12 + side * 9 - upAxis * 5, eye - burstDir * 10 + side * 6 + upAxis * 5,
                     burstStart};
        float u = clamp((tick - 18.f) / 28.f, 0.f, 4.f);
        int i = min(3, int(u));
        float f = (u - i);
        V mid = eye + side * (i % 2 ? -.42f : .42f) + upAxis * (i % 2 ? .4f : -.45f);
        // Cubic Hermite segments share both the eye and its tangent. Endpoints
        // have zero speed so the banking pose can turn between passes.
        V tangent =
            unit(path[i + 1] - path[i]) * (1.42f * min(length3(path[i] - mid), length3(path[i + 1] - mid)));
        if (f < .5f)
        {
            float u = f * 2;
            return mix(path[i], mid, ease(u)) + tangent * (u * u * (u - 1));
        }
        u = f * 2 - 1;
        return mix(mid, path[i + 1], ease(u)) + tangent * (u * (1 - u) * (1 - u));
    }
    void burstFrame(Audio &a)
    {
        tickMotion();
        for (auto &stone : stones)
            ++stone.broken;
        erase_if(stones, [](const auto &s) { return s.broken > 21; });
        ++t;
        if (flash)
            --flash;
        kickback *= .88f;
        boost = burstBlend();
        if (parried)
            --parried;
        lean *= .84f;
        ascend *= .84f;
        thrust *= .84f;
        zoom *= .88f;
        pan *= .88f;
        ++special;
        // The effect's main transient occurs 347 ms into the supplied clip.
        // Start once so it lines up with the first pass on tick 32.
        if (special == 12)
            a.play("triangle_fx", .45f);
        unfurl = max(0.f, unfurl - .033f);
        if (special == 30)
        {
            lensOffset = v();
        }
        pos = passPosition(float(special));
        if (length3(pos - eye) <= Near)
            closeTicks = min(600, closeTicks + 1);
        if (special >= 32 && special <= 116 && (special - 32) % 28 == 0)
        {
            damage(MaxBoss / 40, eye, special == 116);
            a.play("slam", .37f);
            kickback = 0.f;
        }
        if (special >= 46 && special <= 102 && (special - 18) % 28 == 0)
            a.play("burst", .16f);
        if (special > BurstTicks)
        {
            special = 0;
            pos = burstStart;
            boost = 0;
            kind = Rest;
            idle = 28;
            cooldown = 8;
            zoom = 0;
            pan = 0;
            if (!boss)
                win = 1;
        }
    }
    void enqueue(int key)
    {
        // XXO has exactly one legal continuation at each step. Store the
        // length of the queued prefix, including presses ahead of playback.
        // A wrong key never overwrites the next link or supplies a missing X.
        const int next = (linkWait ? links : 0) + buffer;
        if (next >= 3 || key != (next == 2 ? 2 : 1)) return;
        if (!linkWait && cooldown > RepeatWindow) return;
        ++buffer;
    }
    void recordStrikes(unsigned btn, unsigned tap)
    {
        if ((btn & 16) || stun || arriving || dead || win || special || retryFrame) return;
        if (tap & 1) enqueue(1);
        if (tap & 2) enqueue(2);
    }
    void strike(Audio &a)
    {
        if (!buffer || parry || stun || swat>12) return;
        const int beatIndex=linkWait ? links : 0;
        if (beatIndex>2 || (beatIndex ? quick : cooldown)) return;
        const bool kick=beatIndex==2, counterHit=counter>0;
        const int side=beatIndex ? 1 : -1;
        // Split damage across the projections. Only the kick builds charge.
        const int power=counterHit ? 112 : kick ? 70 : beatIndex ? 27 : 23;
        ++move;
        ++swings;
        voice(a, kick ? 1 : 0);
        swat=0;
        releaseTicks=0;
        poseTick=Rig::PunchFrames*beatIndex;
        if (!beatIndex) trailStarts[1]=trailStarts[2]=-1;
        trailStarts[beatIndex]=t;
        links=beatIndex+1;
        // Follow the approved contact sheet, relative to each accepted press.
        // Both S08 arcs use the same rotation. Their shake directions differ.
        const int count=kick?2:4;
        for(int i=0;i<count;++i)
        {
            const int impact=(kick ? Rig::SlashContact[i] : Rig::FistContact[beatIndex])-poseTick;
            const int launch=kick ? Rig::SlashLaunch[i]-poseTick : 0;
            float laneX=kick?0.f:side*(i%2?-1.f:1.f)*(i<2?.067f:.045f);
            float laneY=kick?0.f:(i==0||i==3?.052f:-.048f)+side*.008f;
            V ray=unit(forward+right*laneX+up*laneY);
            const int pay=power*(i+1)/count-power*i/count;
            hits.push_back({-launch,impact-launch+(kick?12:6),impact-launch,pay,kick&&i?-1:side,kick,kick||counterHit,false,
                pos+up*.006f,ray,v(),unit(XMVector3Cross(ray,up))});
            hits.back().group=swings;
            hits.back().jab=i;
        }
        --buffer;
        counter=0;
        quick=Rig::PunchFrames;
        linkWait=kick ? 0 : LinkWindow;
        cooldown=kick ? Rig::SpinFrames + Rig::RecoveryFrames : LinkWindow;
        a.play("step",.109f);
    }
    void advance(Audio &a, unsigned btn, unsigned tap, float dx, float dy, float rx, float ry)
    {
        if (retryFrame)
        {
            int next = retryFrame+1;
            if (next == ResetOut)
                retry(a);
            retryFrame = next < ResetOut+ResetBlack+ResetIn ? next : 0;
            return;
        }
        if (dead)
        {
            tickMotion();
            if (stun)
                --stun;
            // Keep the game running through the SSonic_dead clip. The fall
            // accelerates after a brief upward recoil and ends below the lava.
            ++t;
            kickback *= .87f;
            unfurl = max(0.f, unfurl - .027f);
            lensOffset *= .9f;
            float f = sat((dead - 8.f) / 77.f);
            pos = mix(launchFrom, launchTo, f*f) + v(0,.47f*sinf(XM_PI*sat(dead/29.f)),0);
            if (++dead == FallTicks)
            {
                retry(a);
                retryFrame = ResetOut;
            }
            return;
        }
        if (win)
        {
            ++win;
            return;
        }
        if (arriving)
        {
            handoff();
            return;
        }
        if (special)
        {
            burstFrame(a);
            return;
        }
        if (btn & 16)
        {
            buffer = 0;
            links = linkWait = 0;
            hits.clear();
            cancelMotion();
        }
        else recordStrikes(btn,tap);
        if ((tap & 4) && length3(pos - eye) <= Near && charge >= RequiredKicks && !stun && closeTicks < roarLimit() && kind != Roar && !(btn & 16))
        {
            startBurst(a);
            return;
        }
        if (freeze)
        {
            // Hit stop consumes input edges, but no combat time. Remember a
            // fresh chord for the next live tick without extending its window.
            if ((tap & 8) && !pcd && !stun)
                pendingParry = true;
            --freeze;
            return;
        }
        if (pendingParry)
        {
            tap |= 8;
            pendingParry = false;
        }
        tickMotion();
        t++;
        for (int *n : {&cooldown, &quick, &linkWait, &pcd, &parry, &counter, &parried, &stun, &chain, &stagger,
                       &flash, &swat})
            if (*n > 0)
                --*n;
        if (!linkWait && links && links<3)
        {
            if (buffer) linkWait=1; // Honour a press on the inclusive final tick.
            else links=0;
        }
        if (!chain)
            combo = 0;
        if ((tap & 8) && !pcd && !stun && !(btn & 16))
        {
            parry = ParryTicks;
            pcd = 25;
            swat = 24;
            buffer = 0;
            swatSide = kind == Claw ? (armIndex % 2 ? -1 : 1) : (move % 2 ? -1 : 1);
            cancelMotion();
            erase_if(hits, [](auto &h) { return h.age <= 0; });
        }
        V prev = pos;
        fly(a, btn, dx, dy, rx, ry);
        incoming(a, prev);
        if (dead)
        {
            guardView();
            return;
        }
        zoom += ((kind == Rest
                      ? 0.f
                      : ease((duration - left) / 32.f) * ease((left + (kind == Rocks ? recover : kind == Laser ? BeamTicks : 36)) / 32.f)) -
                 zoom) *
                .09f;
        pan += ((counter || parried ? 1.f : 0.f) - pan) * .095f;
        kickback *= .83f;
        guardView();
        const Hit *soundHit=nullptr;
        for (auto &h : hits)
        {
            ++h.age;
            // If a delayed second punch occupied the voice channel, the
            // slash launch is the next safe cue. A voiced kick is still
            // inside its own cooldown here and cannot trigger twice.
            if (!h.age && h.kick)
            {
                if (!h.jab) voice(a,1);
                a.play("step", .094f);
            }
            if (h.landed || h.age < 0 || h.age > h.impact)
                continue;
            // Only the length of the visible stroke adapts to the eye surface.
            // Keep the player's original aim and test the full swept volume
            // again on the contact tick. A moving eye can still leave the ray.
            V start = h.start;
            float width = h.kick ? .52f : .40f;
            float from = width * h.size(0.f);
            float to = width * h.size(1.f);
            float nearest = FLT_MAX;
            int eyeIndex = -1;
            float length = h.reach();
            for (int i = 0; i < 7; i++)
            {
                float r = i ? 1.f : 2.04f;
                float d = strikeEntry(start, h.dir, length, eyes[i], r + from, r + to);
                if (d < nearest)
                {
                    nearest = d;
                    eyeIndex = i;
                }
            }
            h.stopped=eyeIndex>=0 ? sat(nearest/length) : 1.f;
            if (eyeIndex >= 0 && h.age==h.impact)
            {
                h.contact = start + h.dir * nearest;
                h.landed = true;
                h.connectedAt=h.age;
                if (!h.credited)
                {
                    ++contacts;
                    ++combo;
                    // The first slash to connect earns the kick's only charge.
                    if (h.kick)
                        charge = min(RequiredKicks, charge + 1);
                    for (auto &peer : hits)
                        if (peer.group == h.group)
                            peer.credited = true;
                }
                chain = 93;
                V normal = unit(h.contact - eyes[eyeIndex]);
                h.surface = eyes[eyeIndex] + normal * (eyeIndex ? 1.f : EyeRadius);
                damage(h.dmg, h.surface, false, &h);
                // Merge simultaneous fist contacts into one transient.
                if (!soundHit || h.jab>soundHit->jab) soundHit=&h;
            }
        }
        if(soundHit)landedSound(a,soundHit->big,soundHit->kick,soundHit->jab);
        gold += ((charge >= RequiredKicks ? 1.f : 0.f) - gold) * .17f;
        erase_if(hits, [](auto &h) { return h.age > h.length; });
        if (!(btn & 16))
            strike(a);
    }
};

