#ifdef NDEBUG
#undef NDEBUG
#endif
#include "phoenix_battle.h"
#include <cassert>
#include <cstdio>
using namespace Phoenix;
static Pad edge(unsigned tap)
{
    Pad p{};
    p.held = p.tap = tap;
    return p;
}
static int cueCount(const Fight &b, std::string_view name)
{
    return int(std::count_if(b.sounds.begin(), b.sounds.begin() + b.soundCount,
                             [name](Sound cue) { return cue.name == name; }));
}
static void until(Fight &b, Phase goal)
{
    for (int i = 0; i < 1600 && b.phase != goal; ++i)
        b.advance({});
    assert(b.phase == goal);
}
static void parrySet(Fight &b, unsigned mask = 7)
{
    int successes = 0;
    for (int i = 0; i < 3; ++i)
    {
        until(b, Phase::Dive);
        int old = b.health;
        bool guard = (mask & (1u << i)) != 0;
        successes += guard;
        while (b.phase == Phase::Dive)
        {
            b.advance(edge((b.untilDive() == 10 && guard) ? Guard : 0));
            bool contact = b.phase != Phase::Dive;
            assert(cueCount(b, "rings") == (contact && !guard));
            assert(cueCount(b, "parry") == (contact && guard));
        }
        bool clean = i == 2 && successes == 3;
        assert(b.phase == (clean ? Phase::Recoil : Phase::Turn));
        assert(b.health == old - (guard ? 0 : 22));
        assert(b.fireStrength() == 1 && !b.vulnerable());
        assert(b.guards == successes);
    }
}
static void chain(Fight &b)
{
    int c = b.charges;
    float gold = b.gold;
    float startHP = b.bossHealth();
    float floor = (Fight::Rounds - 1 - b.round) * (100.f / Fight::Rounds) + 1.f;
    for (int t = 0; t <= 90; ++t)
    {
        int previous = b.effectIndex;
        b.advance(edge(t == 0 || t == 8 ? Cross : t == 13 ? Circle : 0));
        // Check the bar on every tick, including the two hits of Circle.
        int damage = (t >= 6 ? 3 : 0) + (t >= 20 ? 3 : 0) + (t >= 49 ? 4 : 0) + (t >= 61 ? 4 : 0);
        float expected = std::max(floor, startHP - float(damage) / Fight::Rounds);
        assert(std::abs(b.bossHealth() - expected) < .001f);
        assert(b.charges == std::min(3, c + (t >= 49 ? 1 : 0)));
        gold += ((b.charges >= 3 ? 1.f : 0.f) - gold) * .17f;
        assert(std::abs(b.gold - gold) < .000001f);
        assert(!cueCount(b, "rings"));
        if (t == 49)
        {
            // The shared strike pass owns contact. No Phoenix flash or charge marker.
            assert(b.effectIndex == previous && b.hitFlash > 0);
            assert(cueCount(b, c >= 2 ? "bird/damage2" : "bird/damage1") == 1);
        }
    }
}
static void checkInterruptedCombo()
{
    for (int stop : {5, 6, 20, 49})
    {
        Fight b;
        b.bird = {0, 16, 0};
        b.sonic = b.bird + Z * 9;
        b.enter(Phase::Collapse);
        for (int t = 0; t <= stop; ++t)
            b.advance(edge(t == 0 || t == 8 ? Cross : t == 13 ? Circle : 0));
        float hp = b.bossHealth();
        int damage = stop == 5 ? 0 : stop == 6 ? 3 : stop == 20 ? 6 : 10;
        assert(std::abs(hp - (100.f - float(damage) / Fight::Rounds)) < .001f);
        b.sonic = b.bird + Z * (Fight::Reach + 6);
        b.advance({});
        assert(b.pose < 0 && b.bossHealth() == hp && b.charges == (stop == 49));
        until(b, Phase::Ignite);
        assert(b.timedRecovery && !b.charges && b.bossHealth() == hp);
        b.enter(Phase::Bank);
        parrySet(b);
        until(b, Phase::Collapse);
        assert(!b.charges && b.bossHealth() == hp);
        chain(b);
    }
}
static void checkTriangleKill(Fight b)
{
    assert(b.finalRound() && b.charges == 3);
    // Exercise the health floor independently of the vulnerability timer.
    b.tiredStart = b.tick;
    for (int i = 0; i < 5; ++i)
    {
        chain(b);
        assert(b.bossHealth() >= 1 && !b.finishTime && b.vulnerable() && b.whiteout() == 0);
    }
    assert(b.bossHealth() == 1 && b.charges == 3);
    assert(b.gold > .999f);
    Vec near = b.sonic;
    b.sonic = b.bird + Z * (Fight::Reach + 3);
    b.advance(edge(Triangle));
    assert(b.vulnerable() && !b.finishTime);
    b.sonic = near;
    b.advance(edge(Triangle));
    assert(b.phase == Phase::Rush);
    assert(b.gold == 0);
    while (b.phase == Phase::Rush)
    {
        assert(b.bossHealth() > 0 && b.bossHealth() <= 1 && !b.finishTime && !b.whiteout());
        b.advance({});
    }
    assert(b.phase == Phase::Down && b.finishTime == b.tick && b.bossHealth() == 0);
    assert(cueCount(b, "bird/dead2") == 1 && cueCount(b, "slam") == 1);
}
static void checkHover()
{
    Fight b;
    b.tick = 1900;
    b.bird.y = 8;
    b.sonic = {0, 13, 10};
    b.enter(Phase::Collapse);
    assert(b.hover().weight == 0);
    until(b, Phase::Exposed);
    float low = b.bird.y, high = b.bird.y;
    int beats = 0;
    bool droop = false, raise = false;
    for (int i = 0; i < 480; ++i)
    {
        float y = b.bird.y;
        Hover h = b.hover();
        assert(h.weight == 1 && h.flinch == 0 && h.effort > 0 && h.effort < 1);
        assert(std::abs(y - Fight::HoverClearance - h.lift) < .001f);
        assert(h.stroke >= 0 && h.stroke < 66 && b.close() && b.vulnerable());
        droop |= h.nod < -.5f;
        raise |= h.nod > 0;
        b.advance({});
        float step = b.hover().stroke - h.stroke;
        if (step < 0)
        {
            ++beats;
            step += 66;
        }
        assert(step > 0 && step < 1.1f && std::abs(b.bird.y - y) < .10f);
        low = std::min(low, b.bird.y);
        high = std::max(high, b.bird.y);
    }
    assert(beats >= 3 && high - low > 1.3f && droop && raise);
    // A hit interrupts the upper body without resetting the flight clock.
    Fight idle = b;
    for (int i = 0; i < 24; ++i)
    {
        idle.advance({});
        b.advance(edge(i == 0 ? Cross : 0));
        assert(b.hover().stroke == idle.hover().stroke && b.bird.y == idle.bird.y);
        if (i == 9)
            assert(b.hover().flinch > .3f);
    }
    assert(b.hover().flinch == 0);
}
static void checkLastParry(Vec at, Vec direction, int round)
{
    Fight b;
    b.round = round;
    b.dives = b.guards = 2;
    b.bird = at - direction * 28;
    b.sonic = at;
    b.enter(Phase::Dive);
    while (b.phase == Phase::Dive)
    {
        Pad pad = edge(b.untilDive() == 9 ? Guard : 0);
        if (at.y < Fight::HoverClearance)
            pad.pitch = -.35f;
        b.advance(pad);
    }
    assert(b.lastParry() && b.phase == Phase::Recoil);
    Vec contact = b.bird;
    assert(len(contact - (b.sonic - b.look * Fight::Contact)) < .001f);
    Vec incoming = unit(flat(b.look));
    float fire = b.fireStrength();
    int partial = 0;
    for (int n = 0; n < 80 && b.phase == Phase::Recoil; ++n)
    {
        b.advance({});
        assert(b.fireStrength() <= fire && b.vulnerable() == (b.phase == Phase::Collapse));
        fire = b.fireStrength();
        if (fire > 0 && fire < 1)
            ++partial;
    }
    assert(b.phase == Phase::Collapse && partial > 35 && fire == 0);
    Vec anchor = b.bird;
    assert(len(flat(anchor - contact)) <= 3.91f && dot(anchor - contact, incoming) < -1.f);
    auto checkAnchor = [&] {
        assert(len(flat(b.bird - anchor)) < .001f);
        assert(len(flat(b.sonic)) <= 60.001f);
    };
    assert(b.vulnerable() && b.close());
    // Attack on the first update after burnout. The kick must count
    // through the transition from collapse to sustained hovering.
    Fight early = b;
    chain(early);
    assert(early.charges == 1 && early.phase == Phase::Exposed);
    checkAnchor();
    assert(b.hoverHeight == std::max(Fight::HoverClearance, anchor.y));
    for (int n = 0; n < 300; ++n)
    {
        b.advance({});
        checkAnchor();
        assert(std::abs(b.bird.y - b.hoverHeight - b.hover().lift) < .001f);
        assert(b.close());
    }
    for (int n = 0; n < 3; ++n)
    {
        chain(b);
        checkAnchor();
    }
    b.advance(edge(Triangle));
    assert(b.phase == Phase::Rush && len(flat(b.origin - anchor)) < .001f);
    until(b, Phase::Down);
    auto wave = b.effects[(b.effectIndex - 1) % b.effects.size()];
    assert(wave.type == Effect::Wave);
    assert(len(wave.p - (flat(anchor) + Y * Fight::ground(anchor))) < .001f);
    for (int i = 0; i < 36; ++i)
    {
        b.advance({});
        assert(len(flat(b.bird - anchor)) < .001f);
    }
}
// Boost away, strafe both ways, climb, dive, or reverse at the last moment.
// Guard is deliberately never pressed.
static Pad evadeDive(const Fight &b, int pattern)
{
    Pad p{};
    if (b.phase != Phase::Dive)
        return p;
    p.held = Boost;
    switch (pattern)
    {
    case 0:
        p.y = -1;
        break;
    case 1:
        p.x = -1;
        break;
    case 2:
        p.x = 1;
        break;
    case 3:
        p.pitch = 1;
        p.y = 1;
        p.x = .35f;
        break;
    case 4:
        p.pitch = -1;
        p.y = 1;
        p.x = -.45f;
        break;
    case 5:
        p.x = b.untilDive() <= 10 ? -1.f : 1.f;
        p.y = -.54f;
        break;
    }
    return p;
}
static void checkEvasion()
{
    int contacts = 0;
    for (int round = 0; round < Fight::Rounds; ++round)
        for (int pattern = 0; pattern < 6; ++pattern)
            for (int a = 0; a < 9; ++a)
                for (float h : {4.5f, 18.f, 32.f})
                {
                    Fight b;
                    b.round = round;
                    b.sonic = radial(a * Pi / 4) * (a == 8 ? 0.f : 52.f) + Y * h;
                    // Start clear of the banking sweep to isolate all three
                    // unguarded dive hits from ordinary flight contact.
                    b.bird = radial(a * Pi / 4 + 1.5f + round * .5f) * Fight::Rim + Y * 30;
                    b.enter(Phase::Bank);
                    for (int pass = 1; pass <= 3; ++pass)
                    {
                        until(b, Phase::Dive);
                        int health = b.health;
                        assert(health == 100 - 22 * (pass - 1));
                        Vec start = b.sonic;
                        while (b.phase == Phase::Dive)
                        {
                            bool hit = b.untilDive() == 1;
                            b.advance(evadeDive(b, pattern));
                            assert(!b.parried && !b.guards && !b.vulnerable());
                            assert(b.health == health - (hit ? 22 : 0));
                            assert(cueCount(b, "rings") == int(hit));
                            assert(cueCount(b, "parry") == 0);
                            // Track the live position each tick, even on a late juke.
                            assert(dot(unit(b.sonic - b.bird), b.look) > .9999f);
                        }
                        assert(b.phase == Phase::Turn && b.dives == pass && b.hurt == Fight::HurtTicks);
                        assert(len(b.bird + b.look * Fight::Contact - b.sonic) < .001f);
                        assert(b.flaming() && b.fireStrength() == 1);
                        if (a == 8 && pass == 1)
                        {
                            assert(len(start - b.sonic) > 8.f);
                            if (h == 18 && pattern == 3)
                                assert(b.sonic.y > 30);
                            if (h == 18 && pattern == 4)
                                assert(b.sonic.y < 6);
                        }
                        ++contacts;
                    }
                    assert(b.health == 34);
                    until(b, Phase::Dive);
                    assert(!b.dives && !b.guards && !b.vulnerable());
                }
    assert(contacts == 1458);
}

