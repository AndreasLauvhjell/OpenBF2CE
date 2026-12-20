// [TEMP] [CHOSEN, not recovered] Raw motion/history setup for replay, without setter snaps.
#pragma once
#include "../../BF2/Physics/PhysicsNode.h"
namespace retail_seam {
// Observes the float arguments, then forwards to the real Math body. Restore after replay.
using RotationObserver = void (*)(float, const dice::hfe::Vec3&);
RotationObserver exchangeRotationObserver(RotationObserver);
struct PhysicsMotion {
    dice::hfe::Vec3 speed, acceleration, localLinear, integration; // ELF +0x20,+0x2C,+0x38,+0x44
    dice::hfe::Vec3 friction, localAngular; // +0xC4,+0xAC
    bool enabled, platform; // +0x0C,+0x215
};
struct PhysicsHistory {
    dice::hfe::Vec3 oldPosition, linearSum, angularSum; // +0x148,+0x1A0,+0x154
    dice::hfe::Vec3 linear[3], angular[5]; // +0x1AC,+0x160
    int linearIndex, angularIndex; // +0x1D0,+0x19C
    bool initialized; // +0x144
};
struct PhysicsTuning {
    float damping, linearSleep, angularSleep, localYDamping, airborneGravity;
};
void setPhysicsMotion(dice::hfe::world::PhysicsNode&, const PhysicsMotion&);
PhysicsMotion physicsMotion(const dice::hfe::world::PhysicsNode&);
// Raw ELF +0x94 and +0x5C; bypass speed clamps and underwater setters during replay.
dice::hfe::Vec3& physicsRotationalSpeed(dice::hfe::world::PhysicsNode&);
float& physicsUnderWater(dice::hfe::world::PhysicsNode&);
// Raw +0x11C and +0x216/+0x218, for fixed-parent and cache replay.
void setPhysicsFixToParent(dice::hfe::world::PhysicsNode&,bool);
void setInverseInertiaCache(dice::hfe::world::PhysicsNode&,bool,const dice::hfe::Vec3&);
bool inverseInertiaCacheValid(const dice::hfe::world::PhysicsNode&);
void setPhysicsHistory(dice::hfe::world::PhysicsNode&, const PhysicsHistory&);
PhysicsHistory physicsHistory(const dice::hfe::world::PhysicsNode&);
// Restore the returned values after each replay; these are live production tuning values.
PhysicsTuning exchangePhysicsTuning(const PhysicsTuning&);
}
