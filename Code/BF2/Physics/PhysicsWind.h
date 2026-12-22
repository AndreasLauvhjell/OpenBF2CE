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

// The drag code that asks for wind. Each kind has its own factor on top of the master scale.
enum Consumer
{
    ConsumerSoldier = 0,   // SoldierPhysicsNode drag (soldiers walking, jumping, ragdoll root)
    ConsumerVehicle = 1,   // PhysicsNode::updatePositionalDragAdvanced (vehicles, crates, any mesh body with drag)
    ConsumerWing    = 2,   // PhysicsWing airflow (aircraft lift)
    ConsumerOther   = 3,   // simple drag: particles, shell cases, debris, point bodies
    ConsumerCount   = 4
};

// Master factor on the global wind that reaches physics. 0 = retail (default). Clamped to 0..10.
float scale();
void  setScale(float value);

// Factor per consumer, multiplied with the master scale. Clamped to 0..10.
// Defaults: soldier 0.3 (soldiers are pushed strongly by the retail drag law), the rest 1.
float consumerScale(Consumer consumer);
void  setConsumerScale(Consumer consumer, float value);

// Upper limit of the global wind speed in m/s before the scales apply. Default 15, clamped to 0..100.
float maxSpeed();
void  setMaxSpeed(float value);

// True when physics wind is switched on (master scale > 0). The drag clip uses this to pick its wind-aware form.
bool active();

// The global wind as physics and water waves see it: WindManager global wind times the gust factor
// (water_time), limited to maxSpeed. No scale is applied. Zero when there is no WindManager.
Vec3 globalWind();

// Wind velocity (m/s) that a drag term at `position` subtracts from the body's velocity.
// Always includes the retail getWind() result. Adds scale * consumerScale * (global wind limited to maxSpeed)
// when active, and adds nothing when `position` is under water (water, not air, drags the body there).
// Sleeping bodies never reach this code: the drag block is skipped for them, so wind does not wake them.
Vec3 sample(const Vec3& position, Consumer consumer);

// The retail wind only: exactly IPhysicsSystem::getWind(), nothing else.
Vec3 retailWind();

// Same as sample(), for a node that is asked for its own absolute position. The position (a virtual call that
// retail does not make at this place) is read only when physics wind is on; at scale 0 the only call is the
// retail getWind(), so the call sequence is the retail one. Node needs `const Vec3& getAbsolutePosition() const`.
template <class Node>
inline Vec3 sampleAt(const Node* node, Consumer consumer)
{
    if (!active())
        return retailWind();
    return sample(node->getAbsolutePosition(), consumer);
}

// Drag-step clip for the wind path. Retail caps a step at the current speed, which is right only when drag
// opposes the motion. With wind a drag step can push a resting body, and the retail clip then drops the push
// toward one side of each axis. This keeps the retail cap when drag and speed have the same sign and passes
// the step through otherwise. `speed` and `drag` have the sign convention of PhysicsNode::clipDragComponent
// (drag is the step that will be negated).
float clipDragStepForWind(float speed, float drag);

} // namespace physics_wind
} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_PHYSICSWIND_H
