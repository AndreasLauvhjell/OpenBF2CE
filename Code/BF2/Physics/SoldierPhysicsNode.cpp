// Path:     [INFERRED] Physics/SoldierPhysicsNode.cpp - see the header.

#include "SoldierPhysicsNode.h"
#include "PhysicsWind.h"                                  // physics_wind::sample
#include "../Platform/X87Compat.h"
#include "DragArithmetic.h"
#include "SoldierArithmetic.h"

#include <math.h>

#include "BasicPhysicsSystem.h"
#include "../Core/Ids.h"
#include "../Game/Utility/Vars.h"          // the three tuning vars updatePositionalPhysics reads
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/ObjectLayoutAccess.h"
#include "../Game/Objects/Game/Soldier.h"   // updateLatencyState samples getPose() (+0x278)
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants
#include "../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {
// [CHOSEN, not recovered] The retail rings hold 16 one-tick samples (0.5 s at 30 Hz). They keep the
// same time span at any tick rate: 16 x rate / 30 samples, allocated for the highest rate.
namespace {
const int kLatencyRingCapacity = 16 * tickrate::kMaxTicksPerSecond / tickrate::kRetailTicksPerSecond;
inline int latencyRingSize() { return tickrate::scaledRetailTicks(16); }
}

// .bss pointers filled by this TU's static initialiser, names and defaults read off the
// registration sites (0x83768D7..0x8376929). `phy-print` defaults to -1, which is what keeps
// updatePositionalPhysics's printDebug arm shut - and printDebug is an empty 13-byte body anyway.
float* const g_posDampVar      = Vars::getFloat("p-pos-damp", 0.99000001f);        // ds:0x8ABAC50
float* const g_posDampWaterVar = Vars::getFloat("p-pos-damp-water", 0.89999998f);  // ds:0x8ABAC54
int*   const g_phyPrintVar     = Vars::getInt("phy-print", -1);                    // ds:0x8ABAC58

typedef object_detail::LayoutAccess L;

static const float EPS = 0.000001f;

static inline void snapSmall(Vec3& v)
{
    if (fabsf(v.x) < EPS) v.x = 0.0f;
    if (fabsf(v.y) < EPS) v.y = 0.0f;
    if (fabsf(v.z) < EPS) v.z = 0.0f;
}

static inline void zero(Vec3& v) { v.x = v.y = v.z = 0.0f; }

// Advanced soldier drag carries three inlined copies of this projection in both retail ports.
// The axes are not assumed to be unit length: the projection divides by the squared axis length.
static inline Vec3 projectOntoDragAxis(const Vec3& value, const Vec3& axis)
{
    const float axisLengthSquared = axis.x * axis.x + axis.y * axis.y + axis.z * axis.z;
    if (fabsf(axisLengthSquared) > 0.00000011920929f)
    {
        const float scale = (value.x * axis.x + value.y * axis.y + value.z * axis.z)
                          / axisLengthSquared;
        Vec3 projected = { axis.x * scale, axis.y * scale, axis.z * scale };
        return projected;
    }
    return Vec3::getZero();
}

// Preserve the ordered branches from the x87 code, including their NaN behavior. Soldier drag
// passes an already-negative force into this helper and adds the result without negating it.
static inline float clipSoldierDragComponent(float speed, float drag)
{
    if (speed >= 0.0f)
    {
        if (speed > drag)
            return drag;
    }
    else if (speed <= drag)
    {
        return drag;
    }
    return speed;
}

// [CHOSEN] With physics wind on, the step is not clipped. This routine's step already carries the drag sign
// (negative = against the relative velocity), and the retail clip then caps a step that pushes a resting soldier
// toward positive axes at the current speed, i.e. at zero. With wind off the retail clip stays.
static inline float clipSoldierDrag(float speed, float drag)
{
    return physics_wind::active() ? drag : clipSoldierDragComponent(speed, drag);
}

static inline IPhysicsSystem* physicsSystem()
{
    return static_cast<IPhysicsSystem*>(basicPhysicsSystem);
}

// PointPhysicsNode ctor, then the fields; otherCollisionLod = 2.
SoldierPhysicsNode::SoldierPhysicsNode()
{
    m_refCount = 1;
    zero(m_rotationalSpeed);
    m_positionalFriction = m_positionalAcceleration;     // the base just zeroed it - (0,0,0)
    m_frictionCount = 0;
    zero(m_collidingMeshTangentSpeed);
    m_tangentSpeedTtl = 0;
    m_prevTransformation = Mat4::getIdentity();
    m_prevTransformationIsObjects = true;
    m_latency = 0;
    m_latencyIndex = 0;
    m_otherCollisionLod = 2;                         // +0x8C
}


