// [CHOSEN, not recovered] Switches of the visible deviation (recoil based deviation).
//
// Retail hides the weapon's deviation in a random cone around the aim. With `visible` on, a weapon that
// has `ObjectTemplate.createComponent DefaultRecoilDeviationComp` shows it instead: the bloom of a shot
// becomes a sideways kick of the aim, the bullet leaves along the aim, and the weapon may follow a spray
// pattern. A sway component (a separate feature) can use the steady part of the deviation as a slow sway
// of the aim; without it the feature works the same and shows no sway.
//
// Console names, client: openbf2.deviation.<name>, dedicated server: openbf2.sv.deviation.<name>.
// Client and server both run the simulation, so both must hold the same values.
//
//   visible        0/1       default 0   master switch; 0 = exactly the retail behaviour
//   toRecoilRatio  0..1      default 1   share of the cone that becomes sway and kick (0 = retail cone)
//   kickScale      0..10     default 1   factor on the sideways kick of a shot
//   kickSmooth     0..0.5 s  default 0   a shot's kick is spread over this time
//   sprayScale     0..10     default 1   factor on the weapon's spray pattern
//   swayScale      0..10     default 1   for a sway component, if one is present
//   maxSway        0..30 deg default 0   for a sway component, if one is present
//   holdRemovesAll 0/1       default 0   for a sway component, if one is present

#ifndef CORE_DEVIATIONVISIBLESETTINGS_H
#define CORE_DEVIATIONVISIBLESETTINGS_H

#include <string>

namespace dice {
namespace hfe {
namespace deviation_visible {

struct Values
{
    bool  visible;
    float maxSway;           // degrees; 0 = no cap
    bool  holdRemovesAll;
    float swayScale;
    float kickScale;
    float kickSmooth;        // seconds a shot's sideways kick is spread over; 0 = all in the next tick
    float ratio;             // 0..1: the share of the retail spread that becomes sway and kick
    float sprayScale;        // factor on the weapon's spray pattern
};

inline Values defaults()
{
    const Values values = { false, 0.0f, false, 1.0f, 1.0f, 0.0f, 1.0f, 1.0f };
    return values;
}

/// value kept within 0..largest; not a number counts as 0.
inline float clampValue(float value, float largest)
{
    if (!(value > 0.0f))
        return 0.0f;
    return value > largest ? largest : value;
}

const float kLargestSway   = 30.0f;
const float kLargestScale  = 10.0f;
const float kLargestSmooth = 0.5f;

/// The values of this process (console).
inline Values& value()
{
    static Values values = defaults();
    return values;
}

/// The name of the last weapon preset typed (still, truefreeaim, dream, default).
inline std::string& presetName()
{
    static std::string name = "default";
    return name;
}

/// Writes one weapon preset into value(); false for an unknown name.
inline bool applyPreset(const std::string& name)
{
    Values values = defaults();
    if (name == "still" || name == "truefreeaim")
        values.visible = true;          // no random cone: bullets go where the weapon points
    else if (name == "dream")
    {
        // No random cone, no random sideways kick (the side motion comes from the weapon's spray
        // pattern), the kick spread over 0.1 s.
        values.visible = true;
        values.kickScale = 0.0f;
        values.kickSmooth = 0.1f;
        // The sway stays inside the zoomed free aim box (8 x 6 degrees at the hip view, 2.5 degrees high at
        // 2x zoom); what a box cuts off would move the camera. 0 (openbf2.deviation.maxSway 0) removes the cap.
        values.maxSway = 2.5f;
    }
    else if (name != "default")
        return false;
    value() = values;
    presetName() = name;
    return true;
}

} // namespace deviation_visible
} // namespace hfe
} // namespace dice

#endif // CORE_DEVIATIONVISIBLESETTINGS_H
