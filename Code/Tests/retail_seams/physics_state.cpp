// [TEMP] [CHOSEN, not recovered] Includes the real integrator and its live tuning handles.
#include "../../BF2/Math/Mat4.h"
namespace dice { namespace hfe {
void observePhysicsRotation(Mat4&, float, const Vec3&);
} }
#define setRotateAboutLine observePhysicsRotation
#include "../../BF2/Physics/PhysicsNode.cpp"
#undef setRotateAboutLine
#include "physics_state.h"
#include "movement_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
retail_seam::RotationObserver rotationObserver = nullptr;
}
namespace dice { namespace hfe {
void observePhysicsRotation(Mat4& out, float degrees, const Vec3& axis)
{
    if (rotationObserver) rotationObserver(degrees, axis);
    setRotateAboutLine(out, degrees, axis);
}
} }
namespace retail_seam { namespace access {
RETAIL_MEMBER(MotionSpeed, PointPhysicsNode, Vec3, m_positionalSpeed)
RETAIL_MEMBER(MotionAcceleration, PointPhysicsNode, Vec3, m_positionalAcceleration)
RETAIL_MEMBER(MotionLocalLinear, PointPhysicsNode, Vec3, m_localLinearSpeed)
RETAIL_MEMBER(MotionIntegration, PointPhysicsNode, Vec3, m_linearIntegrationVelocity)
RETAIL_MEMBER(MotionFriction, PhysicsNode, Vec3, m_positionalFriction)
RETAIL_MEMBER(MotionLocalAngular, PhysicsNode, Vec3, m_localAngularSpeed)
RETAIL_MEMBER(MotionEnabled, StaticPhysicsNode, bool, m_enabled)
RETAIL_MEMBER(MotionPlatform, PhysicsNode, bool, m_isPlatformPhysics)
RETAIL_MEMBER(MotionRotationalSpeed, PhysicsNode, Vec3, m_rotationalSpeed)
RETAIL_MEMBER(MotionUnderWater, PointPhysicsNode, float, m_underWater)
RETAIL_MEMBER(FixToParent, PhysicsNode, bool, m_fixToParent)
RETAIL_MEMBER(InertiaValid, PhysicsNode, bool, m_inverseInertiaValid)
RETAIL_MEMBER(InertiaCache, PhysicsNode, Vec3, m_inverseInertia)
RETAIL_MEMBER(HistoryOldPosition, PhysicsNode, Vec3, m_oldPosition)
RETAIL_MEMBER(HistoryLinearSum, PhysicsNode, Vec3, m_vec1A0)
RETAIL_MEMBER(HistoryAngularSum, PhysicsNode, Vec3, m_vec154)
using LinearRing = Vec3[3];
using AngularRing = Vec3[5];
RETAIL_MEMBER(HistoryLinear, PhysicsNode, LinearRing, m_vec1AC)
RETAIL_MEMBER(HistoryAngular, PhysicsNode, AngularRing, m_vec160)
RETAIL_MEMBER(HistoryLinearIndex, PhysicsNode, int, m_dword1D0)
RETAIL_MEMBER(HistoryAngularIndex, PhysicsNode, int, m_dword19C)
RETAIL_MEMBER(HistoryInitialized, PhysicsNode, bool, m_byte144)
} }
namespace retail_seam {
using namespace access;
RotationObserver exchangeRotationObserver(RotationObserver observer)
{
    const auto previous = rotationObserver;
    rotationObserver = observer;
    return previous;
}
Vec3& physicsRotationalSpeed(PhysicsNode& node) { return node.*member(MotionRotationalSpeed{}); }
float& physicsUnderWater(PhysicsNode& node) { return node.*member(MotionUnderWater{}); }
void setPhysicsFixToParent(PhysicsNode& node,bool value) { node.*member(FixToParent{})=value; }
void setInverseInertiaCache(PhysicsNode& node,bool valid,const Vec3& value)
{ node.*member(InertiaValid{})=valid; node.*member(InertiaCache{})=value; }
bool inverseInertiaCacheValid(const PhysicsNode& node) { return node.*member(InertiaValid{}); }
AngularTuning exchangeAngularTuning(const AngularTuning& state)
{
    AngularTuning previous{*g_rotDamping, *g_rotDampingWater, *g_inertiaScale};
    *g_rotDamping=state.damping; *g_rotDampingWater=state.waterDamping;
    *g_inertiaScale=state.inertiaScale;
    return previous;
}
#if DEDICATED && !defined(_MSC_VER)
Vec3 physicsAngularProjection(bf2x87::Real x, bf2x87::Real y, bf2x87::Real z,
                              const Mat4& basis, int axis, bool force)
{
    if (axis < 0 || axis > 2) std::abort();
    return projectAngularAxis(x, y, z, basis.m + 4 * axis, force || axis == 2, force);
}
#endif
void setPhysicsMotion(PhysicsNode& node, const PhysicsMotion& state)
{
    node.*member(MotionSpeed{})=state.speed;
    node.*member(MotionAcceleration{})=state.acceleration;
    node.*member(MotionLocalLinear{})=state.localLinear;
    node.*member(MotionIntegration{})=state.integration;
    node.*member(MotionFriction{})=state.friction;
    node.*member(MotionLocalAngular{})=state.localAngular;
    node.*member(MotionEnabled{})=state.enabled;
    node.*member(MotionPlatform{})=state.platform;
}
PhysicsMotion physicsMotion(const PhysicsNode& node)
{
    return {node.*member(MotionSpeed{}),node.*member(MotionAcceleration{}),
        node.*member(MotionLocalLinear{}),node.*member(MotionIntegration{}),
        node.*member(MotionFriction{}),node.*member(MotionLocalAngular{}),
        node.*member(MotionEnabled{}),node.*member(MotionPlatform{})};
}
void setPhysicsHistory(PhysicsNode& node, const PhysicsHistory& state)
{
    node.*member(HistoryOldPosition{})=state.oldPosition;
    node.*member(HistoryLinearSum{})=state.linearSum;
    node.*member(HistoryAngularSum{})=state.angularSum;
    for (int i=0; i!=3; ++i) (node.*member(HistoryLinear{}))[i]=state.linear[i];
    for (int i=0; i!=5; ++i) (node.*member(HistoryAngular{}))[i]=state.angular[i];
    node.*member(HistoryLinearIndex{})=state.linearIndex;
    node.*member(HistoryAngularIndex{})=state.angularIndex;
    node.*member(HistoryInitialized{})=state.initialized;
}
PhysicsHistory physicsHistory(const PhysicsNode& node)
{
    PhysicsHistory state{};
    state.oldPosition=node.*member(HistoryOldPosition{});
    state.linearSum=node.*member(HistoryLinearSum{});
    state.angularSum=node.*member(HistoryAngularSum{});
    for (int i=0; i!=3; ++i) state.linear[i]=(node.*member(HistoryLinear{}))[i];
    for (int i=0; i!=5; ++i) state.angular[i]=(node.*member(HistoryAngular{}))[i];
    state.linearIndex=node.*member(HistoryLinearIndex{});
    state.angularIndex=node.*member(HistoryAngularIndex{});
    state.initialized=node.*member(HistoryInitialized{});
    return state;
}
PhysicsTuning exchangePhysicsTuning(const PhysicsTuning& state)
{
    PhysicsTuning previous{*g_posDamping,*g_sleepSpeed,*g_sleepRotSpeed,
                           *g_localLinearYDamp,*g_inAirGravityMod};
    *g_posDamping=state.damping; *g_sleepSpeed=state.linearSleep;
    *g_sleepRotSpeed=state.angularSleep; *g_localLinearYDamp=state.localYDamping;
    *g_inAirGravityMod=state.airborneGravity;
    return previous;
}
}
