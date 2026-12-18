#include "dragoon_fight.h"
#include <cassert>
#include <cstdio>
using namespace Dragoon;

static int reach(Fight &f, Phase phase, bool evade=false)
{
    for (int i=0; i<1200; ++i)
    {
        if (f.phase==phase) return i;
        Input in{};
        if (evade && f.phase==Phase::IceFlight)
        {
            in.held=16;
            in.x=1;
        }
        f.step(in);
    }
    assert(false);
    return 0;
}
// Former no-damage route. Keeping the same lateral lane should be unsafe.
static Input strafe(const Fight &f)
{
    const int lane=f.round ? f.age/28 : (f.age+2)/25;
    const bool left=bool(lane&1);
    return {16,0,left ? -1.f : 1.f};
}
// Cross the arena and change course between salvos. Recenter before ice.
static Input weave(const Fight &f, int pitch, float period, float heading)
{
    const int bank=f.age-(Fight::FirstFire-76);
    if (bank<0) return {};
    const float beat=bank*6.28318531f/period;
    const float a=heading+.15f*beat+.95f*std::sin(beat)+.50f*std::cos(.52f*beat);
    const unsigned center=f.age==f.lastFire()+20 ? TitanFlight::Recenter : 0;
    return {16,center,std::cos(a),std::sin(a),0,bank<pitch ? 1.f : 0.f};
}
static void evadeBarrage(Fight &f)
{
    // A wall or a previous knockback can obstruct a bank. Try distinct
    // paths from the same opening and require a clean run on real inputs.
    for (float heading : {0.f,1.57079633f,3.14159265f,-1.57079633f})
        for (int pitch : {0,2,8,14})
            for (float period : {28.f,32.f,36.f,24.f,22.f,25.f,35.f,39.f})
            {
                Fight run=f;
                const Point start=run.player;
                float travel=0;
                while (run.phase==Phase::Cannons && !run.bulletCaught)
                {
                    run.step(weave(run,pitch,period,heading));
                    travel=std::max(travel,std::hypot(run.player.x-start.x,run.player.z-start.z));
                }
                if (travel>=18.f && !run.bulletCaught && run.phase==Phase::IceCharge)
                {
                    assert(run.health==f.health && run.lostRings==f.lostRings);
                    f=run;
                    return;
                }
            }
    assert(false && "No clean bank through this volley");
}
// Run actual projectile collision for all four damage/dodge combinations.
static void sequence(Fight &f, bool bullets, bool ice)
{
    reach(f,Phase::Cannons);
    assert(!f.bulletCaught && !f.iceCaught && !f.fired);
    if (bullets)
    {
        while (f.phase==Phase::Cannons) f.step({});
    }
    else evadeBarrage(f);
    assert(f.phase==Phase::IceCharge && f.bulletCaught==bullets);
    assert(f.fired==(f.round ? 60 : 48) && f.barrageTicks()==(f.round ? 426 : 425));
    assert(!f.blocking && f.canFly());
    reach(f,Phase::IceFlight);
    assert(f.cue==Cue::Ice);
    while (f.phase==Phase::IceFlight)
        f.step(ice ? Input{} : Input{16,0,f.leftSwipe() ? 1.f : -1.f});
    assert(f.frozen()==ice && f.iceCaught==ice && f.bulletCaught==bullets);
    assert(f.phase==(ice ? Phase::IceReset : Phase::Drill));
    for (auto &shot:f.shots) assert(!shot.life);
    if (!ice) return;

    Point start=f.player;
    int health=f.health;
    int delay=Fight::Shatter+Fight::BreakTicks;
    for (int i=1;i<=delay;++i)
    {
        f.step({24,8,1,1,1,1});
        assert(!f.parry && !f.parryWindow() && !f.open());
        assert(f.frozen()==(ice && i<Fight::Shatter));
        assert((f.cue==Cue::Shatter)==(ice && i==Fight::Shatter));
        if (ice && i>=Fight::Shatter) assert(f.stun==delay-i);
        else assert(!f.stun);
        assert(length(f.player-start)<.0001f);
        assert(f.phase==(i==delay ? Phase::Cannons : Phase::IceReset));
    }
    assert(!f.bulletCaught && !f.iceCaught && !f.guard && !f.beamCount && !f.fired);
    assert(f.health==health-(ice ? 12 : 0));
}
static void parry(Fight &f, int early)
{
    assert(f.phase==Phase::Drill && !f.frozen());
    float range=length(f.boss-f.player);
    int duration=f.drillTicks();
    for (int i=1;i<=duration;++i)
    {
        f.step({16,i==duration-early ? 8u : 0u,1,0,0,1});
        if (i==duration-1) assert(length(f.boss-f.player)<range*.65f);
    }
}
static void combos(Fight &f)
{
    assert(f.open());
    for (int i=0;i<3;i++)
    {
        f.step({4,4});
        assert(f.open() && !f.ready());
        for (unsigned key : {1u,1u,2u}) f.step({key,key});
        for (int j=0;j<100 && f.combos==i;++j) f.step({});
        assert(f.combos==i+1);
        for (int j=0;j<42;++j) f.step({});
        assert(f.combos==i+1);
    }
    assert(f.ready());
    f.step({4,4});
    assert(f.phase==Phase::Storm);
    int punches=0, previous=-1, gap=100;
    const int start=f.tick;
    int lastPoints=f.bossPoints();
    float lastHp=f.bossHealth();
    assert(lastPoints==(Fight::Rounds-f.round)*Fight::RoundHP-12*Fight::StrikeDamage);
    const Point axis=f.direction, startPosition=f.boss;
    float displacement=0;
    int reversals=0, above=0, below=0, hidden=0, left=0, right=0;
    Point prior=f.framingPlayer();
    while (f.phase==Phase::Storm)
    {
        f.step({});
        assert(f.pose>=-1 && f.pose<Fight::KickStart);
        assert(f.bossHealth()<=lastHp);
        const int elapsed=f.tick-start;
        assert(f.vanished()==(elapsed>=Fight::StormStart && elapsed<Fight::LastPunch));
        if (f.vanished()) ++hidden;
        assert(length(f.framingPlayer()-prior)<.36f);
        prior=f.framingPlayer();
        assert((f.bossHealth()<lastHp)==(f.cue==Cue::Punch));
        assert(lastPoints-f.bossPoints()==(f.cue==Cue::Punch ? 23 : 0));
        lastPoints=f.bossPoints();
        lastHp=f.bossHealth();
        if (f.cue!=Cue::Punch) continue;
        assert(elapsed==Fight::Contacts.at(punches));
        assert(f.pose==(punches%2 ? Fight::RightHit : Fight::LeftHit));
        if (f.pose==Fight::LeftHit) ++left;
        else ++right;
        assert(length(f.player-f.strikePosition(punches))<.0001f);
        assert(length(f.impact-f.stormTarget(punches))<.0001f);
        const float push=dot(f.boss-startPosition,axis);
        assert(push>displacement && push-displacement<.2f);
        if (f.vanished())
        {
            assert(f.vulnerable() && !f.open());
            assert(length(f.player-f.framingPlayer())>1.f);
            const Point arm=unit(f.impact-f.player);
            assert(dot(arm,f.strikeDirection(punches))>.9999f);
            const auto radial=f.strikeSide(punches);
            if (punches && dot(f.strikeSide(punches-1),radial)<-.25f) ++reversals;
            if (radial.y>.6f) ++above;
            if (radial.y<-.6f) ++below;
        }
        else
        {
            assert(!f.vulnerable() && f.launched() && punches==63);
            assert(length(f.player-f.impact)<3.f);
        }
        displacement=push;
        if (previous>=0)
        {
            assert(elapsed-previous<=gap);
            gap=elapsed-previous;
        }
        previous=elapsed;
        ++punches;
    }
    assert(left==32 && right==32);
    assert(hidden==Fight::LastPunch-Fight::StormStart);
    assert(reversals>=35 && above>=10 && below>=10);
    assert(displacement>5.5f && displacement<7.f);
    assert(Fight::LastPunch==198 && punches==64 && gap==2);
    assert(!f.age && f.launched() && f.cue==Cue::Punch && f.pose==Fight::RightHit);
    assert(f.tick==start+Fight::Contacts.back());
    assert(length(f.boss-f.player)>3);
}
static void barrage()
{
    Fight f;
    reach(f,Phase::Cannons);
    const float startingRange=length(f.player-f.boss);
    float furthest=startingRange;
    int spawned=0, landed=0, blocked=0;
    int hpAtBlock=0, atEdge=0;
    Point edge{};
    while (f.phase==Phase::Cannons)
    {
        const bool locked=f.blocking;
        Input input=locked ? Input{0,0,1,1,0,1} : Input{};
        const Point before=f.player;
        Point muzzle{};
        int health=f.health;
        f.step(input,[&](const Fight &state) {
            assert(state.phase==Phase::Cannons);
            assert(state.barrel==spawned%Fight::Barrels);
            assert(state.age==Fight::FirstFire+spawned*5);
            ++spawned;
            // A moving per-barrel fixture catches old-frame emission and
            // advancing a projectile before its first render.
            muzzle=state.boss+Point{.18f*state.barrel,.15f,2.5f};
            return muzzle;
        });
        furthest=std::max(furthest,length(f.player-f.boss));
        if (f.cue==Cue::Fire)
        {
            int born=0;
            for (auto &s:f.shots)
            {
                if (!s.life || s.born!=f.tick) continue;
                assert(!s.ice && length(s.position-muzzle)<.00001f);
                assert(length(s.source-muzzle)<.00001f);
                ++born;
            }
            assert(born==1 && f.fired==spawned);
        }
        if (f.hitTime==9)
        {
            if (f.blockedHit)
            {
                assert(f.health==health-1 && f.blocking);
                ++blocked;
            }
            else
            {
                assert(health-f.health==2 && length(f.recoil)>.11f);
                ++landed;
            }
        }
        if (!locked && f.blocking)
        {
            assert(landed==1 && f.bulletCaught && f.guardAge==1);
            assert(std::hypot(f.player.x,f.player.z)<Fight::ArenaRadius-5.f);
            hpAtBlock=f.health;
        }
        if (locked)
        {
            assert(f.health==hpAtBlock-blocked && !f.boost && !length(f.velocity));
            assert(length(f.player-before)<.4f);
            if (f.phase==Phase::Cannons)
            {
                assert(f.blocking && !f.canFly());
                assert(f.guard==std::min(f.guardAge,Fight::GuardTicks));
            }
            if (atEdge) assert(length(f.player-edge)<.0001f);
            if (std::hypot(f.player.x,f.player.z)>Fight::ArenaRadius-.0001f)
            {
                if (!atEdge) edge=f.player;
                ++atEdge;
            }
        }
        assert(f.age<=f.barrageTicks());
    }
    assert(furthest>startingRange+18 && landed==1 && blocked>5 && atEdge>25);
    assert(spawned==landed+blocked && f.phase==Phase::IceCharge && !f.blocking);
    assert(f.health==100-2*landed-blocked && f.health==51);
    f.step({16,0,1});
    assert(f.canFly() && length(f.player-edge)>.01f);
    for (int i=0;i<Fight::GuardTicks;++i) f.step({});
    assert(f.guardBlend()==0);

    // Merely flying out to the ring without being hit cannot trap Sonic.
    Fight free;
    free.player={0,0,Fight::ArenaRadius};
    free.startBarrage();
    free.step({16,0,0,-1});
    assert(free.canFly() && !free.blocking);
}

