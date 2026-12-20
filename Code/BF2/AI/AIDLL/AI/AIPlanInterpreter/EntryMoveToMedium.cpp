// Medium-LOD vehicle movement entry. Attested TU: EntryMoveToMedium.cpp.

// static init: ELF 0x2BB1C0 (__tcf_0 0x2BB220, _GLOBAL__I 0x2BB250): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "EntryMoveToMedium.h"
#include "../AIUtils/PlanArithmetic.h"
#include "../AIUtils/MediumArithmetic.h"

#include "InfanteryControl.h"
#include "TankControl.h"
#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAMoveTo.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../Math/Mat4.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace ai {

namespace {

// ELF 0x2BA300. The output's y is cleared before the trigonometric calls; input may alias output.
void rotate2d(const Vec3& input, Vec3& output, float angle)
{
    output.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    // The cosine is stored as a float at once; the sine stays live (ELF 0x2BA340).
    const float cosine = bf2x87::libCosfStored(angle); // ELF 002BA335
    plan_arithmetic::rotated(input, output, cosine, bf2x87::wide(bf2x87::libSinf(angle))); // ELF 002BA340
#else
    const float cosine = cosf(angle);
    const float sine = sinf(angle);
    output.x = cosine * input.x - sine * input.z;
    output.z = sine * input.x + cosine * input.z;
#endif
}

} // namespace

// ELF 0x2BA3A0 (C1; C2 0x2BA380).
EntryMoveToMedium::EntryMoveToMedium()
{
}

// ELF 0x2BA3E0 (D1; D2 0x2BA3C0, D0 0x2BA400).
EntryMoveToMedium::~EntryMoveToMedium()
{
}

// ELF 0x2BB270.
int EntryMoveToMedium::getTargetId()
{
    return 7;
}

// ELF 0x2BA440. Moves a vehicle without physics, limits its heading change by the turn radius,
// and aligns the resulting transform with the terrain normal.
bool EntryMoveToMedium::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using R=bf2x87::Real;
#endif
    BAPAMoveTo* const moveTo = static_cast<BAPAMoveTo*>(script);
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    if (!info)
    {
        done = true;
        ok = false;
        return true;
    }
    IAIObject* const object = info->getAIObject();
    IAIObjectMobile* const mobile = object->getMobile();
    IAIObjectPhysical* const physical = object->getPhysical();
    if (physical->hasPhysicsEnabled())
        physical->disablePhysics(object->getSide());
    if (moveTo->isFinished(bot))
    {
        done = true;
        ok = true;
        return true;
    }
    done = false;
    const Vec3 facing = info->getFaceing();
    const Vec3& velocity = mobile->getSpeed();
    TankControl::resetControls(bot, bot->getInput(), true, false, false,
#if DEDICATED && !defined(_MSC_VER)
                               bf2x87::store(tick_arithmetic::forward(velocity,facing)));
#else
                               velocity.x * facing.x + velocity.y * facing.y + velocity.z * facing.z);
#endif
    Vec3 position = object->getPosition();
    Vec2 position2;
    vec3ToVec2XZ(position, position2);
    Vec2 point;
    point.x = point.y = 0.0f;
    bool arrived;
    ok = static_cast<unsigned char>(moveTo->update(point, done, arrived, 0.0f)) != 0;
    if (!ok)
    {
        done = true;
        return true;
    }
    if (done || arrived)
        return true;
#if DEDICATED && !defined(_MSC_VER)
    Vec2 delta;
    const float distance=medium_arithmetic::delta(point,position2,delta);
#else
    Vec2 delta;
    delta.x = point.x - position2.x;
    delta.y = point.y - position2.y;
    const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y);
#endif
    const Mat4 previous = object->getTransformation();
    Vec2 forward2;
    forward2.x = previous.m[8];
    forward2.y = previous.m[10];
#if DEDICATED && !defined(_MSC_VER)
    tick_arithmetic::normal2(forward2);
    float forwardDot;
    const float angle=medium_arithmetic::heading(delta,distance,forward2,forwardDot);
#else
    vehiclecontrol::normalizeVec2(forward2);
    // The shipped angle calculation divides by distance even when it is zero.
    const float inverse = 1.0f / distance;
    const float targetX = inverse * delta.x;
    const float targetZ = inverse * delta.y;
    float rightDot = targetX * forward2.y - targetZ * forward2.x;
    const float forwardDot = targetX * forward2.x + targetZ * forward2.y;
    if (rightDot < -1.0f)
        rightDot = -1.0f;
    else if (rightDot > 1.0f)
        rightDot = 1.0f;
    float angle = acosf(rightDot) - 1.570796371f;
    if (forwardDot < 0.0f)
    {
        const float sign = angle > 0.0f ? 1.0f : (0.0f > angle ? -1.0f : 0.0f);
        angle = sign * 3.141592741f - angle;
    }
#endif
#if DEDICATED && !defined(_MSC_VER)
    const float scaledSpeed=medium_arithmetic::scaledSpeed(forwardDot,previous.m[5],.6f);
