// [TEMP] [CHOSEN, not recovered] Includes the production TU so replay uses its actual helpers.
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.cpp"
#include "projectile_update.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ProjectileInhibited, GenericProjectile, bool, m_byte181)
RETAIL_MEMBER(ProjectilePrediction, GenericProjectile, bool, m_localPredict)
RETAIL_MEMBER(ProjectileStopped, GenericProjectile, bool, m_byte20C)
RETAIL_MEMBER(ProjectileLaunch, GenericProjectile, int, m_dword1BC)
RETAIL_MEMBER(ProjectilePrevious, GenericProjectile, Vec3, m_vec210)
RETAIL_MEMBER(ProjectileTracerVelocity, GenericProjectile, Vec3, m_vec22C)
RETAIL_MEMBER(ProjectileTrail, GenericProjectile, IObject*, m_trailEffectObject)
RETAIL_MEMBER(ProjectileSeek, GenericProjectile, IProjectileSeekComp*, m_seekComp)
RETAIL_MEMBER(ProjectileFollow, GenericProjectile, IProjectileFollowComp*, m_followComp)
RETAIL_MEMBER(ProjectileCollision, GenericProjectile, IProjectileCollisionComp*, m_collisionComp)
RETAIL_MEMBER(ProjectileDetonation, GenericProjectile, IProjectileDetonationComp*, m_detonationComp)
} }
namespace retail_seam {
using namespace access;
void setProjectileUpdateState(GenericProjectile& object, const ProjectileUpdateState& state)
{
    object.*member(ProjectileInhibited{}) = state.inhibited;
    object.*member(ProjectilePrediction{}) = state.localPrediction;
    object.*member(ProjectileStopped{}) = state.stopped;
    object.*member(ProjectileLaunch{}) = state.launchTick;
    object.*member(ProjectilePrevious{}) = state.previousPosition;
    object.*member(ProjectileTracerVelocity{}) = state.tracerVelocity;
    object.*member(ProjectileTrail{}) = state.trail;
    object.*member(ProjectileSeek{}) = state.seek;
    object.*member(ProjectileFollow{}) = state.follow;
    object.*member(ProjectileCollision{}) = state.collision;
    object.*member(ProjectileDetonation{}) = state.detonation;
}
ProjectileUpdateState projectileUpdateState(const GenericProjectile& object)
{
    return {object.*member(ProjectileInhibited{}), object.*member(ProjectilePrediction{}),
        object.*member(ProjectileStopped{}), object.*member(ProjectileLaunch{}),
        object.*member(ProjectilePrevious{}), object.*member(ProjectileTracerVelocity{}),
        object.*member(ProjectileTrail{}), object.*member(ProjectileSeek{}),
        object.*member(ProjectileFollow{}), object.*member(ProjectileCollision{}),
        object.*member(ProjectileDetonation{})};
}
#if DEDICATED && !defined(_MSC_VER)
bool projectileTracerBasis(Vec3& direction, Vec3& right, Vec3& up)
{ return dice::hfe::world::projectileTracerBasis(direction,right,up); }
bool projectileAcceleration(const Vec3& speed, const Vec3& forward, float maximum, float force, Vec3& acceleration)
{ return dice::hfe::world::projectileAcceleration(speed,forward,maximum,force,acceleration); }
#endif
}