static void checkBurnout()
{
    for (int lead : {7, 6, 1, 0})
    {
        Fight b;
        b.bird = {0, 18, 0};
        b.sonic = {0, 18, 7};
        b.look = Z;
        b.dives = b.guards = 3;
        b.enter(Phase::Recoil);
        while (b.phase == Phase::Recoil)
        {
            assert(b.flaming() && !b.vulnerable() && b.pose < 0);
            b.advance(edge(b.frame + 1 == Fight::RecoilTime - lead ? Cross : 0));
        }
        assert(!b.flaming() && b.fireStrength() == 0 && b.vulnerable());
        assert(cueCount(b, "bird/breath") == 1);
        if (lead == 7)
        {
            assert(b.pose < 0);
            Vec from = b.sonic;
            Pad sidestep{};
            sidestep.x = 1;
            b.advance(sidestep);
            assert(len(b.sonic - from) > .35f);
            continue;
        }
        assert(b.pose == 0 && cueCount(b, "punch1") == 1);
        for (int t = 1; t <= Fight::CollapseTime; ++t)
        {
            b.advance(edge(t == 9 ? Cross : t == 18 ? Circle : 0));
            assert(b.pose == t && b.vulnerable());
            assert(!cueCount(b, "bird/breath"));
            if (t == 6)
                assert(cueCount(b, "impactS") == 1);
            if (t == 9)
                assert(b.hover().flinch > .3f);
        }
        assert(b.charges == 1 && b.phase == Phase::Exposed);
    }
}
static void checkPursuit(int round, Vec at)
{
    Fight b;
    b.round = round;
    b.enter(Phase::Orbit);
    b.frame = b.orbitTime() - 3;
    // Start on the orbit. Sweeping from the default center spawn would
    // create a fictitious body hit before the pursuit under test.
    b.bird = radial(std::atan2(b.origin.x, b.origin.z) + b.frame * b.orbitRate()) * Fight::Rim +
             Y * b.orbitHeight(float(b.frame));
    b.sonic = at;
    b.advance({});
    int approaches = 0;
    float longest = 0;
    for (int n = 0; n < 1000 && b.phase != Phase::Recoil; ++n)
    {
        if (b.phase == Phase::Dive && b.frame == 0)
        {
            ++approaches;
            assert(b.untilDive() == 66 - 6 * round && b.distance() > 48);
            if (b.dives)
                assert(b.distance() > 74);
        }
        auto prev = b.bird, heading = b.look;
        int tick = b.tick;
        float clock = b.featherPhase;
        bool frozen = b.contactStop > 0;
        b.advance(edge(b.untilDive() == 9 ? Guard : 0));
        longest = std::max(longest, b.distance());
        if (frozen)
        {
            assert(b.phase == Phase::Turn && b.tick == tick && b.featherPhase == clock);
            assert(len(prev - b.bird) == 0);
            continue;
        }
        // A wide approach is time to react, not a stationary warning.
        assert(len(prev - b.bird) > .36f && dot(b.look, heading) > .97f);
        assert(len(b.previousHeading(1) - heading) < .0001f);
        assert(len(flat(b.sonic)) <= 60.001f && b.health == 100);
        assert(!cueCount(b, "bird/attack_sign"));
    }
    assert(b.lastParry() && b.phase == Phase::Recoil && approaches == 3);
    assert(longest > 120);
}

