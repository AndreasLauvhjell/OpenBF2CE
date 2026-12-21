// [CHOSEN, not recovered] Tells the game when a projectile's sweep passes a parachute, so that the
// canopy (which has no projectile collision of its own) can be tested. The physics layer only calls
// the hook; the parachute installs it.

#ifndef PHYSICS_CANOPYPASSHOOK_H
#define PHYSICS_CANOPYPASSHOOK_H

#include "../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {

class IObject;

/// Called for a projectile near a parachute with the tick's sweep: from start to start + sweep.
typedef void (*CanopyPassHook)(IObject* chute, IObject* projectile, const Vec3& start, const Vec3& sweep);

/// Null until a parachute has been created. Defined in PointResponsePhysics.cpp.
extern CanopyPassHook g_canopyPassHook;

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_CANOPYPASSHOOK_H
