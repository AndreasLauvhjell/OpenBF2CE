// [CHOSEN, not recovered] openbf2.sv.vehicleAbility.tickScale <0|1> (default 1).
//
// Player::updateAbility (the in-vehicle medic heal, engineer repair and support ammo) runs once per server tick
// and applies the kit's abilityInVehicleStrength each time. 1: the strength is scaled to the tick rate, so the
// amount per second is the same as at 30 Hz. 0: the full strength on every tick (4x as fast at 120 Hz), kept
// for comparison. No difference at 30 Hz.
// Server only. Normally left at 1.

#ifndef CORE_VEHICLEABILITYSETTINGS_H
#define CORE_VEHICLEABILITYSETTINGS_H

#include "SimulationTickRate.h"

namespace dice {
namespace hfe {
namespace vehicle_ability_settings {

inline bool& tickScaleFlag()
{
    static bool on = true;
    return on;
}

inline bool tickScale()           { return tickScaleFlag(); }
inline void setTickScale(bool on) { tickScaleFlag() = on; }

/// The factor on the kit's strength for one server tick.
inline float strengthFactor()
{
    return tickScale() ? tickrate::retailTickScale() : 1.0f;
}

} // namespace vehicle_ability_settings
} // namespace hfe
} // namespace dice

#endif // CORE_VEHICLEABILITYSETTINGS_H
