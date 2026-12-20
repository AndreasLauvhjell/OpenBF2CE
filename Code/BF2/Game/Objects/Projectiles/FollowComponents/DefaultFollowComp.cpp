// Default projectile target-following behavior.

#include "DefaultFollowComp.h"
#include "../../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] per-tick turn limits

#include <cfloat>
#include <cmath>
#include <new>
#include <sstream>
#include <string>

#include "../ProjectileCompTemplates.h"
#include "../ProjectileFrame.h"
#include "../../Base/BundleTemplate.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../ObjectLayoutAccess.h"
#include "../../../Utility/Vars.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/System.h"
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Physics/IPhysicsNode.h"
#include "../../../../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

#if DEDICATED && !defined(_MSC_VER)
struct FollowVector { bf2x87::Real x, y, z; };
FollowVector followLoad(const Vec3& v)
{ return {bf2x87::wide(v.x), bf2x87::wide(v.y), bf2x87::wide(v.z)}; }
Vec3 followStore(const FollowVector& v)
{ return {bf2x87::store(v.x), bf2x87::store(v.y), bf2x87::store(v.z)}; }
bf2x87::Real followDot(const FollowVector& a, const FollowVector& b)
{
    return bf2x87::add(bf2x87::add(bf2x87::mul(a.x,b.x),bf2x87::mul(a.y,b.y)),
                       bf2x87::mul(a.z,b.z));
}
bf2x87::Real followRoot(bf2x87::Real squared)
{
    auto root = bf2x87::squareRoot(squared);
    if (bf2x87::isNaN(root))
        root = bf2x87::wide(std::sqrt(bf2x87::store(squared)));
    return root;
}
bf2x87::Real followLength(const Vec3& v)
{ const auto a=followLoad(v); return followRoot(followDot(a,a)); }
float followArrivalTime(const Vec3& direction, const Vec3& velocity)
{
    // ELF 0x08295FFA..0x08296051.
    auto speedRoot=followLength(velocity);
    const auto d=followLoad(direction);
    const auto squared=followDot(d,d);
    auto distanceRoot=bf2x87::squareRoot(squared);
    if (bf2x87::isNaN(distanceRoot)) {
        speedRoot=bf2x87::wide(bf2x87::store(speedRoot));
        distanceRoot=bf2x87::wide(std::sqrt(bf2x87::store(squared)));
    }
    return bf2x87::store(bf2x87::div(distanceRoot,speedRoot));
}
struct FollowPrediction { Vec3 position, direction; };
FollowPrediction followPrediction(const Vec3& origin, const Vec3& target,
                                  const Vec3& velocity, float arrival, float factor)
{
    // ELF 0x0829605F..0x0829610C: FSTS copies preserve the live sums
    // into subtraction. The stored predicted position is a replay output.
    using namespace bf2x87;
    const auto lane=[&](float speed,float at) {
        return add(mul(mul(wide(arrival),wide(speed)),wide(factor)),wide(at));
    };
    const FollowVector prediction={lane(velocity.x,target.x),lane(velocity.y,target.y),
                                   lane(velocity.z,target.z)};
    return {followStore(prediction),followStore({sub(prediction.x,wide(origin.x)),
        sub(prediction.y,wide(origin.y)),sub(prediction.z,wide(origin.z))})};
}
#endif

float* const g_predictionFactor =
    Vars::getFloat("follow-component-prediction-factor", 0.1f);
// This cvar is registered by the shipped TU but has no reader in either followTarget body.
float* const g_targetYOffset = Vars::getFloat("targetYOffset", 0.0f);
float* const g_maxDistKillMissile = Vars::getFloat("maxDistKillMissile", 15.0f);

float length(const Vec3& value)
{
    return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
}

float dot(const Vec3& lhs, const Vec3& rhs)
{
    return lhs.x * rhs.x + lhs.y * rhs.y + lhs.z * rhs.z;
}

Vec3 cross(const Vec3& lhs, const Vec3& rhs)
{
    const Vec3 result = {
        lhs.y * rhs.z - lhs.z * rhs.y,
        lhs.z * rhs.x - lhs.x * rhs.z,
        lhs.x * rhs.y - lhs.y * rhs.x
    };
    return result;
}