SoldierPhysicsNode::~SoldierPhysicsNode()
{
    if (m_latency)
        delete[] m_latency;
}

void SoldierPhysicsNode::addRef()  { ++m_refCount; }
int  SoldierPhysicsNode::getRef()  { return m_refCount; }
int  SoldierPhysicsNode::release()
{
    const int r = --m_refCount;
    if (r == 0) delete this;
    return r;
}

void* SoldierPhysicsNode::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)         return const_cast<SoldierPhysicsNode*>(this);
    if (iid == IID_IPhysicsNode)  return const_cast<SoldierPhysicsNode*>(this);
    return 0;
}

IPhysicsNode* SoldierPhysicsNode::getParent() const
{
    IObject* p = L::parent(m_object);
    return p ? static_cast<IPhysicsNode*>(L::physicsNode(p)) : 0;
}

void SoldierPhysicsNode::setAbsoluteTransformation(const Mat4& m) { m_object->setAbsoluteTransformation(m); }
void SoldierPhysicsNode::setAbsolutePosition(const Vec3& p)       { m_object->setAbsolutePosition(p); }

const Mat4& SoldierPhysicsNode::getPrevTransformation() const
{
    if (m_prevTransformationIsObjects)
        return m_object->getAbsoluteTransformation();
    return m_prevTransformation;
}

// BF2.exe 0x006EA310; dedicated PE 0x0069F740; ELF 0x08376CB0.
void SoldierPhysicsNode::setPrevTransformation(const Mat4& m)
{
    m_prevTransformationIsObjects = false;
    m_prevTransformation = m;
}

const Vec3& SoldierPhysicsNode::getPositionalSpeed() const
{
    if (L::parent(m_object))
        return Vec3::getZero();
    return m_positionalSpeed;
}

const Vec3& SoldierPhysicsNode::getRotationalSpeed() const
{
    if (L::parent(m_object))
        return Vec3::getZero();
    return m_rotationalSpeed;
}

// / 0x8376A60, 143 B: Y only, then the snap on all three.
void SoldierPhysicsNode::setRotationalSpeed(const Vec3& v)
{
    m_rotationalSpeed.y = v.y;
    snapSmall(m_rotationalSpeed);
}

void SoldierPhysicsNode::addRotationalSpeed(const Vec3& v)
{
    m_rotationalSpeed.y = v.y + m_rotationalSpeed.y;
    snapSmall(m_rotationalSpeed);
}

void SoldierPhysicsNode::setPositionalFriction(const Vec3& v)
{
    m_positionalFriction = v;
    snapSmall(m_positionalFriction);
}

// the running mean.
void SoldierPhysicsNode::addFrictionAtAbsolutePosition(const Vec3&, const Vec3& f)
{
    if (!m_enabled)
        return;
#if DEDICATED && !defined(_MSC_VER)
    m_positionalFriction=soldier_arithmetic::frictionMean(m_positionalFriction,f,m_frictionCount);
    const unsigned int next=static_cast<unsigned int>(m_frictionCount)+1u;
    std::memcpy(&m_frictionCount,&next,sizeof(next));
#else
    const float n = static_cast<float>(m_frictionCount);
    const float sz = m_positionalFriction.z * n + f.z;
    const float sx = m_positionalFriction.x * n + f.x;
    const float sy = m_positionalFriction.y * n + f.y;
    const float inv = 1.0f / static_cast<float>(m_frictionCount + 1);
    m_positionalFriction.x = sx * inv;
    m_positionalFriction.y = sy * inv;
    m_positionalFriction.z = sz * inv;
    ++m_frictionCount;
#endif
}

