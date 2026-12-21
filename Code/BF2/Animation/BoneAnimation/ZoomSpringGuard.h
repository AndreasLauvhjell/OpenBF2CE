// [CHOSEN, not recovered] Guard for the first-person weapon spring's zoom weight. Retail fix, see
// docs/retail-fixes.md ("Zoomed weapon spring weight stays within range"). Not a Battlefield 2 1.50
// setting.
//
// Soldier::updateFirstPersonAnimations weighs the weapon's zoomed spring against the hip spring with
//
//     zoom = 1 - (fov - aimFov) / (hipFov - aimFov)
//
// It is 0 at the hip FOV and 1 at the weapon's aim factor and was never meant to leave 0..1. Data can
// make it: a hold-breath zoom (sway.holdZoomFactor) takes the FOV below the aim factor, and an aim factor
// next to the hip FOV makes the divisor nearly 0. Aim 1.099, hold 1.0 and hip 1.1 give a weight of 100;
// the spring then moves the weapon about 100 times too far. An aim factor equal to the hip FOV divides
// by zero.
//
// With the guard on:
//  - An aim factor within kMinSpan of the hip FOV is no view change, so the FOV cannot tell aiming from
//    the hip. The weight is 1 while the weapon is aimed and follows the FOV (against a span of kMinSpan)
//    otherwise.
//  - Every other weight is clamped to 0..kMaxWeight. What retail-like data gives passes unchanged (aim
//    0.9 and hold 0.85 gives 1.25).
//
// Switch: openbf2.zoom.safeSpring (client), Game/Main/OpenBF2AnimConsole.cpp. Default 1 = guard,
// 0 = the formula above exactly.

#ifndef ANIMATION_BONEANIMATION_ZOOMSPRINGGUARD_H
#define ANIMATION_BONEANIMATION_ZOOMSPRINGGUARD_H

#include <cmath>

namespace dice {
namespace anim {
namespace zoom_spring {

/// Aim factors closer than this (radians) to the hip FOV count as "no view change".
const float kMinSpan = 0.05f;
/// Largest weight with the guard on; a hold zoom may take the weight past 1.
const float kMaxWeight = 2.0f;

inline bool& enabledRef()
{
    static bool on = true;
    return on;
}

inline bool enabled() { return enabledRef(); }
inline void setEnabled(bool on) { enabledRef() = on; }

/// Weight of the zoomed spring.
struct Weight
{
    bool  active;   ///< False: leave the spring amplitude alone (the FOV is not below the hip FOV).
    float value;    ///< The weight; meaningful when active.
    float retail;   ///< What the unguarded formula gives (infinite or NaN for a zero divisor).
};

/// @param fov     The player's current FOV in radians.
/// @param hipFov  The camera's active (hip) FOV.
/// @param aimFov  The weapon's aim factor; the caller has checked it is above 0.
/// @param aimed   True while the weapon is in its zoomed state.
inline Weight weight(float fov, float hipFov, float aimFov, bool aimed)
{
    const float span = hipFov - aimFov;
    Weight w = { false, 0.0f, 1.0f - (fov - aimFov) / span };
    if (!enabled())
    {
        w.active = fov < hipFov;
        w.value = w.retail;
        return w;
    }
    if (span >= kMinSpan)
    {
        if (fov < hipFov)
        {
            w.active = true;
            w.value = w.retail < 0.0f ? 0.0f : (w.retail > kMaxWeight ? kMaxWeight : w.retail);
        }
        return w;
    }
    if (aimed)
    {
        w.active = true;
        w.value = 1.0f;
    }
    else if (fov < hipFov)
    {
        const float part = (hipFov - fov) / kMinSpan;
        w.active = true;
        w.value = part > 1.0f ? 1.0f : part;
    }
    return w;
}

/// True when the guard changed the weight by more than a rounding error (for the [TEMP] log).
inline bool changed(const Weight& w)
{
    return w.active && !(std::fabs(w.value - w.retail) < 0.001f);
}

} // namespace zoom_spring
} // namespace anim
} // namespace dice

#endif // ANIMATION_BONEANIMATION_ZOOMSPRINGGUARD_H