// Exact Vec3::normalize semantics used at PE 0x45BFA0 and inlined by the ELF. The return value
// (-20001 on a degenerate vector) is ignored by every call in this component.
void normalize(Vec3& value)
{
    const float lengthSquared =
        value.x * value.x + value.y * value.y + value.z * value.z;
    if (std::fabs(lengthSquared - 1.0f) >= FLT_EPSILON)
    {
        if (std::fabs(lengthSquared) < FLT_EPSILON)
        {
            value.x = 0.0f;
            value.y = 0.0f;
            value.z = 0.0f;
        }
        else
        {
            const float inverseLength = 1.0f / std::sqrt(lengthSquared);
            value.x *= inverseLength;
            value.y *= inverseLength;
            value.z *= inverseLength;
        }
    }
}

float clampUnit(float value)
{
    if (value < -1.0f)
        return -1.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

// bf2_w32ded.exe outlines this operation twice at 0x5BB490/0x5BB500; the ELF inlines it. Parent state is
// sampled independently for pitch and yaw, and even an epsilon-small angle writes the unchanged
// transformation back through the corresponding setter.
void rotateObject(IObject* object, float degrees, unsigned int axisOffset)
{
    const bool hasParent = object_detail::LayoutAccess::parent(object) != 0;
    Mat4 transformation = hasParent
        ? object->getRelativeTransformation()
        : object->getAbsoluteTransformation();

    if (std::fabs(degrees) > FLT_EPSILON)
    {
        const Vec3 axis = {
            transformation.m[axisOffset],
            transformation.m[axisOffset + 1],
            transformation.m[axisOffset + 2]
        };
        Mat4 adjustment = Mat4::getIdentity();
        setRotateAboutLine(adjustment, degrees, axis);
        const Mat4 original = transformation;
        transformation.rotMult(original, adjustment);
    }

    // ELF 0x082966AA / 0x0829686A; dedicated PE 0x005BB4C9 / 0x005BB538;
    // client PE 0x0061B609 / 0x0061B678:
    // re-read the parent after rotation calls.
    if (object_detail::LayoutAccess::parent(object))
        object->setRelativeTransformation(transformation);
    else
        object->setAbsoluteTransformation(transformation);
}

// Rebuild only the first three components of the basis rows. The fourth components and the
// translation row remain exactly as the current absolute transformation supplied them.
void makeHorizontalBasis(Mat4& transformation)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x082969E6..0x08296AD7: retain the cross products through the
    // squared length, but scale their stored copies. Do not fold the zero products.
    const auto forward = followLoad({transformation.m[8], transformation.m[9],
                                     transformation.m[10]});
    const auto zero = bf2x87::wide(0);
    const auto one = bf2x87::wide(1);
    const auto epsilon = bf2x87::wide(FLT_EPSILON);
    const FollowVector right = {
        bf2x87::sub(forward.z, bf2x87::mul(forward.y, zero)),
        bf2x87::sub(bf2x87::mul(forward.x, zero), bf2x87::mul(zero, forward.z)),
        bf2x87::sub(bf2x87::mul(forward.y, zero), forward.x)
    };
    Vec3 storedRight = followStore(right);
    const auto rightSquared = bf2x87::add(
        bf2x87::add(bf2x87::mul(right.y, right.y), bf2x87::mul(right.x, right.x)),
        bf2x87::mul(right.z, right.z));
    if (!bf2x87::quietLess(bf2x87::abs(bf2x87::sub(rightSquared, one)), epsilon))
    {
        if (bf2x87::quietLess(bf2x87::abs(rightSquared), epsilon))
            storedRight = {0.0f, 0.0f, 0.0f};
        else
        {
            const auto inverse = bf2x87::div(one, followRoot(rightSquared));
            const auto stored = followLoad(storedRight);
            storedRight = followStore({bf2x87::mul(stored.x, inverse),
                                      bf2x87::mul(stored.y, inverse),
                                      bf2x87::mul(stored.z, inverse)});
        }
    }

    // ELF 0x08296AD7..0x08296D75: the second cross uses the stored right
    // row and live forward lanes. Only this near-one difference spills to float.
    const auto r = followLoad(storedRight);
    const FollowVector up = {
        bf2x87::sub(bf2x87::mul(r.z, forward.y), bf2x87::mul(r.y, forward.z)),
        bf2x87::sub(bf2x87::mul(r.x, forward.z), bf2x87::mul(forward.x, r.z)),
        bf2x87::sub(bf2x87::mul(forward.x, r.y), bf2x87::mul(forward.y, r.x))
    };
    Vec3 storedUp = followStore(up);
    const auto upSquared = bf2x87::add(bf2x87::mul(up.z, up.z),
        bf2x87::add(bf2x87::mul(up.x, up.x), bf2x87::mul(up.y, up.y)));
    const float difference = bf2x87::store(bf2x87::sub(upSquared, one));
    if (!bf2x87::quietLess(bf2x87::wide(std::fabs(difference)), epsilon))
    {
        if (bf2x87::quietLess(bf2x87::abs(upSquared), epsilon))
            storedUp = {0.0f, 0.0f, 0.0f};
        else
        {
            const auto inverse = bf2x87::div(one, followRoot(upSquared));
            const auto stored = followLoad(storedUp);
            storedUp = followStore({bf2x87::mul(stored.x, inverse),
                                   bf2x87::mul(stored.y, inverse),
                                   bf2x87::mul(stored.z, inverse)});
        }
    }
    transformation.m[0] = storedRight.x;
    transformation.m[1] = storedRight.y;
    transformation.m[2] = storedRight.z;
    transformation.m[4] = storedUp.x;
    transformation.m[5] = storedUp.y;
    transformation.m[6] = storedUp.z;
#else
    Vec3 forward = {
        transformation.m[8], transformation.m[9], transformation.m[10]
    };
    const Vec3 up = { 0.0f, 1.0f, 0.0f };
    Vec3 right = cross(up, forward);
    normalize(right);
    Vec3 correctedUp = cross(forward, right);
    normalize(correctedUp);

    transformation.m[0] = right.x;
    transformation.m[1] = right.y;
    transformation.m[2] = right.z;
    transformation.m[4] = correctedUp.x;
    transformation.m[5] = correctedUp.y;
    transformation.m[6] = correctedUp.z;
#endif
}