// / : this class's simple positional drag. Like the
// RotationalPointPhysicsNode twin, it writes straight into the accumulator: there is no virtual
// acceleration call and no epsilon snap. Both retail ports preserve the component-wise arithmetic.
void SoldierPhysicsNode::updatePositionalDragSimple(float radius, float dragMod)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08375AA0..0x08375BCA. The scaled velocity spills across getWind.
    using namespace bf2x87;
    if (!m_enabled) return;
    const Vec3 scaled{store(mul(wide(m_positionalSpeed.x),wide(dragMod))),
        store(mul(wide(m_positionalSpeed.y),wide(dragMod))),
        store(mul(wide(dragMod),wide(m_positionalSpeed.z)))};
    const Vec3 wind=physics_wind::sampleAt(this, physics_wind::ConsumerSoldier);   // [CHOSEN] openbf2.physics.windScale; retail getWind() at scale 0
    const Real inv=div(wide(1),wide(m_mass));
    const auto drag=[&](float v,float w) {
        return mul(mul(mul(mul(mul(sub(wide(v),wide(w)),wide(3.1415927f)),wide(radius)),
            wide(radius)),wide(m_drag)),inv);
    };
    m_positionalAcceleration.x=store(sub(wide(m_positionalAcceleration.x),drag(scaled.x,wind.x)));
    m_positionalAcceleration.y=store(sub(wide(m_positionalAcceleration.y),drag(scaled.y,wind.y)));
    m_positionalAcceleration.z=store(sub(wide(m_positionalAcceleration.z),drag(scaled.z,wind.z)));
#else
    if (!m_enabled)
        return;
    const Vec3 wind = physics_wind::sampleAt(this, physics_wind::ConsumerSoldier);   // [CHOSEN] openbf2.physics.windScale; retail getWind() at scale 0
    const float rx = m_positionalSpeed.x * dragMod - wind.x;
    const float ry = m_positionalSpeed.y * dragMod - wind.y;
    const float rz = dragMod * m_positionalSpeed.z - wind.z;
    const float ax = rx * 3.1415927f * radius * radius * m_drag;
    const float ay = ry * 3.1415927f * radius * radius * m_drag;
    const float az = radius * (3.1415927f * rz * radius) * m_drag;
    const float invMass = 1.0f / m_mass;
    m_positionalAcceleration.x = m_positionalAcceleration.x - ax * invMass;
    m_positionalAcceleration.y = m_positionalAcceleration.y - ay * invMass;
    m_positionalAcceleration.z = m_positionalAcceleration.z - az * invMass;
#endif
}

// updatePositionalDragAdvanced - / This is the
// soldier-specific twin of PhysicsNode's rigid-body drag routine, not a call through to it. It
// projects wind-relative velocity onto the object's three (possibly scaled) axes, weights those
// projections by the fixed soldier cross sections supplied by updatePhysics, and adds the result
// directly to the point node's positional acceleration. There is no platform guard, collision-box
// force point, or torque arm on this path. Both retail ports agree on the ordering below.

// The negative sign is deliberately folded into dragScale before clipping. Consequently this
// routine's clipping is observably different from PhysicsNode's positive-scale-then-negate path.
// BF2.exe 0x006EA6D0
void SoldierPhysicsNode::updatePositionalDragAdvanced(float areaZ, float areaY, float areaX,
                                                       float velocityFactor)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08375BD0..0x083760DA. All three axis-length tests use live denominators.
    using namespace drag_arithmetic;
    if (!m_enabled) return;
    const Mat4& transformation=getAbsoluteTransformation();
    const Vec3 scaled{store(mul(wide(m_positionalSpeed.x),wide(velocityFactor))),
        store(mul(wide(m_positionalSpeed.y),wide(velocityFactor))),
        store(mul(wide(velocityFactor),wide(m_positionalSpeed.z)))};
    const Vec3 wind=physics_wind::sampleAt(this, physics_wind::ConsumerSoldier);   // [CHOSEN] openbf2.physics.windScale; retail getWind() at scale 0
    const Vector live{sub(wide(scaled.x),wide(wind.x)),sub(wide(scaled.y),wide(wind.y)),
        sub(wide(scaled.z),wide(wind.z))};
    const Vec3 relative{store(live.x),store(live.y),store(live.z)};
    const float scale=store(div(mul(root(squared(live)),wide(-m_drag)),wide(m_mass)));
    Vec3 sum{0,0,0};
    accumulate(sum,project(relative,transformation.m,false),mul(wide(scale),wide(areaX)));
    accumulate(sum,project(relative,transformation.m+4,false),mul(wide(scale),wide(areaY)));
    const Vector step=lastStep(sum,project(relative,transformation.m+8,false),mul(wide(scale),wide(areaZ)));
    m_positionalAcceleration.x=store(add(mul(wide(clipped(m_positionalSpeed.x,step.x)),wide(tickrate::ticksPerSecondF())),
        wide(m_positionalAcceleration.x)));
    m_positionalAcceleration.y=store(add(mul(wide(clipped(m_positionalSpeed.y,step.y)),wide(tickrate::ticksPerSecondF())),
        wide(m_positionalAcceleration.y)));
    m_positionalAcceleration.z=store(add(mul(wide(clipped(m_positionalSpeed.z,step.z)),wide(tickrate::ticksPerSecondF())),
        wide(m_positionalAcceleration.z)));
    snapSmall(m_positionalAcceleration);
