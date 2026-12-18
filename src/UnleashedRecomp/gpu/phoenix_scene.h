#pragma once
#include "phoenix_assets.h"

namespace Phoenix
{
// The sp_sonic_forceaura02 emitter batches dot_common1 separately from
// its small flame sprites. Its gold RGB stays fixed while alpha and the
// number of live particles change. The texture slot varies between loads.
constexpr bool playerAuraBatch(unsigned vertices, uint8_t red, uint8_t green, uint8_t blue)
{
    const bool goldDots = red == 255 && green == 246 && blue == 87;
    return vertices >= 4 && (goldDots || (vertices <= 240 && blue <= red + 28));
}

struct Frame
{
    Vec x{1, 0, 0}, y = Y, z = Z, p{};
    Vec operator()(Vec point) const
    {
        return p + x * point.x + y * point.y + z * point.z;
    }
    // Carry the wing axis through vertical flight. Rebuilding it from world
    // up at the apex would flip the body upright halfway through the loop.
    static Frame turn(const Fight &b)
    {
        Vec f = unit(b.look);
        if (b.frame < Fight::FlyPast)
            return face(b.bird, f);
        Vec right = b.frame <= Fight::Inverted ? b.side : unit(cross(f, Y), b.side);
        Vec up = cross(f, right);
        float roll = Pi * ease((b.frame - Fight::Inverted - 3.f) / (Fight::TurnTime - Fight::Inverted - 7));
        if (b.dives % 2 == 0)
            roll = -roll;
        float c = std::cos(roll), s = std::sin(roll);
        return {right * c + up * s, up * c - right * s, f, b.bird};
    }
    static Frame face(Vec pos, Vec direction, float size = 1, float roll = 0)
    {
        Vec f = unit(direction), r = unit(cross(Y, f), {1, 0, 0}), u = cross(f, r);
        float c = std::cos(roll) * size, s = std::sin(roll) * size;
        return {r * c + u * s, u * c - r * s, f * size, pos};
    }
};
struct Camera
{
    Vec eye, forward, right, up;
    float fov = 52;
    Vec followEye{}, followAim{};
    bool tracking = false;
    void aim(Vec e, Vec target, float degrees)
    {
        eye = e;
        forward = unit(target - eye);
        right = unit(cross(forward, Y), {1, 0, 0});
        up = cross(right, forward);
        fov = degrees;
    }
    // A fixed mark in the court for the native fly-in, flip and hold.
    // The camera can dolly around it without moving Sonic with the lens.
    Frame victory(const Fight &b, float seconds)
    {
        Vec out = Fight::approach(b.origin, b.axis, 36, 68);
        Vec facing = unit(out * 27 - cross(Y, out) * 6);
        Vec side = cross(Y, facing);
        Vec spot = flat(b.origin) + facing * 17 - side * 2.45f;
        spot.y = std::max(.04f, Fight::ground(spot)) + .99f;
        Frame mark{side, Y, facing, spot};
        float arrival = 1 - ease((seconds - 1.22f) / 1.85f);
        float flip = ease((seconds - 4.85f) / .9f) * (1 - ease((seconds - 6.1f) / .79f));
        float hold = ease((seconds - 5.78f) / 1.31f);
        Vec lens{2.12f - arrival * .9f + hold * .12f,
                 2.23f + arrival * 1.75f + flip * .93f - hold * .35f,
                 4.22f + arrival * 3.76f + flip * 1.72f + hold * .44f};
        Vec aimAt{1.18f + arrival * .34f + flip * .36f,
                  1.14f + arrival * 1.92f + flip * .22f - hold * .08f,
                  -.15f - arrival * 5.8f - flip * .76f + hold * .68f};
        aim(mark(lens), mark(aimAt), 45 + 8 * flip - 3 * hold);
        return mark;
    }
    // The Results clip has its own clock, which can slow relative to the UI.
    // Follow the actual animated chest through the somersault. Keep enough
    // sky below the title for the boots when Sonic is upside down.
    void trackFlip(Vec chest, Vec mark, float seconds)
    {
        float weight = ease((seconds - 4.6f) / .65f) * (1 - ease((seconds - 6.55f) / .45f));
        Vec ray = chest - eye;
        float distance = dot(forward, ray);
        if (weight <= 0 || distance < 1)
            return;
        float rise = std::max(0.f, chest.y - mark.y - 1.28f);
        // Split the correction between the dolly and its aim. A pure tilt
        // whips the horizon down and carries the body behind the rank text.
        float lift = rise * .64f * weight;
        aim(eye + Y * (.68f * lift), eye + forward * distance + Y * lift, fov);
    }
    float orbitArc = 0;
    void orbitPlayer(const Fight &b, Vec &eye, Vec &aimAt, float &degrees, float weight)
    {
        Vec dir = b.view.forward(), up = cross(b.view.right(), dir);
        // The same .294 depth and .046 vertical offset as the shield
        // camera, scaled with the player. Keep the lens above the paving.
        float depth = (.294f + .036f * b.boostWeight) * (1.48f / .049f);
        Vec lift = up * (.046f * 1.48f / .049f * std::cos(b.view.pitch));
        float drop = dir.y * depth - lift.y;
        if (drop > b.sonic.y - 2.2f)
        {
            float clearance = (b.sonic.y - 2.2f) / drop;
            lift = lift * clearance;
            depth *= clearance;
        }
        Vec arm = eye - b.sonic, manual = lift - dir * depth;
        // Orbit along the short arc so the camera never passes through
        // the player when returning from the opposite side.
        auto yaw = [](Vec p) { return std::atan2(p.x, p.z); };
        auto pitch = [](Vec p) { return std::atan2(p.y, std::hypot(p.x, p.z)); };
        // Keep the chosen arc while blending. A moving target can cross
        // the opposite bearing partway through a return to boss tracking.
        float angle = yaw(manual) - yaw(arm);
        orbitArc = weight >= 1 ? 0 : orbitArc + std::remainder(angle - orbitArc, 2 * Pi);
        float y = weight >= 1 ? yaw(manual) : yaw(arm) + orbitArc * weight;
        float p = pitch(arm) + (pitch(manual) - pitch(arm)) * weight;
        float distance = len(arm) + (len(manual) - len(arm)) * weight;
        eye = b.sonic + (radial(y) * std::cos(p) + Y * std::sin(p)) * distance;
        Vec autoRay = unit(aimAt - (b.sonic + arm));
        Vec focus = arm - autoRay * dot(arm, autoRay);
        aimAt = b.sonic + lerp(focus, lift, weight);
        degrees += (45 + 7 * b.boostWeight - degrees) * weight;
    }
    void follow(const Fight &b, const ArenaCollision *arena = nullptr)
    {
        auto phase = b.phase;
        float t = float(b.frame);
        Vec hero = b.sonic, boss = b.bird;
        // Keep the current gameplay framing on a loss. Translate with the
        // player and respect the usual ground clearance without a cut.
        if (phase == Phase::Fall && tracking)
        {
            Vec e = hero + followEye;
            if (e.y < 2.2f)
            {
                // A steep upwards view can put the lens directly below the
                // player. Slide along the same bearing as the floor closes in.
                Vec arm = flat(followEye);
                float slide = ease((2.2f - e.y) / std::max(1.f, -followEye.y));
                e += unit(arm) * (std::max(0.f, 5.f - len(arm)) * slide);
                e.y = 2.2f;
            }
            aim(e, hero + followAim, fov);
            return;
        }
        Vec away = unit(flat(hero - boss), -unit(flat(b.heading)));
        Vec left = cross(Y, away);
        Vec ray = unit(hero - boss, away);
        Vec side = unit(cross(Y, ray), left);
        Vec offset = ray;
        float d = b.distance();
        // Pull back as the bird takes flight to keep both sides of a volley
        // visible. Blend the lens with Sonic's boost and release before diving.
        float wide = phase == Phase::Ignite  ? ease((b.launchTime() - 22.f) / 62.f)
                     : phase == Phase::Orbit ? 1.f
                     : phase == Phase::Bank  ? 1 - ease(t / Fight::ClimbOut)
                                             : 0.f;
        Vec e = hero + offset * (6.4f + b.boostWeight * 1.4f + wide * 3.8f) + Y * (1.95f + wide * 1.55f) +
                side * 1.45f;
        Vec target = hero + unit(boss - hero) * std::clamp(.48f * d, 5.f, 17.f) + Y * 1.15f;
        float degrees = 53.f + 10.f * b.boostWeight + wide * (9.f - 4.f * b.boostWeight);
        if (phase == Phase::Arrival || (phase == Phase::Ignite && !b.stormTime()))
        {
            // Frame Sonic left of the tail and above his gauge. Return to
            // the normal chase lens as the Phoenix flies out to the rim.
            float close = 1 - wide * wide;
            e += (side * 1.48f - Y * 1.35f) * close;
            target = target - Y * (1.35f * close);
        }
        if (phase == Phase::Arrival)
        {
            // Push beneath the primaries as start_game unfurls the wings.
            // Ease back to the chase camera while the name cast dissolves.
            float push = ease((t - 69.f) / 42.f);
            float sweep = ease(t / 121.f);
            float release = ease((t - 203.f) / (Fight::IntroTime - 203.f));
            float yaw = -.81f + .785f * sweep + .134f * ease((t - 121.f) / 82.f);
            float lift = ease((t - 125.f) / 62.f);
            Vec dolly = flat(boss) + radial(yaw) * (27.f - push * 10.95f) + Y * (11.f + push * 3.65f);
            Vec focal = boss + Y * (2.7f - 1.95f * push + .51f * lift) + Z * (1.7f * (1 - push));
            e = lerp(dolly, e, release);
            target = lerp(focal, target, release);
            degrees = 49 + 4 * release;
            // Shake only the world camera, with a short recoil at the first
            // pressure front. Shake is a function of the clip, not render FPS.
            const float age = float(b.roarAge());
            if (age >= 0 && age < 65)
            {
                const float kick = ease(age / 3) * (1 - ease((age - 4) / 32));
                float shake = 0;
                for (int pulse : Fight::Pulses)
                {
                    float dt = age - pulse;
                    shake += ease(dt / 2) * (1 - ease(dt / 26)) * (1 - .017f * pulse);
                }
                Vec out = unit(e - target);
                Vec right = unit(cross(Y, out));
                Vec up = cross(out, right);
                float x = std::sin(age * .94f) + .41f * std::sin(age * 1.51f);
                float y = std::sin(age * 1.19f) + .48f * std::sin(age * .65f);
                Vec tremor = (right * (.113f * x) + up * (.153f * y)) * shake;
                e += out * (.75f * kick) - tremor * .28f;
                target += tremor;
                degrees += 1.28f * kick;
            }
        }
        else if (phase == Phase::Turn)
        {
            // Pan across the pass on the same side of Sonic, then look up
            // from his shoulder to follow the inversion and the return dive.
            Vec from = unit(flat(b.face));
            Vec arm = unit(from * 11 + cross(Y, from) * (b.passSide * 14));
            // Keep the climb in profile. Finish the pan as the wings roll
            // level so the next charge comes straight down the view axis.
            float pan =
                .56f * ease(t / (Fight::FlyPast + 8.f)) +
                .44f * ease((t - Fight::FlyPast - 20.f) / (Fight::TurnTime - Fight::FlyPast - 32.f));
            float yaw = std::atan2(dot(cross(arm, -b.axis), Y), dot(arm, -b.axis)) * pan;
            Vec boom = arm * std::cos(yaw) + cross(Y, arm) * std::sin(yaw);
            float pull = ease(t / 16.f);
            float release = ease((t - Fight::Inverted - 6.f) / (Fight::TurnTime - Fight::Inverted - 6));
            Vec track = hero + boom * (17.8045f + 2 * pull) +
                        Y * (4 - ease(t / 35.f) * (3 + .39f * std::max(0.f, boss.y - hero.y)));
            e = lerp(track, e, release);
            e.y = std::max(2.2f, e.y);
            Vec mid = unit(unit(hero - e) + unit(boss - e));
            Vec aimAt = lerp(hero + Y, e + mid * 22.f, ease(t / 14.f));
            target = lerp(aimAt, target, ease((release - .6f) / .4f));
            degrees += (9 + 7 * pull) * (1 - release);
        }
        else if (phase == Phase::Dive || phase == Phase::Recoil)
        {
            float u = phase == Phase::Dive
                          ? ease((t - (b.diveTime() - Fight::CameraLead)) / (Fight::CameraLead - 2.f))
                          : 1 - ease((t - 20) / 39);
            Vec dir = unit(flat(b.look), away);
            Vec track = hero + dir * 11 + cross(Y, dir) * (b.passSide * 14) + Y * 4;
            Vec aimAt = hero + Y;
            if (phase == Phase::Recoil)
            {
                float spread = ease(t / 20.f);
                track += (dir * 2 - cross(Y, dir) * (9 * b.passSide)) * spread;
                aimAt += (boss - hero) * (.59f * spread);
            }
            e = lerp(e, track, u);
            target = lerp(target, aimAt, u);
            degrees += u * 9;
            if (phase == Phase::Dive && u > 0 && u < 1)
            {
                // Balance the framing as the eye moves out from under a steep dive.
                Vec mid = unit(unit(hero - e) + unit(boss - e));
                float weight = 4 * u * (1 - u) * ease((boss.y - hero.y) / 12.f);
                target = lerp(target, e + mid * len(target - e), weight);
            }
        }
        else if (b.finisher())
        {
            // Follow one unbroken path across the rush/ground transition.
            float age = float(b.slamAge());
            float pass = std::min(age + Fight::Slam, float(Fight::Apex));
            float climb = ease((pass - Fight::Climb) / 23);
            float dive = ease((age + 17) / 17);
            float settle = ease((age - 3) / 88);
            float entry = ease(pass / 18);
            Vec view = Fight::approach(b.origin, b.axis, 36, 68);
            Vec flank = cross(Y, view);
            Vec shot = view * (28 + std::sin(pass * .045f) * 4) + flank * (15 - pass * .22f);
            Vec approach = b.origin + shot + Y * (4 + climb * 9) + view * (climb * 10);
            Vec center = flat(b.origin) + Y * Fight::ground(b.origin);
            Vec low = center + view * (15 + 12 * settle) - flank * (13 - 7 * settle) +
                      Y * (8.85f + 1.35f * settle);
            Vec focus =
                lerp(b.origin + Y * (climb * 12.8f),
                     center + b.axis * 1.6f + Y * (3.1f + settle * 1.45f) - b.side * (settle * .55f), dive);
            // A high parry can start the plunge well above the usual altitude.
            // Keep the elevated subject in view until it actually moves down.
            float high = std::max(0.f, b.origin.y - 9.2f);
            float fall = sat(1 + age / float(Fight::Slam - Fight::Strike));
            Vec elevation = Y * (high * dive * (1 - fall * (.72f + .28f * fall)));
            focus += elevation;
            low += Y * (high * (1 - fall * (.72f + .28f * fall)));
            Vec initialRay = unit(b.heroStart - b.origin, b.axis);
            Vec initialEye = b.heroStart + initialRay * 6.4f + Y * 1.95f + b.side * 1.45f;
            Vec initialAim = b.heroStart -
                             initialRay * std::clamp(.48f * len(b.heroStart - b.origin), 5.f, 17.f) +
                             Y * 1.15f;
            Vec track = lerp(initialEye, lerp(approach, low, dive), entry);
            Vec aimAt = lerp(initialAim, focus, entry);
            float lens = 53 + climb * 9 - dive * 21 + settle * 3;
            // The last low banking turn is nearest the lens.
            lens += 5 * ease((pass - 64) / 8) * (1 - ease((pass - 75) / 9));
            // Sonic rises to a fixed altitude, even when the body lands in
            // the lower ring. Offset the recovery shot by the floor drop.
            float rise = b.finalRound() ? .85f : 2.55f + (.14f - center.y);
            aimAt += Y * (rise * ease((age - 9) / 14) * (1 - ease((age - 27) / 19)));
            float restore = b.finalRound() ? 0.f : ease((age - 14) / 52);
            e = lerp(track, e, restore);
            target = lerp(aimAt, target, restore);
            degrees = lens + (degrees - lens) * restore;
        }
        // Keep the hanging head visible past Sonic's quills. Hand the camera
        // back to the player as soon as they steer it, or to the first pass.
        if (phase == Phase::Collapse || phase == Phase::Exposed || (phase == Phase::Rush && t < 18))
        {
            float bias = (phase == Phase::Collapse ? ease((t - 11) / 35)
                          : phase == Phase::Rush   ? 1 - ease(t / 18)
                                                   : 1.f);
            e += (phase == Phase::Rush ? b.side : side) * (2.5f * bias);
            // Keep the arena in frame as the bird struggles for height.
            float heave = phase == Phase::Rush ? b.origin.y - b.hoverHeight : b.hover().lift;
            target = target - Y * ((.74f + .56f * heave) * bias);
            degrees += 2.f * bias;
        }
        if ((phase == Phase::Down && !b.finalRound()) || (phase == Phase::Ignite && b.stormTime()))
        {
            // Clear Sonic's silhouette during the grounded wind-up. Keep
            // this composition as the original spinning clip takes flight.
            float recovery =
                phase == Phase::Down ? ease((t - 26.f) / 28.f) : 1 - ease((b.launchTime() - 2.f) / 38.f);
            e += (side * 6.2f + away * 3.8f + Y * 1.8f) * recovery;
            degrees += 5.f * recovery;
            if (phase == Phase::Ignite && t >= Fight::Burst)
            {
                float age = float(b.pushAge());
                float kick = ease((age + 1) / 4) * (1 - ease((age - 5) / 19));
                // Let Sonic recoil into the foreground while the camera
                // catches up. Hold the skyline during the first fracture.
                e = e - away * (1.58f * kick);
                target += Y * (.23f * kick * std::sin(age * 2.1f));
                float wide = ease((t - 8) / 26) * (1 - ease((t - 77) / 42));
                e += (away * 8.f + Y * 3.7f) * wide;
                degrees += wide * 7;
                if (arena && b.breakTick >= 0 && b.breakTick == b.waveTick)
                {
                    // Frame a breakable pagoda behind the spin, even if
                    // Sonic finished his attack at the opposite rim.
                    Vec out = unit(flat(b.heroStart - b.start));
                    Vec wing = cross(Y, out);
                    Vec view = out;
                    float best = -2;
                    for (Vec p : arena->towers)
                    {
                        Vec direction = unit(flat(b.start - p));
                        float score = dot(direction, out);
                        if (score > best)
                        {
                            best = score;
                            view = direction;
                        }
                    }
                    float flank = dot(view, wing) > 0 ? -1.f : 1.f;
                    Vec shot = unit(view + cross(Y, view) * (.39f * flank));
                    float show = ease((t - 9) / 36) * (1 - ease((t - 91) / 49));
                    // If the two nearest sight lines fit the lens, put
                    // the bird between them for the first collapse.
                    float pick = .10f;
                    for (Vec a : arena->towers)
                        for (Vec c : arena->towers)
                        {
                            Vec first = unit(flat(b.start - a)), last = unit(flat(b.start - c));
                            Vec bisect = unit(first + last);
                            float d = dot(first, last), alignment = dot(out, bisect);
                            if (d < .45f && d > -.06f && alignment > pick)
                            {
                                shot = bisect;
                                pick = alignment;
                            }
                        }
                    Vec eyeAt = flat(b.start) + shot * 52 + Y * 23.f;
                    e = lerp(e, eyeAt, show);
                    target = lerp(target, flat(b.start) + Y * 21.f, show);
                    degrees += (55.f - degrees) * show;
                }
            }
        }
        if (b.view.blend > 0 && !b.finisher())
            orbitPlayer(b, e, target, degrees, ease(b.view.blend));
        else if (phase == Phase::Rush && b.view.blend > 0 && t < 18)
            orbitPlayer(b, e, target, degrees, ease(b.view.blend) * (1 - ease(t / 18.f)));
        else
            orbitArc = 0;
        for (auto &a : b.effects)
        {
            int age = b.tick - a.tick;
            if (age >= 0 && age < 16 &&
                (a.type == Effect::Wave || a.type == Effect::Parry || a.type == Effect::Hurt))
            {
                float w = (1 - age / 16.f) * (a.type == Effect::Wave ? .39f : .29f);
                target += Vec{std::sin(1.8f * age), std::cos(2.5f * age), 0} * w;
            }
        }
        e.y = std::max(e.y, 2.2f);
        aim(e, target, degrees);
        tracking = true;
        followEye = eye - hero;
        followAim = followEye - forward * dot(followEye, forward);
    }
};
struct Color
{
    float r = 1, g = 1, b = 1, a = 1;
    Color alpha(float w) const
    {
        return {r, g, b, a * sat(w)};
    }
};
constexpr Color gold{1, .72f, .12f}, hot{1, .24f, .055f}, white{};
struct Vertex
{
    Vec p;
    float u, v;
    Vec normal{};
    Color color{};
};
using Indices = std::vector<uint16_t>;
using Vertices = std::vector<Vertex>;
enum class Mode
{
    Solid,
    Cutout,
    Alpha,
    Glow
};
// Material IDs shared by the stage pass and the offscreen renderer.
// Keep the CSD, particle and skin bindings independent of landscape UV scrolls.
inline int materialPass(int surface, const Key &texture)
{
    if (surface == 2)
    {
        if (texture == "myk_water_st_common_dif")
            return 8;
        if (texture.starts_with("chn_water_ny_fall"))
            return 9;
        if (texture == "chn_cfog_sample01")
            return 10;
        if (texture == "chn_plant_ih_lotus_dif")
            return 14;
        if (texture == "chn_obj_ly_potblackA_dif")
            return 15;
    }
    if (surface == 3)
    {
        if (texture == "em_boss_chn_eye_dif" || texture == "em_boss_cha_eye_dif")
            return 11;
        if (texture == "em_boss_chn_dif")
            return 18;
        if (texture == "em_boss_chn_fur_dif")
            return 19;
        if (texture == "em_boss_chn_eyeball")
            return 12;
        if (texture == "em_boss_chn_lens01_dif")
            return 13;
    }
    return surface;
}
struct Batch
{
    Key texture;
    const Part *source = nullptr;
    bool card = false, terrain = false, refract = false;
    Vertices vertices;
    Indices indices;
    Mode mode;
    Color tint;
};
struct Scene
{
    Data &data;
    Camera camera;
    SkinMatrix palette[256]{};
    Vec wings[2]{}, playerRoot{}, lightOrigin{}, mouth{};
    static constexpr Color plumeFire{1.f, .34f, .54f};
    // The pressure cell is white. Include the red-orange of the underlying
    // fire_b01 texels as well as the emitter tint used on the Phoenix.
    static constexpr Color flameFront{plumeFire.r, .40f * plumeFire.g, .06f * plumeFire.b};
    Frame resultMark{};
    // The cinematic ignition is visual only. Contact and input still begin
    // with the playable launch, and a recovery relights from zero.
    float fire = 0;
    std::vector<Batch> commands;
    size_t count = 0;
    explicit Scene(Data &d) : data(d)
    {
    }
    Batch &batch(const Key &key, Mode mode, Color tint)
    {
        if (count == commands.size())
            commands.emplace_back();
        auto &out = commands[count++];
        out.texture = key;
        out.source = nullptr;
        out.card = out.terrain = out.refract = false;
        out.vertices.clear();
        out.indices.clear();
        out.mode = mode;
        out.tint = tint;
        return out;
    }
    void quad(Batch &q, Vec center, Vec horiz, Vec vert, float u = 0, float v = 0, float w = 1, float h = 1)
    {
        uint16_t j = uint16_t(q.vertices.size());
        q.vertices.insert(q.vertices.end(), {{center - horiz + vert, u, v},
                                             {center + horiz + vert, u + w, v},
                                             {center + horiz - vert, u + w, v + h},
                                             {center - horiz - vert, u, v + h}});
        for (int i : {0, 1, 2, 0, 2, 3})
            q.indices.push_back(uint16_t(j + i));
    }
    // Consecutive additive quads with identical constants share one upload
    // and draw. Maintain their original order and 16-bit index limits.
    Batch &sprite(const Key &tex, Color color)
    {
        if (count)
        {
            Batch &last = commands[count - 1];
            if (last.mode == Mode::Glow && !last.source && !last.card && !last.terrain &&
                !last.refract && last.texture == tex && last.vertices.size() <= 65532 &&
                last.tint.r == color.r && last.tint.g == color.g &&
                last.tint.b == color.b && last.tint.a == color.a)
                return last;
        }
        return batch(tex, Mode::Glow, color);
    }
    void glow(Vec p, float r, Color c, const Key &tex = "eff_com_flash00", float angle = 0,
              float height = 1)
    {
        Vec x = camera.right * (r * std::cos(angle)) + camera.up * (r * std::sin(angle));
        quad(sprite(tex, c), p, x, cross(x, camera.forward) * height);
    }
    void streak(Vec a, Vec b, float r, Color color)
    {
        if (len(b - a) < .01f)
            return;
        Vec normal = unit(cross(b - a, a - camera.eye), camera.up);
        quad(sprite("eff_spsonic_tail", color), (a + b) * .5f, (b - a) * .58f, normal * r);
    }
    // A connected ribbon keeps the individual kinks joined even at a pixel
    // across. Short, tapering side branches flicker at half the simulation rate.
    void arc(Vec a, Vec b, float width, float opacity, int seed)
    {
        float length = len(b - a);
        if (length < .13f)
            return;
        auto &q = batch("eff_com_thunder_00", Mode::Glow, gold.alpha(opacity));
        Vec tangent = unit(b - a), normal = unit(cross(tangent, camera.forward), camera.right);
        auto filament = [&](Vec from, Vec to, float r, int steps, bool fork) {
            Vec side = unit(cross(to - from, camera.forward), normal);
            Vec joint = from;
            for (int i = 0; i <= steps; ++i)
            {
                float u = float(i) / steps;
                float jitter =
                    std::sin(seed * 3.978f + i * 43.14f) + .55f * std::cos(seed * 1.19f + i * 19.79f);
                Vec p = lerp(from, to, u);
                if (i && i < steps)
                    p += side * (jitter * std::min(.16f, length * .09f) * (fork ? .48f : 1.f));
                Vec edge = side * (r * (fork ? 1 - u : .88f + .12f * jitter));
                uint16_t base = uint16_t(q.vertices.size());
                q.vertices.push_back({p + edge, u, 0});
                q.vertices.push_back({p - edge, u, 1});
                if (i)
                    for (int offset : {-2, -1, 0, 0, -1, 1})
                        q.indices.push_back(uint16_t(base + offset));
                if (i == steps / 2)
                    joint = p;
            }
            return joint;
        };
        Vec branch = filament(a, b, width, std::clamp(int(length * 3), 4, 19), false);
        if (length > 1.2f && seed % 3)
            filament(branch, branch + tangent * (.22f * length) + normal * (seed % 2 ? .66f : -.57f),
                     width * .74f, 5, true);
    }
    void model(const Key &key, Frame frame, bool skin, Color color = {}, bool terrain = false)
    {
        for (auto &part : data.meshes.at(key))
        {
            Mode mode = part.slot == 0 ? Mode::Solid : part.slot == 2 ? Mode::Cutout : Mode::Alpha;
            if ((key == "feather" || key == "flat_feather") && part.slot == 1)
                mode = Mode::Glow;
            auto &q = batch(part.texture, mode, color);
            q.source = &part;
            q.terrain = terrain;
            q.indices = part.indices;
            q.vertices.reserve(part.vertices.size());
            for (auto &v : part.vertices)
            {
                Vec p = v.position, n = unit(frame(v.normal) - frame.p);
                if (skin)
                {
                    p = {};
                    n = {};
                    int sum = 0;
                    for (int j = 0; j < 4; j++)
                    {
                        if (!v.weights[j])
                            continue;
                        p += palette[v.joints[j]].transform(v.position) * float(v.weights[j]);
                        auto &bone = palette[v.joints[j]];
                        n += (bone.transform(v.normal) - bone.transform({})) * float(v.weights[j]);
                        sum += v.weights[j];
                    }
                    p = p * (1.f / std::max(sum, 1));
                    n = unit(frame(n) - frame.p);
                }
                q.vertices.push_back({frame(p), v.u, v.v, n});
            }
        }
    }
    // Vertical sweep of a round glove against the actual skinned back. Consider
    // the face and all three edges so thin feather ridges cannot slip between
    // samples. Only the brief drive and compression use this test.
    float handOffset(size_t first, Vec center) const
    {
        constexpr float radius = .25f;
        float height = -.55f;
        auto edge = [&](Vec a, Vec b) {
            Vec d = b - a;
            float span = dot(flat(d), d);
            float t = d.y > 0 ? 1.f : 0.f;
            if (span > 1e-9f)
            {
                float nearT = -dot(flat(a), d) / span;
                Vec nearPoint = flat(a + d * nearT);
                float remaining = radius * radius - dot(nearPoint, nearPoint);
                if (remaining < 0)
                    return;
                // Maximize y + sqrt(r^2 - x^2 - z^2) along this edge.
                t = sat(nearT + d.y * std::sqrt(remaining / (span * dot(d, d))));
            }
            Vec p = a + d * t;
            float h = radius * radius - dot(flat(p), p);
            if (h >= 0)
                height = std::max(height, p.y + std::sqrt(h));
        };
        for (size_t i = first; i < count; ++i)
        {
            auto &part = commands[i];
            for (size_t k = 0; k + 2 < part.indices.size(); k += 3)
            {
                Vec p = part.vertices[part.indices[k]].p - center;
                Vec q = part.vertices[part.indices[k + 1]].p - center;
                Vec r = part.vertices[part.indices[k + 2]].p - center;
                if (std::max({p.y, q.y, r.y}) + radius < height || std::max({p.x, q.x, r.x}) < -radius ||
                    std::min({p.x, q.x, r.x}) > radius || std::max({p.z, q.z, r.z}) < -radius ||
                    std::min({p.z, q.z, r.z}) > radius)
                    continue;
                Vec u = q - p, v = r - p, n = cross(u, v);
                if (std::abs(n.y) > 1e-7f)
                {
                    Vec touch = unit(n) * (n.y > 0 ? -radius : radius);
                    float x = cross(touch - p, v).y / n.y, z = cross(u, touch - p).y / n.y;
                    if (x >= 0 && z >= 0 && x + z <= 1)
                    {
                        height = std::max(height, p.y + x * u.y + z * v.y - touch.y);
                        continue;
                    }
                }
                edge(p, q);
                edge(q, r);
                edge(r, p);
            }
        }
        return height <= -.55f ? 0.f : std::min(.55f, height);
    }
    // Project a contact patch onto the local paving. Subdivide only near the
    // mosaic so a wing and its shadow can span two different elevations.
    void contactShadow(Vec at, Vec across, Vec along, float alpha)
    {
        if (alpha <= 0)
            return;
        auto &q = batch("eff_com_flash00", Mode::Alpha, {.008f, .012f, .028f, alpha});
        if (len(flat(at)) > 34 + len(across) + len(along))
        {
            quad(q, flat(at) + Y * (Fight::ground(at) + .015f), across, along);
            return;
        }
        constexpr int N = 10;
        for (int j = 0; j <= N; ++j)
            for (int i = 0; i <= N; ++i)
            {
                float u = i / float(N), v = j / float(N);
                Vec p = at + across * (2 * u - 1) + along * (1 - 2 * v);
                p.y = Fight::ground(p) + .015f;
                int base = int(q.vertices.size());
                q.vertices.push_back({p, u, v});
                if (i && j)
                    for (int n : {-N - 2, -N - 1, 0, -N - 2, 0, -1})
                        q.indices.push_back(uint16_t(base + n));
            }
    }
    template <class Animator> void boss(const Fight &b, Animator &rig)
    {
        auto sample = [&](const char *name, float frame, bool loop = true, float w = 1.f) {
            rig.layer(name, frame / 30.f, w, loop);
        };
        auto phase = b.phase;
        int t = b.tick;
        bool limp = phase == Phase::Collapse || phase == Phase::Exposed || b.finisher();
        const Hover hover = b.hover();
        const int age = b.slamAge();
        bool impact = b.finisher() && age >= Fight::Strike - Fight::Slam;
        float tilt = 0;
        Vec forward = b.look;
        // Keep the downstroke continuous. The grounded homing clip folds
        // the wings across the chest and cannot be restarted mid-flight.
        bool flying = phase == Phase::Ignite || phase == Phase::Orbit || phase == Phase::Bank;
        sample("fly_l_A", flying ? b.wingKey() : t * .5f);
        if (phase == Phase::Arrival)
        {
            sample("wait_l_A", 174.f + (b.frame - Fight::IntroTime) * .5f);
            sample("start_game", b.frame * .5f, false,
                   1 - ease((b.frame - Fight::IntroClip) / float(Fight::IntroTime - Fight::IntroClip)));
        }
        if (phase == Phase::Ignite)
        {
            float launch = float(b.launchTime());
            sample("wait_l_A", 54.f + launch * .5f, true, 1 - ease(launch / 22.f));
            if (b.stormTime() && b.frame < b.stormTime())
            {
                // Timed recovery starts in the air instead of the landing pose.
                // Carry the exhausted stroke into the first turn of storm.
                float enter = b.timedRecovery ? ease(b.frame / 12.f) : 1.f;
                if (enter < 1)
                {
                    auto old = Hover::sample(t - b.tiredStart, 1, 60, 0);
                    sample("tired_l", t * .5f);
                    sample("fly_tired_l_A", old.stroke, true, old.effort);
                    tilt = old.roll * (1 - enter);
                    forward = unit(forward + Y * (old.pitch * (1 - enter)));
                }
                sample("storm", 50.f * b.frame / b.stormTime(), false,
                       enter * (1 - ease((launch - 4) / 8)));
            }
        }
        if (phase == Phase::Orbit)
            tilt = b.wingTilt();
        if (phase == Phase::Bank || phase == Phase::Dive || phase == Phase::Turn || phase == Phase::Recoil)
        {
            float glide = 1;
            if (phase == Phase::Bank)
            {
                float bank = b.turnIn ? float(b.frame - b.turnIn) / Fight::BankTime : 0;
                tilt = .32f * (1 - ease(b.frame / 26.f)) + .92f * std::sin(Pi * ease(bank));
                // Crossfade the glide entry into the looping flight without
                // restarting its wing phase at the attack boundary.
                sample("glide_s", 21.f + b.frame * .47f, false, ease(b.frame / 13.f));
                glide = ease((b.frame - 16) / 26.f);
            }
            // The last glide key differs from the first. Close that seam
            // in the preceding two keys so the tips do not jump on wrap.
            float key = std::fmod(t * .31f, 6.f);
            sample("glide_l_A", key, false, glide);
            if (key > 4)
                sample("glide_l_A", 0, false, glide * ease((key - 4) / 2));
            if (phase != Phase::Bank)
            {
                float pullUp = 4 * (1 - ease((b.bird.y - 6.5f) / 3.5f));
                sample("glide_e", pullUp * .5f, false, ease(pullUp / 4.f));
            }
            if (phase == Phase::Turn)
            {
                float bank = ease((b.frame - 5.f) / 26) * (1 - ease((b.frame - Fight::FlyPast) / 30.f));
                sample("glide_e", 6 * bank, false, bank * .68f);
            }
        }
        if (phase == Phase::Recoil || phase == Phase::Collapse)
        {
            // The original damage motion folds the primaries, fans them
            // open at keys 24–30, then lifts them into the landing pose.
            float age = phase == Phase::Recoil ? float(b.frame) : float(Fight::RecoilTime);
            sample("damage", 48 * age / Fight::RecoilTime, false, ease(age / 7.f));
        }
        if (limp)
        {
            float tired = 1.f;
            if (phase == Phase::Collapse)
            {
                // The original landing sweeps the tail thirteen metres below
                // the root. At low altitude fold into the airborne pose earlier.
                float low = 1 - ease((b.hoverHeight - 10.f) / 4.f);
                sample("tired_landing_s", b.frame * 1.35f, false, ease(b.frame / 12.f));
                tired = std::max(hover.weight, low * ease(b.frame / 13.f));
            }
            sample("tired_l", t * .5f, true, tired);
            if (hover.weight > 0)
            {
                sample("fly_tired_l_A", hover.stroke, true, hover.weight * hover.effort);
                tilt = hover.roll;
                forward = unit(forward + Y * hover.pitch);
            }
            if (hover.flinch > 0)
                rig.react(hover.damageKey, hover.flinch);
            if (impact)
            {
                // In the original 30 Hz clip the torso strikes at 137, the
                // wings sweep down next, and the jaw reaches the floor at 143.
                // Let the head and primaries follow through after the hip stops.
                float key = 137.f + (age < 0 ? age * .85f : age * .58f);
                sample("dead", key, false, ease(1 + float(age) / (Fight::Slam - Fight::Strike)));
                sample("landing_storm", (age - Fight::RiseStart) * (2.f / 3.f), false, b.recovery(age));
                forward = b.axis;
            }
        }
        Frame body = phase == Phase::Turn ? Frame::turn(b) : Frame::face(b.bird, forward, 1, tilt);
        body.p += body.x * hover.sway - body.z * (hover.flinch * .8f);
        rig.palette(palette, body, hover, b);
        wings[0] = body(rig.joint("FxC1_L"));
        wings[1] = body(rig.joint("FxC1_R"));
        size_t first = count;
        lightOrigin = body.p;
        if (phase == Phase::Arrival)
        {
            // The two tips in the glare mesh's bind pose. The Jaw pivot
            // is inside the skull, so follow both animated tips instead.
            Vec upper = rig.bindPoint("Head", palette, {0, 3.61854f, 6.76807f});
            Vec lower = rig.bindPoint("Jaw", palette, {0, 3.72399f, 6.62203f});
            mouth = body(lerp(upper, lower, .5f));
        }
        fire = phase == Phase::Arrival                    ? ease((b.frame - 66.f) / 27.f)
               : phase == Phase::Ignite && !b.stormTime() ? 1.f
                                                         : b.fireStrength();
        // Retain the white down and violet wing material through burnout,
        // impact and Results. Only the shield emitters and lamp change.
        model("lit", body, true);
        playerRoot = b.sonic;
        if (impact)
        {
            float height = Fight::chest(age);
            float spread = 1 + (1 - height) * .21f;
            float base = Fight::ground(b.bird);
            float settle = ease((age - 5.f) / 11) * (b.finalRound() ? 1.f : 1 - ease((age - 40.f) / 10));
            for (size_t i = first; i < count; ++i)
                for (auto &v : commands[i].vertices)
                {
                    Vec d = v.p - b.bird;
                    v.p = b.bird + flat(d) * spread + Y * (d.y * height);
                    v.normal = unit(flat(v.normal) * height + Y * (v.normal.y * spread));
                    float floor = Fight::ground(v.p);
                    v.p.y = std::max(v.p.y + (floor - base) * settle, floor);
                }
            if (age <= 6)
            {
                // Measured from the left wrist at frame 5, at the cinematic scale.
                Vec knuckles = rig.limb("Hand_L") + b.side * .025f + b.axis * .04f - Y * .15f;
                Vec correction = Y * handOffset(first, knuckles);
                rig.translatePlayer(correction);
                playerRoot += correction;
                Vec strike = knuckles + correction - Y * .18f;
                float power = 1 - ease((age - 1.f) / 5);
                glow(strike, 1.25f, gold.alpha(.66f * power));
                for (int sign : {-1, 1})
                    arc(strike, strike + b.side * (sign * 2.3f) + Y * .22f, .038f, .72f * power,
                        t / 2 + sign);
            }
            float contact = ease((age + 3.f) / 5) * (b.finalRound() ? 1.f : 1 - ease((age - 40.f) / 12));
            contactShadow(b.bird, b.side * 6.7f, b.axis * 5.6f, .83f * contact);
            contactShadow(body(rig.joint("Head")), b.side * 2.45f, b.axis * 3.75f, .91f * settle);
            for (auto wing : wings)
            {
                Vec dir = unit(flat(wing - b.bird));
                Vec width = cross(Y, dir);
                contactShadow(b.bird + dir * 4, dir * 5.1f, width * 3.5f, .83f * settle);
                contactShadow(b.bird + dir * 10, dir * 6.1f, width * 3.2f, .78f * settle);
            }
        }
        if (fire > 0)
        {
            // Use both chains of authored wing sockets and the three body
            // sockets from the original Phoenix rig. Sample the original fire
            // particle cells with independently phased life and drift.
            float fade = fire;
            if (phase == Phase::Ignite && b.stormTime() && b.frame < b.stormTime())
            {
                float time = b.frame / float(b.stormTime());
                float strength = fade * (1 - ease((time - .55f) / .35f));
                for (int band = 0; band < 3; ++band)
                {
                    float yaw = time * 13.f + band * 1.57f;
                    Vec across = radial(yaw) * (7.5f - band);
                    Vec at = b.bird - Y * (1.5f + band * 2.7f);
                    quad(batch("eff_boss_chn_tornado", Mode::Glow, white.alpha(strength * .62f)), at,
                         across, cross(Y, across));
                }
            }
            float drift = 1.55f + 4.25f * ease((b.airspeed - .7f) / 1.4f);
            int index = 0;
            for (const char *name : {"Fx1_C", "Fx2_C", "Fx3_C", "FxA1_L", "FxB1_L", "FxC1_L", "FxD1_L",
                                     "FxA1_R", "FxB1_R", "FxC1_R", "FxD1_R", "Head"})
            {
                Vec at = body(rig.joint(name));
                float seed = ++index * 2.399963f;
                glow(at, 2.8f + std::sin(t * .26f + seed) * .32f, Color{1, .33f, .53f, fade * .69f},
                     "eff_boss_chn_fire_belt", .16f * std::sin(seed + t * .18f), 1.4f);
                // Warm scattered light behind each burning feather root,
                // with a cooler corona where the two wings meet the chest.
                glow(at + Y * .8f, index <= 3 ? 6.3f : 4.05f, {1, .12f, .33f, fade * .275f},
                     "eff_common_fire_pt00", seed, 1.19f);
                auto &plume = batch("eff_boss_chn_fire_b01", Mode::Glow, plumeFire.alpha(fade * .35f));
                for (int k = 0; k < 8; k++)
                {
                    float u = std::fmod(t * .039f + index * .349f + k * .125f, 1.f);
                    Vec source = at + body.x * (std::sin(k * 4.1f + seed) * 1.02f);
                    Vec p = source + Y * (u * 3.6f) - forward * (u * drift);
                    float r = (1 - u * .71f) * 1.61f;
                    quad(plume, p, camera.right * r, camera.up * r * 1.47f);
                }
                float u = std::fmod(.027f * t + seed, 1.f);
                glow(at + Y * (u * 4) - forward * (3 * u), 1.1f, white.alpha(fade * (1 - u)),
                     "eff_boss_chn_firespark01", seed);
            }
        }
    }
    void player(const Fight &b)
    {
        float t = float(b.tick);
        int f = b.slamAge() + Fight::Slam;
        if (b.finisher() && f >= Fight::PassStart && f < Fight::Slam + 5)
        {
            float fade = 1 - ease((f - Fight::Strike) / float(Fight::Slam - Fight::Strike + 5));
            for (int i = 0; i < 7; i++)
            {
                Vec from = b.rushPos(f - i - 1), to = b.rushPos(f - i);
                float w = (1 - i / 7.f) * fade;
                streak(from, to, 1.95f * w, gold.alpha(.79f * w));
                streak(from, to, .68f * w, white.alpha(.88f * w));
                if (i < 5 && w > .03f)
                {
                    int seed = b.tick / 2 + 5 * (f - i);
                    for (int sign : {-1, 1})
                    {
                        auto offset = [&](int tick) {
                            Vec dir = b.rushPos(tick + 1) - b.rushPos(tick - 1);
                            Vec side = unit(cross(dir, camera.forward), camera.up);
                            return side * (sign * (1.03f + .26f * std::sin(tick * 1.7f + sign)));
                        };
                        arc(from + offset(f - i - 1), to + offset(f - i), sign == 1 ? .056f : .043f,
                            .9f * w, seed + sign * 7);
                    }
                }
            }
            glow(playerRoot, 4.f, gold.alpha(.68f * fade), "eff_common_cross_ray00", t * .29f);
        }
    }
    void flightFeathers(const Fight &b)
    {
        for (bool flat : {true, false})
            featherModels(b, flat);
        featherTrails(b);
    }
    void featherModels(const Fight &b, bool flat)
    {
        int active = 0;
        for (auto &s : b.feathers)
            active += s.age >= 0 && s.flatVane() == flat;
        if (!active)
            return;
        // Combine each native material into one draw for the entire volley.
        // Keep the point aligned to velocity while the vane follows the bend.
        for (auto &part : data.meshes.at(flat ? "flat_feather" : "feather"))
        {
            auto &mesh = batch(part.texture, part.slot == 1 ? Mode::Glow : Mode::Cutout, {});
            mesh.source = &part;
            mesh.vertices.reserve(part.vertices.size() * active);
            mesh.indices.reserve(part.indices.size() * active);
            for (auto &s : b.feathers)
            {
                if (s.age < 0 || s.flatVane() != flat)
                    continue;
                Vec f = s.forward();
                float phase = s.seed + s.age * .19f;
                Vec x = s.spin();
                if (flat)
                {
                    // Keep the broad vane visible through the turn. Only
                    // the longer homing projectile rolls fully about its axis.
                    float bank = .48f * std::sin(phase) + 6 * dot(s.right, s.bend);
                    x = s.right * std::cos(bank) + cross(f, s.right) * std::sin(bank);
                }
                Vec y = unit(cross(f, x));
                x = cross(y, f);
                Vec flex = s.bend * 3.6f + y * ((flat ? .24f : .11f) * std::sin(phase * 1.62f));
                flex = flex - f * dot(flex, f);
                const Vec origin = s.past(0);
                const float size = flat ? 1.4f : .62f;
                const float length = flat ? 1.71f : 3.49f;
                uint16_t base = uint16_t(mesh.vertices.size());
                for (auto &v : part.vertices)
                {
                    Vec p = v.position, n = v.normal;
                    float back = sat(((flat ? .857f : .94f) - p.z) / length);
                    Vec world = origin + (x * p.x + y * p.y + f * p.z) * size + flex * (back * back);
                    Vec normal = x * n.x + y * n.y + f * n.z;
                    normal += f * (dot(normal, flex) * (2 * back / (length * size)));
                    mesh.vertices.push_back({world, v.u, v.v, unit(normal)});
                }
                for (auto index : part.indices)
                    mesh.indices.push_back(uint16_t(base + index));
            }
        }
    }
    void featherTrails(const Fight &b)
    {
        if (std::none_of(b.feathers.begin(), b.feathers.end(), [](const auto &s) { return s.age >= 0; }))
            return;
        // Advect the original fire cells along the recorded helix. The
        // trail stays on the outside of a turn and dissipates from the tail.
        // Join successive samples with a tapering strip of the projectile
        // material. The hot centre stays connected at high speed.
        auto &core = batch("em_boss_chb_fire", Mode::Glow, {1, .72f, .44f, .84f});
        for (auto &s : b.feathers)
        {
            if (s.age < 2)
                continue;
            Vec side = camera.up;
            int length = s.flatVane() ? 9 : int(s.path.size());
            int n = std::min(s.age, length - 1);
            for (int k = 0; k <= n; k++)
            {
                Vec p = s.past(k);
                Vec along = s.past(std::max(0, k - 1)) - s.past(std::min(n, k + 1));
                Vec next = unit(cross(along, p - camera.eye), side);
                side = dot(side, next) < 0 ? -next : next;
                float t = k / float(n);
                float u = .68f - .64f * t + .03f * std::sin(s.age * .31f + s.seed);
                Vec width = side * ((s.flatVane() ? .55f : .75f) * (1 - t * t));
                uint16_t j = uint16_t(core.vertices.size());
                core.vertices.push_back({p - width, u, 0});
                core.vertices.push_back({p + width, u, 1});
                if (k)
                    for (int index : {-2, -1, 0, 0, -1, 1})
                        core.indices.push_back(uint16_t(j + index));
            }
        }
        auto &fire = batch("eff_boss_chn_smoke2", Mode::Glow, {1, .86f, .63f, .88f});
        for (auto &s : b.feathers)
        {
            if (s.age < 1)
                continue;
            int length = s.flatVane() ? 9 : int(s.path.size());
            int n = std::min(s.age, length - 1);
            for (int i = 1; i <= n; ++i)
            {
                float t = i / float(length);
                float cycle = s.seed + (s.age - i) * 2.4f + i * .16f;
                Vec point = s.past(i) + Y * (t * t * .79f);
                Vec along = unit(s.past(i - 1) - s.past(i), camera.up);
                Vec side = unit(cross(along, point - camera.eye), camera.right);
                float r = ((s.flatVane() ? 1.13f : 1.46f) + .15f * std::sin(cycle)) * (1 - .76f * t);
                Vec height = unit(along + camera.up * (.18f + t * .67f), camera.up);
                height = unit(height + cross(side, camera.forward) * .4f, camera.up);
                quad(fire, point, side * r, height * (r * 2.10f));
            }
        }
        auto &sparks = batch("eff_boss_chn_firespark01", Mode::Glow, {1, .77f, .41f, .85f});
        for (auto &s : b.feathers)
        {
            if (s.age < 4)
                continue;
            for (int i = 3; i <= std::min(s.age, s.flatVane() ? 8 : int(s.path.size()) - 1); i += 4)
            {
                float u = i / float(s.path.size());
                float a = s.seed + (s.age - i) * .36f;
                Vec point = s.past(i) + Y * (u * 1.25f);
                Vec axis = camera.right * std::cos(a) + camera.up * std::sin(a);
                float size = 1.1f - .57f * u;
                quad(sparks, point, axis * size, cross(axis, camera.forward) * size);
            }
        }
        for (auto &s : b.feathers)
        {
            if (s.age < 0)
                continue;
            if (s.age < 6)
                glow(s.past(s.age), 2.6f, white.alpha(.8f * (1 - s.age / 6.f)), "eff_boss_chn_muzzle1",
                     s.seed + s.age * .12f);
            glow(s.past(0), 1.55f, hot.alpha(.49f), "eff_boss_chn_fire_belt", s.seed + s.age * .33f);
        }
    }
    void explosion(const Effect &fx, int age)
    {
        // The stock sphere explosion uses a sixteen-cell ignition sheet,
        // a short muzzle flash, expanding hot smoke and a spray of sparks.
        float t = age / 25.f;
        float fade = 1 - ease(t);
        float size = 2.6f + 4.4f * ease(t);
        Vec point = fx.p + Y * (t * t * 1.7f);
        int cell = std::min(15, age * 16 / 25);
        auto &blast = batch("eff_common_explosion1", Mode::Glow, white.alpha(fade));
        quad(blast, point, camera.right * size, camera.up * size, (cell % 4) * .25f, (cell / 4) * .25f,
             .25f, .25f);
        float angle = fx.tick * 2.4f + fx.p.x;
        if (age < 9)
        {
            float flash = 1 - ease(age / 9.f);
            glow(fx.p, 3.6f, white.alpha(.78f * flash), "eff_boss_chn_muzzle2", angle);
            glow(fx.p, 2.f + age * .5f, hot.alpha(flash), "eff_boss_afr_shock1", angle + .62f);
        }
        glow(point, size * .92f, Color{1, .38f, .11f, .42f * fade}, "eff_boss_chn_smoke1",
             angle + .38f * t);
        auto &embers = batch("eff_boss_chn_spark01", Mode::Glow, {1, .63f, .22f, fade});
        for (int i = 0; i < 10; ++i)
        {
            float phi = angle + i * 2.4f;
            Vec dir = unit(radial(phi) + Y * std::sin(phi * 3.46f));
            Vec p = point + dir * (.45f + ease(1 - (1 - t) * (1 - t)) * (2.7f + .85f * std::cos(phi))) -
                    Y * (t * t * 2);
            quad(embers, p, camera.right * .24f, camera.up * .24f);
        }
    }
    void cryFront(const Fight &b, float aspect)
    {
        const int age = b.roarAge();
        if (age <= 0 || age >= Fight::Pulses.back() + Fight::PulseLife)
            return;
        const Vec ray = mouth - camera.eye;
        const float distance = dot(ray, camera.forward);
        if (distance < 1)
            return;
        const float halfHeight = distance * std::tan(camera.fov * (Pi / 360));
        // Account for the off-centre beak and ultrawide cameras. The last
        // crest exits the furthest corner before the strength reaches zero.
        const float extent = std::hypot(aspect + std::abs(dot(ray, camera.right)) / halfHeight,
                                        1 + std::abs(dot(ray, camera.up)) / halfHeight);
        // Thin annuli keep the face, title and the area between fronts clear.
        // One draw and one colour resolve serve all of the visible crests.
        auto &q = batch("eff_boss_chn_shockwave", Mode::Alpha, {});
        q.refract = true;
        constexpr int segments = 128;
        for (int pulse : Fight::Pulses)
        {
            float t = float(age - pulse) / Fight::PulseLife;
            if (t <= 0 || t >= 1)
                continue;
            float fade = ease(t * 15) * (1 - ease((t - .68f) / .32f)) * (1 - pulse * .011f);
            float depth = .967f - .54f * t;
            Vec center = camera.eye + ray * depth;
            float r = halfHeight * depth * (.025f + extent * t * (.95f + .44f * t));
            float width = std::min(r * .48f, halfHeight * depth * (.073f + .10f * t));
            for (int j = 0; j <= segments; ++j)
            {
                float a = 2 * Pi * (j % segments) / segments;
                float x = std::cos(a), y = std::sin(a);
                Vec dir = camera.right * x + camera.up * y;
                float curl = .075f * std::sin(7 * a + pulse + 6 * t) + .042f * std::sin(11 * a - 9 * t);
                Vec crest = center + dir * (r + width * curl);
                int start = int(q.vertices.size());
                for (int side : {-1, 1})
                    q.vertices.push_back({crest + dir * (width * side), float(side), fade, {x, -y, t}});
                if (j)
                    for (int k : {-2, -1, 0, 0, -1, 1})
                        q.indices.push_back(uint16_t(start + k));
            }
        }
    }
    void spinFront(const Fight &b)
    {
        int age = b.waveAge();
        if (age < 0 || age >= 68)
            return;
        float radius = Fight::WaveSpeed * age;
        float intensity = ease(age / 3.f) * (1 - ease((age - 39.f) / 29));
        // Use the Phoenix pressure-wave cell, aligned with the ground.
        // The outer edge and every reaction share the same travel time.
        Vec x{1, 0, 0};
        Vec p = flat(b.waveOrigin) + Y * 12.f;
        auto &front = batch("eff_boss_chn_shockwave", Mode::Glow, flameFront.alpha(.95f * intensity));
        quad(front, p, x * (radius * 1.28f), Z * (radius * 1.28f));
        auto &mist = batch("eff_boss_chn_dust", Mode::Alpha, flameFront.alpha(.42f * intensity));
        for (int i = 0; i < 52; ++i)
        {
            float a = i * (2 * Pi / 52);
            Vec dir = radial(a);
            Vec at = p + dir * (radius + 1.25f * std::sin(i * 2.76f));
            float height = 1.9f + 1.4f * std::sin(i * 1.74f);
            quad(mist, at, cross(Y, dir) * (.095f * radius + .94f), Y * height);
        }
    }
    void buildings(const Fight &b)
    {
        for (size_t i = 0; i < data.towers.size(); ++i)
        {
            auto &tower = data.towers[i];
            Vec center = data.arena.towers[i];
            int age = b.towerAge(center);
            if (age < 0)
            {
                model(tower.whole, {}, false, {}, true);
                continue;
            }
            Vec away = unit(flat(center - b.breakOrigin)), side = cross(Y, away);
            // The fractured bodies share the intact object's transform.
            // Keep the footing anchored. The short delay increases up
            // the tower as each unsupported storey begins to fall.
            for (size_t j = 0; j < tower.pieces.size(); ++j)
            {
                auto &piece = tower.pieces[j];
                if (j < 2)
                {
                    model(piece.key, {}, false, {}, true);
                    continue;
                }
                if (age >= 125)
                    continue;
                Vec pivot = piece.pivot;
                float u = sat(.5f + (pivot.y - center.y) / 77.6f);
                float seed = float(j * 7 + i * 23);
                float time = std::max(0.f, (age - 2.f - 9.f * u - 2.f * std::sin(seed)) / 60.f);
                Vec out = unit(flat(pivot - center), away);
                Vec velocity = away * (9 + u * 13) + out * (7 + 5 * std::sin(seed * 4)) +
                               side * (8 * std::cos(seed * 3)) + Y * (5 + u * 7 + 4 * std::sin(seed));
                Vec offset = velocity * time - Y * (46.f * time * time);
                if (pivot.y + offset.y < center.y - 74.f)
                    continue;
                Vec axis = unit(side + out * .52f + Y * (.63f * std::cos(seed)));
                float angle = time * (1.18f + 1.92f * std::cos(2 * seed));
                auto spin = [&](Vec p) {
                    return p * std::cos(angle) + cross(axis, p) * std::sin(angle) +
                           axis * (dot(axis, p) * (1 - std::cos(angle)));
                };
                Frame frame{spin({1, 0, 0}), spin(Y), spin(Z), pivot + offset - spin(pivot)};
                model(piece.key, frame, false, {}, true);
            }
            if (age >= 121)
                continue;
            // Secondary pieces and dust vent from the exposed seams.
            float t = age / 60.f;
            float alpha = ease(age / 8.f) * (1 - ease((age - 37.f) / 84));
            auto &dust = batch("eff_boss_chn_smoke3", Mode::Alpha, {.62f, .62f, .66f, .56f * alpha});
            for (int j = 0; j < 16; ++j)
            {
                float w = float(13 * j + i);
                Vec point = center + Y * (-22.f + 12 * (j % 5) - 13 * t) +
                            radial(w * 4.57f) * (11.f + 10.f * t) + away * (10 * t);
                float r = (6.5f + 11 * t) * (1 + .27f * std::sin(w));
                quad(dust, point, camera.right * r, camera.up * r);
            }
            auto &chips = batch("eff_boss_chn_debris", Mode::Alpha, {.73f, .72f, .65f, alpha});
            for (int j = 0; j < 27; ++j)
            {
                float w = j * 5.71f + float(i);
                Vec p = center + Y * (-24 + 9.f * (j % 7) + t * (13 - 45 * t)) +
                        radial(w) * (11.f + t * 18) + away * (17 * t);
                Vec x = camera.right * std::cos(w + 4 * t) + camera.up * std::sin(w + 4 * t);
                quad(chips, p, x * 3.9f, cross(x, camera.forward) * 3.9f);
            }
        }
    }
    void effects(const Fight &b)
    {
        flightFeathers(b);
        for (auto &fx : b.effects)
        {
            int age = b.tick - fx.tick;
            if (fx.type == Effect::Landing)
            {
                if (age >= 0 && age < 21)
                {
                    float u = age / 21.f;
                    auto &dust = batch("eff_boss_chn_dust", Mode::Alpha,
                                       {.68f, .65f, .58f, .54f * (1 - u) * (1 - u)});
                    for (int i = 0; i < 8; ++i)
                    {
                        Vec pos =
                            fx.p + radial(i * Pi * .25f) * (.34f + 1.15f * ease(u)) + Y * (.08f + .25f * u);
                        quad(dust, pos, camera.right * (.35f + .52f * u), camera.up * (.19f + .31f * u));
                    }
                }
                continue;
            }
            if (fx.type == Effect::Detonate)
            {
                if (age >= 0 && age < 25)
                    explosion(fx, age);
                continue;
            }
            bool wave = fx.type == Effect::Wave;
            // The shared Dark Gaia impact pass draws the pulse on the
            // animated hand. Keep this event only for the camera response.
            if (fx.type == Effect::Parry || age < 0 || age >= (wave ? 49 : 22))
                continue;
            float t = age / (wave ? 49.f : 22.f);
            float a = 1 - t;
            Vec at = fx.p;
            const bool relight = fx.type == Effect::Flare && b.phase == Phase::Ignite && b.stormTime();
            Color c = relight ? flameFront : fx.type == Effect::Hurt ? hot : gold;
            float radius = wave ? 18.f : 4.5f;
            float flash = wave ? .7f * (1 - ease(age / 7.f)) : a;
            glow(at, radius * (.48f + t), c.alpha(flash));
            glow(at, radius * (.35f + t), white.alpha(flash * flash), "eff_common_cross_ray00", t * 2);
            if (wave)
            {
                for (int i = 0; i < 3; i++)
                {
                    float q = sat((t - i * .135f) * 1.36f);
                    if (q <= 0 || q >= 1)
                        continue;
                    float r = 2 + 50 * (1 - (1 - q) * (1 - q));
                    Vec center = flat(at) + Y * (.27f + q * .4f);
                    quad(batch("eff_com_ray_ring05", Mode::Glow, gold.alpha(.69f * (1 - q))), center,
                         {r, 0, 0}, {0, 0, r});
                    quad(batch("eff_boss_dg_shockwave00", Mode::Glow, gold.alpha(.69f * (1 - q))), center,
                         {r, 0, 0}, {0, 0, r});
                    quad(batch("eff_boss_chn_shockwave", Mode::Glow, white.alpha(.57f * (1 - q))), center,
                         {r, 0, 0}, {0, 0, r});
                }
                for (int i = 0; i < 18; i++)
                {
                    Vec delta = radial(i * Pi / 9);
                    Vec p = flat(at) + delta * (3 + t * (26 + 3 * std::sin(i * 5.4f))) +
                            Y * (.3f + 1.7f * std::sin(Pi * t));
                    glow(p, 1.7f + t * 4, gold.alpha(.42f * a), "eff_boss_chn_dust", float(i), .67f);
                }
            }
            else
                glow(at, radius * (.5f + t), c.alpha(a), "eff_com_ray_ring05");
            auto &sparks = batch("eff_spsonic_tail", Mode::Glow, c.alpha(a));
            for (int j = 0; j < (wave ? 48 : 13); ++j)
            {
                float seed = float(j + fx.tick);
                Vec dir = unit(radial(seed * 2.4f) + Y * (.5f + std::sin(j * 1.17f)));
                Vec p = at + dir * ((.43f + t * 1.8f) * radius * (.72f + .28f * std::cos(j * .83f))) -
                        Y * t * t * radius * .74f;
                quad(sparks, p, dir * a * radius * (wave ? .15f : .32f),
                     camera.up * (wave ? .063f : .086f));
            }
        }
    }
    void shadow(Vec p, float r)
    {
        float opacity = .42f - .23f * sat(p.y / 24.f);
        contactShadow(p, {r * .58f, 0, 0}, {0, 0, r * .43f}, opacity);
    }
    void title(int frame, float aspect)
    {
        if (frame < 0 || frame >= Fight::NameTime)
            return;
        // Use the source CSD canvas and its three ordered cast groups. The
        // mirrored fire cells are additive. The metallic lettering uses alpha.
        float sx = std::min(1.f, (16.f / 9) / aspect);
        float sy = std::min(1.f, aspect / (16.f / 9));
        Batch *pass = nullptr;
        for (auto &cell : data.nameCard[frame])
        {
            Mode mode = cell.sheet ? Mode::Alpha : Mode::Glow;
            if (!pass || pass->mode != mode)
            {
                pass = &batch(cell.sheet ? "mat_boss_en_001" : "mat_result_comon_001", mode, {});
                pass->card = true;
            }
            auto first = uint16_t(pass->vertices.size());
            for (auto &v : cell.corner)
            {
                auto channel = [&](int shift) { return float((v.rgba >> shift) & 255) / 255; };
                Vec point{(v.x / 640 - 1) * sx, (1 - v.y / 360) * sy, 0};
                pass->vertices.push_back(
                    {point, v.u, v.v, {}, {channel(0), channel(8), channel(16), channel(24)}});
            }
            for (int j : {0, 1, 2, 2, 1, 3})
                pass->indices.push_back(uint16_t(first + j));
        }
    }
    // The second Super Sonic emitter is a separate four-frame spray of
    // motes. It follows the chest and stays independent of combo charges.
    void forceMotes(const Fight &b, Vec core, float resultSeconds = 0)
    {
        if (b.hurt || b.phase == Phase::Fall || !data.textures.contains("eff_supersonic_forceaura02"))
            return;
        const float tick = b.tick + resultSeconds * 60;
        float clock = tick * .185f;
        float blend = ease(clock - std::floor(clock));
        float boost = b.boostWeight;
        float scale = 1.75f + .48f * boost;
        float angle = tick * .013f;
        Vec x = camera.right * std::cos(angle) + camera.up * std::sin(angle);
        Vec y = cross(x, camera.forward);
        for (int j = 0; j < 2; ++j)
        {
            int cell = (int(clock) + j) & 3;
            auto &q = batch("eff_supersonic_forceaura02", Mode::Glow,
                            white.alpha((j ? blend : 1 - blend) * .83f));
            quad(q, core, x * scale, y * scale, .5f * (cell & 1) + .004f, .5f * (cell >> 1) + .004f, .492f,
                 .492f);
        }
    }
    // Each texture holds a sequence of frames. Clamp UVs inside a single
    // cell to keep neighbouring flames out of the bilinear footprint.
    void torches(float ticks)
    {
        auto flame = [&](const Key &texture, int grid, float border, Color color) {
            // Blend successive frames in the additive pass. Keep the two
            // layers rooted in the bowl even when the camera looks down.
            for (size_t i = 0; i < data.torches.size(); ++i)
            {
                const Vec base = data.torches[i];
                const float seed = float(i) * 2.39996f;
                const float time = ticks * (grid == 4 ? .337f : .127f) + seed;
                const float w = ease(time - std::floor(time));
                const bool brazier = base.y > 3;
                const float width = (brazier ? 1.68f : 2.18f) * (grid == 4 ? 1.f : .76f);
                const float height = (brazier ? 2.68f : 2.12f) * (grid == 4 ? 1.f : 1.17f);
                const Vec up = Y * (height * (1 + .068f * std::sin(ticks * .17f + seed))) +
                               camera.right * (.14f * std::sin(ticks * .092f + seed));
                const float span = 1.f / grid;
                for (int next = 0; next < 2; ++next)
                {
                    const int cell = (int(time) + next) % (grid * grid);
                    auto &q = batch(texture, Mode::Glow, color.alpha(next ? w : 1 - w));
                    quad(q, base + up - Y * .22f, camera.right * width, up,
                         float(cell % grid) * span + border, float(cell / grid) * span + border,
                         span - 2 * border, span - 2 * border);
                }
            }
        };
        flame("eff_comon_fire01", 4, 1.f / 256, {1, .81f, .57f, .94f});
        flame("eff_common_fire_pt00", 2, 1.f / 64, {1, .58f, .28f, .56f});
    }
    template <class Animator> void compose(const Fight &b, Animator &rig, float aspect = 16.f / 9,
                                            float resultSeconds = 0, bool nativeEmitter = false)
    {
        count = 0;
        if (b.phase == Phase::Results)
            resultMark = camera.victory(b, resultSeconds);
        else
            camera.follow(b, &data.arena);
        torches(b.tick + resultSeconds * 60);
        buildings(b);
        spinFront(b);
        shadow(b.bird, 15);
        if (b.phase == Phase::Fall && b.frame > Fight::Land - 12)
        {
            float w = ease((b.frame - Fight::Land + 12.f) / 12);
            Vec at = flat(b.sonic) + Y * (b.target.y + .015f);
            quad(batch("eff_com_flash00", Mode::Alpha, {.008f, .012f, .028f, .39f + .53f * w}), at,
                 b.side * (1.65f - .65f * w), b.axis * 1.45f);
        }
        else if (b.phase != Phase::Results)
            shadow(b.sonic, 3);
        boss(b, rig);
        if (b.phase == Phase::Fall && b.frame > Fight::Land - 16 && !data.support.empty())
        {
            float gap = std::max(0.f, b.sonic.y - b.target.y - .23f);
            float align = ease((b.frame - Fight::Land + 16.f) / 14);
            Vec lift = Y * ((b.target.y + .009f + gap - rig.playerBottom(data.support)) * align);
            rig.translatePlayer(lift);
            playerRoot += lift;
        }
        if (b.phase == Phase::Results)
            return; // The native entrance supplies the new light and shadow positions.
        if (!nativeEmitter)
            forceMotes(b, lerp(rig.limb("Hips"), rig.limb("Spine1"), .73f));
        player(b);
        effects(b);
        cryFront(b, aspect);
        title(b.nameFrame(), aspect);
    }
};
} // namespace Phoenix