void makeDownwardBasis(Mat4& transformation)
{
    const Vec3 forward = { 0.0f, -1.0f, 0.0f };
    Vec3 right = { 1.0f, 0.0f, 0.0f };
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08296E17..0x08296E6E materializes this basis, including -0.
    const Vec3 up = {-0.0f, 0.0f, 1.0f};
#else
    Vec3 up = cross(forward, right);
    normalize(up);
    right = cross(up, forward);
    normalize(right);
#endif

    transformation.m[0] = right.x;
    transformation.m[1] = right.y;
    transformation.m[2] = right.z;
    transformation.m[4] = up.x;
    transformation.m[5] = up.y;
    transformation.m[6] = up.z;
    transformation.m[8] = forward.x;
    transformation.m[9] = forward.y;
    transformation.m[10] = forward.z;
}

} // namespace

DefaultFollowComp::DefaultFollowComp(DefaultFollowCompTemplate* objectTemplate)
    : m_refCount(1)
    , m_template(objectTemplate)
    , m_yawTurn(0.0f)
    , m_pitchTurn(0.0f)
    , m_targetObject()
    , m_delayTick(0)
    , m_initialSpeedMagnitude(0.0f)
    , m_firstFollow(true)
    , m_previousSpeed()
    , m_terminal(false)
    , m_killDistanceReached(false)
{
    ProjectileComp::m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
}

// BF2.exe 0x0061BE20; dedicated PE 0x005BB590: deleting form with member/base cleanup inlined.
DefaultFollowComp::~DefaultFollowComp() {}

void DefaultFollowComp::addRef() { ++m_refCount; }
int DefaultFollowComp::getRef() { return m_refCount; }

int DefaultFollowComp::release()
{
    const int remaining = m_refCount - 1;
    const bool last = (m_refCount == 1);
    m_refCount = remaining;
    if (last && this)
        delete this;
    return remaining;
}