#else
    if (!m_enabled)
        return;

    const Mat4& transformation = getAbsoluteTransformation();
    const Vec3 wind = physics_wind::sampleAt(this, physics_wind::ConsumerSoldier);   // [CHOSEN] openbf2.physics.windScale; retail getWind() at scale 0
    const Vec3 relativeVelocity = {
        m_positionalSpeed.x * velocityFactor - wind.x,
        m_positionalSpeed.y * velocityFactor - wind.y,
        m_positionalSpeed.z * velocityFactor - wind.z
    };
    const float dragScale = sqrtf(relativeVelocity.x * relativeVelocity.x
                                + relativeVelocity.y * relativeVelocity.y
                                + relativeVelocity.z * relativeVelocity.z)
                          * -m_drag / m_mass;

    const Vec3 axisX = { transformation.m[0], transformation.m[1], transformation.m[2] };
    const Vec3 axisY = { transformation.m[4], transformation.m[5], transformation.m[6] };
    const Vec3 axisZ = { transformation.m[8], transformation.m[9], transformation.m[10] };
    const Vec3 projectedX = projectOntoDragAxis(relativeVelocity, axisX);
    const Vec3 projectedY = projectOntoDragAxis(relativeVelocity, axisY);
    const Vec3 projectedZ = projectOntoDragAxis(relativeVelocity, axisZ);

    Vec3 drag = {
        projectedX.x * (dragScale * areaX)
            + projectedY.x * (dragScale * areaY)
            + projectedZ.x * (dragScale * areaZ),
        projectedX.y * (dragScale * areaX)
            + projectedY.y * (dragScale * areaY)
            + projectedZ.y * (dragScale * areaZ),
        projectedX.z * (dragScale * areaX)
            + projectedY.z * (dragScale * areaY)
            + projectedZ.z * (dragScale * areaZ)
    };
    drag.x *= tickrate::tickSeconds();
    drag.y *= tickrate::tickSeconds();
    drag.z *= tickrate::tickSeconds();
    drag.x = clipSoldierDrag(m_positionalSpeed.x, drag.x) * tickrate::ticksPerSecondF();
    drag.y = clipSoldierDrag(m_positionalSpeed.y, drag.y) * tickrate::ticksPerSecondF();
    drag.z = clipSoldierDrag(m_positionalSpeed.z, drag.z) * tickrate::ticksPerSecondF();

#if !DEDICATED
    addPositionalAcceleration(drag);
#else
    m_positionalAcceleration.x += drag.x;
    m_positionalAcceleration.y += drag.y;
    m_positionalAcceleration.z += drag.z;
    snapSmall(m_positionalAcceleration);
#endif
#endif
}

#if !DEDICATED
// BF2.exe 0x006EA330; name [INFERRED]. The x component loads self first;
// y and z load the argument first. All three sums are stored before snapping.
void SoldierPhysicsNode::addPositionalAcceleration(const Vec3& value)
{
    m_positionalAcceleration.x = bf2x87::store(bf2x87::add(
        bf2x87::wideQuiet(m_positionalAcceleration.x), bf2x87::wideQuiet(value.x)));
    m_positionalAcceleration.y = bf2x87::store(bf2x87::add(
        bf2x87::wideQuiet(value.y), bf2x87::wideQuiet(m_positionalAcceleration.y)));
    m_positionalAcceleration.z = bf2x87::store(bf2x87::add(
        bf2x87::wideQuiet(value.z), bf2x87::wideQuiet(m_positionalAcceleration.z)));
    if (bf2x87::less(bf2x87::abs(bf2x87::wideQuiet(m_positionalAcceleration.x)), bf2x87::wide(EPS)))
        m_positionalAcceleration.x = 0.0f;
    if (bf2x87::less(bf2x87::abs(bf2x87::wideQuiet(m_positionalAcceleration.y)), bf2x87::wide(EPS)))
        m_positionalAcceleration.y = 0.0f;
    if (bf2x87::less(bf2x87::abs(bf2x87::wideQuiet(m_positionalAcceleration.z)), bf2x87::wide(EPS)))
        m_positionalAcceleration.z = 0.0f;
}
#endif

