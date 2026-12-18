#pragma once
#include <algorithm>
#include <cmath>

// Shared by all three Super Sonic encounters. Keep these channels on the 60 Hz
// combat clock. The rig evaluates each layer only when a frame is rendered.
namespace TitanFlight
{
inline constexpr float Cruise = .176f, Boost = .569f;
inline constexpr unsigned Recenter = 32;
// From the first actionable stun tick through the last Triangle input.
inline constexpr int OpeningTicks = 10 * 60;

// Keep one simulation step per 60 Hz refresh when the CPU wakes a few
// milliseconds early or late. Only the threshold changes. The clock still
// debits one full tick and carries all remaining time to the next refresh.
struct StepWindow
{
    static constexpr double Tick = 1.0 / 60.0;
    double margin;
    constexpr explicit StepWindow(double elapsed)
        : margin(elapsed >= .55 * Tick && elapsed <= 1.45 * Tick ? .35 * Tick : 0.) {}
    constexpr double first() const { return Tick - margin; }
    constexpr double next() const { return Tick + margin; }
};

inline float speed(float boost)
{
    return std::lerp(Cruise, Boost, boost);
}

inline float readyGlow(float gold, bool ready)
{
    return gold + ((ready ? 1.f : 0.f) - gold) * .17f;
}

inline void stick(float &x, float &y)
{
    float n = std::hypot(x, y);
    float m = std::clamp((n - .145f) / .855f, 0.f, 1.f) / std::max(.001f, n);
    x *= m;
    y *= m;
}
// Perfect Dark Gaia's manual view. The caller applies the radial dead
// zone once before integrating the two angular velocities at 60 Hz.
inline void steer(float x, float y, float &yaw, float &pitch, float &turn, float &tilt)
{
    turn += (x * (.014f + .043f * std::abs(x)) - turn) * .29f;
    tilt += (y * (.011f + .030f * std::abs(y)) - tilt) * .29f;
    yaw -= turn;
    pitch = std::clamp(pitch + tilt, -1.545f, 1.545f);
}
inline void rotate(float rx, float ry, float &turn, float &tilt, float &angle, float &pitch)
{
    stick(rx, ry);
    steer(rx, ry, angle, pitch, turn, tilt);
}
inline void turn(int t, float yaw, float elevation, float planar, float &flightYaw, float &flightPitch)
{
    if (t <= 1)
        flightYaw = yaw;
    else if (planar > .05f)
        flightYaw += std::clamp(std::remainder(yaw - flightYaw, 6.28318530718f), -.13f, .13f);
    flightPitch = t <= 1 ? elevation : flightPitch + std::clamp(elevation - flightPitch, -.105f, .105f);
}
inline void weights(float x, float y, float z, float &lean, float &ascend, float &thrust)
{
    lean += std::clamp((x - lean) * .17f, -.115f, .115f);
    ascend += (y - ascend) * .15f;
    thrust += std::clamp((z - thrust) * .17f, -.125f, .125f);
}
inline void boost(bool fast, float &value)
{
    value += ((fast ? 1.f : 0.f) - value) * .18f;
}
} // namespace TitanFlight
