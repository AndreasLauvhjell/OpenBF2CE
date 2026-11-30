// [CHOSEN, not recovered] What the server records about one destroyed vehicle with an enemy inside. Built
// once by serverGiveDamage; the script event OpenBF2VehicleDestroyed (statistics) and the "You destroyed"
// line (Game/Common/OpenBF2Channel.h) are both filled from it. No retail image has it.
#ifndef GAME_COMMON_VEHICLEDESTROYEDRECORD_H
#define GAME_COMMON_VEHICLEDESTROYEDRECORD_H

#include <string>

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {

struct VehicleDestroyedRecord
{
    int          attackerId;       // the player who destroyed it
    unsigned int templateId;       // object template id of the vehicle (its root object)
    std::string  templateName;     // that template's name: stable across builds, for statistics
    bool         hasShot;          // a projectile did it: shotPosition and metres are set
    Vec3         shotPosition;     // where the projectile started (muzzle, throw or launch point)
    float        metres;           // from shotPosition to the vehicle
    Vec3         vehiclePosition;  // the vehicle's position when it was destroyed
    int          enemiesInside;    // living enemies of the attacker in it, at least 1
    std::string  weaponTemplate;   // template name of the weapon used, as PlayerKilled's weapon; empty = none
    std::string  vehicleTemplate;  // template name of what the attacker used (vehicle or soldier), empty = none
};

} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_VEHICLEDESTROYEDRECORD_H