void* DefaultFollowComp::queryInterface(unsigned int iid) const
{
    DefaultFollowComp* const self = const_cast<DefaultFollowComp*>(this);
    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IProjectileComp || iid == IID_IProjectileFollowComp)
        return static_cast<IProjectileFollowComp*>(self);
    return 0;
}

unsigned int DefaultFollowComp::getInterfaceID() const
{
    return IID_IProjectileFollowComp;
}

// Yes, false: GenericProjectile drives its follow component directly. Both shipped ports retain a
// real updateComponent body despite this answer.
bool DefaultFollowComp::hasUpdate() const
{
    return false;
}

void DefaultFollowComp::updateComponent(float, unsigned int)
{
    IObject* const target = m_targetObject.get();
    if (target && m_delayTick <= static_cast<unsigned int>(WorldPref::getTickCount()))
        (void)followTarget(target);
}

// Retail resets only these fields. The turn values, delay tick, first speed sample, and
// kill-distance latch are deliberately not reset here.
void DefaultFollowComp::activate()
{
    m_targetObject = WeakPtr<IObject>();
    m_terminal = false;
    m_previousSpeed.x = 0.0f;
    m_previousSpeed.y = 0.0f;
    m_previousSpeed.z = 0.0f;
    m_firstFollow = true;
    m_initialSpeedMagnitude = 0.0f;
}

void DefaultFollowComp::setTargetObject(IObject* target)
{
    m_targetObject = target ? target->getWeakPtr() : WeakPtr<IObject>();
}

void DefaultFollowComp::setDelayTick(unsigned int tick)
{
    m_delayTick = tick;
}

bool DefaultFollowComp::followTarget(IObject* target)
{
    if (!target)
        return false;
    if (m_terminal)
        return true;

    // Sample before testing the new distance. Crossing the threshold this call raises the latch,
    // but the straight-through terminal arm is entered only on the following call.
    const bool wasKillDistanceReached = m_killDistanceReached;

    // The flag belongs to the target's immediate parent template, not the target template and not
    // a root-parent replacement. Both ports perform this exact two-step raw walk.
    IObject* const targetParent = object_detail::LayoutAccess::parent(target);
    if (targetParent)
    {
        const IObjectTemplate* const parentTemplate =
            object_detail::LayoutAccess::objectTemplate(targetParent);
        // ELF 0x08295E63..0x08295E75; both PEs 0x0061B6E4 / 0x005BACD4:
        // a parent must have a template; only the implementation result is tested.
        BundleTemplate* const bundleTemplate = static_cast<BundleTemplate*>(
            const_cast<IObjectTemplate*>(parentTemplate)->queryImplementation(CID_BundleTemplate));
        if (bundleTemplate && bundleTemplate->getKillHeatSeekingMissile())
        {
            // ELF 0x08296FCE..0x08297067; client PE 0x0061B700..0x0061B71D /
            // dedicated PE 0x005BACF0..0x005BAD0D sample the immediate parent.
            const Vec3 projectilePosition = m_initObject->getAbsolutePosition();
            const Vec3& targetPosition = targetParent->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
            const FollowVector separation={
                bf2x87::sub(bf2x87::wide(targetPosition.x),bf2x87::wide(projectilePosition.x)),
                bf2x87::sub(bf2x87::wide(targetPosition.y),bf2x87::wide(projectilePosition.y)),
                bf2x87::sub(bf2x87::wide(targetPosition.z),bf2x87::wide(projectilePosition.z))};
            if (bf2x87::quietGreater(bf2x87::wide(*g_maxDistKillMissile),
                                    followRoot(followDot(separation,separation))))
#else
            const Vec3 separation = {
                targetPosition.x - projectilePosition.x,
                targetPosition.y - projectilePosition.y,
                targetPosition.z - projectilePosition.z
            };
            if (length(separation) < *g_maxDistKillMissile)
#endif
                m_killDistanceReached = true;
        }
    }

    if (wasKillDistanceReached)
    {
        IPhysicsNode* const node = static_cast<IPhysicsNode*>(
            object_detail::LayoutAccess::physicsNode(m_initObject));
        if (node)
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 0x08295EB9..0x08295EE6 spills the root across the frame query.
            const float speed = bf2x87::store(followLength(node->getPositionalSpeed()));
#else
            const float speed = length(node->getPositionalSpeed());
#endif
            const Mat4& transformation = m_initObject->getAbsoluteTransformation();
            const Vec3 redirected = {
                transformation.m[8] * speed,
                transformation.m[9] * speed,
                transformation.m[10] * speed
            };
            node->setPositionalSpeed(redirected);
        }
        return true;
    }

    const Vec3& projectilePositionRef = m_initObject->getAbsolutePosition();
    const Vec3 projectilePosition = projectilePositionRef;
    const Vec3& firstTargetPosition = target->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08295F7A..0x08295FC6 stores all three differences before getRootParent.
    Vec3 direction = followStore({
        bf2x87::sub(bf2x87::wide(firstTargetPosition.x),bf2x87::wide(projectilePosition.x)),
        bf2x87::sub(bf2x87::wide(firstTargetPosition.y),bf2x87::wide(projectilePosition.y)),
        bf2x87::sub(bf2x87::wide(firstTargetPosition.z),bf2x87::wide(projectilePosition.z))});
