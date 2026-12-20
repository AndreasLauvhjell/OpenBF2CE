// Interception and steering towards a moving target. Evidence: libaidll.so 1.5.3153 (ia-32).

#include "BAPARunOverObject.h"

#include "BAPActionInline.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIPlanInterpreter/CarControl.h"
#include "../AIUtils/RunOverArithmetic.h"
#include "../AIUtils/TickArithmetic.h"
#include "../Main/IAIPathfinding.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
// static init: ELF 0x1DFB40 (__tcf_0 0x1DFBA0, _GLOBAL__I 0x1DFBD0): <iostream>'s Init object only.
#include <iostream>

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x1DF470 (C1; C2 0x1DF410). BAPStatement() (controls 0), then the members.
BAPARunOverObject::BAPARunOverObject(unsigned int object, unsigned long long controls, int patternId)
{
    m_object = object;
    m_controls18 = controls;
    m_patternId = patternId;
}

// ELF 0x1DFBF0 (D1; D0 0x1DFC30): base only.
BAPARunOverObject::~BAPARunOverObject()
{
}

// ELF 0x1DF4D0. Without the bot's equipment it returns false and
// leaves ok = true, done = false. Without the target's information, or when IAIPathfinding +0x8C
// finds no clear line from the bot's last valid position to the target's (for the bot's vehicle
// number), it is done. Otherwise the intercept point is the target's position advanced by its
// velocity over the bot's travel time, refined once; the car steers at it with speed 50 through
// CarControl::controlTowardsDirection, the angle measured from the bot's normalised XZ facing.
// Shipped quirks kept: the target's mobile part is used unchecked, the bot's speed is not tested
// against zero, the trace's hit point is unused.
bool BAPARunOverObject::execute(Bot* bot, bool& ok, bool& done)
{
    ok = true;
    done = false;
    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    if (!equipment)
        return false;
    IPIMobile* const mobile = equipment->getMobile();
    IPIPhysical* const physical = equipment->getPhysical();
    Information* const target = informationManager->getInformation(m_object);
    if (!target)
    {
        done = true;
        return true;
    }
    IPIMobile* const targetMobile = target->getMobile();
    const IPIMobile::ValidPos& targetValid = targetMobile->getLastValidPosition(mobile->getVehicleNumber());
    const IPIMobile::ValidPos& ownValid = mobile->getLastValidPosition();
    Vec3 hit;
    hit.x = 0.0f;
    hit.y = 0.0f;
    hit.z = 0.0f;
    unsigned int polygon;
    IAIPathfinding* const pathfinding = IAIPathfinding::instance;
    const int equipmentType = equipment->getUnit()->getEquipmentType();
    if (!pathfinding->trace(ownValid.polygon, ownValid.island, mobile->getVehicleNumber(),
                                         ownValid.position, targetValid.position, hit, polygon, equipmentType,
                                         -1, 0.0f, 5, 0))
    {
        done = true;
        return true;
    }

    const Vec3& own = equipment->getPosition();
    const Vec3& at = target->getPosition();
#if DEDICATED && !defined(_MSC_VER)
    const float distance = run_over_arithmetic::distance(at,own);
#else
    const float dx = at.x - own.x;
    const float dy = at.y - own.y;
    const float dz = at.z - own.z;
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 001DF788..001DF792: divide by the live magnitude, then spill both values.
    const CoordinateScalar liveSpeed = mobile->getSpeedMagnitude();
    const float speed = bf2x87::store(liveSpeed);
    const float time = bf2x87::store(bf2x87::wide(distance) / bf2x87::wide(liveSpeed));
#else
    const float speed = mobile->getSpeedMagnitude();
    const float time = distance / speed;
#endif
    const Vec3& velocity = targetMobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const float refinedTime=run_over_arithmetic::refine(at,own,velocity,time,speed);
#else
    Vec3 predicted;
    predicted.x = at.x + time * velocity.x;
    predicted.y = at.y + time * velocity.y;
    predicted.z = at.z + time * velocity.z;
    const float px = predicted.x - own.x;
    const float py = predicted.y - own.y;
    const float pz = predicted.z - own.z;
    const float refinedTime = std::sqrt(pz * pz + px * px + py * py) / speed;
#endif
    const Vec3& velocity2 = targetMobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 toIntercept=run_over_arithmetic::direction(at,own,velocity2,refinedTime);
#else
    Vec3 intercept;
    intercept.x = refinedTime * velocity2.x + at.x;
    intercept.y = refinedTime * velocity2.y + at.y;
    intercept.z = refinedTime * velocity2.z + at.z;
    Vec3 toIntercept;
    toIntercept.x = intercept.x - own.x;
    toIntercept.y = intercept.y - own.y;
    toIntercept.z = intercept.z - own.z;
#endif
    Vec2 direction;
    direction.x = 0.0f;
    direction.y = 0.0f;
    vec3ToVec2XZ(toIntercept, direction);

    Vec2 normal;
    normal.x = 0.0f;
    normal.y = 0.0f;
    Vec2 facing;
    facing.x = 0.0f;
    facing.y = 0.0f;
    vec3ToVec2XZ(equipment->getFaceing(), facing);
#if DEDICATED && !defined(_MSC_VER)
    // ELF 001DF968..001DFAB4: live unit test, stored-square zero test, live reciprocal.
    tick_arithmetic::carNormal(facing); // ELF SQRTF fallback 001DFABB
#else
    bapinline::normalize(facing);
#endif
    getNormal(facing, normal);
#if DEDICATED && !defined(_MSC_VER)
    const float angle=bf2x87::store(getSignedDiffAngleToDirWithNormal(facing,normal,direction)); // ELF 001DFA36
#else
    const float angle = getSignedDiffAngleToDirWithNormal(facing, normal, direction);
#endif
    ok = CarControl::controlTowardsDirection(equipment, equipment->getControlInfo(), mobile, physical, bot->getInput(),
                                             50.0f, 1.0f, angle, 1.0f, 1.0f) != 0;
    return true;
}

// ELF 0x1DFB30
BAPStatementType BAPARunOverObject::getId() const
{
    return BAPSTRunOverObject;
}

// ELF 0x1DFB20
bool BAPARunOverObject::hasDefault()
{
    return false;
}

} // namespace ai
} // namespace hfe
} // namespace dice
