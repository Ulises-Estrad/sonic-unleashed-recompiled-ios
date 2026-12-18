#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include "titan_flight.h"

// Fixed 60 Hz simulation. No dependency on the renderer, guest or audio device.
namespace Dragoon
{
using TitanFlight::StepWindow;
struct Point
{
    float x = 0, y = 0, z = 0;
    Point operator+(Point b) const { return {x+b.x, y+b.y, z+b.z}; }
    Point operator-(Point b) const { return {x-b.x, y-b.y, z-b.z}; }
    Point operator*(float s) const { return {x*s, y*s, z*s}; }
};
inline float dot(Point a, Point b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline float length(Point p) { return std::sqrt(dot(p,p)); }
inline Point unit(Point p)
{
    const float d = length(p);
    return d > .0001f ? p*(1.f/d) : Point{0,0,-1};
}
inline Point side(Point p) { return unit({-p.z,0,p.x}); }
inline float curve(float x)
{
    x = std::clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
inline Point lerp(Point a, Point b, float w) { return a+(b-a)*w; }
inline bool crosses(Point a, Point b, float radius)
{
    const Point d = b-a;
    const float t = std::clamp(-dot(a,d)/std::max(.00001f,dot(d,d)),0.f,1.f);
    return length(a+d*t) <= radius;
}

enum class Phase { Intro, Cannons, IceCharge, IceFlight, IceReset, Drill, Stalled, Storm,
                   Knockback, Launch, Blast, Clear, Down, Recovering };
enum class Cue
{
    None, Fire, Cold, Ice, Freeze, Shatter, Miss, Charge, Swing, Crush, Parry,
    Punch, Kick, Ready, Flurry, Explosion, Reboot
};
struct Bolt
{
    Point position{}, velocity{};
    int life = 0;
    bool ice = false;
    int born = 0;
    Point source{};
    // A round turns only until its last few frames. A committed miss
    // continues past Sonic instead of circling back through the camera.
    float lead = 0;
    bool guiding = false;
    int lockTicks = 4;
    Point arc{}, intercept{}, spread{};
    bool locked = false;
    int hookTicks = 0;
    bool cutTurn = false;
};
// A shot starts at the animated outlet and spreads along its radial offset
// from the central guide. The simulation can also run with a single point.
struct Outlet
{
    Point tip, center;
    Outlet(Point at) : tip(at), center(at) {}
    Outlet(Point at, Point hub) : tip(at), center(hub) {}
};
struct Impact
{
    Point position{}, direction{};
    int life=0;
    int ring=-1; // Lava impacts have no lost ring.
};
struct Input
{
    unsigned held = 0, pressed = 0;
    float x = 0, y = 0, rx = 0, ry = 0;
};
struct Fight
{
    // The three studio strikes contact on frames 6, 20 and 49. Frame 61
    // is a second slash of the same kick and never grants a second charge.
    static constexpr int PunchFrames = 16, KickStart = 32, ComboFrames = 90;
    static constexpr int ParryTicks = 15, StalledTicks = TitanFlight::OpeningTicks, SwatFrames = 24;
    static constexpr int RestartBlend = 16;
    static constexpr int StartMotion = 180, IntroTicks = 228, TitleStart = 6;
    static constexpr int Rounds = 3;
    // Match Titan's integer HP scale. Four contacts spend the original
    // 18% XXO share of a round. Only the first kick arc grants a charge.
    static constexpr int BossHP = 9600, RoundHP = BossHP/Rounds;
    static constexpr int StrikeDamage = 144;
    static constexpr int LaunchTicks = 104, WhiteTicks = 60, HoldTicks = 6;
    // Start the fade over the expanded fireball, before it turns to smoke.
    static constexpr int FadeStart = 48;
    static constexpr int BlastTicks = FadeStart + WhiteTicks + HoldTicks;
    static constexpr int LeftHit = 6, RightHit = 20, KickHit = 49, KickFollow = 61;
    static constexpr int Shatter = 70, BreakTicks = 46;
    // Time a new boost against the last tenth of the ice charge or
    // the approaching projectile. The body still has to clear its core.
    static constexpr int DodgeLead = 6;
    static constexpr int StormStart = 14;
    // Contact-to-contact spacings. Retime the original D21 punches between
    // their exact contact frames, so even a two-tick jab still connects.
    static constexpr auto Contacts = [] {
        // Keep each pair on the same beat before the two-tick sprint.
        constexpr int gaps[] = {7,6,5,5,4,4,3,3,3,3,3,3,3};
        std::array<int,64> hits{};
        hits[0]=StormStart+LeftHit;
        for (std::size_t i=1;i<hits.size();++i)
        {
            const auto pair=(i-1)/2;
            hits[i]=hits[i-1]+(pair < std::size(gaps) ? gaps[pair] : 2);
        }
        return hits;
    }();
    static constexpr int LastPunch=Contacts.back();
    static constexpr float ArenaRadius = 25.f, IceSpeed = 3.05f, Cruise = TitanFlight::Cruise;
    // The mantle is ten units below the original origin. Raise the flight
    // volume together with the intro, aim limits and stagger positions.
    static constexpr float Altitude=6.f, Floor=Altitude-4.f, Ceiling=Altitude+8.f;
    static constexpr int ChargeTicks = 90, GuardTicks = 10, Barrels = 6;
    // Play all 54 samples of balkan_s at the authored 30 Hz before firing.
    static constexpr int CockStart = 36, FirstFire = CockStart+106, FlightTicks = 48, ImpactTicks = 30;
    // After the recoil, replay egb_start at the same speed as the opening.
    // The arms snap apart on source frame 48. No hold or skipped frames.
    static constexpr int Recover = 42, SpreadArms = Recover+48*2;
    static constexpr int Hover = Recover+StartMotion, KnockbackTicks = Hover+32;
    // Keep the swipe clock alive across impact, including the fixed death shot.
    static constexpr int SwipeContact = 52, SwipeEnd = 54;
    static constexpr float SwipeRange = 8.78f;
    int swipeTick = -1000, iceFlightTicks = 0;
    int hoverStart = StartMotion;
    bool boostHeld = false, iceCommitted = false;
    Point iceTarget{};
    float guardEscape = 0;
    Phase phase = Phase::Intro;
    Phase fatalAttack = Phase::Down;
    int fatalAge = 0;
    int tick = 0, age = 0, round = 0, health = 100, stun = 0;
    int roundDamage = 0, launchAge = 0;
    bool knockbackStopped = false;
    int combos = 0, strike = 0, pose = -1, wait = 0, parry = 0, cooldown = 0;
    int flash = 0, swat = 0, fire = 0, stunDuration = 1;
    bool boost = false, bulletCaught = false, iceCaught = false;
    bool blocking = false, blockedHit = false, malfunction = false;
    int guard = 0, guardAge = 0, hitTime = 0, barrel = 0, fired = 0;
    static constexpr int ViewTicks=20;
    float yaw=0, pitch=0, turn=0, tilt=0, speedBlend=0;
    int orbit=0;
    bool manual=false;
    Point travel{}, trackedMotion{};
    Point flightCenter{}, heading{}, relativeHeading{}, targetVelocity{};
    float focus = 0;
    static constexpr int SampleStride = 4;
    std::array<Point,3*SampleStride> flightPath{};
    Point recoil{}, shotContact{}, retreatVelocity{}, sight{};
    // Four ticks between shots in later rounds. Keep a full half-second
    // of impacts, including overlapping explosions on the guard.
    static constexpr int FastGap=4;
    static constexpr int RingTicks=21, ChimeGap=24;
    int lostRings=0, chimeTick=-ChimeGap;
    std::array<Impact,(ImpactTicks+FastGap-1)/FastGap> bursts{};
    float pushSpeed=0, pursuit=0;
    std::array<Point,33> beam{};
    int beamCount = 0;
    Point player{0,Altitude,11}, boss{6,Altitude+2,-14}, velocity{}, direction{0,0,-1};
    Point anchor{}, origin{}, impact{}, icePoint{}, release{};
    std::array<Bolt,16> shots{};
    std::array<unsigned,3> buffer{};
    int queued = 0;
    Cue cue = Cue::None;

    float bulletSpeed() const { return round ? 3.55f : 3.30f; }
    int shotGap() const { return round ? FastGap : 5; }
    int shotCount() const { return Barrels*(round ? 10 : 8); }
    int fireTick(int shot) const { return FirstFire+shot*shotGap(); }
    int lastFire() const { return fireTick(shotCount()-1); }
    int barrageTicks() const { return lastFire()+FlightTicks; }
    int drillTicks() const { return SwipeContact; }
    int swipeAge() const { return phase==Phase::Drill ? age-SwipeContact : tick-swipeTick; }
    // Both authored swing clips cross the player on source frame 38.
    // Slow down the two high-speed frames spanning contact, then run
    // the spin, arm extension and return all the way to frame 68.
    static constexpr float swingFrame(int t)
    {
        constexpr int key[][2]={{-38,0},{-17,28},{-12,32},{-7,36},{-5,37},
                                {0,38},{6,39},{13,41},{22,45},{32,53},{SwipeEnd,68}};
        for (std::size_t i=1;i<std::size(key);++i)
        {
            if (t>key[i][0]) continue;
            const auto &a=key[i-1], &b=key[i];
            return a[1]+float(std::max(0,t-a[0])*(b[1]-a[1]))/(b[0]-a[0]);
        }
        return 68.f;
    }
    bool frozen() const { return phase==Phase::IceReset && iceCaught && age<Shatter; }
    // round counts completed Triangle attacks. Alternate the drill side on each pass.
    bool leftSwipe() const { return round%2==1; }
    bool lastRound() const { return round==Rounds-1; }
    bool launched() const { return phase==Phase::Launch || phase==Phase::Knockback; }
    int startMotionAge() const
    {
        const int t=phase==Phase::Intro ? age : phase==Phase::Knockback ? age-Recover :
                    phase==Phase::Recovering ? age-RestartBlend : -1;
        return t>=0 && t<=StartMotion ? t : -1;
    }
    float stormSpeed() const
    {
        if (phase!=Phase::Storm) return 0;
        return curve((age-Contacts[4])/float(Contacts[52]-Contacts[4]));
    }
    float rush() const { return curve((age-(drillTicks()-41))/28.f); }
    float guardBlend() const { return curve(float(guard)/GuardTicks); }
    bool vulnerable() const
    {
        return health>0 && malfunction && !iceCaught &&
               ((phase==Phase::Stalled && !expired()) || phase==Phase::Storm);
    }
    bool expired() const { return age>=StalledTicks; }
    bool open() const { return vulnerable() && phase==Phase::Stalled; }
    bool vanished() const { return phase==Phase::Storm && age>=StormStart; }
    Point framingPlayer() const { return vanished() ? release : player; }
    bool ready() const { return open() && combos == 3; }
    bool finishing() const { return round==Rounds; }
    float whiteout() const
    {
        if (!finishing()) return 0.f;
        if (phase==Phase::Clear) return 1.f;
        if (phase!=Phase::Blast) return 0.f;
        const float flash=.46f*(1-curve(age/10.f));
        const float fade=curve((age-FadeStart)/float(WhiteTicks));
        return std::max(flash,fade);
    }
    bool parryWindow() const { return phase == Phase::Drill && drillTicks()-age <= ParryTicks; }
    bool cinematic() const
    {
        return phase==Phase::Storm || (phase==Phase::Knockback && age<KickStart-RightHit) || finishing();
    }
    bool canFly() const
    {
        return (phase==Phase::Cannons && !blocking) || phase==Phase::IceCharge ||
               phase==Phase::IceFlight || phase==Phase::Drill || phase==Phase::Recovering ||
               (phase==Phase::Knockback && !cinematic());
    }
    int bossPoints() const { return (Rounds-round)*RoundHP - roundDamage; }
    float bossHealth() const { return 100.f*bossPoints()/BossHP; }
    void hitArmour(int barrageIndex = -1)
    {
        if (!vulnerable()) return;
        const int left = RoundHP-roundDamage;
        if (barrageIndex < 0)
        {
            // A broken chain still did damage. Taper repeated partial
            // strings so all 64 punches can still hit before the launch.
            roundDamage += std::min(StrikeDamage,left/10);
        }
        else
        {
            // Share the remaining points between the actual strikes.
            // Triangle can start before the last kick's second arc.
            roundDamage += left/(int(Contacts.size())-barrageIndex);
        }
    }
    void enter(Phase next)
    {
        // Only the actual collision at the end of a parried rush opens
        // the armour. Carry that permission into the earned finisher only.
        if (next==Phase::Stalled)
        {
            if (phase!=Phase::Drill || age!=drillTicks() || !parry ||
                iceCaught || !health) return;
            malfunction=true;
        }
        else if (next==Phase::Storm)
        {
            if (!ready()) return;
        }
        else malfunction=false;
        if (next==Phase::IceCharge) iceCommitted=false;
        if (next==Phase::Drill) iceFlightTicks=phase==Phase::IceFlight ? age : 0;
        phase = next;
        age = 0;
        if (next!=Phase::Cannons)
        {
            guardEscape=0;
            blocking=false;
            recoil={};
            fire=0;
        }
        anchor = boss;
        origin = player;
        direction = unit(boss-player);
        if (next==Phase::Storm) pushSpeed=pursuit=0;
        if (next==Phase::Knockback)
        {
            hoverStart=tick+Hover;
            knockbackStopped=false;
        }
        queued = 0;
        strike = wait = 0;
        pose = -1;
        if (!canFly())
        {
            boost = false;
            velocity = {};
            travel = {};
        }
    }
    void startBarrage()
    {
        combos = parry = cooldown = 0;
        fired = barrel = guard = hitTime = beamCount = 0;
        bulletCaught = iceCaught = blocking = blockedHit = false;
        retreatVelocity = recoil = trackedMotion = {};
        flightCenter=player;
        heading=relativeHeading=targetVelocity={};
        focus=0;
        enter(Phase::Cannons);
    }
    void damage(int amount)
    {
        health=std::max(0,health-amount);
        if (!health)
        {
            // Park the active attack for the wide shot. Preserve the
            // current barrel flash, existing bolts and vent cycle.
            fatalAttack=phase;
            fatalAge=age;
            const int muzzle=fire;
            enter(Phase::Down);
            fire=muzzle;
        }
    }
    void burstAt(Point at,Point incoming,int ring=-1)
    {
        // If different flight times bunch shots together, replace only
        // the oldest fading burst. Every new hit gets an impact flash.
        auto slot=std::min_element(bursts.begin(),bursts.end(),
            [](const Impact &a,const Impact &b) { return a.life<b.life; });
        *slot={at,unit(incoming),ImpactTicks,ring};
    }
    void bulletHit(Point incoming)
    {
        // The first hit takes control immediately. Following rounds hit the
        // crossed gloves, and each one still drives Sonic toward the rim.
        blockedHit=blocking;
        hitTime=9;
        shotContact=player-unit(incoming)*(blocking ? .45f : .25f);
        // A ring belongs to each actual contact, even when two bullets
        // arrive together. Only the chime is rate limited.
        burstAt(shotContact,incoming,lostRings++);
        if (tick-chimeTick>=ChimeGap) chimeTick=tick;
        bulletCaught=blocking=true;
        boost=false;
        travel={};
        velocity={};
        if (std::hypot(player.x,player.z)<ArenaRadius-.0001f)
            recoil=recoil+unit({incoming.x,0,incoming.z})*.135f;
        // Crossed gloves reduce the damage but never nullify a round,
        // including at the edge where recoil has nowhere left to go.
        damage(blockedHit ? 1 : 2);
    }
    void slideGuard()
    {
        player=player+recoil;
        recoil=recoil*.905f;
        const float radius=std::hypot(player.x,player.z);
        if (radius>=ArenaRadius)
        {
            player.x*=ArenaRadius/radius;
            player.z*=ArenaRadius/radius;
            recoil={};
        }
    }
    Point viewForward() const
    {
        if (!orbit) return unit(boss-player);
        const float flat=std::cos(pitch);
        return {-flat*std::sin(yaw),std::sin(pitch),-flat*std::cos(yaw)};
    }
    void aimView(const Input &input)
    {
        // Track Eggman until the first deliberate manual movement. Once
        // turned, the chosen world heading survives stick release and fire.
        // The crossed guard and ice lock neither steer nor change the view.
        if (blocking || phase==Phase::IceReset) return;
        const bool center=(input.pressed & TitanFlight::Recenter) || !canFly();
        if (center) manual=false;
        else if (std::hypot(input.rx,input.ry)>.145f) manual=true;
        if (!orbit && !manual) return;

        const Point toPlayer=player-boss;
        const float targetYaw=std::atan2(toPlayer.x,toPlayer.z);
        const float targetPitch=std::atan2(-toPlayer.y,std::hypot(toPlayer.x,toPlayer.z));
        if (!orbit) { yaw=targetYaw; pitch=targetPitch; }
        if (manual)
        {
            TitanFlight::rotate(input.rx,input.ry,turn,tilt,yaw,pitch);
            orbit=std::min(ViewTicks,orbit+1);
        }
        else
        {
            // Ease back by the shortest arc for R3 or the scripted parry.
            turn=tilt=0;
            const float u=1-curve((orbit-1.f)/ViewTicks)/curve(float(orbit)/ViewTicks);
            yaw+=std::remainder(targetYaw-yaw,6.283185307f)*u;
            pitch+=(targetPitch-pitch)*u;
            --orbit;
        }
    }
    void breakGuard(const Input &input)
    {
        // Keep the damage and the missed dodge. Only cancel the restraint.
        // Launch across the sight line even from rest at the outer wall.
        if (!blocking || !(input.held&16) || stun || phase!=Phase::Cannons) return;
        const Point lateral=side(boss-player);
        const float aim=dot(side(viewForward())*input.x+viewForward()*input.y,lateral);
        guardEscape=std::abs(aim)>.12f ? std::copysign(1.f,aim) : leftSwipe() ? -1.f : 1.f;
        recoil={};
        guardAge=0;
        blocking=false;
        speedBlend=1;
        velocity=lateral*(guardEscape*TitanFlight::Boost);
    }
    void fly(const Input &input)
    {
        const Point forward=unit({boss.x-player.x,0,boss.z-player.z});
        float dx=input.x,dy=input.y;
        TitanFlight::stick(dx,dy);
        boost=(input.held & 16) && !stun && !parry;
        speedBlend+=((boost ? 1.f : 0.f)-speedBlend)*.18f;
        if (!boost || std::hypot(dx,dy)>.15f) guardEscape=0;
        if (boost && !guardEscape && std::hypot(dx,dy)<.15f) dy=1;
        if (stun) dx=dy=0;
        const Point aim=viewForward();
        travel=guardEscape ? side(forward)*guardEscape : side(aim)*dx+aim*dy;
        // Snap a deliberate boost reversal into the opposite lane before
        // the next round arrives. Keep ordinary flight and coasting intact.
        const bool reverse=phase==Phase::Cannons && boost && dot(velocity,travel)<-.24f;
        velocity=stun ? velocity*.94f : lerp(velocity,travel*TitanFlight::speed(speedBlend),reverse ? .92f : .21f);
        // Preserve strafing while the machine peels away at the rim. A
        // sustained forward boost must not carry Sonic through its arm.
        if (phase==Phase::Cannons || phase==Phase::Recovering || phase==Phase::Knockback)
        {
            const float range=std::hypot(boss.x-player.x,boss.z-player.z);
            const float inward=std::max(0.f,dot(velocity,forward));
            velocity=velocity-forward*(inward*(1-curve((range-8.f)/4.f)));
        }
        player = player + velocity;
        player.y = std::clamp(player.y,Floor,Ceiling);
        float radius = length({player.x,0,player.z});
        if (radius>=ArenaRadius)
        {
            player.x *= ArenaRadius/radius;
            player.z *= ArenaRadius/radius;
        }
    }
    void retreat()
    {
        // The farthest point on the flight ring is opposite Sonic. Blend
        // around the centre to avoid reversing direction as he crosses it.
        Point flat{player.x,0,player.z}, delta{boss.x-player.x,0,boss.z-player.z};
        Point away=unit(delta);
        Point outer=unit(lerp(away,unit(flat)*-1.f,curve(length(flat)/9.f)));
        const float bank=(leftSwipe() ? -1.f : 1.f)*.13f*std::sin(.033f*age);
        Point goal=unit(outer+side(outer)*bank)*ArenaRadius;
        goal.y=std::clamp(player.y+3.f+1.35f*std::sin(.035f*age),Altitude+1,Altitude+9);
        // If Sonic has flown behind the boss, peel out around him first.
        if (length(delta)<12 && dot(goal-boss,away)<0)
            goal=boss+away*8.f+side(away)*(leftSwipe() ? -12.f : 12.f);
        Point desired=goal-boss;
        desired=desired*(std::min(.095f,.61f/std::max(length(desired),.001f)));
        retreatVelocity=lerp(retreatVelocity,desired,.18f);
        boss=boss+retreatVelocity;
        const float radius=length({boss.x,0,boss.z});
        if (radius>ArenaRadius)
        {
            boss.x*=ArenaRadius/radius;
            boss.z*=ArenaRadius/radius;
        }
    }
    // A fresh boost during the final wind-up or the flight commits the ice
    // to Sonic's current location. Give him Gaia's full lateral speed at once
    // so the actual swept collision still decides a close call.
    void evadeIce(const Input &input)
    {
        const bool held=(input.held&16)!=0;
        const bool pressed=held && !boostHeld;
        boostHeld=held;
        if (!pressed || iceCommitted || stun ||
            !(phase==Phase::IceFlight || (phase==Phase::IceCharge && ChargeTicks-age<=DodgeLead))) return;

        iceCommitted=true;
        iceTarget=player;
        const Point across=side(boss-player);
        const float aim=dot(side(viewForward())*input.x+viewForward()*input.y,across);
        guardEscape=std::abs(aim)>.12f ? std::copysign(1.f,aim) : leftSwipe() ? -1.f : 1.f;
        velocity=across*(guardEscape*TitanFlight::Boost);
        speedBlend=1;
    }
    // Follow the target with the arm as well as with each separate shot.
    void aimAtPlayer(bool ice)
    {
        const Point drift=velocity+recoil;
        const float speed=ice ? IceSpeed : bulletSpeed();
        const float travel=std::max(0.f,length(player-boss)-(ice ? 6.f : 4.f))/speed;
        const float lead=ice ? TitanFlight::Boost : Cruise;
        sight=ice && iceCommitted ? iceTarget :
              player+drift*(travel*std::min(1.f,lead/std::max(.001f,length(drift))));
        if (health) sight.y=std::clamp(sight.y,Floor,Ceiling);
        const float r=std::hypot(sight.x,sight.z);
        if (r>ArenaRadius) { sight.x*=ArenaRadius/r; sight.z*=ArenaRadius/r; }
    }
    void launch(bool ice, Outlet outlet)
    {
        const Point muzzle=outlet.tip;
        Point axis=unit(sight-outlet.center);
        Point hook{};
        int hookTicks=0;
        if (!ice)
        {
            // Fan out from the actual six animated sockets, with different
            // elevations and widths on consecutive turns of the cylinder.
            const Point radial=muzzle-outlet.center;
            Point tangent=radial-axis*dot(radial,axis);
            if (dot(tangent,tangent)<.0001f)
            {
                const Point x=side(axis), y={-axis.y*x.z,x.z*axis.x-x.x*axis.z,x.x*axis.y};
                const float angle=fired*2.39996323f;
                tangent=x*std::cos(angle)+y*std::sin(angle);
            }
            const float spread=.40f+.15f*((5*fired+round)%7);
            const float clearance=curve((length(player-muzzle)-4.f)/17.f);
            const float range=length(player-muzzle);
            if (fired%3==1 && !blocking && range>12.f)
            {
                // Two outlets per turn send long hooks around the rest of
                // the fan. Use the short path against a stationary guard
                // so delayed hooks don't stack up as Sonic boosts out.
                const Point right=side(axis);
                const float sign=dot(tangent,right)<0 ? -1.f : 1.f;
                const float lift=std::clamp(unit(tangent).y*.52f,-.15f,.5f);
                const Point out=unit(right*sign+Point{0,lift,0});
                hookTicks=std::clamp(int(1.4f*range/bulletSpeed()+.5f),6,17);
                hook=out*std::min(range*2.f,84.f);
                axis=unit(axis+out*(2.6f*clearance)+unit(tangent)*.6f);
            }
            else axis=unit(axis+unit(tangent)*(spread*clearance));
        }
        for (auto &shot : shots)
        {
            if (shot.life) continue;
            shot = {muzzle,axis*(ice ? IceSpeed : bulletSpeed()),ice ? 32 : FlightTicks,ice,tick,muzzle};
            if (ice)
            {
                beam[0]=muzzle;
                beamCount=1;
            }
            else
            {
                // Two intercepts, a return shot, and cuts through the current
                // lane. Vary the order and the approach on each revolution.
                const int cycle=fired/Barrels;
                const int pattern=(fired+cycle*5+round*2)%Barrels;
                constexpr float leads[]={1.f,.12f,-.89f,1.f,.35f,-.35f};
                constexpr int locks[]={7,9,6,9,7,8};
                shot.lead=leads[pattern];
                shot.cutTurn=pattern%3==0;
                shot.lockTicks=locks[pattern]+(cycle+barrel+round)%3;
                const Point right=side(sight-muzzle);
                const float sign=((fired+cycle+round)&1) ? -1.f : 1.f;
                // The ring of sockets covers a cone across and above
                // the flight line before it narrows onto a steady path.
                const float angle=(fired+.5f)*1.04719755f+cycle*.71f;
                shot.spread=right*std::cos(angle)+Point{0,std::sin(angle),0};
                shot.arc=(right*sign+Point{0,((pattern+cycle)%3-1)*.82f,0})*
                    std::min(8.f,length(player-muzzle)*.19f);
                if (hookTicks) { shot.arc=hook; shot.hookTicks=hookTicks; }
                shot.guiding=true;
                ++fired;
            }
            fire = ice ? 8 : 5;
            cue = ice ? Cue::Ice : Cue::Fire;
            break;
        }
    }
    void finishIce(bool hit, Point at)
    {
        iceCaught=hit;
        icePoint=at;
        shots={};
        guard=hitTime=0;
        stun=parry=cooldown=swat=0;
        // Vulcan damage has already been spent. A clean core miss leaves
        // steering intact and immediately commits the Dragoon to the swipe.
        enter(hit ? Phase::IceReset : Phase::Drill);
        cue=hit ? Cue::Freeze : Cue::Miss;
    }
    // Measure the bend locally in world space. Keep vertical motion and
    // modest changes of speed. A sudden reversal breaks the prediction.
    Point leadTurn(Point from, Point fallback, float remaining) const
    {
        if (age<int(flightPath.size())) return fallback;
        auto past=[&](int i) { return flightPath[(age-i*SampleStride)%flightPath.size()]; };
        const Point a=player-past(1), b=past(1)-past(2), c=past(2)-past(3);
        const float square=dot(a,a);
        if (square<.16f || dot(b,b)<.16f) return fallback;
        // Normalize the previous chord to the current speed. A steady
        // bend satisfies a + c = 2 cos(angle) b in any flight plane.
        const Point prior=b*std::sqrt(square/dot(b,b));
        const float cosine=dot(a,prior)/square;
        if (cosine<-.2f || cosine>.997f) return fallback;
        const Point error=a+c-prior*(2.f*cosine);
        if (dot(error,error)>.065f*square) return fallback;

        const Point next=a*(2.f*cosine)-prior;
        const float angle=std::acos(cosine);
        const Point radial=(next-a)*(.5f/(cosine-1.f));
        const Point tangent=(next+a)*(.5f/std::sin(angle));
        auto at=[&](float t) {
            const float theta=angle*(t/SampleStride);
            return player+radial*(std::cos(theta)-1.f)+tangent*std::sin(theta);
        };
        const float flight=length(at(remaining)-from)/bulletSpeed()-1.f;
        return at(std::clamp(flight,0.f,12.f));
    }

    void steer(Bolt &shot,Point movement)
    {
        if (!health || (!shot.ice && !shot.guiding)) return;
        const float speed=shot.ice ? IceSpeed : bulletSpeed();
        const float distance=length((shot.locked ? shot.intercept : player)-shot.position);
        const float remaining=std::max(0.f,distance/speed-1.f);
        Point target=player+movement*remaining;
        if (shot.ice)
        {
            if (iceCommitted) target=iceTarget;
        }
        else
        {
            // Choose a point in space first. Continue the bank into it
            // without sampling Sonic again, even if he turns underneath.
            if (!shot.locked)
            {
                const bool fast=!blocking && dot(movement,movement)>Cruise*Cruise*1.1f;
                const float tracking=shot.cutTurn ? focus : 0.f;
                const Point drift=fast ? lerp(trackedMotion*shot.lead,targetVelocity,tracking) : movement;
                const float closing=speed-dot(drift,unit(player-shot.position));
                const float flight=std::max(0.f,distance/std::max(speed*.5f,closing)-1.f);
                shot.intercept=player+drift*flight;
                // The two lead rounds follow through the bank. They still
                // commit to a world position and can miss after a late dodge.
                const float lock=std::lerp(float(shot.lockTicks),5.f,tracking);
                shot.locked=fast && remaining<=lock &&
                    (!shot.hookTicks || tick-shot.born>=shot.hookTicks/2);
                if (fast && tracking>0.f)
                    shot.intercept=lerp(shot.intercept,leadTurn(shot.position,shot.intercept,remaining),tracking);
                if (fast)
                    shot.intercept=shot.intercept+shot.spread*((1-focus)*5.8f);
                shot.intercept.y=std::clamp(shot.intercept.y,Floor,Ceiling);
                const float radius=std::hypot(shot.intercept.x,shot.intercept.z);
                if (radius>ArenaRadius)
                {
                    shot.intercept.x*=ArenaRadius/radius;
                    shot.intercept.z*=ArenaRadius/radius;
                }
            }
            // Ease the outer lane back toward a real intercept. Closing
            // early (a head-on boost) also shortens the hook.
            float bank=curve((remaining-4.f)/7.f);
            if (shot.hookTicks)
                bank=curve((remaining-4.f)/3.f)*curve(1.f-(tick-shot.born)/float(shot.hookTicks));
            target=shot.intercept+shot.arc*bank;
            target.y=std::clamp(target.y,Floor,Ceiling);
        }
        const float edge=std::hypot(target.x,target.z);
        if (!shot.hookTicks && edge>ArenaRadius) { target.x*=ArenaRadius/edge; target.z*=ArenaRadius/edge; }

        // The terminal segment is ballistic. Once a round commits it can
        // neither follow a dodge nor turn around on the far side of Sonic.
        const float travelled=length(shot.position-shot.source);
        const float portion=travelled/std::max(.001f,travelled+distance);
        const float bend=.17f+.58f*curve((portion-.08f)/.43f);
        const float turn=shot.ice ? (iceCommitted ? 1.f : .44f+.56f*curve((7-remaining)/5)) :
                                   remaining<=4 ? 1.f : bend;
        const Point offset=target-shot.position;
        if (dot(offset,offset)>.00001f)
            shot.velocity=unit(lerp(unit(shot.velocity),unit(offset),turn))*speed;
        if (!shot.ice && remaining<=4) shot.guiding=false;
    }
    void trackFlight(Point previous)
    {
        const Point movement=player-previous;
        // Phoenix's feather lead filters all three components of actual
        // motion. Use the horizontal footprint only to judge relocation.
        targetVelocity=lerp(targetVelocity,movement,.25f);
        flightCenter=lerp(flightCenter,player,1.f/72.f);
        const float distance=std::hypot(player.x-flightCenter.x,player.z-flightCenter.z);
        const float local=1-curve((distance-6.8f)/5.f);

        // A held strafe curves in world space as the camera orbits. Test
        // consistency both in the arena and relative to the boss.
        const Point dir=movement*(1.f/std::max(Cruise,length(movement)));
        const Point facing=unit({boss.x-previous.x,0,boss.z-previous.z});
        const Point relative{dot(side(facing),dir),dir.y,dot(facing,dir)};
        heading=lerp(heading,dir,.115f);
        relativeHeading=lerp(relativeHeading,relative,.115f);
        const float aligned=std::max(length(heading),length(relativeHeading));
        const float straight=curve((aligned-.85f)/.085f);
        // Lose precision quickly and reacquire it gradually. These numbers
        // affect aim only. Contact still uses the swept path of each bolt.
        const float aim=blocking ? 0.f : std::max(local,straight);
        focus=std::lerp(focus,aim,aim>focus ? .055f : .32f);

        // Return shots cover both directions along a repeated line.
        if (age>0) flightPath[(age-1)%flightPath.size()]=previous;
        if (dot(trackedMotion,movement)<0) trackedMotion=trackedMotion*-1.f;
        trackedMotion=lerp(trackedMotion,movement,.085f);
    }
    void projectiles(Point previous,float lava=-10.f)
    {
        if (phase==Phase::Cannons) trackFlight(previous);
        for (auto &shot : shots)
        {
            if (!shot.life || shot.born==tick) continue;
            const Point start = shot.position;
            steer(shot,player-previous);
            shot.position = start + shot.velocity;
            --shot.life;
            if (!health)
            {
                // Bolts in flight keep their original paths. Once Sonic
                // falls through the surface there is no invisible guard.
                if (start.y>=lava && shot.position.y<lava)
                {
                    const float u=(start.y-lava)/(start.y-shot.position.y);
                    burstAt(lerp(start,shot.position,u),shot.velocity);
                    shot.life=0;
                }
                continue;
            }
            if (shot.ice && beamCount<int(beam.size())) beam[beamCount++]=shot.position;
            // Test the dense ice core, excluding its translucent outer wind.
            if (crosses(start-previous,shot.position-player,shot.ice ? .90f : blocking ? 1.16f : .81f))
            {
                if (shot.ice) return finishIce(true,player);
                shot.life = 0;
                bulletHit(shot.velocity);
                if (!health) return;
            }
            else if (shot.ice && (!shot.life ||
                     dot((iceCommitted ? iceTarget : player)-shot.position,shot.velocity)<=0))
                return finishIce(false,shot.position);
        }
    }
    static constexpr int contactPose(int i) { return (i&1) ? RightHit : LeftHit; }
    // The sides, heights and depths change independently. Each dash
    // reverses across the armour, with occasional vertical cuts and dives.
    Point strikeSide(int i) const
    {
        constexpr Point cuts[]={
            {-1,.54f,-.38f}, {.94f,-.45f,.12f}, {-.38f,-1,-.36f}, {.53f,1,-.30f},
            {-1,-.24f,.20f}, {.97f,.19f,-.45f}, {-.64f,1,-.43f}, {.26f,-1,-.22f},
            {1,.61f,.18f}, {-.9f,-.66f,-.57f}, {.09f,1,-.38f}, {-.88f,-.13f,.06f},
            {.73f,-.95f,-.27f}, {-.99f,.74f,-.16f}, {1,-.03f,-.57f}, {-.22f,-1,-.46f}
        };
        Point axis=cuts[i%std::size(cuts)];
        if ((i/16)%2) axis.y=-axis.y;
        if (leftSwipe() != (i>=32)) axis.x=-axis.x;
        const Point x=side(direction);
        const Point y={-direction.y*x.z,x.z*direction.x-x.x*direction.z,x.x*direction.y};
        return unit(x*axis.x+y*axis.y+direction*axis.z);
    }
    Point stormTarget(int i) const
    {
        const Point chest=launched() ? anchor : boss;
        if (i==int(Contacts.size())-1) return chest-direction*1.68f;
        return chest-direction*1.30f+strikeSide(i)*1.12f;
    }
    Point strikeDirection(int i) const
    {
        return unit(direction*.52f-strikeSide(i));
    }
    Point strikePosition(int i) const
    {
        if (i<0 || i==int(Contacts.size())-1) return release;
        return stormTarget(i)-strikeDirection(i)*1.02f;
    }
    Point dashPosition(float t) const
    {
        // Each contact has an outward exit and a straight approach to
        // the next punch. Pass in front of the hull between opposing hits.
        if (t<=StormStart || t>=LastPunch) return release;
        const auto next=std::lower_bound(Contacts.begin(),Contacts.end(),t);
        const int i=int(next-Contacts.begin());
        const float start=i ? Contacts[i-1] : StormStart;
        const float u=(t-start)/(*next-start);
        const Point from=strikePosition(i-1), to=strikePosition(i);
        const Point exit=i ? from-strikeDirection(i-1)*.59f : from-direction*.31f;
        const Point entry=to-(i==int(Contacts.size())-1 ? direction : strikeDirection(i))*.77f;
        if (u<.2f) return lerp(from,exit,u*5);
        if (u>.8f) return lerp(entry,to,(u-.8f)*5);
        const float mid=(u-.2f)/.6f;
        return lerp(exit,entry,mid)-direction*((1-std::abs(2*mid-1))*(1.23f+.23f*(i%4)));
    }
    void record(unsigned edges)
    {
        if (!open() || ready()) return;
        const unsigned key = edges&3;
        if (key && queued<3) buffer[queued++] = key;
    }
    void combo()
    {
        if (!open() || swat>12) return;
        if (pose>=0 && !wait)
        {
            ++pose;
            if ((strike==1 && pose==PunchFrames-1) || (strike==2 && pose==KickStart-1))
            {
                // Display the last frame before consuming a buffered link.
                // The native link window is 26 ticks from each punch.
                wait = 12;
                return;
            }
            if (pose==ComboFrames)
            {
                pose=-1;
                strike=0;
            }
            if (pose==LeftHit || pose==RightHit || pose==KickHit || pose==KickFollow)
            {
                hitArmour();
                impact = boss-direction*1.32f;
                flash = pose<32 ? 7 : 11;
                cue = pose<32 ? Cue::Punch : Cue::Kick;
                if (pose==KickHit && ++combos==3)
                {
                    cue = Cue::Ready;
                    queued = 0;
                }
            }
        }
        if (ready()) return;
        if (wait && !--wait)
        {
            pose=-1;
            strike=0;
        }
        if (queued && (strike==0 || wait))
        {
            const unsigned key = buffer[0];
            for (int i=1;i<queued;++i) buffer[i-1]=buffer[i];
            --queued;
            if (key != (strike==2 ? 2u : 1u))
            {
                // A wrong link breaks the current chain only.
                queued = strike = wait = 0;
                pose=-1;
                return;
            }
            swat=0;
            pose = strike*PunchFrames;
            ++strike;
            wait=0;
        }
    }

    template<class Emitter>
    void vulcan(Emitter muzzleAt)
    {
        // Hold the contact position until the drill clears Sonic. The
        // return motion overlaps the retreat and the next gun wind-up.
        if (swipeAge()>=18) retreat();
        aimAtPlayer(false);
        if (fired<shotCount() && age==fireTick(fired))
        {
            barrel=fired%Barrels;
            launch(false,muzzleAt(*this));
        }
    }
    // The player stays in Down on the Gaia retry clock. A copy of the
    // lethal frame runs only the attack already in progress, without a
    // second hit test, player input, another phase or a new voice cue.
    void resumeAttack(const Fight &fatal)
    {
        *this=fatal;
        phase=fatalAttack;
        age=fatalAge;
        recoil=velocity={};
        if (phase==Phase::IceReset)
            anchor=boss-direction*(2.1f*curve(age/28.f));
    }
    template<class Emitter>
    void followThrough(Point falling,float lava,Emitter muzzleAt)
    {
        ++tick;
        ++age;
        cue=Cue::None;
        if (fire) --fire;
        for (auto &burst:bursts) if (burst.life) --burst.life;
        if (phase==Phase::Cannons)
        {
            const Point previous=player;
            player=falling;
            player.y=std::max(lava,player.y);
            velocity=player-previous;
            vulcan(muzzleAt);
            projectiles(previous,lava);
        }
    }

    void step(const Input &input)
    {
        step(input,[](const Fight &f) {
            const Point axis=unit(f.sight-f.boss);
            const bool ice=f.phase==Phase::IceFlight;
            const Point center=f.boss+side(axis)*1.5f+axis*(ice ? 6.f : 4.f);
            const float a=f.barrel*1.04719755f+f.tick*.13f;
            const Point offset=side(axis)*std::cos(a)+Point{0,std::sin(a),0};
            return Outlet(center+offset*(ice ? 0.f : .31f),center);
        });
    }
    struct OpenSky
    {
        float operator()(const Fight &) const { return 2.f; }
    };
    // Resolve the actual animated emitter after this tick's movement and
    // barrel selection. The first visible point is on that exact socket.
    template<class Emitter, class Sweep=OpenSky>
    void step(const Input &input, Emitter muzzleAt, Sweep sweep={})
    {
        cue = Cue::None;
        ++tick;
        ++age;
        for (int *timer : {&stun,&parry,&cooldown,&flash,&swat,&fire,&hitTime})
            if (*timer) --*timer;
        for (auto &burst:bursts) if (burst.life) --burst.life;
        Point previous = player;
        evadeIce(input);
        breakGuard(input);
        if (phase!=Phase::Down) aimView(input);
        if (canFly()) fly(input);
        else
        {
            speedBlend*=.82f;
            if (blocking) slideGuard();
        }
        if (phase==Phase::Drill && (input.pressed&8) && !cooldown)
        {
            parry = ParryTicks;
            cooldown = 25;
            swat = SwatFrames;
        }
        switch (phase)
        {
        case Phase::Intro:
            if (age>=IntroTicks) startBarrage();
            break;
        case Phase::Cannons:
        {
            vulcan(muzzleAt);
            if (age>=barrageTicks())
            {
                shots={};
                enter(Phase::IceCharge);
                aimAtPlayer(true);
                cue=Cue::Cold;
            }
            break;
        }
        case Phase::IceCharge:
        {
            // When Sonic circles the rim, turn toward the centre with him.
            // Translating a fixed direction alongside him pins the strafe
            // against the boundary and erases any speed gained from boost.
            const Point inward=unit({-player.x,0,-player.z});
            // Ignore the short coast after the player releases the stick.
            const float follow=curve((std::hypot(player.x-origin.x,player.z-origin.z)-2.f)/12.f)
                               *curve(std::hypot(player.x,player.z)/ArenaRadius);
            const Point facing=unit(lerp(direction,{inward.x,direction.y,inward.z},follow));
            boss = lerp(boss,player+facing*31.f,.075f);
            aimAtPlayer(true);
            if (age>=ChargeTicks)
            {
                enter(Phase::IceFlight);
                launch(true,muzzleAt(*this));
            }
            break;
        }
        case Phase::IceFlight:
            boss.y += .012f*std::sin(.09f*age);
            break;
        case Phase::IceReset:
        {
            // Give the beam time to dissipate. On a direct hit the ice
            // breaks before the first new shot can leave the revolver.
            boss=anchor+direction*(2.1f*curve(age/28.f));
            if (age==Shatter)
            {
                cue=Cue::Shatter;
                damage(12);
                if (!health) break;
                // Play the complete Super Sonic damage clip as the ice
                // bursts. The gun cannot restart until he has recovered.
                stunDuration=stun=BreakTicks;
            }
            if (age>=Shatter+BreakTicks) startBarrage();
            break;
        }
        case Phase::Drill:
        {
            const int duration = drillTicks();
            if (age==6) cue=Cue::Charge;
            if (age==duration-11) cue=Cue::Swing;
            const float u=rush();
            boss = lerp(anchor,player+direction*SwipeRange,u)
                 + side(direction)*((leftSwipe() ? 1.f : -1.f)*3.f*std::sin(u*3.14159265f));
            if (age>=duration)
            {
                swipeTick=tick;
                if (parry)
                {
                    cue=Cue::Parry;
                    enter(Phase::Stalled);
                    parry=cooldown=0;
                    flash=14;
                    impact=player;
                }
                else
                {
                    swat=0;
                    cue=Cue::Crush;
                    damage(24);
                    if (!health) break;
                    startBarrage();
                    impact=player;
                    stunDuration=stun=33;
                    velocity=unit(player-boss)*.68f;
                }
            }
            break;
        }
        case Phase::Stalled:
        {
            // A single ten-second window starts on the parry. Neither
            // waiting nor landing hits moves its deadline. Once triggered,
            // Triangle plays to completion on its own animation clock.
            if (!open())
            {
                // On timeout only the unfinished round's armour recovers.
                roundDamage=combos=flash=0;
                retreatVelocity={};
                enter(Phase::Recovering);
                hoverStart=tick+RestartBlend+StartMotion;
                break;
            }
            // Keep the pursuit inside the open shaft even after a parry
            // against the perimeter. The disabled machine drifts inward.
            Point mark=anchor+direction*1.2f;
            mark.y=std::clamp(mark.y,Altitude+1.5f,Altitude+5);
            const float radius=length({mark.x,0,mark.z});
            if (radius>18) { mark.x*=18/radius; mark.z*=18/radius; }
            boss = lerp(anchor,mark,curve(age/55.f)) + Point{0,.24f*std::sin(age*.11f),0};
            player = lerp(origin,boss-direction*6.f,curve((age-8)/31.f));
            if (ready() && (input.pressed&4))
            {
                enter(Phase::Storm);
                // Aim the last combination above the lower ring of rocks.
                Point level=unit({direction.x,0,direction.z});
                direction=unit(level+Point{0,lastRound() ? .14f : .04f,0});
                cue=Cue::Flurry;
                break;
            }
            record(input.pressed);
            combo();
            break;
        }
        case Phase::Storm:
        {
            if (!vulnerable() || combos!=3)
            {
                startBarrage();
                break;
            }
            // Keep the flight camera and machine stable while the real
            // player moves between contacts on the receding armour.
            const bool contact=std::binary_search(Contacts.begin(),Contacts.end(),age);
            if (contact) pushSpeed+=.031f+.012f*stormSpeed();
            boss=boss+direction*pushSpeed;
            pushSpeed*=.62f;
            pursuit+=(dot(boss-anchor,direction)-pursuit)*.42f;
            const float gap=4.1f-.92f*stormSpeed();
            release=lerp(origin,anchor+direction*(pursuit-gap),curve(age/float(StormStart)));
            player=dashPosition(float(age));
            if (age<StormStart) break;
            if (age<Contacts.front())
            {
                pose=age-StormStart;
                break;
            }
            const int i=int(std::upper_bound(Contacts.begin(),Contacts.end(),age)-Contacts.begin())-1;
            pose=contactPose(i);
            if (contact)
            {
                cue=Cue::Punch;
                flash=5;
                hitArmour(i);
                impact=stormTarget(i);
                if (age==LastPunch)
                {
                    // This same contact releases the machine. No extra
                    // wind-up, enlarged projection or attached push.
                    ++round;
                    roundDamage=combos=0;
                    enter(finishing() ? Phase::Launch : Phase::Knockback);
                    pose=contactPose(i);
                    break;
                }
            }
            break;
        }
        case Phase::Recovering:
            // Re-engage the engines without advancing the round or launching.
            if (age>RestartBlend) retreat();
            if (age==RestartBlend+48*2) cue=Cue::Reboot;
            if (age>=RestartBlend+StartMotion+24) startBarrage();
            break;
        case Phase::Knockback:
            pose = age<KickStart-RightHit ? RightHit+age : -1;
            // Settle before egb_start so its own root motion supplies the
            // lift and sweep. Leave the last half-second to the hover loop.
            if (age<=Recover && !knockbackStopped)
            {
                const Point from=boss;
                const float brake=curve((age-16)/float(Recover-16));
                const float arc=std::sin(3.14159265f*age/Recover);
                const float travel=23.f*(1-std::pow(.947f,float(age)));
                boss=anchor+direction*(travel+(18.f-travel)*brake)+Point{0,1.7f*arc*arc,0};
                const float hit=sweep(*this);
                if (hit<=1)
                {
                    boss=from+(boss-from)*hit;
                    knockbackStopped=true;
                }
            }
            if (age==SpreadArms) cue=Cue::Reboot;
            if (age>=KnockbackTicks) startBarrage();
            break;
        case Phase::Launch:
        {
            const Point from=boss;
            pose = age<KickStart-RightHit ? RightHit+age : -1;
            player = origin + direction*(2*curve(age/22.f));
            // Unobstructed, the throw covers over four arena diameters.
            // Sweep before advancing the explosion clock or playing audio.
            boss=anchor+direction*(age*(3.02f-.0085f*age))+Point{0,age*.34f,0};
            const float hit=sweep(*this);
            launchAge=age;
            if (hit<=1 || age>=LaunchTicks)
            {
                if (hit<=1) boss=from+(boss-from)*hit;
                enter(Phase::Blast);
                cue=Cue::Explosion;
            }
            break;
        }
        case Phase::Blast:
            if (age>=BlastTicks) enter(Phase::Clear);
            break;
        case Phase::Clear: break;
        case Phase::Down:
            // The Dark Gaia Battle owns position and timing through the
            // fatal fall. Its pose is mapped back into this arena each tick.
            break;
        }
        if (phase==Phase::Cannons || phase==Phase::IceCharge || phase==Phase::IceFlight)
            projectiles(previous);
        guardAge=blocking ? guardAge+1 : 0;
        guard=std::clamp(guard+(blocking ? 1 : -1),0,GuardTicks);
    }
};
}