const Vec3& SoldierPhysicsNode::getTangentSpeed(const Vec3&)
{
    return getRootNode()->getPositionalSpeed();
}

const Vec3& SoldierPhysicsNode::getPositionalFriction() const { return m_positionalFriction; }

// Integrates soldier motion for dt; this nonvirtual method hides PointPhysicsNode's version.
// Clamps acceleration above 1000 but discards friction above 250. Submersion above 0.05 uses at
// least a half-water damping blend. Moves by mean pre/post velocity and clears all three accumulators.
// BF2.exe 0x006EABD0
void SoldierPhysicsNode::updatePositionalPhysics(float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083760F0..0x0837640D. Damping and half sums remain live until their field stores.
    using namespace drag_arithmetic;
    if (!m_enabled) return;
    const Real sq=squared({wide(m_positionalAcceleration.x),wide(m_positionalAcceleration.y),
        wide(m_positionalAcceleration.z)});
    if (greater(sq,wide(1000000))) {
        const Real k=div(wide(1000),root(sq));
        m_positionalAcceleration.y=store(mul(wide(m_positionalAcceleration.y),k));
        m_positionalAcceleration.x=store(mul(wide(m_positionalAcceleration.x),k));
        m_positionalAcceleration.z=store(mul(wide(m_positionalAcceleration.z),k));
    }
    if (greater(squared({wide(m_positionalFriction.x),wide(m_positionalFriction.y),wide(m_positionalFriction.z)}),
        wide(62500))) zero(m_positionalFriction);
    if (*g_phyPrintVar!=-1) printDebug();
    addPositionalSpeed(m_localLinearSpeed);
    const Vec3 before=m_positionalSpeed;
    const Vec3 step{store(mul(add(wide(m_positionalFriction.x),wide(m_positionalAcceleration.x)),wide(dt))),
        store(mul(add(wide(m_positionalFriction.y),wide(m_positionalAcceleration.y)),wide(dt))),
        store(mul(add(wide(m_positionalFriction.z),wide(m_positionalAcceleration.z)),wide(dt)))};
    addPositionalSpeed(step);
    Real water=wide(m_underWater);
    if (!greater(wide(1),water)) water=wide(1);
    if (greater(water,wide(0.050000001f)) && greater(wide(0.5f),water)) water=wide(0.5f);
    const Real damping=add(mul(sub(wide(1),water),wide(*g_posDampVar)),mul(water,wide(*g_posDampWaterVar)));
    const Vector speed{mul(wide(m_positionalSpeed.x),damping),mul(wide(m_positionalSpeed.y),damping),
        mul(damping,wide(m_positionalSpeed.z))};
    m_positionalSpeed={store(speed.x),store(speed.y),store(speed.z)};
    m_linearIntegrationVelocity={store(mul(add(wide(before.x),speed.x),wide(0.5f))),
        store(mul(add(speed.y,wide(before.y)),wide(0.5f))),
        store(mul(add(speed.z,wide(before.z)),wide(0.5f)))};
    const Vec3& here=getAbsolutePosition();
    const Vec3 there{store(add(wide(here.x),mul(wide(dt),wide(m_linearIntegrationVelocity.x)))),
        store(add(wide(here.y),mul(wide(dt),wide(m_linearIntegrationVelocity.y)))),
        store(add(wide(here.z),mul(wide(dt),wide(m_linearIntegrationVelocity.z))))};
    setAbsolutePosition(there);
    zero(m_positionalAcceleration); zero(m_positionalFriction); zero(m_localLinearSpeed);
#else
    if (!m_enabled)
        return;

    const float accelerationSq = m_positionalAcceleration.x * m_positionalAcceleration.x
                               + m_positionalAcceleration.y * m_positionalAcceleration.y
                               + m_positionalAcceleration.z * m_positionalAcceleration.z;
    if (accelerationSq > 1000000.0f)                             // length > 1000
    {
        const float scale = 1000.0f / sqrtf(accelerationSq);
        m_positionalAcceleration.x *= scale;
        m_positionalAcceleration.y *= scale;
        m_positionalAcceleration.z *= scale;
    }

    if (m_positionalFriction.x * m_positionalFriction.x
        + m_positionalFriction.y * m_positionalFriction.y
        + m_positionalFriction.z * m_positionalFriction.z > 62500.0f)   // length > 250
    {
        m_positionalFriction.x = 0.0f;                            // discarded, not clamped
        m_positionalFriction.y = 0.0f;
        m_positionalFriction.z = 0.0f;
    }

    if (*g_phyPrintVar != -1)
        printDebug();

    addPositionalSpeed(m_localLinearSpeed);                       // the impulses folded in first

    const Vec3 speedBefore = m_positionalSpeed;

    Vec3 step;
    step.x = (m_positionalAcceleration.x + m_positionalFriction.x) * dt;
    step.y = (m_positionalAcceleration.y + m_positionalFriction.y) * dt;
    step.z = (m_positionalAcceleration.z + m_positionalFriction.z) * dt;
    addPositionalSpeed(step);

    float underWater = m_underWater;
    if (underWater >= 1.0f)
        underWater = 1.0f;
    if (underWater > 0.050000001f && underWater < 0.5f)
        underWater = 0.5f;                                        // the snap - see above
    // [CHOSEN, not recovered] the blend is tuned per 30 Hz tick; tickrate::perTickFactor keeps it per second.
    const float damping = tickrate::perTickFactor((1.0f - underWater) * *g_posDampVar + underWater * *g_posDampWaterVar);
    m_positionalSpeed.x *= damping;
    m_positionalSpeed.y *= damping;
    m_positionalSpeed.z *= damping;

    m_linearIntegrationVelocity.x = (m_positionalSpeed.x + speedBefore.x) * 0.5f;
    m_linearIntegrationVelocity.y = (m_positionalSpeed.y + speedBefore.y) * 0.5f;
    m_linearIntegrationVelocity.z = (m_positionalSpeed.z + speedBefore.z) * 0.5f;

    const Vec3& here = getAbsolutePosition();                     // -> the object, slot 27
    Vec3 there;
    there.x = here.x + dt * m_linearIntegrationVelocity.x;
    there.y = here.y + dt * m_linearIntegrationVelocity.y;
    there.z = here.z + dt * m_linearIntegrationVelocity.z;
    setAbsolutePosition(there);                                   // -> the object, slot 28

    m_positionalAcceleration.x = 0.0f;
    m_positionalAcceleration.y = 0.0f;
    m_positionalAcceleration.z = 0.0f;
    m_positionalFriction.x = 0.0f;
    m_positionalFriction.y = 0.0f;
    m_positionalFriction.z = 0.0f;
    m_localLinearSpeed.x = 0.0f;
    m_localLinearSpeed.y = 0.0f;
    m_localLinearSpeed.z = 0.0f;
#endif
}

