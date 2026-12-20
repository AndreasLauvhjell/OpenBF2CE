// [TEMP] [CHOSEN, not recovered] Access only; calls retain the archive's real bodies.
#include "movement_state.h"
#include "member_access.h"
#include "../../BF2/Game/Utility/Vars.h"
#include "../../BF2/Game/Objects/ObjectLayoutAccess.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SimpleFloater, SimpleObjectTemplate, float, m_floaterMod)
RETAIL_MEMBER(ParticleFloater, ParticleTemplate, float, m_floaterMod)
RETAIL_MEMBER(AngularSpeed, PhysicsNode, Vec3, m_rotationalSpeed)
RETAIL_MEMBER(AngularAcceleration, PhysicsNode, Vec3, m_rotationalAcceleration)
RETAIL_MEMBER(AngularFriction, PhysicsNode, Vec3, m_rotationalFriction)
RETAIL_MEMBER(AngularIntegration, PhysicsNode, Vec3, m_angularIntegrationVelocity)
RETAIL_MEMBER(AngularInertia, PhysicsNode, Vec3, m_inertiaModifier)
RETAIL_MEMBER(AngularCounter, PhysicsNode, int, m_dwordF4)
RETAIL_MEMBER(PointAngularSpeed, RotationalPointPhysicsNode, Vec3, m_rotationalSpeed)
RETAIL_MEMBER(PointAngularAcceleration, RotationalPointPhysicsNode, Vec3, m_rotationalAcceleration)
RETAIL_MEMBER(PointAngularFriction, RotationalPointPhysicsNode, Vec3, m_rotationalFriction)
RETAIL_MEMBER(PointAngularIntegration, RotationalPointPhysicsNode, Vec3, m_angularIntegrationVelocity)
RETAIL_MEMBER(PointAngularCounter, RotationalPointPhysicsNode, int, m_dwordD0)
RETAIL_MEMBER(PointSpeed, PointPhysicsNode, Vec3, m_positionalSpeed)
RETAIL_MEMBER(PointAcceleration, PointPhysicsNode, Vec3, m_positionalAcceleration)
RETAIL_MEMBER(PointLocal, PointPhysicsNode, Vec3, m_localLinearSpeed)
RETAIL_MEMBER(PointIntegration, PointPhysicsNode, Vec3, m_linearIntegrationVelocity)
RETAIL_MEMBER(PointPrevious, PointPhysicsNode, Vec3, m_lastPosition)
RETAIL_MEMBER(PointAbsoluteSpeed, PointPhysicsNode, Vec3, m_absolutePositionalSpeed)
RETAIL_MEMBER(PointEnabled, StaticPhysicsNode, bool, m_enabled)
RETAIL_MEMBER(PointDrag, PointPhysicsNode, float, m_drag)
RETAIL_MEMBER(PointMass, PointPhysicsNode, float, m_mass)
RETAIL_MEMBER(PointGravity, PointPhysicsNode, float, m_gravityModifier)
RETAIL_MEMBER(PointWater, PointPhysicsNode, float, m_underWater)
RETAIL_MEMBER(SoldierFriction, SoldierPhysicsNode, Vec3, m_positionalFriction)
RETAIL_MEMBER(SoldierFrictionCounter, SoldierPhysicsNode, int, m_frictionCount)
RETAIL_MEMBER(TerrainInverse, Heightmap, Vec3, m_invScale)
RETAIL_MEMBER(TerrainData, Heightmap, void*, m_heightData)
RETAIL_MEMBER(TerrainEdit, HeightmapEditable, unsigned char*, m_editBuffer)
RETAIL_MEMBER(TerrainSize, HeightmapCluster, float, m_heightmapSize)
using Particles = std::vector<RopeParticle>;
RETAIL_MEMBER(RopeParticles, GrapplingHookRope, Particles, m_particles)
RETAIL_MEMBER(ReviveRagDoll, Soldier, dice::anim::RagDoll*, m_ragDoll)
RETAIL_MEMBER(ReviveSkeleton, Soldier, dice::anim::Skeleton*, m_collisionSkeleton)
RETAIL_MEMBER(ReviveAnimation1P, Soldier, dice::anim::IAnimationSystem*, m_animationSystem1P)
RETAIL_MEMBER(ReviveAnimation3P, Soldier, dice::anim::IAnimationSystem*, m_animationSystem3P)
RETAIL_MEMBER(ReviveKit, Soldier, Kit*, m_kit)
RETAIL_MEMBER(ReviveWeapon, Soldier, int, m_dword2D0)
RETAIL_MEMBER(ReviveHelmet, Soldier, int, m_dword2D4)
} }
namespace retail_seam {
using namespace access;
float& templateFloater(SimpleObjectTemplate& t) { return t.*member(SimpleFloater{}); }
float& templateFloater(ParticleTemplate& t) { return t.*member(ParticleFloater{}); }
const LocalBoundingBox* PhysicsBoxFixture::getBoundingBox(int lod)
{
    if (lod != 1) std::abort();
    ++queries;
    return &box;
}
void setPhysicsObjectLinks(IObject& object, ICollisionMesh* mesh, IPhysicsNode* node)
{
    object_detail::LayoutAccess::collisionMesh(&object)=mesh;
    object_detail::LayoutAccess::physicsNode(&object)=node;
}
Vec3& soldierPositionalFriction(SoldierPhysicsNode& node) { return node.*member(SoldierFriction{}); }
int& soldierFrictionCount(SoldierPhysicsNode& node) { return node.*member(SoldierFrictionCounter{}); }
SoldierTuning exchangeSoldierTuning(const SoldierTuning& state)
{
    // Vars returns the production TU's registered handles; its const pointer names are TU-local.
    float* const damping=Vars::getFloat("p-pos-damp",0.99000001f);
    float* const water=Vars::getFloat("p-pos-damp-water",0.89999998f);
    int* const print=Vars::getInt("phy-print",-1);
    const SoldierTuning previous{*damping,*water,*print};
    *damping=state.damping; *water=state.waterDamping; *print=state.print;
    return previous;
}
AngularMotion physicsAngularMotion(const PhysicsNode& n)
{
    return {n.*member(AngularSpeed{}), n.*member(AngularAcceleration{}),
        n.*member(AngularFriction{}), n.*member(AngularIntegration{}),
        n.*member(AngularInertia{}), n.*member(AngularCounter{})};
}
void setPhysicsAngularMotion(PhysicsNode& n, const AngularMotion& s)
{
    n.*member(AngularSpeed{})=s.speed; n.*member(AngularAcceleration{})=s.acceleration;
    n.*member(AngularFriction{})=s.friction; n.*member(AngularIntegration{})=s.integration;
    n.*member(AngularInertia{})=s.inertia; n.*member(AngularCounter{})=s.counter;
}
AngularMotion pointAngularMotion(const RotationalPointPhysicsNode& n)
{
    return {n.*member(PointAngularSpeed{}), n.*member(PointAngularAcceleration{}),
        n.*member(PointAngularFriction{}), n.*member(PointAngularIntegration{}),
        {0,0,0}, n.*member(PointAngularCounter{})};
}
void setPointAngularMotion(RotationalPointPhysicsNode& n, const AngularMotion& s)
{
    n.*member(PointAngularSpeed{})=s.speed; n.*member(PointAngularAcceleration{})=s.acceleration;
    n.*member(PointAngularFriction{})=s.friction; n.*member(PointAngularIntegration{})=s.integration;
    n.*member(PointAngularCounter{})=s.counter;
}
PointMotion pointMotion(const PointPhysicsNode& n)
{
    return {n.*member(PointSpeed{}), n.*member(PointAcceleration{}), n.*member(PointLocal{}),
        n.*member(PointIntegration{}), n.*member(PointPrevious{}), n.*member(PointAbsoluteSpeed{}),
        n.*member(PointEnabled{}), n.*member(PointDrag{}), n.*member(PointMass{}),
        n.*member(PointGravity{}), n.*member(PointWater{})};
}
void setPointMotion(PointPhysicsNode& n, const PointMotion& s)
{
    n.*member(PointSpeed{})=s.speed; n.*member(PointAcceleration{})=s.acceleration;
    n.*member(PointLocal{})=s.local; n.*member(PointIntegration{})=s.integration;
    n.*member(PointPrevious{})=s.previousPosition; n.*member(PointAbsoluteSpeed{})=s.absoluteSpeed;
    n.*member(PointEnabled{})=s.enabled; n.*member(PointDrag{})=s.drag;
    n.*member(PointMass{})=s.mass; n.*member(PointGravity{})=s.gravityModifier;
    n.*member(PointWater{})=s.underWater;
}
Vec3& terrainInverseScale(Heightmap& n) { return n.*member(TerrainInverse{}); }
void* terrainHeightData(Heightmap& n) { return n.*member(TerrainData{}); }
unsigned char* terrainEditBuffer(HeightmapEditable& n) { return n.*member(TerrainEdit{}); }
float& terrainTileSize(HeightmapCluster& n) { return n.*member(TerrainSize{}); }
std::vector<RopeParticle>& ropeParticles(GrapplingHookRope& n) { return n.*member(RopeParticles{}); }
void setSoldierRevival(Soldier& n, const SoldierRevival& s)
{
    n.*member(ReviveRagDoll{})=s.ragDoll; n.*member(ReviveSkeleton{})=s.skeleton;
    n.*member(ReviveAnimation1P{})=s.animation1P; n.*member(ReviveAnimation3P{})=s.animation3P;
    n.*member(ReviveKit{})=s.kit; n.*member(ReviveWeapon{})=s.droppedWeapon;
    n.*member(ReviveHelmet{})=s.droppedHelmet;
}
}