static void checkPresentation()
{
    Fight b;
    int names = 0;
    while (b.phase == Phase::Arrival)
    {
        if (b.nameFrame() >= 0)
            assert(b.nameFrame() == names++);
        assert(!b.flaming() && b.whiteout() == 0);
        b.advance({});
        assert(!cueCount(b, "bird/start"));
        assert(cueCount(b, "bird/roar") == (b.tick == Fight::Roar - Fight::RoarLead));
        assert(cueCount(b, "shockwave") == (b.tick == Fight::Roar));
        assert(b.waveAge() < 0 && b.breakTick < 0 && b.health == 100);
        assert(b.effectIndex == (b.phase == Phase::Ignite ? 1 : 0));
    }
    assert(names == 180 && b.tick == Fight::IntroTime && b.tick > 220);
    assert(b.nameFrame() == -1 && b.phase == Phase::Ignite);
    b.frame = Fight::NameStart;
    assert(b.nameFrame() == -1);
    b.frame = 83;
    b.advance({});
    Vec point = b.bird, heading = b.look;
    b.advance({});
    assert(len(b.bird - point) > .9f && dot(heading, b.look) > .999f);
    for (int rate : {30, 60, 120})
    {
        float alpha = 1;
        for (int frame = 0; frame <= rate * 2; ++frame)
        {
            float t = frame / float(rate);
            float next = Fight::revealRank(t);
            assert(next <= alpha && next >= 0);
            if (t < .42f)
                assert(next == 1);
            if (t >= 1.25f)
                assert(next == 0);
            alpha = next;
        }
    }
}
static void checkFeatherContact()
{
    ArenaCollision arena;
    // Two walls span a cell boundary. Hits select the first face from
    // either direction, even when they cross both in a single tick.
    for (float z : {12.45f, 11.95f})
        arena.add({-3, 5, z}, {3, 5, z}, {0, 15, z});
    assert(std::abs(arena.contact({0, 10, 11}, {0, 10, 13}) - .475f) < .001f);
    assert(std::abs(arena.contact({0, 10, 13}, {0, 10, 11}) - .275f) < .001f);
    assert(arena.contact({4, 10, 11}, {4, 10, 13}) > 1);
    for (auto kind : {Feather::Kind::Flat, Feather::Kind::Corkscrew})
        for (int target : {0, 1, 2})
        {
            Fight b;
            auto &s = b.feathers[0];
            s.kind = kind;
            s.age = 30;
            s.speed = 1.4f;
            s.coasting = true;
            s.right = {1, 0, 0};
            s.velocity = Z * s.speed;
            s.p = Vec{0, 10, 11.5f} - Z * (s.flatVane() ? 1.20f : 1.95f);
            s.path.fill(s.position());
            if (target == 1)
                b.sonic = {0, 10, 12};
            if (target == 2)
                s.fuse = s.age + 1;
            b.projectiles(b.sonic, target == 0 ? &arena : nullptr);
            assert(s.age == -1 && b.effectIndex == 1 + (target == 1));
            assert(b.effects[0].type == Effect::Detonate && cueCount(b, "bird/explode") == 1);
            if (!target)
                assert(std::abs(b.effects[0].p.z - 11.95f) < .001f);
            assert(cueCount(b, "rings") == (target == 1));
            assert(b.health == (target == 1 ? 92 : 100));
            b.projectiles(b.sonic, &arena);
            assert(b.effectIndex == 1 + (target == 1));
        }
}
static void checkTracking()
{
    Fight left;
    left.enter(Phase::Ignite);
    until(left, Phase::Orbit);
    while (left.frame < 34)
        left.advance({});
    Fight right = left;
    for (int tick = 0; tick < 17; ++tick)
    {
        Pad l = edge(Boost);
        l.x = -1;
        l.pitch = .65f;
        Pad r = edge(Boost);
        r.x = 1;
        r.pitch = -.65f;
        left.advance(l);
        right.advance(r);
    }
    int tracked = 0;
    for (size_t i = 0; i < left.feathers.size(); ++i)
    {
        const auto &a = left.feathers[i], &b = right.feathers[i];
        if (a.age < 0)
            continue;
        assert(a.age == b.age && a.speed == b.speed && a.fuse == b.fuse);
        if (dot(a.velocity - b.velocity, left.sonic - right.sonic) > .1f)
            ++tracked;
    }
    assert(tracked >= 4);
}
static void checkWaves()
{
    float rate = 0;
    int lastDive = 100, lastBeat = 120;
    for (int r = 0; r < Fight::Rounds; ++r)
    {
        Fight b;
        b.round = r;
        b.enter(Phase::Ignite);
        assert(b.diveTime() < lastDive && b.orbitRate() > rate && b.wingPeriod() < lastBeat);
        assert(b.diveTime() >= 54 && Fight::ParryTicks == 15);
        lastDive = b.diveTime();
        rate = b.orbitRate();
        lastBeat = b.wingPeriod();
        int before = 0, after = 0;
        while (b.phase == Phase::Ignite)
        {
            if (b.launchTime() == 18)
                before = int(b.wingKey());
            if (b.launchTime() == 42)
                after = int(b.wingKey());
            b.advance({});
        }
        assert(before % 54 < 6 && after % 54 > 21 && after % 54 < 25);
        int launches = 0, flats = 0, volleys = 0, exploded = 0;
        float phase = 0;
        bool bent = false, spin = false;
        while (b.phase == Phase::Orbit || b.phase == Phase::Bank)
        {
            Pad p{};
            p.x = 1;
            p.held = Boost;
            b.advance(p);
            if (b.phase == Phase::Orbit)
            {
                assert(b.bird.y >= 24 && b.whiteout() == 0);
                float delta = b.wingKey() - phase;
                if (delta < 0)
                    delta += 54;
                assert(std::abs(delta - 3.f / b.pairInterval()) < .001f);
                phase = b.wingKey();
            }
            volleys += cueCount(b, "bird/homing");
            for (auto &event : b.effects)
                if (event.type == Effect::Detonate && event.tick == b.tick)
                    ++exploded;
            for (auto &s : b.feathers)
            {
                if (s.age < 0)
                    continue;
                if (!s.age)
                {
                    ++launches;
                    flats += s.flatVane();
                    assert(std::fmod(b.wingKey(), 3.f) == 0);
                    assert(b.wingKey() >= 6 && b.wingKey() <= 18);
                }
                assert(len(s.past(0) - s.position()) < .0001f);
                assert(std::abs(dot(s.right, unit(s.velocity))) < .001f);
                if (s.age >= 12)
                {
                    if (s.flatVane())
                        assert(len(s.position() - s.p) < .0001f);
                    else
                    {
                        assert(len(s.position() - s.p) > .42f);
                        spin = true;
                    }
                    bent |= len(s.bend) > .045f;
                }
            }
        }
        assert(volleys == 4 + r && launches == (r == 0 ? 24 : r == 1 ? 40 : 60));
        assert(flats * 2 == launches && exploded == launches && bent && spin);
        assert(b.health < 100 && b.phase == Phase::Dive);
    }
}

