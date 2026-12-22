// [CHOSEN, not recovered] Personal mod: bot helicopter and jet flying. Retail values are in the
// comments beside each use (libaidll.so ia-32, Ghidra addresses). Switches for A/B runs, read once
// from the server process environment; unset or any value other than "0" enables a change:
//   BF2_BOTAIR_HELISPEED=0  heli cruise capped at 35 m/s (retail) instead of the template max speed
//   BF2_BOTAIR_HELIALT=0    retail heli altitude brake (5..15 m below, up to 90 % slower)
//   BF2_BOTAIR_ALTSCALE=x   cruise clearance scale for idle / roam / waypoint / return flights
//                           (default 1.5; 1 = retail)
//   BF2_BOTAIR_DIVE=0       retail dive limits (jet aim floor 40-50 m, heli aim at most 37 deg down)
//   BF2_BOTAIR_BURNER=0     retail jet throttle 0.5 while aiming at ground targets (on: afterburner
//                           for 7 s after a strafe run and while locked + 7 s)
//   BF2_BOTAIR_SPEEDTURN=0  retail heli turns (rudder only, wings level, 5 m/s above 45 degrees)

#ifndef AI_AIDLL_AI_MAIN_BOTAIRTUNING_H
#define AI_AIDLL_AI_MAIN_BOTAIRTUNING_H

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "../AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace botair {

inline bool switchOn(const char* name)
{
    const char* const value = std::getenv(name);
    return !(value && std::strcmp(value, "0") == 0);
}

inline bool heliSpeed()   { static const bool on = switchOn("BF2_BOTAIR_HELISPEED"); return on; }
inline bool heliAltitude() { static const bool on = switchOn("BF2_BOTAIR_HELIALT"); return on; }
inline bool dive()        { static const bool on = switchOn("BF2_BOTAIR_DIVE"); return on; }
inline bool burner()      { static const bool on = switchOn("BF2_BOTAIR_BURNER"); return on; }
inline bool speedTurn()   { static const bool on = switchOn("BF2_BOTAIR_SPEEDTURN"); return on; }
inline bool takeOffLevel() { static const bool on = switchOn("BF2_BOTAIR_TAKEOFF"); return on; }

// Cruise clearance scale (default 1.5, clamped 0.5..4).
inline float altitudeScale()
{
    static float scale = -1.0f;
    if (scale < 0.0f)
    {
        scale = 1.5f;
        const char* const value = std::getenv("BF2_BOTAIR_ALTSCALE");
        if (value)
        {
            const float parsed = static_cast<float>(std::atof(value));
            if (parsed > 0.0f)
                scale = parsed;
        }
        if (scale < 0.5f)
            scale = 0.5f;
        if (scale > 4.0f)
            scale = 4.0f;
    }
    return scale;
}

// Jet dive recovery: the height lost while pulling out of a dive at `speed` m/s with vertical
// speed `verticalSpeed` (negative = descending), for a pull-out at about 2.5 g. The flight path
// turns on a circle of radius v^2 / a, so the loss is r * (1 - cos(dive angle)).
inline float jetPullOutLoss(float speed, float verticalSpeed)
{
    static const float pullOutAcceleration = 25.0f;
    if (!(speed > 1.0f) || !(verticalSpeed < 0.0f))
        return 0.0f;
    float sine = -verticalSpeed / speed;
    if (sine > 1.0f)
        sine = 1.0f;
    const float cosine = std::sqrt(1.0f - sine * sine);
    return speed * speed / pullOutAcceleration * (1.0f - cosine);
}

// The aim clearance a diving jet keeps: 25 m plus 1.3 x the pull-out loss, plus the 10 m that
// PlaneControl::towardsDirection subtracts, never above the plan's clearance and never below 35.
// `bank` is the right axis' height (transformation m[1]): a banked jet turns part of its pull-up
// sideways, so the loss is divided by the wings-level share sqrt(1 - bank^2), and above a bank of
// 0.5 the plan's (retail) clearance is kept. Run 11 showed jets diving into statics at bank 0.9
// with a 25-38 m clearance.
inline float jetAimClearance(float planClearance, float speed, float verticalSpeed, float bank)
{
    if (std::fabs(bank) > 0.5f)
        return planClearance;
    const float level = std::sqrt(1.0f - bank * bank);
    float clearance = 25.0f + jetPullOutLoss(speed, verticalSpeed) * 1.3f / level + 10.0f;
    if (clearance < 35.0f)
        clearance = 35.0f;
    if (clearance > planClearance)
        clearance = planClearance;
    return clearance;
}

// The map centre a jet returns to: retail uses size / 2 on an axis that starts at `minimum`.
inline float returnCentre(float size, int minimum)
{
    static const bool fix = switchOn("BF2_BOTAIR_CENTRE");
    return fix ? static_cast<float>(minimum) + size * 0.5f : size * 0.5f;
}

// Take-off climb (BF2_BOTAIR_TAKEOFFCLIMB=0 = retail): the take-off point is 350 m ahead and 200 m up
// (retail 500 m), and the take-off feeler looks 5 s ahead. Run 13: J-10s still flew into the trees
// past the Dragon Valley runway with the 3 s feeler.
inline bool takeOffClimb() { static const bool on = switchOn("BF2_BOTAIR_TAKEOFFCLIMB"); return on; }

// Ground feeler (BF2_BOTAIR_FEELER=0 = retail): samples the flight path 0.5..3 s ahead along the
// velocity against the aerial height map (terrain and static objects). When any sample is under
// 15 m, `direction` becomes a straight climb (horizontal heading, about 40 degrees up) for this tick.
// Run 12: 34 jet crashes into statics, 16 of them J-10s flying level into trees after take-off.
// Returns true when it took over. `minimum` gets the lowest sampled clearance.
inline bool feelerOn()
{
    static const bool on = switchOn("BF2_BOTAIR_FEELER");
    return on;
}

inline bool feelerPullUp(const Vec3& position, const Vec3& velocity, Vec3& direction, float& minimum,
                         float seconds = 3.0f)
{
    minimum = 999999.0f;
    if (!feelerOn() || !AerialHeightMap::m_instance)
        return false;
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
    if (!(speed > 20.0f))
        return false;
    for (int i = 1; i <= 6; ++i)
    {
        const float t = seconds / 6.0f * static_cast<float>(i);
        Vec3 sample;
        sample.x = position.x + velocity.x * t;
        sample.y = position.y + velocity.y * t;
        sample.z = position.z + velocity.z * t;
        const float clearance = sample.y - AerialHeightMap::m_instance->getGroundHeight(sample);
        if (clearance < minimum)
            minimum = clearance;
    }
    if (!(minimum < 15.0f))
        return false;
    Vec3 climb;
    climb.x = velocity.x;
    climb.y = 0.0f;
    climb.z = velocity.z;
    const float horizontal = std::sqrt(climb.x * climb.x + climb.z * climb.z);
    if (horizontal > 0.001f)
    {
        climb.x /= horizontal;
        climb.z /= horizontal;
    }
    climb.y = 0.84f;
    const float length = std::sqrt(climb.x * climb.x + climb.y * climb.y + climb.z * climb.z);
    direction.x = climb.x / length;
    direction.y = climb.y / length;
    direction.z = climb.z / length;
    return true;
}

} // namespace botair
} // namespace ai
} // namespace hfe
} // namespace dice

#endif