#else
    const float speedFactor = forwardDot < 0.2f ? 0.2f : forwardDot;
    const float scaledSpeed = speedFactor * previous.m[5] * 0.6f;
#endif
#if DEDICATED && !defined(_MSC_VER)
    const float speed=bf2x87::store(wide(mobile->getMaxSpeed())*wide(scaledSpeed));
#else
    const float speed = mobile->getMaxSpeed() * scaledSpeed;
#endif
    const double timeIncrease = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getTimeIncrease();
    const float dt = static_cast<float>(timeIncrease);
#if DEDICATED && !defined(_MSC_VER)
    const float step=bf2x87::store(wide(dt)*wide(speed));
#else
    const float step = dt * speed;
#endif
    const float radius = mobile->getTurnRadius();
#if DEDICATED && !defined(_MSC_VER)
    const R limit=medium_arithmetic::limit(step,radius);
#else
    const float limitedRadius = radius < 1.0f ? 1.0f : radius;
    const float angularStep = step / limitedRadius;
    const float limit = angularStep < 0.003926991f ? 0.003926991f : angularStep;
#endif
    Vec3 forward;
    if (limit < 6.283185482f && std::fabs(angle) > limit)
    {
        Vec3 current;
        current.x = forward2.x;
        current.y = 0.0f;
        current.z = forward2.y;
        const float sign = angle > 0.0f ? 1.0f : (0.0f > angle ? -1.0f : 0.0f);
#if DEDICATED && !defined(_MSC_VER)
        rotate2d(current,forward,bf2x87::store(wide(sign)*limit));
#else
        rotate2d(current, forward, sign * limit);
#endif
    }
    else
    {
        forward.x = delta.x;
        forward.y = 0.0f;
        forward.z = delta.y;
    }
#if DEDICATED && !defined(_MSC_VER)
    if (!(wide(speed)*wide(timeIncrease)>wide(distance)))
#else
    if (!(static_cast<double>(speed) * timeIncrease > static_cast<double>(distance)))
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        medium_arithmetic::advance(position,delta,distance,dt,speed);
    }
    else if (!(distance>.5f)) {
        position.x=bf2x87::store(wide(previous.m[8])*wide(.5f)+wide(position.x));
        position.z=bf2x87::store(wide(.5f)*wide(previous.m[10])+wide(position.z));
    } else {
        position.x=bf2x87::store(wide(delta.x)+wide(position.x));
        position.z=bf2x87::store(wide(delta.y)+wide(position.z));
    }
#else
        if (distance > 1e-05f)
        {
            const float invDistance = 1.0f / distance;
            delta.x = delta.x * invDistance;
            delta.y = invDistance * delta.y;
        }
        position.x = delta.x * dt * speed + position.x;
        position.z = delta.y * dt * speed + position.z;
    }
    else if (!(distance > 0.5f))
    {
        position.x = previous.m[8] * 0.5f + position.x;
        position.z = 0.5f * previous.m[10] + position.z;
    }
    else
    {
        position.x = delta.x + position.x;
        position.z = delta.y + position.z;
    }
#endif
#if DEDICATED && !defined(_MSC_VER)
    tick_arithmetic::normal3(forward);
#else
    vehiclecontrol::normalizeVec3(forward);
#endif
    const float currentHeight = info->getPosition().y;
    float height;
    Vec3 up;
    up.x = up.y = up.z = 0.0f;
    float slope;
    static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)
        ->getHeightAndNormalForObject(object, position, height, up, slope);
#if DEDICATED && !defined(_MSC_VER)
    if (!(currentHeight>height) || !(wide(currentHeight)-wide(height)>wide(slope)+wide(slope)))
        position.y=bf2x87::store(wide(mobile->getLodHeight())+wide(height));
    else position.y=bf2x87::store(wide(currentHeight)-wide(slope));
#else
    if (!(currentHeight > height) || !(currentHeight - height > slope + slope))
        position.y = mobile->getLodHeight() + height;
    else
        position.y = currentHeight - slope;
#endif
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 right=medium_arithmetic::crossNormal(up,forward,false);
    forward=medium_arithmetic::crossNormal(right,up,true);
#else
    Vec3 right = infantry_detail::crossInline(up, forward);
    vehiclecontrol::normalizeVec3(right);
    forward = infantry_detail::crossInline(right, up);
    vehiclecontrol::normalizeVec3(forward);
#endif
    Mat4 transformation = object->getTransformation();
    transformation.m[0] = right.x;
    transformation.m[1] = right.y;
    transformation.m[2] = right.z;
    transformation.m[4] = up.x;
    transformation.m[5] = up.y;
    transformation.m[6] = up.z;
    transformation.m[8] = forward.x;
    transformation.m[9] = forward.y;
    transformation.m[10] = forward.z;
    transformation.m[12] = position.x;
    transformation.m[13] = position.y;
    transformation.m[14] = position.z;
    object->setTransformation(transformation, bot->getSide());
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