static void checkTimeoutAndContact()
{
    for (int round = 0; round < Fight::Rounds; ++round)
    {
        for (int completed : {0, 1, 2, 3})
        {
            Fight b;
            b.round = round;
            b.bird = {7, 14, -3};
            b.sonic = b.bird + Z * 10;
            b.enter(Phase::Collapse);
            for (int i = 0; i < completed; ++i)
                chain(b);
            float hp = b.bossHealth();
            while (b.tick < Fight::BurnoutTicks - 2)
                b.advance({});
            assert(b.vulnerable() && b.charges == completed);
            auto last = b;
            if (completed == 3)
            {
                last.advance(edge(Triangle));
                assert(last.phase == Phase::Rush);
                until(last, Phase::Down);
                assert(last.passHits == Fight::Passes);
            }
            b.advance(edge(Cross));
            b.advance(edge(Triangle));
            assert(b.phase == Phase::Ignite && b.timedRecovery && b.stormTime() > 0);
            assert(b.round == round && b.pose == -1 && !b.charges && !b.guards && !b.finishTime);
            assert(b.bossHealth() == hp && cueCount(b, "bird/storm1") == 1);
            Vec old = b.sonic;
            until(b, Phase::Orbit);
            assert(b.health == 100 && b.breakTick > 0 && len(b.sonic - old) > 2 && !b.timedRecovery);
            assert(b.bossHealth() == hp && !b.vulnerable());
            b.enter(Phase::Bank);
            parrySet(b);
            until(b, Phase::Collapse);
            assert(!b.charges && b.bossHealth() == hp);
        }
        for (Phase phase : {Phase::Orbit, Phase::Bank})
        {
            Fight b;
            b.round = round;
            b.bird = {0, 26, Fight::Rim};
            b.sonic = b.bird + Z;
            b.enter(phase);
            Fight far = b;
            far.sonic = {0, 5, 0};
            far.advance({});
            assert(far.health == 100 && !cueCount(far, "rings"));
            Fight fatal = b;
            fatal.health = Fight::BodyDamage;
            fatal.advance({});
            assert(fatal.phase == Phase::Fall && !fatal.health);
            b.advance(edge(Guard));
            assert(b.health == 100 - Fight::BodyDamage && b.hurt && cueCount(b, "rings") == 1);
            b.sonic = b.bird;
            b.advance({});
            assert(b.health == 100 - Fight::BodyDamage && !cueCount(b, "rings"));
        }
    }
    Fight sweep;
    sweep.bird = {0, 18, 0};
    sweep.sonic = {9, 18, 0};
    sweep.orbitContact({-9, 18, 0}, sweep.bird, Z);
    assert(sweep.health == 100 - Fight::BodyDamage);
}