static void iceTracking()
{
    Fight f;
    reach(f,Phase::IceCharge);
    for (int i=1;i<Fight::ChargeTicks;++i)
    {
        f.step({});
        assert(f.phase==Phase::IceCharge && !f.beamCount);
    }
    f.step({});
    assert(f.phase==Phase::IceFlight && f.beamCount==1 && f.cue==Cue::Ice);
    Point initial=f.shots[0].velocity;
    assert(std::abs(length(initial)-Fight::IceSpeed)<.0001f);
    const Point source=f.beam[0];
    for (int i=0;i<5;++i) f.step({16,0,1});
    assert(f.phase==Phase::IceFlight && f.beamCount==6);
    assert(f.iceCommitted && f.boost);
    assert(length(f.beam[0]-source)<.0001f);
    for (int i=1;i<f.beamCount;++i)
        assert(std::abs(length(f.beam[i]-f.beam[i-1])-Fight::IceSpeed)<.001f);
    assert(reach(f,Phase::Drill,true)<12);
    assert(!f.frozen() && f.bulletCaught && f.boost && f.canFly());
    assert(f.cue==Cue::Miss && f.iceFlightTicks>0 && !f.stun);
    parry(f,5);
    assert(f.open() && f.bulletCaught && f.malfunction);
}

