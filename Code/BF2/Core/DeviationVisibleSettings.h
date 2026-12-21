// [CHOSEN, not recovered] openbf2.sv.deviation.*: visible deviation. Retail Battlefield 2 has none of this.
//
// Retail spreads every bullet inside a hidden random cone (the weapon's deviation). With
// openbf2.sv.deviation.visible 1 a weapon with DefaultRecoilDeviationComp has no such cone for a human
// soldier: the standing part of the deviation drives the size of the weapon sway, the fire part (bloom)
// drives an extra sideways kick, and the bullet goes where the weapon points.
//
//   openbf2.sv.deviation.visible         0/1, default 0 (0 = nothing changes)
//   openbf2.sv.deviation.maxSway         degrees, 0..30, default 0 = no cap on the sway amplitude
//   openbf2.sv.deviation.holdRemovesAll  0/1, default 0: a hold never goes below the minDev sway
//   openbf2.sv.deviation.swayScale       0..10, default 1 = one sigma of sway per sigma of retail spread
//   openbf2.sv.deviation.kickScale       0..10, default 1
//   openbf2.sv.deviation.kickSmooth      seconds, 0..0.5, default 0: spread each shot's sideways kick over this time
//   openbf2.sv.deviation.toRecoilRatio           0..1, default 1: the share of the retail spread that becomes sway and
//                                        kick; the rest stays a random cone (0 = retail, 1 = no cone)
//
// They are server values because both the server and the client prediction simulate shots and recoil.
// An OpenBF2 client takes the server's values over the extension channel. A player whose client did not
// announce CAP_DEVIATION_VISIBLE keeps the retail cone.
//
// openbf2.sv.weapon.preset still|truefreeaim|default sets these (and the first-frame kick) in one command.
// How the weapon moves on screen is the client's choice (openbf2.renderer.freeAim*).
//
// [RETIRE-WHEN: never] a feature of this tree.

#ifndef CORE_DEVIATIONVISIBLESETTINGS_H
#define CORE_DEVIATIONVISIBLESETTINGS_H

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
};

inline Values defaults()
{
    const Values values = { false, 0.0f, false, 1.0f, 1.0f, 0.0f, 1.0f };
    return values;
}

/// value kept within 0..largest; not a number counts as 0.
inline float clampValue(float value, float largest)
{
    if (!(value > 0.0f))
        return 0.0f;
    return value > largest ? largest : value;
}

const float kLargestSway  = 30.0f;
const float kLargestScale = 10.0f;
const float kLargestSmooth = 0.5f;

/// The values set on this server (console).
inline Values& serverValue()
{
    static Values values = defaults();
    return values;
}

/// A client's copy of the values of the server it is connected to.
struct ClientValue
{
    bool fromServer;
    Values values;
};

inline ClientValue& clientValue()
{
    static ClientValue value = { false, defaults() };
    return value;
}

inline void receiveServerValue(const Values& values)
{
    ClientValue& client = clientValue();
    client.fromServer           = true;
    client.values.visible       = values.visible;
    client.values.maxSway       = clampValue(values.maxSway, kLargestSway);
    client.values.holdRemovesAll = values.holdRemovesAll;
    client.values.swayScale     = clampValue(values.swayScale, kLargestScale);
    client.values.kickScale     = clampValue(values.kickScale, kLargestScale);
    client.values.kickSmooth    = clampValue(values.kickSmooth, kLargestSmooth);
    client.values.ratio         = clampValue(values.ratio, 1.0f);
}

inline void forgetServerValue()
{
    clientValue().fromServer = false;
    clientValue().values = defaults();
}

} // namespace deviation_visible
} // namespace hfe
} // namespace dice

#endif // CORE_DEVIATIONVISIBLESETTINGS_H