// see the header. The dropped getRootNode() and the second getDragMod are the
// ELF's dead calls; the first is kept (a virtual call), the second - a pure function whose result
// is discarded - is not.
void SoldierPhysicsNode::updatePhysics(float dt)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08376410..0x083764CC. Keep even the discarded second drag-modifier call.
    using namespace bf2x87;
    if (!m_enabled) return;
    getRootNode();
    if (greater(wide(m_drag),wide(0))) {
        const float u=greater(wide(1),wide(m_underWater)) ? m_underWater : 1.0f;
        const float dragMod=getDragMod(u);
        updatePositionalDragAdvanced(0.25f,0.25f,0.89999998f,dragMod);
        const float next=greater(wide(1),wide(m_underWater)) ? m_underWater : 1.0f;
        (void)getDragMod(next);
    }
    updatePositionalPhysics(dt);
    const float g=physicsSystem()->getGravity();
    m_frictionCount=0;
    m_positionalAcceleration.y=store(add(mul(wide(g),wide(m_gravityModifier)),wide(m_positionalAcceleration.y)));
#else
    if (!m_enabled)
        return;
    getRootNode();
    if (m_drag > 0.0f)
    {
        float u = 1.0f;
        if (m_underWater < 1.0f)
            u = m_underWater;
        const float dragMod = getDragMod(u);
        updatePositionalDragAdvanced(0.25f, 0.25f, 0.89999998f, dragMod);
    }
    updatePositionalPhysics(dt);
    const float g = physicsSystem()->getGravity();
    m_frictionCount = 0;
    m_positionalAcceleration.y = g * m_gravityModifier + m_positionalAcceleration.y;