#else
    Vec3 direction = {
        firstTargetPosition.x - projectilePosition.x,
        firstTargetPosition.y - projectilePosition.y,
        firstTargetPosition.z - projectilePosition.z
    };
#endif

    IObject* const targetRoot = getRootParent(target);
    IPhysicsNode* const targetNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(targetRoot));
    if (targetNode)
    {
        const Vec3& targetVelocity = targetNode->getAbsolutePositionalSpeed();
        const Math::Vec3* const projectileVelocity =
            static_cast<GenericProjectile*>(m_initObject)->getVelocity();
#if DEDICATED && !defined(_MSC_VER)
        const float arrivalTime=followArrivalTime(direction,*projectileVelocity);
#else
        // Dedicated PE 0x005BAE1B..0x005BAE7F / client 0x0061B82B..0x0061B88F:
        // direction length is (x*x+z*z)+y*y; both roots and the quotient remain live.
        using namespace projectile_frame;
        const auto d = load(direction);
        const auto v = load(*projectileVelocity);
        const auto arrivalTime = div(squareRoot(add(add(mul(d.x,d.x),mul(d.z,d.z)),mul(d.y,d.y))),
                                     squareRoot(add(add(mul(v.x,v.x),mul(v.y,v.y)),mul(v.z,v.z))));
        const auto predictedX = mul(arrivalTime,Real(targetVelocity.x));
        const float predictedY = store(mul(arrivalTime,Real(targetVelocity.y)));
        const float predictedZ = store(mul(arrivalTime,Real(targetVelocity.z)));
        const Vec3 prediction = {store(mul(predictedX,Real(*g_predictionFactor))),
            store(mul(Real(predictedY),Real(*g_predictionFactor))),
            store(mul(Real(predictedZ),Real(*g_predictionFactor)))};
#endif

        // Retail calls getAbsolutePosition on the target again here rather than reusing the first
        // result; keep that observable virtual call.
        const Vec3& targetPosition = target->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
        direction=followPrediction(projectilePosition,targetPosition,targetVelocity,
                                   arrivalTime,*g_predictionFactor).direction;
#else
        const Vec3 predictedPosition = {
            targetPosition.x + prediction.x,
            targetPosition.y + prediction.y,
            targetPosition.z + prediction.z
        };
        direction.x = predictedPosition.x - projectilePosition.x;
        direction.y = predictedPosition.y - projectilePosition.y;
        direction.z = predictedPosition.z - projectilePosition.z;
#endif
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x0829610F..0x08296147: the distance itself is a binary32 spill.
    const float distance=bf2x87::store(followLength(direction));
#else
    const auto d = projectile_frame::load(direction);
    const float distance = projectile_frame::store(projectile_frame::squareRoot(
        projectile_frame::add(projectile_frame::add(projectile_frame::mul(d.x,d.x),
            projectile_frame::mul(d.z,d.z)),projectile_frame::mul(d.y,d.y))));
#endif
    const Mat4& transformation = m_initObject->getAbsoluteTransformation();

    // The retail code constructs a full transpose then multiplies by its 3x3 rotation. Writing the
    // three equivalent row dots directly avoids inventing a missing Mat4::setTranspose declaration.
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08296308..0x082963C5 keeps the row dots and reciprocal live.
    const auto row=[&](unsigned int i) {
        return followDot({bf2x87::wide(transformation.m[i]),bf2x87::wide(transformation.m[i+1]),
                          bf2x87::wide(transformation.m[i+2])},followLoad(direction));
    };
    FollowVector local={row(0),row(4),row(8)};
    Vec3 localDirection=followStore(local);
    if (distance != 0.0f) {
        const auto inverse=bf2x87::div(bf2x87::wide(1),bf2x87::wide(distance));
        localDirection=followStore({bf2x87::mul(local.x,inverse),bf2x87::mul(local.y,inverse),
                                    bf2x87::mul(local.z,inverse)});
    }
    // ELF 0x082963ED..0x08296465: asinf takes float; degree products spill.
    // asinf@GLIBC_2.0 at 0x082963F0/0x08296440 leaves ST0 live into the
    // degree multiply. The dedicated native helper retains the fixed value
    // until each degree-result store.
    const float yawAngle=bf2x87::store(bf2x87::mul(
        bf2x87::wide(bf2x87::libAsinf(clampUnit(localDirection.x))),bf2x87::wide(57.2957763671875f))); // ELF calls 082963F0
    const float pitchAngle=std::fabs(bf2x87::store(bf2x87::mul(
        bf2x87::wide(bf2x87::libAsinf(clampUnit(localDirection.y))),bf2x87::wide(57.2957763671875f)))); // ELF calls 08296440
    // ELF 0x0829646D..0x08296475 also zeros both turns on unordered.
    if (!(localDirection.z > 0.0f))
#else
    Vec3 localDirection = {
        transformation.m[0] * direction.x
            + transformation.m[1] * direction.y
            + transformation.m[2] * direction.z,
        transformation.m[4] * direction.x
            + transformation.m[5] * direction.y
            + transformation.m[6] * direction.z,
        transformation.m[8] * direction.x
            + transformation.m[9] * direction.y
            + transformation.m[10] * direction.z
    };
    if (distance != 0.0f)
    {
        const float inverseDistance = 1.0f / distance;
        localDirection.x *= inverseDistance;
        localDirection.y *= inverseDistance;
        localDirection.z *= inverseDistance;
    }

    const float yawAngle =
        std::asin(clampUnit(localDirection.x)) * 57.2957763671875f;
    const float pitchAngle =
        std::fabs(std::asin(clampUnit(localDirection.y)) * 57.2957763671875f);

    // Dedicated PE 0x005BAFBB..0x005BAFC6 also zeros turns on unordered.
    if (!bf2x87::greater(localDirection.z, 0.0f))
#endif
    {
        m_yawTurn = 0.0f;
        m_pitchTurn = 0.0f;
    }
    else
    {
        // [CHOSEN, not recovered] follow.maxYaw / maxPitch are degrees per tick tuned at 30 Hz; scaled by
        // 30 / rate so a missile turns as fast per second at any tick rate (1.0 at 30 Hz).
        float yaw = m_template->getMaxYaw() * tickrate::retailTickScale();
        const float absoluteYaw = std::fabs(yawAngle);
        if (yaw > absoluteYaw)
            yaw = absoluteYaw;
        m_yawTurn = localDirection.x < 0.0f ? -yaw : yaw;

        float pitch = m_template->getMaxPitch() * tickrate::retailTickScale();
        if (pitch > pitchAngle)
            pitch = pitchAngle;
        m_pitchTurn = localDirection.y > 0.0f ? -pitch : pitch;
    }

    if (m_pitchTurn == 0.0f && m_yawTurn == 0.0f)
        return false;

    // Pitch first about basis row 0, then yaw about the freshly re-read basis row 1.
    rotateObject(m_initObject, m_pitchTurn, 0);
    rotateObject(m_initObject, m_yawTurn, 4);

    Mat4 alignedTransformation = m_initObject->getAbsoluteTransformation();
    IPhysicsNode* const projectileNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(m_initObject));

    if (projectileNode)
    {
        // Two virtual calls are intentional: retail retains the first reference for the later dot
        // or copy, then calls again to calculate the magnitude.
        const Vec3& currentSpeed = projectileNode->getPositionalSpeed();
#if DEDICATED && !defined(_MSC_VER)
        const auto currentMagnitude=followLength(projectileNode->getPositionalSpeed());
#else
        const float currentMagnitude = length(projectileNode->getPositionalSpeed());
#endif
        if (m_firstFollow)
        {
#if DEDICATED && !defined(_MSC_VER)
            m_initialSpeedMagnitude = bf2x87::store(currentMagnitude);
#else
            m_initialSpeedMagnitude = currentMagnitude;
#endif
            m_firstFollow = false;
            m_previousSpeed = currentSpeed;
        }
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x08296D7C..0x08296DB0: discard magnitude; compare live dot.
        else if (bf2x87::quietLess(followDot(followLoad(currentSpeed),followLoad(m_previousSpeed)),
                                  bf2x87::wide(0)))
#else
        else if (dot(currentSpeed, m_previousSpeed) < 0.0f)
#endif
        {
            m_terminal = true;
            const Vec3 fallingSpeed = { 0.0f, -1.0f, 0.0f };
            projectileNode->setPositionalSpeed(fallingSpeed);
            m_initObject->updateFlags(0, 0x1000u);

            makeDownwardBasis(alignedTransformation);
            m_initObject->setAbsoluteTransformation(alignedTransformation);
            m_initObject->handleMessage(static_cast<TemplateMessage>(5), 0, false);
            return true;
        }
        else
        {
            // This arm also handles unordered/NaN dot products, matching the x87 branch.
            m_previousSpeed = currentSpeed;
        }
    }

    makeHorizontalBasis(alignedTransformation);
    m_initObject->setAbsoluteTransformation(alignedTransformation);

    if (projectileNode)
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 0x08296BD7..0x08296C04 spills the root before the frame query.
        const float speed=bf2x87::store(followLength(projectileNode->getPositionalSpeed()));