static void vulcanTracking()
{
    // At equal range the two outer lanes must visibly clear the short
    // spread, approach from opposite sides and still make real contact.
    float left=0, right=0, inner=0;
    for (int i=0;i<Fight::Barrels;++i)
    {
        Fight f;
        f.startBarrage();
        const Point hub{0,Fight::Altitude,-11};
        const float angle=i*1.04719755f;
        const Point muzzle=hub+Point{.31f*std::cos(angle),.31f*std::sin(angle),0};
        f.player=f.sight={0,Fight::Altitude,22};
        f.fired=f.barrel=i;
        f.launch(false,Outlet(muzzle,hub));
        auto &bolt=f.shots[0];
        assert((bolt.hookTicks>0)==(i==1 || i==4));
        while (bolt.life)
        {
            ++f.tick;
            f.projectiles(f.player);
            if (bolt.hookTicks)
            {
                left=std::min(left,bolt.position.x);
                right=std::max(right,bolt.position.x);
                assert(std::abs(length(bolt.velocity)-f.bulletSpeed())<.00001f);
            }
            else inner=std::max(inner,std::abs(bolt.position.x));
        }
        assert(f.lostRings==1);
    }
    assert(-left>16.f && right>16.f && std::min(-left,right)>2.f*inner);

    for (int round=0;round<Fight::Rounds;++round)
    {
        // Different reversal rates and initial directions must not cancel
        // the velocity estimate for a whole cylinder.
        for (int cadence : {10,18,25,28,36,45,64})
            for (float sign : {-1.f,1.f})
            {
                Fight f;
                f.round=round;
                f.startBarrage();
                while (f.phase==Phase::Cannons)
                {
                    const float x=(f.age/cadence)%2 ? -sign : sign;
                    f.step({16,0,x});
                }
                assert(f.lostRings>0 && f.health>0);
            }
    }
    // A turn after lock must leave the remaining bank and flight identical.
    Fight a;
    a.startBarrage();
    while (!a.shots[0].locked && a.age<Fight::FirstFire+24) a.step({16,0,1});
    auto shot=a.shots[0];
    assert(shot.locked && shot.guiding && !shot.ice);
    Fight b=a;
    b.player={10,Fight::Ceiling,0};
    auto other=shot;
    for (int i=0;i<20 && shot.guiding;++i)
    {
        a.steer(shot,{.5f,0,0});
        b.steer(other,{-.2f,.4f,.1f});
        assert(length(shot.velocity-other.velocity)<.00001f);
        shot.position=shot.position+shot.velocity;
        other.position=other.position+other.velocity;
    }
    assert(!shot.guiding && !other.guiding);
}
static void steadyTurns()
{
    Fight turn;
    auto point=[](int tick) {
        const float a=.18f*tick;
        return Point{3*std::cos(a),6+1.8f*std::sin(a),2.4f*std::sin(a)};
    };
    turn.age=int(turn.flightPath.size());
    for (int i=0;i<turn.age;++i) turn.flightPath[i]=point(i);
    turn.player=point(turn.age);
    const Point expected=point(turn.age+6), origin=expected+Point{0,0,7*turn.bulletSpeed()};
    assert(length(turn.leadTurn(origin,{},6)-expected)<.001f);
    // A change of plane should put the shot back on its normal aim.
    turn.player.y+=1;
    assert(length(turn.leadTurn(origin,{},6))==0);

    // Include the old clean route, which varied stick speed while still
    // circling over the same ground. Pitch both ways to the vertical limit.
    for (int round=0;round<Fight::Rounds;++round)
        for (int period : {24,30,36,45,60,75,90,120})
            for (float direction : {-1.f,1.f})
                for (int pitch : {0,24,46,-46})
                for (bool vary : {false,true})
                {
                    Fight f;
                    f.round=round;
                    f.startBarrage();
                    while (f.phase==Phase::Cannons)
                    {
                        const int t=f.age-(pitch ? Fight::FirstFire-48 : 0);
                        Input input{};
                        if (t>=0)
                        {
                            const float swing=vary ? .42f*std::sin(.12f*t) : 0.f;
                            const float angle=direction*(t*6.28318531f/period+swing);
                            const float tilt=t<std::abs(pitch) ? std::copysign(1.f,float(pitch)) : 0.f;
                            input={16,0,std::cos(angle),std::sin(angle),0,tilt};
                        }
                        f.step(input);
                    }
                    assert(f.lostRings>0 && f.health>0 && f.fired==f.shotCount());
                    if (std::abs(pitch)==46 && period<=60) assert(f.lostRings>=5);
                }
}
static void arenaMovement()
{
    // An unchanging stick can still trace a curve in world space when
    // the camera follows Eggman. Check diagonal and lateral holds too.
    for (int round=0;round<Fight::Rounds;++round)
        for (int i=0;i<24;++i)
        {
            Fight f;
            f.round=round;
            f.startBarrage();
            const float angle=i*6.28318531f/24;
            while (f.phase==Phase::Cannons)
                f.step({16,0,std::cos(angle),std::sin(angle)});
            assert(f.lostRings>=8 && f.health<90);
        }

    // A fresh barrage must not inherit the last flight or its aim.
    Fight f;
    f.startBarrage();
    while (f.age<100) f.step({16,0,1});
    assert(f.focus>.9f);
    f.startBarrage();
    assert(!f.focus && !length(f.flightCenter-f.player));
    assert(!length(f.heading) && !length(f.relativeHeading) && !length(f.targetVelocity));
}
static void evasion()
{
    for (int round=0;round<Fight::Rounds;++round)
        for (float side:{-1.f,1.f})
        {
            Fight start;
            start.round=round;
            reach(start,Phase::Cannons);
            for (bool boost:{false,true})
            {
                Fight f=start;
                int bends=0, commits=0;
                const Input hold{boost ? 16u : 0u,0,side};
                while (f.phase==Phase::Cannons)
                {
                    auto before=f.shots;
                    f.step(hold);
                    for (size_t i=0;i<f.shots.size();++i)
                    {
                        const auto &shot=f.shots[i];
                        if (!shot.life) continue;
                        assert(std::abs(length(shot.velocity)-f.bulletSpeed())<.00001f);
                        if (shot.born==f.tick) continue;
                        const float turn=length(shot.velocity-before[i].velocity);
                        if (!before[i].guiding) assert(!turn);
                        if (turn>.2f) ++bends;
                        if (before[i].guiding && !shot.guiding) ++commits;
                    }
                }
                assert(f.bulletCaught && bends>f.shotCount() && commits>f.shotCount()/2);
                assert(boost ? (f.lostRings>=4 && f.lostRings<f.shotCount()/2) :
                               f.lostRings==f.shotCount());
                while (f.phase==Phase::IceCharge || f.phase==Phase::IceFlight) f.step(hold);
                assert(f.frozen() && !f.iceCommitted);
            }
            Fight predictable=start;
            while (predictable.phase==Phase::Cannons) predictable.step(strafe(predictable));
            assert(predictable.bulletCaught && predictable.lostRings>=6);
            Fight moving=start;
            evadeBarrage(moving);
            assert(!moving.bulletCaught && moving.health==100);
            // At the wall, holding or pressing too early is tracked into
            // the freeze. A real late boost keeps Sonic moving into Drill.
            for (int trigger : {-90,-22,-8,-6,-3,0,2,4,8})
            {
                Fight f=moving;
                f.player={0,Fight::Altitude,Fight::ArenaRadius};
                f.velocity={};
                f.boss={0,Fight::Altitude+3,-6};
                f.enter(Phase::IceCharge);
                float change=0;
                while (f.phase==Phase::IceCharge || f.phase==Phase::IceFlight)
                {
                    int t=f.phase==Phase::IceFlight ? f.age : f.age-Fight::ChargeTicks;
                    Point v=f.shots[0].velocity;
                    f.step(t>=trigger ? Input{16,16,side} : Input{});
                    if (t>=0 && f.phase==Phase::IceFlight)
                        change+=length(v-f.shots[0].velocity);
                }
                bool escaped=trigger>=-6 && trigger<=4;
                assert(f.frozen()!=escaped && f.iceCaught!=escaped);
                if (escaped)
                {
                    assert(f.phase==Phase::Drill && f.cue==Cue::Miss);
                    assert(f.canFly() && f.boost && length(f.velocity)>.45f);
                }
                else
                {
                    assert(f.cue==Cue::Freeze && f.phase==Phase::IceReset);
                    if (trigger==-90) assert(change>.01f && !f.iceCommitted);
                }
            }
        }
    // Aiming stays fixed while different outlets diverge radially.
    for (int n=0;n<Fight::Barrels;++n)
    {
        Fight f;
        f.player=f.sight={0,Fight::Altitude,Fight::ArenaRadius};
        const float angle=n*1.04719755f;
        const Point radial{.31f*std::cos(angle),.31f*std::sin(angle),0};
        const Point hub{0,Fight::Altitude,-11};
        f.startBarrage();
        f.barrel=f.fired=n;
        f.launch(false,Outlet(hub+radial,hub));
        const auto &shot=f.shots[0];
        assert(length(shot.source-(hub+radial))==0 && dot(shot.velocity,radial)>0);
        float spread=0;
        for (int j=0;j<24 && !f.blocking;++j)
        {
            ++f.tick;
            f.projectiles(f.player);
            spread=std::max(spread,dot(shot.position-hub,unit(radial)));
        }
        // Every outlet clears the barrel radially before its round bends
        // back in. A stationary target still takes one hit per round.
        assert(spread>2.f && dot(shot.velocity,radial)<0);
        assert(f.lostRings==1 && f.blocking && !shot.life);
    }
}