#endif
}

void SoldierPhysicsNode::setHasSeparatePhysicsUpdate(bool v) { m_hasSeparatePhysicsUpdate = v; }

// see the header.
void SoldierPhysicsNode::reset(bool full)
{
    PointPhysicsNode::reset(full);
    zero(m_positionalFriction);
    m_frictionCount = 0;
    zero(m_rotationalSpeed);
    zero(m_collidingMeshTangentSpeed);
    m_tangentSpeedTtl = 0;
    if (full)
    {
        m_prevTransformationIsObjects = true;
        m_latencyIndex = 0;
        if (m_latency)
        {
            for (int i = 0; i < kLatencyRingCapacity; ++i)
            {
                m_latency[i].position = Vec3::getZero();
                m_latency[i].rotation.w = 1.0f;
                m_latency[i].rotation.x = 0.0f;
                m_latency[i].rotation.y = 0.0f;
                m_latency[i].rotation.z = 0.0f;
                m_latency[i].pose = 0;                     // the ELF zeroes the whole dword here
                m_latency[i].pad[0] = m_latency[i].pad[1] = m_latency[i].pad[2] = 0;
            }
        }
    }
}

bool SoldierPhysicsNode::getIsSleeping() const { return false; }
void SoldierPhysicsNode::setIsSleeping()       {}
void SoldierPhysicsNode::setSleepiness(int)    {}
int  SoldierPhysicsNode::getSleepiness() const { return 1; }
void SoldierPhysicsNode::setIsSleepier()       {}
void SoldierPhysicsNode::setIsAwake()          { PointPhysicsNode::setIsAwake(); }
bool SoldierPhysicsNode::getIsPoint() const    { return false; }

// one ring of sixteen {0, (0,0,0,1), 0}.
void SoldierPhysicsNode::initLatencyCompensation()
{
    LatencyEntry* ring = new LatencyEntry[kLatencyRingCapacity];
    for (int i = 0; i < kLatencyRingCapacity; ++i)
    {
        ring[i].position.x = ring[i].position.y = ring[i].position.z = 0.0f;
        ring[i].rotation.x = ring[i].rotation.y = ring[i].rotation.z = 0.0f;
        ring[i].rotation.w = 1.0f;
        ring[i].pose = 0;                                  // the ELF zeroes the whole dword here
        ring[i].pad[0] = ring[i].pad[1] = ring[i].pad[2] = 0;
    }
    m_latency = ring;
}

bool SoldierPhysicsNode::hasLatencyCompensation() { return m_latency != 0; }

// Stores position, rotation and a one-byte pose in the 16-entry latency ring.
// m_object must be a Soldier; samples use interleaved 32-byte records for pose-aware rewind.
void SoldierPhysicsNode::updateLatencyState()
{
    if (!m_latency)                                                        // +0x104
        return;

    const Mat4& transform = getAbsoluteTransformation();                   // vslot +0x3C

    LatencyEntry& entry = m_latency[m_latencyIndex];                       // +0x108, entries of 32 B
    entry.position.x = transform.m[12];
    entry.position.y = transform.m[13];
    entry.position.z = transform.m[14];

    Quat rotation;
    rotation.x = 0.0f;
    rotation.y = 0.0f;
    rotation.z = 0.0f;                                                     // dead, as compiled
    rotation.fromMat(transform);
    entry.rotation = rotation;

    entry.pose = static_cast<unsigned char>(
        static_cast<Soldier*>(m_object)->getPose());                       // Soldier +0x278

    ++m_latencyIndex;
    if (m_latencyIndex == latencyRingSize())
        m_latencyIndex = 0;
}

// Returns an interpolated historical transform from 1/30-second samples, capped at fourteen steps.
// Optional pose comes from the older sample. The returned historical matrix is shared static storage;
// noncompensated calls return the live transform and pose -1. Not reentrant.
const Mat4& SoldierPhysicsNode::getLatencyCompensatedTransformation(float latency, int* pose)
{
    const float samplePeriod = tickrate::tickSeconds();
    if (!m_enabled || !m_latency ||
#if DEDICATED && !defined(_MSC_VER)
        bf2x87::greaterEqual(bf2x87::wide(samplePeriod),bf2x87::wide(latency)))
#else
        latency <= samplePeriod)
