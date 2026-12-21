// [CHOSEN, not recovered] OpenBF2 physics wind: the wind sample the drag code subtracts from a body's velocity.
//
// Retail never moves a body with wind: IPhysicsSystem::getWind returns a vector that nothing writes, so every
// drag term sees zero wind (BasicPhysicsSystem.h). This file adds one named sampling function. The drag callers
// ask it for the wind at the body's position instead of calling getWind directly. With the scale at 0 (default)
// it returns exactly what getWind returns, so retail behaviour is unchanged.
//
// Source of the wind: world::WindManager's GLOBAL wind (console WindManager.globalWindSpeed / .globalWindDirection),
// times the scale. Local wind affectors (explosions, rotor wash) are NOT included: their templates exist on the
// client only, so including them would make server and client physics disagree.
//
// Network note: wind values are not replicated. Server and clients must run the same WindManager values and the
// same scale, otherwise client-side prediction and server physics drift apart.

#ifndef PHYSICS_PHYSICSWIND_H
#define PHYSICS_PHYSICSWIND_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {
namespace physics_wind {

// Factor on the global wind that reaches physics. 0 = retail (default). Clamped to 0..10.
float scale();
void  setScale(float value);

// Wind velocity (m/s) that a drag term at `position` subtracts from the body's velocity.
// Always includes the retail getWind() result. Adds scale * global wind when scale > 0, and adds
// nothing when `position` is under water (water, not air, drags the body there).
Vec3 sample(const Vec3& position);

} // namespace physics_wind
} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_PHYSICSWIND_H