int main()
{
    checkFeatherContact();
    checkWaves();
    checkTracking();
    checkPresentation();
    for (int round = 0; round < Fight::Rounds; ++round)
    {
        checkPursuit(round, {0, 17, 0});
        for (int i = 0; i < 24; ++i)
            checkPursuit(round, radial(i * Pi / 12) * 60 + Y * 17);
    }
    checkHover();
    checkTimeoutAndContact();
    checkInterruptedCombo();
    checkBurnout();
    checkEvasion();
    for (int round = 0; round < Fight::Rounds; ++round)
    {
        checkLastParry({0, 4.5f, 60}, Z, round);
        checkLastParry({42, 17, 26}, unit(Vec{1, 0, 1}), round);
        checkLastParry({0, 30, -60}, Z, round);
        checkLastParry({0, 14, 16}, Z, round);
        checkLastParry({0, 10, 3}, Z, round);
    }
    Fight f;
    until(f, Phase::Orbit);
    f.advance(edge(Triangle | Cross));
    assert(f.flaming() && !f.charges && f.pose == -1);
    for (int t = 0; t < 144; t++)
    {
        Pad p = edge(Cross | Circle | Triangle);
        p.x = 1;
        p.held |= Boost;
        f.advance(p);
        assert(std::abs(len(flat(f.bird)) - Fight::Rim) < .01f && f.charges == 0);
    }
    assert(std::any_of(f.feathers.begin(), f.feathers.end(), [](auto &s) { return s.age >= 0; }) ||
           f.health < 100);
    f.feathers = {};
    f.feathers[0] = {f.sonic + Vec{4, 0, 0}, {-.2f, 0, 0}, 147};
    f.invulnerable = 0;
    int before = f.health;
    f.lastExplosion = -100;
    f.advance({});
    assert(f.feathers[0].age < 0 && f.health < before && cueCount(f, "rings") == 1);
    // A second feather during invulnerability still explodes, without another loss.
    for (int n = 0; n < 5; ++n)
        f.advance({});
    f.feathers[0] = {f.sonic, {}, Feather::Fuse - 1};
    before = f.health;
    f.advance({});
    assert(cueCount(f, "bird/explode") && f.health == before && !cueCount(f, "rings"));
    // No successful parries carry over from a failed set, even if the
    // third dive was parried. Check all eight patterns in each round.
    for (int round = 0; round < Fight::Rounds; ++round)
        for (unsigned mask = 0; mask < 8; ++mask)
        {
            Fight b;
            b.round = round;
            b.enter(Phase::Bank);
            assert(!cueCount(b, "bird/attack_sign"));
            parrySet(b, mask);
            if (mask != 7)
            {
                while (b.phase == Phase::Turn)
                {
                    assert(b.fireStrength() == 1 && !b.vulnerable());
                    b.advance({});
                }
                assert(b.phase == Phase::Dive && !b.guards && !b.dives);
                parrySet(b);
            }
            until(b, Phase::Collapse);
            assert(b.vulnerable() && !b.flaming());
        }
    // Contact must hold the original arm and timeline even though dives increments.
    for (int i : {0, 1})
    {
        Fight test;
        test.bird = {0, 9, 0};
        test.enter(Phase::Dive);
        test.frame = Fight::Impact - 10;
        test.dives = i;
        test.advance(edge(Guard));
        int side = test.parrySide;
        assert(side == (i ? -1 : 1));
        until(test, Phase::Turn);
        assert(test.parrySide == side && test.parryAnim == 15 && test.contactStop == 3);
        int atImpact = test.tick;
        for (int n = 0; n < 3; ++n)
            test.advance({});
        assert(test.tick == atImpact && test.parryAnim == 15);
        test.advance({});
        assert(test.parryAnim == 14 && test.parrySide == side);
    }
    Fight flight;
    flight.enter(Phase::Orbit);
    Pad climb;
    climb.pitch = 1;
    Vec beforeLook = flight.sonic;
    for (int i = 0; i < 15; ++i)
        flight.advance(climb);
    assert(flight.view.manual && len(flight.sonic - beforeLook) < .0001f);
    climb.y = 1;
    for (int i = 0; i < 8; ++i)
        flight.advance(climb);
    assert(flight.sonic.y > beforeLook.y + 1 && flight.ascend > .1f);
    flight.advance(edge(Boost));
    assert(flight.boostWeight > .17f && flight.boostWeight < .19f);
    flight.advance({});
    assert(flight.boostWeight > 0 && flight.boostWeight < .18f);
    // Check the contact front, both harmless recoils and persistent
    // destruction as a sequence. A new attempt restores the structures.
    ArenaCollision courtyard;
    courtyard.towers = {Vec{109, 0, 0}, Vec{125, 0, 0}, Vec{0, 0, 152}};
    Fight spin;
    int broken = 0;
    for (int round = 0; round < 3; ++round)
    {
        spin.round = round;
        spin.sonic = {0, 12, 23};
        spin.bird = {0, 19, 0};
        spin.enter(Phase::Ignite);
        int falls = 0;
        float peak = 0;
        do
        {
            spin.advance({}, &courtyard);
            assert(spin.health == 100 && spin.hurt == 0 && !spin.invulnerable);
            assert(!cueCount(spin, "rings") && !cueCount(spin, "hurt1") && !cueCount(spin, "hurt2"));
            float push = spin.sonic.z - 23.f;
            if (!round || spin.frame <= Fight::Burst + 6)
                assert(std::abs(push) < .001f || spin.phase == Phase::Orbit);
            peak = std::max(peak, push);
            falls += cueCount(spin, "bird/towerbreak");
            if (round == 1 && spin.frame == Fight::Burst)
            {
                broken = spin.breakTick;
                assert(spin.waveTick == broken && spin.towerAge(courtyard.towers[0]) < 0);
            }
            if (round == 2)
                assert(spin.breakTick == broken);
        } while (spin.phase == Phase::Ignite);
        assert(falls == (round == 1 ? 3 : 0));
        assert(!round ? peak == 0 : std::abs(peak - 4.2f) < .01f);
        if (round)
            assert(spin.towerAge(courtyard.towers[2]) > 0);
    }
    Fight death;
    death.health = 20;
    death.enter(Phase::Dive);
    until(death, Phase::Fall);
    assert(cueCount(death, "rings") == 1);
    int impacts = 0, holds = 0;
    float fade = 0;
    Vec settled{};
    while (death.phase == Phase::Fall)
    {
        assert(death.frame < Fight::RetryTime);
        // The shared ring burst uses the damage clock even during the fall.
        assert(death.hurt == std::max(0, Fight::HurtTicks - death.frame));
        assert(death.retryFade() >= fade);
        fade = death.retryFade();
        if (death.frame <= Fight::RetryFade)
            assert(!fade);
        if (death.frame == Fight::Land)
        {
            assert(!death.health && !death.whiteout());
            ++holds;
            impacts += cueCount(death, "impactL");
            assert(std::abs(death.sonic.y - death.target.y - .23f) < .001f);
        }
        if (death.frame == Fight::Land + 6)
            assert(death.sonic.y > death.target.y + .34f);
        if (death.frame == Fight::Land + 12)
            settled = death.sonic;
        if (death.frame >= Fight::Land + 12)
            assert(len(settled - death.sonic) < .0001f);
        death.advance(edge(Boost | Guard));
        assert(cueCount(death, "rings") == 0);
    }
    assert(impacts == 1 && holds == 3 && fade == 1 && death.phase == Phase::Arrival);
    assert(death.breakTick < 0 && death.waveTick < 0);
    assert(death.health == 100 && !death.round);
    Fight b;
    static_assert(Fight::Rounds == 3);
    float remaining = 100;
    for (int r = 0; r < Fight::Rounds; r++)
    {
        bool last = r == Fight::Rounds - 1;
        until(b, Phase::Bank);
        assert(b.round == r && b.charges == 0);
        assert(b.finalRound() == last && std::abs(b.bossHealth() - remaining) < .001f);
        parrySet(b);
        until(b, Phase::Exposed);
        b.advance(edge(Circle | Triangle));
        assert(b.vulnerable() && b.pose < 0);
        b.advance(edge(Cross));
        for (int i = 0; i < 50; i++)
            b.advance({});
        assert(!b.charges && b.pose < 0);
        b.sonic = limit(b.bird - unit(flat(b.bird)) * 39);
        b.advance(edge(Cross));
        assert(b.pose < 0);
        b.sonic = limit(b.bird + b.axis * 12);
        for (int c = 0; c < 3; ++c)
        {
            b.advance(edge(Triangle));
            assert(b.vulnerable());
            chain(b);
            assert(b.bossHealth() < remaining && b.bossHealth() > 0);
            remaining = b.bossHealth();
        }
        if (last)
            checkTriangleKill(b);
        b.advance(edge(Triangle));
        assert(b.phase == Phase::Rush);
        assert(cueCount(b, "triangle") == int(r != 1));
        assert(cueCount(b, "triangle_growl") == int(r == 1));
        int crossings = 0;
        float maxPass = 0;
        int start = b.tick;
        while (b.phase == Phase::Rush)
        {
            assert(!b.finishTime && b.bossHealth() >= 1);
            Vec old = b.sonic, before = b.bird;
            float health = b.bossHealth();
            int hits = b.passHits;
            b.advance({});
            float amount = health - b.bossHealth();
            if (b.phase == Phase::Down)
                assert(amount > maxPass && b.passHits == Fight::Passes);
            else if (b.passHits != hits)
            {
                assert(b.passHits == hits + 1 && amount > 0 && cueCount(b, "impactL") == 1);
                maxPass = std::max(maxPass, amount);
            }
            else
                assert(amount == 0);
            if (b.tick - start >= Fight::Apex)
                assert(b.hover().weight == 0 && b.hover().flinch == 0);
            if (b.tick - start > Fight::Strike)
                assert(b.bird.y < before.y && b.sonic.y > b.bird.y);
            if (b.frame > Fight::PassStart && b.frame <= Fight::Climb &&
                swept(old - b.origin, b.sonic - b.origin, .6f))
                ++crossings;
        }
        assert(crossings == 6 && b.tick == start + Fight::Slam);
        assert(b.phase == Phase::Down && b.slamAge() == 0 && b.bird.y < 1.2f);
        assert(b.finishTime == (last ? b.tick : 0));
        assert(len(b.sonic - b.rushPos(Fight::Slam)) < .001f);
        int impact = b.tick;
        int waves = b.effectIndex;
        auto wave = b.effects[(waves - 1) % b.effects.size()];
        assert(wave.type == Effect::Wave && wave.tick == impact && wave.p.y == Fight::ground(b.bird));
        bool voice = false;
        for (int i = 0; i < b.soundCount; ++i)
            voice |= b.sounds[i].name == (last ? "bird/dead2" : "bird/damage2");
        assert(voice);
        Vec resting = b.slamBird(30);
        int frames = 0;
        float white = 0;
        int faded = 0, rises = 0;
        while (b.phase == Phase::Down && frames++ < 200)
        {
            assert(b.whiteout() >= white && b.whiteout() <= 1);
            white = b.whiteout();
            if (!last || b.frame <= 64)
                assert(white == 0);
            if (white > 0 && white < 1)
                ++faded;
            assert(!b.flaming() && !b.vulnerable());
            if (b.frame >= 8 && (last || b.frame < Fight::RiseStart - 6))
                assert(b.eyeClosure() == 1);
            if (!last && b.frame > Fight::RiseStart + 10)
                assert(b.eyeClosure() == 0);
            assert(b.bird.y >= Fight::ground(b.bird) + 1.26f * Fight::chest(b.frame) - .001f);
            assert(len(flat(b.bird - resting)) < .001f);
            if (b.frame == 11)
                assert(b.bird.y > resting.y + .15f);
            if (last && b.frame > 30)
                assert(len(b.bird - resting) < .001f);
            b.advance(edge(Triangle | Circle | Cross));
            rises += cueCount(b, "bird/storm1");
            assert(b.effectIndex == waves + (b.phase == Phase::Ignite ? 1 : 0));
        }
        assert(rises == int(!last));
        remaining = 100.f * (Fight::Rounds - r - 1) / Fight::Rounds;
        assert(std::abs(b.bossHealth() - remaining) < .001f);
        assert(last ? (faded >= 70 && white == 1 && b.whiteout() == 1) : (!faded && !white));
        assert(frames == (last ? Fight::Knockout : Fight::Recover) + 2);
        if (!last)
        {
            assert(b.stormTime() == (r == 0 ? 80 : 72));
            assert(b.whiteout() == 0 && b.fireStrength() == 0);
            assert(b.eyeClosure() == 0);
            assert(b.phase == Phase::Ignite && !b.finishTime && b.bird.y > 12.f);
            b.health = 100;
        }
    }
    assert(b.phase == Phase::Results && b.finishTime && b.bird.y < 1.5f);
    assert(b.tick == b.finishTime + Fight::Knockout);
    struct Mixer
    {
        void play(Sound, bool)
        {
        }
        void reset()
        {
        }
    } audio;
    for (int rate : {30, 60, 120, 144})
    {
        Session s;
        for (int i = 0; i < rate * 3; i++)
            s.update({}, 1. / rate, audio);
        assert(s.fight.tick == 180);
        s.update(edge(Blur), .02, audio);
        s.update(edge(Blur), .05, audio);
        assert(s.fight.tick == 180);
        s.update({}, 1. / 60., audio);
        assert(s.fight.tick == 181);
    }
    // Phase can drift to either edge of a tick after a late frame. Tiny
    // variations about that boundary must not repeat or skip poses.
    constexpr double tick = TitanFlight::StepWindow::Tick;
    for (double offset : {0., .5 * tick, .99 * tick})
    {
        Session s;
        s.accumulator = offset;
        for (int i = 1; i <= Fight::IntroTime; ++i)
        {
            s.update({}, tick + (i % 2 ? -.00035 : .00035), audio);
            assert(s.fight.tick == i);
        }
        s.suspend(0);
        s.update({}, 3 * tick, audio);
        assert(s.fight.tick == Fight::IntroTime + 3);
    }
    // Holding a boost through the first volley should produce the same
    // launch positions, helix and contacts at all three render rates.
    Fight reference;
    for (int rate : {30, 60, 120})
    {
        Session s;
        Pad steer = edge(Boost);
        steer.x = 1;
        for (int i = 0; i < rate * 9; ++i)
            s.update(steer, 1. / rate, audio);
        auto &shot = s.fight;
        assert(shot.tick == 540 && shot.phase == Phase::Orbit);
        if (rate == 30)
        {
            reference = shot;
            continue;
        }
        assert(reference.health == shot.health && reference.effectIndex == shot.effectIndex);
        for (size_t i = 0; i < shot.feathers.size(); ++i)
        {
            auto &a = shot.feathers[i], &b = reference.feathers[i];
            assert(a.age == b.age && len(a.tip() - b.tip()) < .001f);
        }
    }
    puts("Phoenix encounter checks passed");
}