static void opening()
{
    Fight f;
    for (int i=0;i<Fight::IntroTicks;++i)
    {
        assert(f.phase==Phase::Intro && !f.canFly() && !f.whiteout());
        assert(f.startMotionAge()==(i<=Fight::StartMotion ? i : -1));
        assert(!f.fired && !f.parry && !f.queued && !f.guard);
        f.step({31,31,1,1,1,1});
    }
    assert(f.phase==Phase::Cannons && f.health==100 && !f.fired);
    assert(Fight::TitleStart + Fight::StartMotion < Fight::IntroTicks);
}

static void flightControls()
{
    Fight f;
    f.startBarrage();
    assert(f.player.y==Fight::Altitude && !f.manual && !f.orbit);
    const Point still=f.player;
    f.step({0,0,.05f,.05f,.1f,.1f});
    assert(!f.manual && !length(f.player-still));
    assert(dot(f.viewForward(),unit(f.boss-f.player))>.99999f);

    // Rotate in place, release, then fly along the retained world heading.
    for (int i=0;i<24;++i) f.step({0,0,0,0,.78f,.62f});
    assert(f.manual && f.orbit==Fight::ViewTicks && !length(f.player-still));
    for (int i=0;i<26;++i) f.step({});
    const Point aim=f.viewForward();
    assert(aim.y>.3f && dot(aim,unit(f.boss-f.player))<.9f);
    for (int i=0;i<12;++i) f.step({0,0,0,1});
    assert(dot(f.viewForward(),aim)>.99999f && dot(unit(f.velocity),aim)>.99999f);
    assert(f.player.y>still.y && f.player.y<=Fight::Ceiling);
    const float cruise=length(f.velocity);
    for (int i=0;i<12;++i) f.step({16});
    assert(f.boost && length(f.velocity)>cruise && dot(unit(f.velocity),aim)>.99999f);

    // R3 restores automatic framing without snapping to the opposite side.
    f.step({0,TitanFlight::Recenter});
    assert(!f.manual && f.orbit && dot(aim,f.viewForward())>.99f);
    for (int i=1;i<Fight::ViewTicks;++i) f.step({});
    assert(!f.orbit && dot(f.viewForward(),unit(f.boss-f.player))>.99999f);
    const float startYaw=f.yaw;
    for (int i=0;i<160;++i) f.aimView({0,0,0,0,1,0});
    assert(f.yaw<startYaw-6.28f);
    for (int i=0;i<120;++i) f.aimView({0,0,0,0,0,-1});
    assert(f.pitch==-1.545f && f.viewForward().y<-.999f);
    for (int i=0;i<120;++i) f.aimView({0,0,0,0,0,1});
    assert(f.pitch==1.545f && f.viewForward().y>.999f);
    f.enter(Phase::Drill);
    f.age=f.drillTicks()-1;
    f.step({8,8});
    assert(f.open());
    for (int i=0;i<Fight::ViewTicks;++i) f.step({0,0,0,0,1,1});
    assert(!f.manual && !f.orbit);
}