#endif
    {
        if (pose)
            *pose = -1;
        return getAbsoluteTransformation();
    }

    float integralSamples = 0.0f;
    const float fractionalSamples = modff(
#if DEDICATED && !defined(_MSC_VER)
        bf2x87::store(bf2x87::div(bf2x87::wide(latency),bf2x87::wide(samplePeriod))),
#else
        latency / samplePeriod,
#endif
        &integralSamples);
#if DEDICATED && !defined(_MSC_VER)
    const float blend=bf2x87::store(bf2x87::sub(bf2x87::wide(1),bf2x87::wide(fractionalSamples)));
    int sampleCount=bf2x87::toIntTruncate(bf2x87::wide(integralSamples));
#else
    const float blend = 1.0f - fractionalSamples;

    int sampleCount = static_cast<int>(integralSamples);
#endif
    if (sampleCount >= latencyRingSize() - 1)
        sampleCount = latencyRingSize() - 2;

    int newerIndex;
#if DEDICATED && !defined(_MSC_VER)
    const unsigned int indexBits=static_cast<unsigned int>(m_latencyIndex)-static_cast<unsigned int>(sampleCount);
    std::memcpy(&newerIndex,&indexBits,sizeof(newerIndex));
#else
    newerIndex = m_latencyIndex - sampleCount;
#endif
    if (newerIndex < 0)
        newerIndex += latencyRingSize();
    if (
#if DEDICATED && !defined(_MSC_VER)
        static_cast<unsigned int>(newerIndex) >= static_cast<unsigned int>(latencyRingSize()))
#else
        newerIndex >= latencyRingSize())
#endif
        newerIndex = latencyRingSize() - 1;

    int olderIndex = newerIndex - 1;
    if (olderIndex < 0)
        olderIndex = latencyRingSize() - 1;

    Quat rotation;
    rotation.x = 0.0f;
    rotation.y = 0.0f;
    rotation.z = 0.0f;
    rotation.w = 1.0f;
    rotation.slerp(m_latency[olderIndex].rotation, m_latency[newerIndex].rotation, blend);

    static Mat4 compensated = Mat4::getIdentity();
    rotation.toMat(compensated);
#if DEDICATED && !defined(_MSC_VER)
    compensated.m[12]=soldier_arithmetic::interpolate(m_latency[olderIndex].position.x,m_latency[newerIndex].position.x,blend);
    compensated.m[13]=soldier_arithmetic::interpolate(m_latency[olderIndex].position.y,m_latency[newerIndex].position.y,blend);
    compensated.m[14]=soldier_arithmetic::interpolate(m_latency[olderIndex].position.z,m_latency[newerIndex].position.z,blend);
#else
    compensated.m[12] = m_latency[olderIndex].position.x
        + (m_latency[newerIndex].position.x - m_latency[olderIndex].position.x) * blend;
    compensated.m[13] = m_latency[olderIndex].position.y
        + (m_latency[newerIndex].position.y - m_latency[olderIndex].position.y) * blend;
    compensated.m[14] = m_latency[olderIndex].position.z
        + (m_latency[newerIndex].position.z - m_latency[olderIndex].position.z) * blend;
#endif

    if (pose)
        *pose = m_latency[olderIndex].pose;
    return compensated;
}

IPhysicsNode* SoldierPhysicsNode::getRootNode()
{
    return static_cast<IPhysicsNode*>(L::physicsNode(getRootParent(m_object)));
}


// BF2.exe 0x006EA5A0
void SoldierPhysicsNode::setCollidingMeshTangentSpeed(const Vec3& v)
{
    m_collidingMeshTangentSpeed = v;
    m_tangentSpeedTtl = 20;
}

void SoldierPhysicsNode::getCollidingMeshTangentSpeed(Vec3& out)
{
    if (m_tangentSpeedTtl <= 0)
    {
        out.x = out.y = out.z = 0.0f;
        return;
    }
    --m_tangentSpeedTtl;
    out = m_collidingMeshTangentSpeed;
}

void SoldierPhysicsNode::printDebug() const {}

float SoldierPhysicsNode::getDragMod(float u)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083765C0; updatePhysics stores the live return to its drag argument.
    using namespace bf2x87;
    return store(sub(add(mul(wide(u), wide(25)), wide(1)), wide(u)));
#else
    return u * 25.0f + 1.0f - u;
#endif
}

} // namespace world
} // namespace hfe
} // namespace dice
