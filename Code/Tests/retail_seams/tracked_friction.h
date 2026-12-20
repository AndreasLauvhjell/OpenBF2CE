// [TEMP] [CHOSEN, not recovered] Arithmetic replay of the dedicated tracked-turn arm.
#pragma once
#include "../../BF2/Math/Vec3.h"
#include <array>
namespace retail_seam {
struct TrackedFrictionInput {
    // ELF Engine +0x210/+0x214, template +0x604, before getRotationalSpeed.
    float sum;
    int count;
    float speedLimit;
    float rotationalSpeedY; // IPhysicsNode +0x64 result +0x04
    // ELF reloads Engine +0x210/+0x214 after that query.
    float reloadedSum;
    int reloadedCount;
    float turnAcceleration; // reloaded template +0x600
    float rotationX; // Engine +0x140
    float maxRotationX; // template +0x188; ratio spills to local -0x160
    float nextInput; // local -0x1b8, the tracked-turn gate already passed
    dice::hfe::Vec3 acceleration; // IPhysicsNode +0xB0 result
};
// Returns whether +0x7C receives the output vector; leaves output untouched on refusal.
bool trackedFriction(const TrackedFrictionInput&, dice::hfe::Vec3& output);
struct TrackedFrictionResult {
    float ratio, threshold, turn; // ELF -0x160; threshold and later turn reuse -0x198
    bool applied;
    dice::hfe::Vec3 acceleration;
    std::array<unsigned int,3> nodeCalls;
    unsigned int callCount;
};
TrackedFrictionResult trackedFrictionState(const TrackedFrictionInput&);
}
