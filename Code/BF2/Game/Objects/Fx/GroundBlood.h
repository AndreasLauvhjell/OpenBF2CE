// [CHOSEN, not recovered] Blood stains on the ground and blood pools under dead bodies. This is an
// OpenBF2 extension, not recovered Battlefield 2 1.50 behaviour. Client only; see GroundBlood.cpp.

#ifndef GAME_OBJECTS_FX_GROUNDBLOOD_H
#define GAME_OBJECTS_FX_GROUNDBLOOD_H

#if !DEDICATED

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {

class IObject;

namespace ground_blood {

// A visible impact on `target` with the target material `targetMaterial`. Leaves a stain on the
// terrain near and behind the hit when the material is a soldier's body and the soldier is on foot.
void onImpact(int targetMaterial, IObject* target, const Vec3& position, const Vec3& direction);

// Called for every soldier every tick. `bodyCentre` is the ragdoll's centre, or null while the
// soldier has no ragdoll. A body that comes to rest gets one growing pool. `soldier` is only used
// as a key and is never read through.
void onSoldierUpdate(const void* soldier, const Vec3* bodyCentre);

// The body is gone: the soldier was reset or destroyed. Its pool stops growing; what is there stays
// and fades as usual. Safe to call for any soldier.
void onSoldierGone(const void* soldier);

// Grows the pools and fades old blood. Called once per game logic tick.
void update(float deltaTime);

// Removes all blood and releases the renderer objects. Called when the game logic resets.
void reset();

} // namespace ground_blood
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // GAME_OBJECTS_FX_GROUNDBLOOD_H
