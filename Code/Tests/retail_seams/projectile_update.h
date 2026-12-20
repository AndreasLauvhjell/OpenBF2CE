// [TEMP] [CHOSEN, not recovered] State and arithmetic access for the real projectile update.
#pragma once
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.h"
namespace retail_seam {
struct ProjectileUpdateState {
    bool inhibited, localPrediction, stopped; // ELF +0x181, +0x205, +0x20C
    int launchTick; // +0x1BC
    dice::hfe::Vec3 previousPosition, tracerVelocity; // +0x210, +0x22C
    dice::hfe::world::IObject* trail; // +0x21C, borrowed
    dice::hfe::world::IProjectileSeekComp* seek; // +0x158, borrowed
    dice::hfe::world::IProjectileFollowComp* follow; // +0x15C, borrowed
    dice::hfe::world::IProjectileCollisionComp* collision; // +0x150, borrowed
    dice::hfe::world::IProjectileDetonationComp* detonation; // +0x154, borrowed
};
// Restore borrowed collaborators before destruction. setAssociatedTracer owns its weak handle;
// use that production setter to supply a tracer, including a handle whose target later expires.
void setProjectileUpdateState(dice::hfe::world::GenericProjectile&, const ProjectileUpdateState&);
ProjectileUpdateState projectileUpdateState(const dice::hfe::world::GenericProjectile&);
#if DEDICATED && !defined(_MSC_VER)
// False leaves the output rows untouched; direction is the stored normalized/vertical direction.
bool projectileTracerBasis(dice::hfe::Vec3& direction, dice::hfe::Vec3& right, dice::hfe::Vec3& up);
// False leaves the acceleration argument untouched, as the production node is not called.
bool projectileAcceleration(const dice::hfe::Vec3& speed, const dice::hfe::Vec3& forward,
                            float maximum, float force, dice::hfe::Vec3& acceleration);
#endif
}