#else
        const float speed = length(projectileNode->getPositionalSpeed());
#endif
        const Mat4& finalTransformation = m_initObject->getAbsoluteTransformation();
        const Vec3 redirected = {
            finalTransformation.m[8] * speed,
            finalTransformation.m[9] * speed,
            finalTransformation.m[10] * speed
        };
        projectileNode->setPositionalSpeed(redirected);
    }
    return true;
}

// DefaultFollowCompTemplate.
DefaultFollowCompTemplate::DefaultFollowCompTemplate()
    : m_refCount(1)
    , m_maxYaw(1.0f)
    , m_maxPitch(1.0f)
    , m_changeYaw(0.1f)
    , m_changePitch(0.1f)
    , m_minDist(50.0f)
{
}

void DefaultFollowCompTemplate::addRef() { ++m_refCount; }
int DefaultFollowCompTemplate::getRef() { return m_refCount; }

int DefaultFollowCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        ::operator delete(this);
    return remaining;
}

void* DefaultFollowCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultFollowCompTemplate* const self = const_cast<DefaultFollowCompTemplate*>(this);
    if (iid == IID_IBase
        || iid == IID_IObjectTemplateComponent
        || iid == IID_IProjectileCompTemplate)
    {
        return static_cast<IObjectTemplateComponent*>(self);
    }
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultFollowCompTemplate::getClassID() const
{
    return CID_DefaultFollowCompTemplate;
}

unsigned int DefaultFollowCompTemplate::getInterfaceID()
{
    return IID_IProjectileFollowCompTemplate;
}

IObjectComponent* DefaultFollowCompTemplate::createComponent()
{
    return new DefaultFollowComp(this);
}

void DefaultFollowCompTemplate::objectCreated(IObject*) {}
void DefaultFollowCompTemplate::objectDestroyed(IObject*) {}
void DefaultFollowCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultFollowCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == getClassID() ? this : 0;
}

bool DefaultFollowCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    script << "ObjectTemplate.follow.maxYaw " << m_maxYaw << std::endl;
    script << "ObjectTemplate.follow.maxPitch " << m_maxPitch << std::endl;
    script << "ObjectTemplate.follow.changePitch " << m_changePitch << std::endl;
    script << "ObjectTemplate.follow.changeYaw " << m_changeYaw << std::endl;
    script << "ObjectTemplate.follow.minDist " << m_minDist << std::endl;

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
