// [TEMP] [CHOSEN, not recovered] Extra raw state for real soldier collision replay.
#pragma once
#include "soldier_state.h"
namespace retail_seam {
struct SoldierCollisionTuning {
    float feetLevel,extendRay,collisionAdjust,pivot;
    float crushDepth,crushSpeedSquared,vehicleSpeedSquared;
    int testCount,startBackAt,takeFallDamage,draw;
};
// Restore the returned handles after replay; the production Vars registrations own them.
SoldierCollisionTuning exchangeSoldierCollisionTuning(const SoldierCollisionTuning&);
bool& soldierTerrainIntersection(SoldierResponsePhysics&); // ELF +F8
Vec3& soldierTerrainPoint(SoldierResponsePhysics&); // ELF +EC
}
