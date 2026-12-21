// [CHOSEN, not recovered] Server settings for parachutes (openbf2.sv.parachute.*). Bound to the console
// in Game/Main/OpenBF2Console.cpp (dedicated image); other images keep the defaults.

#ifndef GAME_GAMESERVER_PARACHUTESETTINGS_H
#define GAME_GAMESERVER_PARACHUTESETTINGS_H

#include "../Common/OpenBF2Channel.h"      // clients learn the animation and stiffness settings

namespace dice {
namespace hfe {
namespace parachute_settings {

/// Damage points a canopy takes before it fails; 0 turns canopy damage off.
inline int& canopyHealth()
{
    static int value = 600;
    return value;
}

/// Chance in percent that a chute with a dead soldier goes into a spiral.
inline int& deathSpinChance()
{
    // [TEMP] [RETIRE-WHEN: parachute-collision-tests-done] Normally 50; off while collisions are tested.
    static int value = 0;
    return value;
}

/// 1: a dead soldier stays in the seat and loops the seat death animation until landing.
/// 0: a ragdoll hung in the harness. A client gets the server's value over the OpenBF2 channel.
inline int& deathAnimation()
{
    static int value = 0;
    return value;
}

/// How much the hung ragdoll's hips and head keep their shape, 0 (limp) to 200.
inline int& stiffness()
{
    static int value = 100;
    return value;
}

/// 1: the hung body sits on a movable joint at the shoulders, and stays on it after the landing until the
/// chute is removed. 0: held fast, and let go at the landing. A client gets the server's value.
inline int& joint()
{
    static int value = 1;
    return value;
}

/// How far the head of a hung dead body drops forward, in degrees from upright (0 to 90). 0: the head
/// is held upright. The head is stiff on the trunk, also after the landing. A client gets the value.
inline int& headHang()
{
    static int value = 50;
    return value;
}

/// 1: the pin targets of the hung body's arms and hips lie inside the reach of the body's own bones. 0: the
/// fixed targets, which the arms cannot reach. A client gets the value.
inline int& reach()
{
    static int value = 1;
    return value;
}

inline void setReach(int value)
{
    reach() = value != 0 ? 1 : 0;
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setHeadHang(int degrees)
{
    headHang() = degrees < 0 ? 0 : (degrees > 90 ? 90 : degrees);
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setJoint(int value)
{
    joint() = value != 0 ? 1 : 0;
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setDeathAnimation(int value)
{
    deathAnimation() = value != 0 ? 1 : 0;
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setStiffness(int value)
{
    stiffness() = value < 0 ? 0 : (value > 200 ? 200 : value);
    openbf2_channel::serverParachuteSettingsChanged();
}

/// How hard the arms and the legs of a hung dead body are held, 0 (free) to 200. A client gets the values.
inline int& armStiffness()
{
    static int value = 100;
    return value;
}

inline int& legStiffness()
{
    static int value = 100;
    return value;
}

inline void setArmStiffness(int value)
{
    armStiffness() = value < 0 ? 0 : (value > 200 ? 200 : value);
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setLegStiffness(int value)
{
    legStiffness() = value < 0 ? 0 : (value > 200 ? 200 : value);
    openbf2_channel::serverParachuteSettingsChanged();
}

inline void setCanopyHealth(int value)
{
    canopyHealth() = value < 0 ? 0 : value;
}

inline void setDeathSpinChance(int percent)
{
    deathSpinChance() = percent < 0 ? 0 : (percent > 100 ? 100 : percent);
}

} // namespace parachute_settings
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_PARACHUTESETTINGS_H
