// [CHOSEN, not recovered] What the server records about one kill, for the script event OpenBF2PlayerKilled
// (statistics). Built by serverGiveDamage where it raises retail's PlayerKilled for the same kill. No retail
// image has it.
#ifndef GAME_COMMON_KILLRECORD_H
#define GAME_COMMON_KILLRECORD_H

#include <string>

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {

struct KillRecord
{
    int         attackerId;        // -1 without an attacker
    int         victimId;
    std::string weaponTemplate;    // template name of PlayerKilled's weapon, empty = none
    std::string vehicleTemplate;   // template name of what the attacker used (vehicle or soldier), empty = none
    bool        headshot;          // the killing hit was on the head material (Common/HeadMaterial.h)
    bool        hasShot;           // a projectile did it and the attacker is another player
    Vec3        shotPosition;      // where the projectile started (muzzle, throw or launch point)
    float       metres;            // from shotPosition to the victim's root object
    Vec3        victimPosition;    // the victim's root object (soldier or vehicle) at the kill
    bool        wallbang;          // [CHOSEN, not recovered] the bullet went through a wall first (GameLogicDamage.h)
    bool        ricochet;          // [CHOSEN, not recovered] the bullet ricocheted first
    bool        vehicleExplosion;  // [CHOSEN, not recovered] the blast of a destroyed vehicle did it
    std::string explodingVehicleTemplate;   // [CHOSEN, not recovered] that vehicle's template name, empty = none
};

} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_KILLRECORD_H