static void recoveryControls()
{
    for (auto phase : {Phase::Recovering,Phase::Knockback})
    {
        Fight f;
        f.round=1;
        f.enter(phase);
        const int follow=phase==Phase::Knockback ? Fight::KickStart-Fight::RightHit : 0;
        const int start=phase==Phase::Knockback ? Fight::Recover : Fight::RestartBlend;
        Point previous=f.player;
        while (f.phase==phase)
        {
            const int t=f.age+1;
            Input input{16,0,(t/30)%2 ? -1.f : 1.f,0,.55f,0};
            f.step(input);
            if (t<follow)
            {
                assert(f.cinematic() && !f.canFly() && !length(f.player-previous));
                continue;
            }
            assert(f.canFly() && f.boost && f.manual && !f.stun && !f.cinematic());
            if (t==start || t==start+60 || t==start+120 || t==start+180)
                assert(length(f.player-previous)>.01f);
            assert(!f.vulnerable() && f.bossPoints()==2*Fight::RoundHP);
            previous=f.player;
        }
        assert(f.phase==Phase::Cannons && f.manual && f.boost);
    }
}

static void wideShot()
{
    for (int round=0;round<Fight::Rounds;++round)
    {
        Fight lost;
        lost.round=round;
        lost.health=2;
        lost.startBarrage();
        while (lost.phase==Phase::Cannons) lost.step({});
        assert(lost.phase==Phase::Down && lost.fatalAttack==Phase::Cannons);
        assert(lost.health==0 && lost.fatalAge>Fight::FirstFire && lost.fired>1);
        Fight attack;
        attack.resumeAttack(lost);
        assert(attack.age==lost.fatalAge && attack.barrel==lost.barrel);
        int count=lost.fired,active=0;
        for (const auto &shot:attack.shots) active+=shot.life>0;
        assert(active>0);
        bool splash=false;
        for (int t=1;t<=112;++t)
        {
            Point target=lost.origin-Point{0,.21f*t,0};
            lost.step({31,31,1,1,1,1});
            attack.followThrough(target,-10.f,[&](const Fight &state) {
                assert(state.barrel==count%Fight::Barrels);
                assert(state.age==Fight::FirstFire+count*state.shotGap());
                ++count;
                return Outlet(state.boss+Point{.2f,0,2});
            });
            assert(lost.phase==Phase::Down && lost.age==t && !lost.health);
            assert(attack.fired==count && !attack.health && !attack.blocking);
            assert(attack.tick==lost.tick && attack.age==lost.fatalAge+t);
            assert(attack.phase==Phase::Cannons);
            assert((attack.cue==Cue::Fire)==((attack.age-Fight::FirstFire)%attack.shotGap()==0));
            for (const auto &blast:attack.bursts)
                if (blast.life && std::abs(blast.position.y+10.f)<.001f) splash=true;
        }
        assert(splash && count-lost.fired>=22);
        // A lethal swipe or shattering ice must finish on the same clock.
        // Buttons during the fall cannot reopen the fight.
        for (bool ice:{false,true})
        {
            Fight f;
            f.round=round;
            f.health=ice ? 12 : 24;
            f.startBarrage();
            evadeBarrage(f);
            reach(f,Phase::IceFlight);
            while (f.phase==Phase::IceFlight)
                f.step(ice ? Input{} : Input{16,0,f.leftSwipe() ? 1.f : -1.f});
            const auto terminal=ice ? Phase::IceReset : Phase::Drill;
            assert(f.phase==terminal);
            reach(f,Phase::Down);
            assert(f.fatalAttack==terminal && f.fatalAge==(ice ? Fight::Shatter : f.drillTicks()));
            assert(f.cue==(ice ? Cue::Shatter : Cue::Crush));
            Fight action;
            action.resumeAttack(f);
            for (int t=1;t<=112;++t)
            {
                f.step({31,31,1,1,1,1});
                action.followThrough(f.origin-Point{0,.21f*t,0},-10.f,[](const Fight &state) {
                    assert(false);
                    return Outlet(state.boss);
                });
                assert(!action.frozen() && action.phase==terminal && action.age==f.fatalAge+t);
                assert(f.phase==Phase::Down && !f.health && !f.vulnerable() && f.round==round);
            }
        }
    }
}
static void vulcanDamage()
{
    for (int round=0;round<Fight::Rounds;++round)
    {
        Fight f;
        f.round=round;
        f.startBarrage();
        int hits=0, chimes=0, lastChime=-Fight::ChimeGap;
        while (f.phase==Phase::Cannons)
        {
            const auto before=f.health;
            f.step({});
            if (f.hitTime==9)
            {
                assert(f.blockedHit==(hits>0) && before-f.health==(hits ? 1 : 2));
                assert(f.lostRings==hits+1);
                if (f.chimeTick==f.tick)
                {
                    assert(f.tick-lastChime>=Fight::ChimeGap);
                    lastChime=f.tick;
                    ++chimes;
                }
                else assert(hits && f.tick-lastChime<Fight::ChimeGap);
                int flashes=0;
                for (const auto &burst:f.bursts) if (burst.life==Fight::ImpactTicks)
                {
                    assert(length(burst.position-f.shotContact)<.0001f);
                    assert(burst.ring==hits);
                    ++flashes;
                }
                assert(flashes==1);
                ++hits;
            }
            else assert(f.health==before && f.chimeTick!=f.tick && f.lostRings==hits);
        }
        assert(chimes>0 && chimes<=10);
        assert(hits==f.shotCount() && f.health==(round ? 39 : 51));
        // A blocked round at the wall can be fatal. Two bullets reaching
        // the same position in one simulation step each count exactly once.
        f.startBarrage();
        f.player={0,Fight::Altitude,Fight::ArenaRadius};
        f.health=4;
        auto fire=[&](int slot) {
            f.shots[slot]={f.player-Point{0,0,2},Point{0,0,3},12,false,f.tick-1};
        };
        fire(0);
        fire(1);
        f.projectiles(f.player);
        assert(f.health==1 && f.blocking && f.blockedHit && !length(f.recoil));
        assert(f.bursts[0].life==Fight::ImpactTicks && f.bursts[1].life==Fight::ImpactTicks);
        assert(f.bursts[0].ring==hits && f.bursts[1].ring==hits+1);
        assert(f.lostRings==hits+2 && f.chimeTick==f.tick);
        f.projectiles(f.player);
        assert(f.health==1);
        fire(0);
        f.projectiles(f.player);
        assert(!f.health && !f.blocking && !f.vulnerable() && f.phase==Phase::Down);
        assert(f.fatalAttack==Phase::Cannons);
        assert(f.lostRings==hits+3 && f.bursts[2].ring==hits+2);
        f.burstAt({0,-10,0},{0,-1,0});
        assert(f.bursts[3].ring<0 && f.lostRings==hits+3);
    }
}
static void swipeRecovery()
{
    static_assert(Fight::swingFrame(-38)==0 && Fight::swingFrame(0)==38 &&
                  Fight::swingFrame(Fight::SwipeEnd)==68);
    for (int round=0;round<Fight::Rounds;++round)
    {
        Fight f;
        f.round=round;
        sequence(f,false,false);
        const float intact=f.bossHealth();
        for (int t=-Fight::SwipeContact;t<=Fight::SwipeEnd;++t)
        {
            assert(f.swipeAge()==t && !f.vulnerable() && f.bossHealth()==intact);
            assert(Fight::swingFrame(t)>=Fight::swingFrame(t-1));
            if (t==0) assert(f.cue==Cue::Crush && f.health==76);
            if (t>=0)
            {
                assert(f.phase==Phase::Cannons && f.health==76 && !f.parryWindow());
                assert(!f.fired && f.cue!=Cue::Parry);
                if (t<18) assert(length(f.boss-f.anchor)<.0001f);
            }
            f.step({7,7});
        }
        assert(!f.combos && !f.queued && !f.malfunction);
    }
}
static void guardedArmour()
{
    for (int round=0;round<Fight::Rounds;++round)
    {
        Fight f;
        f.round=round;
        const float hp=f.bossHealth();
        f.enter(Phase::Stalled);
        f.enter(Phase::Storm);
        assert(f.phase==Phase::Intro && !f.vulnerable());
        // A pose, a stale combo count or a buffered Triangle press alone
        // must never grant damage or a round through the armor.
        for (auto phase:{Phase::Stalled,Phase::Storm})
        {
            Fight denied=f;
            denied.phase=phase;
            denied.age=phase==Phase::Storm ? Fight::LastPunch-1 : 100;
            denied.combos=3;
            denied.record(1);
            denied.combo();
            assert(!denied.vulnerable() && !denied.queued && denied.bossHealth()==hp);
            denied.step({4,4});
            assert(denied.bossHealth()==hp && denied.round==round && !denied.malfunction);
        }
        // Mash a correct combination and Triangle through a clean dodge,
        // then take the swipe. No buffered input can carry into a stall.
        for (int i=0;i<1200 && f.cue!=Cue::Crush;++i)
        {
            const unsigned keys[]={1,1,2,4};
            const unsigned edge=keys[i%4];
            float x=f.leftSwipe() ? -1.f : 1.f;
            if (f.phase==Phase::IceFlight) x=-x;
            if (f.phase!=Phase::Cannons && f.phase!=Phase::IceFlight) x=0;
            f.step({edge|(x ? 16u : 0u),edge,x});
            assert(!f.vulnerable() && !f.ready() && !f.queued && !f.combos);
            assert(f.bossHealth()==hp && f.round==round);
        }
        assert(f.cue==Cue::Crush && f.phase==Phase::Cannons);
        f.enter(Phase::Stalled);
        assert(!f.open() && f.bossHealth()==hp);
        sequence(f,false,false);
        parry(f,0);
        assert(f.open() && f.vulnerable() && f.malfunction && f.cue==Cue::Parry);
        assert(f.bossHealth()==hp && !f.combos && !f.queued);
        f.enter(Phase::Storm);
        assert(f.open());
        Fight idle=f;
        static_assert(Fight::StalledTicks==600);
        for (int t=1;t<Fight::StalledTicks;t++)
        {
            idle.step({2,2});
            assert(idle.open());
        }
        idle.step({4,4});
        assert(idle.phase==Phase::Recovering && !idle.malfunction && !idle.vulnerable());
        int frames=0;
        while (idle.phase==Phase::Recovering)
        {
            if (idle.startMotionAge()>=0) assert(idle.startMotionAge()==frames++);
            idle.step({7,7});
            assert(!idle.queued && !idle.combos && !idle.vulnerable() && idle.bossHealth()==hp);
        }
        assert(idle.phase==Phase::Cannons && frames==Fight::StartMotion+1);
        // Wait longer than the old idle deadline before beginning the
        // complete sequence. The granted finisher may run beyond the window.
        Fight delayed=f;
        for (int i=0;i<270;++i) delayed.step({});
        assert(delayed.open() && !delayed.combos);
        combos(delayed);
        assert(delayed.round==round+1 && delayed.tick-f.tick>Fight::StalledTicks);
        Fight late=f;
        while (late.age<Fight::StalledTicks-15) late.step({});
        late.step({1,1});
        for (int j=0;j<12;j++) late.step({});
        assert(late.open() && late.bossPoints()==f.bossPoints()-Fight::StrikeDamage);
        late.step({});
        assert(late.open());
        late.step({});
        assert(late.phase==Phase::Recovering && late.bossHealth()==hp);
        assert(late.tick-f.tick==Fight::StalledTicks);
        Fight last=f;
        last.combos=3;
        last.age=Fight::StalledTicks-2;
        last.step({4,4});
        assert(last.phase==Phase::Storm && last.malfunction);
        // Even a completed set loses permission on the timeout tick.
        f.combos=3;
        f.age=Fight::StalledTicks-1;
        f.step({4,4});
        assert(f.phase==Phase::Recovering && !f.vulnerable() && f.bossHealth()==hp);
        f.enter(Phase::Storm);
        assert(f.phase==Phase::Recovering && !f.ready());
    }
}
static void boostBreak()
{
    for (int r=0;r<3;++r)
        for (float x:{-1.f,0.f,1.f})
        {
            Fight f;
            f.round=r;
            reach(f,Phase::Cannons);
            while (!f.blocking) f.step({});
            for (int j=0;j<40;j++) f.step({});
            const int hp=f.health, rings=f.lostRings;
            const auto start=f.player;
            f.step({16,0,x});
            assert(!f.blocking && f.boost && f.bulletCaught);
            for (int j=0;j<15;j++) f.step({16,0,x});
            assert(f.health==hp && f.lostRings==rings && f.chimeTick!=f.tick);
            assert(length(f.player-start)>6);
            for (int j=0;j<50 && !f.blocking;j++) f.step({});
            assert(f.blocking && !f.boost && f.health==hp-2);
            assert(f.lostRings==rings+1 && f.chimeTick==f.tick);
            while (f.phase==Phase::Cannons) f.step({16,0,x});
            assert(f.bulletCaught && f.phase==Phase::IceCharge);
            reach(f,Phase::IceFlight);
            while (f.phase==Phase::IceFlight) f.step({16,0,1});
            assert(f.phase==Phase::Drill && !f.vulnerable());
        }
}
static void earlyTriangle()
{
    // Triangle on the first legal tick can cancel the second arc of
    // kick three. Also try extra punches from interrupted links.
    for (int broken=0; broken<=2; ++broken)
    {
        Fight f;
        f.round=Fight::Rounds-1;
        f.enter(Phase::Drill);
        parry(f,0);
        while (f.swat) f.step({});
        for (int i=0; i<broken; ++i)
        {
            f.step({1,1});
            f.step({2,2});
            for (int t=0; t<40 && f.pose>=0; ++t) f.step({});
            assert(!f.combos && f.bossPoints()==Fight::RoundHP-(i+1)*Fight::StrikeDamage);
        }
        for (int i=0; i<3; ++i)
        {
            for (unsigned key : {1u,1u,2u}) f.step({key,key});
            for (int t=0; t<100 && !f.ready() && f.pose>=0; ++t) f.step({});
        }
        assert(f.ready() && f.pose==Fight::KickHit);
        const int pool=f.bossPoints();
        assert(pool==Fight::RoundHP-(11+broken)*Fight::StrikeDamage);
        f.step({4,4});
        assert(f.phase==Phase::Storm && f.bossPoints()==pool);
        int count=0;
        while (f.phase==Phase::Storm)
        {
            const int hp=f.bossPoints();
            assert(hp>0);
            f.step({});
            const int delta=hp-f.bossPoints();
            if (f.cue!=Cue::Punch) assert(delta==0);
            else
            {
                assert(delta==pool/64 || delta==(pool+63)/64);
                ++count;
            }
        }
        assert(count==64 && !f.bossPoints() && f.phase==Phase::Launch);
    }
}
static void interruptedStrings()
{
    // Keep breaking the link after X-X for the entire opening.
    // Even the last jab must cost HP without stealing a knockback.
    Fight f;
    f.round=Fight::Rounds-1;
    f.enter(Phase::Drill);
    parry(f,0);
    int hits=0;
    while (f.open())
    {
        int before=f.bossPoints();
        f.step({1,1});
        if (!f.open()) break;
        assert(!f.combos && !f.ready());
        if (f.cue==Cue::Punch)
        {
            assert(f.bossPoints()<before);
            ++hits;
        }
        else assert(f.bossPoints()==before);
        assert(f.bossPoints()>=int(Fight::Contacts.size()));
    }
    assert(hits>30 && f.phase==Phase::Recovering);
    assert(f.bossPoints()==Fight::RoundHP && f.round==2);
}
static void framePacing()
{
    constexpr double tick = StepWindow::Tick;
    double remainder = 0.;
    auto advance = [&](double elapsed) {
        remainder += elapsed;
        StepWindow window(elapsed);
        int steps = 0;
        while (remainder >= (steps ? window.next() : window.first()))
        {
            remainder -= tick;
            ++steps;
        }
        return steps;
    };
    // Jitter about both sides of a tick boundary must not produce 0/2 pairs.
    for (double boundary : {0., .98 * tick})
    {
        remainder = boundary;
        for (int i=0; i<3600; ++i)
            assert(advance(tick + (i%2 ? .004 : -.004)) == 1);
        assert(std::abs(remainder-boundary) < 1e-9);
    }
    remainder = 0.;
    assert(advance(0.) == 0);
    assert(advance(.5*tick) == 0);
    assert(advance(.5*tick) == 1);
    assert(advance(2*tick) == 2);
    assert(advance(3.25*tick) == 3);
    for (double rate : {30., 50., 59.94, 60., 72., 90., 120., 144.})
    {
        remainder = 0.;
        int steps = 0;
        for (int i=0; i<6000; ++i) steps += advance(1./rate);
        assert(std::abs(steps*tick + remainder - 6000/rate) < 1e-8);
        assert(remainder >= -.35*tick && remainder <= 1.35*tick);
    }
}
int main()
{
    framePacing();
    earlyTriangle();
    interruptedStrings();
    boostBreak();
    steadyTurns();
    arenaMovement();
    guardedArmour();
    vulcanDamage();
    swipeRecovery();
    wideShot();
    opening();
    flightControls();
    recoveryControls();
    barrage();
    iceTracking();
    vulcanTracking();
    evasion();
    assert(crosses({-8,0,0},{8,0,0},.1f));
    assert(!crosses({-8,1,0},{8,1,0},.9f));
    // A buffered XXO plays all three source motions, including the two link
    // poses and both arcs of the kick. Only one combo is credited.
    Fight chain;
    chain.enter(Phase::Drill);
    parry(chain,0);
    while (chain.swat) chain.step({});
    assert(chain.open());
    for(int frame=0;frame<Fight::ComboFrames;++frame)
    {
        unsigned edge=frame==0 || frame==8 ? 1 : frame==18 ? 2 : 0;
        int points=chain.bossPoints();
        chain.step({edge,edge});
        assert(chain.pose==frame);
        assert(chain.combos==(frame>=Fight::KickHit ? 1 : 0));
        Cue contact=frame==6 || frame==20 ? Cue::Punch :
                    frame==49 || frame==61 ? Cue::Kick : Cue::None;
        assert(chain.cue==contact);
        assert(points-chain.bossPoints()==(contact==Cue::None ? 0 : Fight::StrikeDamage));
    }
    chain.step({});
    assert(chain.pose==-1);
    static_assert(Fight::Rounds==3);
    for (int round=0;round<Fight::Rounds;++round)
    {
        for (bool bullets:{true,false}) for (bool ice:{true,false})
        {
            Fight f;
            f.round=round;
            sequence(f,bullets,ice);
            // Only the actual ice hit requires another volley.
            if (ice) sequence(f,false,false);
            assert(f.phase==Phase::Drill && f.leftSwipe()==(round==1));
            for (int early=0;early<=Fight::ParryTicks;++early)
            {
                Fight branch=f;
                parry(branch,early);
                assert(branch.open()==(early<Fight::ParryTicks));
            }
        }
    }
    {
        Fight f;
        sequence(f,false,false);
        Fight fail=f;
        auto hp=fail.health;
        parry(fail,15);
        assert(!fail.frozen() && fail.health==hp-24 && fail.phase==Phase::Cannons);
        assert(!fail.fired && !fail.combos && !fail.guard && !fail.parry);
        for (int i=0;i<Fight::FirstFire;++i) fail.step({});
        assert(fail.cue==Cue::Fire && fail.fired==1 && fail.barrel==0);
        // Holding both shoulders through the whole move gives no auto-parry.
        fail=f;
        fail.step({8,8});
        while (fail.phase==Phase::Drill) fail.step({8,0});
        assert(!fail.open() && !fail.frozen());
        fail=f;
        parry(fail,0);
        assert(fail.open() && fail.swat==Fight::SwatFrames);
        for (int i=1;i<=Fight::SwatFrames;++i)
        {
            fail.step({});
            assert(fail.swat==Fight::SwatFrames-i);
        }
        for (unsigned key : {1u,2u,1u,4u}) fail.step({key,key});
        for (int i=0;i<130;++i) fail.step({1,0});
        // The first X connected before the wrong link.
        assert(!fail.combos && fail.bossPoints()==Fight::BossHP-Fight::StrikeDamage);
        reach(fail,Phase::Cannons);
        assert(!fail.ready() && fail.round==0 && fail.combos==0);
        assert(fail.bossPoints()==Fight::BossHP);
        for (int completed=1;completed<=2;++completed)
        {
            parry(f,completed==1 ? 14 : 6);
            combos(f);
            assert(f.phase==Phase::Knockback && f.round==completed && !f.finishing());
            const float expected=100.f*(3-completed)/3;
            assert(std::abs(f.bossHealth()-expected)<.001f);
            const int launch=f.tick;
            assert(f.hoverStart==launch+Fight::Recover+Fight::StartMotion);
            Point settled{};
            for (int tick=0;tick<Fight::KnockbackTicks;++tick)
            {
                assert(f.phase==Phase::Knockback && !f.whiteout() && !f.finishing());
                const int elapsed=tick-Fight::Recover;
                const int motion=elapsed>=0 && elapsed<=Fight::StartMotion ? elapsed : -1;
                assert(f.startMotionAge()==motion);
                if (elapsed==0) settled=f.boss;
                if (elapsed>=0) assert(length(f.boss-settled)<.00001f);
                f.step({});
                assert(f.cue!=Cue::Explosion && f.bossHealth()==expected);
                assert((f.cue==Cue::Reboot)==(tick+1==Fight::SpreadArms));
                assert(f.cue!=Cue::Fire && !f.fire);
            }
            assert(f.phase==Phase::Cannons && !f.combos && !f.fired);
            assert(f.startMotionAge()==-1 && f.tick==f.hoverStart+32);
            Fight retry=f;
            sequence(retry,true,true);
            assert(retry.round==completed && retry.bossHealth()==expected && !retry.whiteout());
            sequence(f,false,false);
        }
        parry(f,4);
        combos(f);
        assert(f.phase==Phase::Launch && f.round==3 && f.finishing() && !f.bossHealth());
        // Strike an island partway through a step. The explosion starts
        // at contact, with the same fade and no extra damage or audio cue.
        Fight early=f;
        for (int i=0;i<23;++i) early.step({});
        Fight next=early;
        next.step({});
        const Point hit=lerp(early.boss,next.boss,.37f);
        early.step({},[](const Fight &){return Outlet{Point{}};},[](const Fight &){return .37f;});
        assert(early.phase==Phase::Blast && early.cue==Cue::Explosion && early.age==0);
        assert(early.launchAge==24 && length(early.boss-hit)<.0001f);
        assert(early.finishing() && early.round==3 && !early.bossPoints());
        for (int i=0;i<Fight::BlastTicks;++i)
        {
            early.step({});
            assert(early.cue!=Cue::Explosion && length(early.boss-hit)<.0001f);
        }
        assert(early.phase==Phase::Clear && early.whiteout()==1);
        float previous=length(f.boss-f.player);
        for (int i=0;i<Fight::LaunchTicks;++i)
        {
            assert(f.phase==Phase::Launch && !f.whiteout() && f.startMotionAge()==-1);
            f.step({});
            float distance=length(f.boss-f.player);
            assert(distance>previous);
            previous=distance;
        }
        assert(f.phase==Phase::Blast && f.cue==Cue::Explosion && previous>220);
        assert(f.whiteout()>0 && f.whiteout()<1);
        static_assert(Fight::FadeStart==48 && Fight::WhiteTicks==60 && Fight::HoldTicks==6);
        for (int i=1;i<=Fight::BlastTicks;++i)
        {
            const float before=f.whiteout();
            f.step({});
            if (i<=10) assert(f.whiteout()<=before);
            else assert(f.whiteout()>=before);
            if (i>=10 && i<=Fight::FadeStart) assert(f.whiteout()==0.f);
            if (i==Fight::FadeStart+Fight::WhiteTicks/2) assert(f.whiteout()==.5f);
            assert((f.whiteout()==1)==(i>=Fight::BlastTicks-Fight::HoldTicks));
            if (i<Fight::BlastTicks) assert(f.phase==Phase::Blast);
        }
        assert(f.phase==Phase::Clear && f.whiteout()==1);
        f.step({});
        assert(f.cue==Cue::None);
    }
    Fight lose;
    for(int i=0;i<6500 && lose.health>0;++i) lose.step({});
    assert(lose.phase==Phase::Down);
    std::puts("Dragoon combat checks passed.");
}
