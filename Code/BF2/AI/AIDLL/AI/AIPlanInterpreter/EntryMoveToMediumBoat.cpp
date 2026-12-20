// Medium-LOD boat movement entry. Attested TU: EntryMoveToMediumBoat.cpp.

// static init: ELF 0x2BC280 (__tcf_0 0x2BC2E0, _GLOBAL__I 0x2BC310): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "EntryMoveToMediumBoat.h"
#include "../AIUtils/PlanArithmetic.h"
#include "../AIUtils/MediumArithmetic.h"

#include "BoatControl.h"
#include "InfanteryControl.h"
#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAMoveTo.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IAIPathfinding.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../Math/LocalBoundingBox.h"
#include "../../../../Math/Mat4.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace ai {

namespace {

// ELF 0x2BB280.
void rotate2d(const Vec3& input, Vec3& output, float angle)
{
    output.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    // The cosine is stored as a float at once; the sine stays live (ELF 0x2BB2C0).
    const float cosine = bf2x87::libCosfStored(angle); // ELF 002BB2B5
    plan_arithmetic::rotated(input, output, cosine, bf2x87::wide(bf2x87::libSinf(angle))); // ELF 002BB2C0
#else
    const float cosine = cosf(angle);
    const float sine = sinf(angle);
    output.x = cosine * input.x - sine * input.z;
    output.z = sine * input.x + cosine * input.z;
#endif
}

} // namespace

// ELF 0x2BB320 (C1; C2 0x2BB300).
EntryMoveToMediumBoat::EntryMoveToMediumBoat()
{
}

// ELF 0x2BB360 (D1; D2 0x2BB340, D0 0x2BB380).
EntryMoveToMediumBoat::~EntryMoveToMediumBoat()
{
}

// ELF 0x2BC330.
int EntryMoveToMediumBoat::getTargetId()
{
    return 7;
}

// ELF 0x2BB3C0. Moves the boat without physics, retaining a running statement when both the
// current and proposed positions fail the pathfinding check. Grounded boats follow the terrain;
// floating boats use the water level and a world-up axis.
bool EntryMoveToMediumBoat::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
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
    bool resetDone;
    BoatControl::resetControls(bot, true, false, false, resetDone);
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
    if (distance <= 0.01f)
    {
        done = true;
        return true;
    }
    object->releaseObjectFromSpawner();
    IAIObjectMobile* const mobile = object->getMobile();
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
    IAITerrain* const terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
#if DEDICATED && !defined(_MSC_VER)
    const float scaledSpeed=medium_arithmetic::scaledSpeed(forwardDot,previous.m[5],.9f);
#else
    const float speedFactor = forwardDot < 0.2f ? 0.2f : forwardDot;
    const float scaledSpeed = speedFactor * previous.m[5] * 0.9f;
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
    const int equipmentType = info->getUnit()->getEquipmentType();
    if (static_cast<unsigned char>(moveTo->usesPathfinding()))
    {
        const Vec3& currentPosition = info->getPosition();
        const int vehicle = mobile->getVehicleNumber();
        if (!IAIPathfinding::instance->isValidPosition(vehicle, equipmentType, currentPosition, true))
        {
            const int candidateVehicle = mobile->getVehicleNumber();
            if (!IAIPathfinding::instance->isValidPosition(candidateVehicle, equipmentType, position, true))
                return true;
        }
    }
    Vec3 up;
    up.x = up.y = up.z = 0.0f;
    unsigned char material;
    const float height = terrain->getHeightAndNormal(position.x, position.z, up, material);
    const float water = terrain->getWaterLevel(position.x, position.z);
    const float lodHeight = mobile->getLodHeight();
    Vec3 right;
#if DEDICATED && !defined(_MSC_VER)
    if (wide(water)-wide(lodHeight)>wide(height))
#else
    if (water - lodHeight > height)
#endif
    {
#if DEDICATED && !defined(_MSC_VER)
        position.y=bf2x87::store(wide(mobile->getLodHeight())+wide(water));
#else
        position.y = mobile->getLodHeight() + water;
#endif
        up.x = 0.0f;
        up.y = 1.0f;
        up.z = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
        right=medium_arithmetic::cross(up,forward);
#else
        right = infantry_detail::crossInline(up, forward);
#endif
    }
    else
    {
        LocalBoundingBox* const bounds = const_cast<LocalBoundingBox*>(physical->getLocalBoundingBox());
#if DEDICATED && !defined(_MSC_VER)
        position.y=bf2x87::store(wide(.5f)*wide(bounds->getSize().y)+wide(height));
#else
        position.y = 0.5f * bounds->getSize().y + height;
#endif
#if DEDICATED && !defined(_MSC_VER)
        right=medium_arithmetic::crossNormal(up,forward,false);
#else
        right = infantry_detail::crossInline(up, forward);
        vehiclecontrol::normalizeVec3(right);
#endif
#if DEDICATED && !defined(_MSC_VER)
        forward=medium_arithmetic::crossNormal(right,up,true);
#else
        forward = infantry_detail::crossInline(right, up);
        vehiclecontrol::normalizeVec3(forward);
#endif
    }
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
