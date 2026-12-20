// EntryTankMoveToDirection (split out of BAPEntries.cpp by S0, bodies unchanged).

// static init: ELF 0x2C5110 (__tcf_0 0x2C5170, _GLOBAL__I 0x2C51A0): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"
#include "../AIUtils/LibraryArgumentArithmetic.h"
#include "../AIUtils/TickArithmetic.h"

#include "EntryTankMoveToDirection.h"

#include "ControlFunctions.h"
#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAMoveToDirection.h"
#include "../AIBotActionPlan/BAPCondition.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2C4760 (C1; C2 0x2C4740).
EntryTankMoveToDirection::EntryTankMoveToDirection()
{
}

// ELF 0x2C47A0 (D1; D2 0x2C4780, D0 0x2C47C0).
EntryTankMoveToDirection::~EntryTankMoveToDirection()
{
}

// ELF 0x2C51C0.
int EntryTankMoveToDirection::getTargetId()
{
    return 8;
}

// ELF 0x2C4800.
bool EntryTankMoveToDirection::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const auto normalize=[](Vec2& v) { tick_arithmetic::carNormal(v); };
#else
    const auto normalize=[](Vec2& v) { vehiclecontrol::normalizeVec2(v); };
#endif
    BAPAMoveToDirection* const moveTo = static_cast<BAPAMoveToDirection*>(script);
    Vec2 position = {0.0f, 0.0f};
    Vec2 direction = {0.0f, 0.0f};
    Vec2 normal = {0.0f, 0.0f};
    Vec2 facing = {0.0f, 0.0f};
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    if (!info)
    {
        done = true;
        ok = false;
        return true;
    }
    IAIObjectPhysical* const physical = info->getAIObject()->getPhysical();
    if (!physical->hasPhysicsEnabled())
        physical->enablePhysics(info->getSide());
    if (moveTo->isFinished(bot))
    {
        done = true;
        ok = true;
        return true;
    }
    done = false;
    vec3ToVec2XZ(info->getPosition(), position);
    const Vec3 face = info->getFaceing();
    vec3ToVec2XZ(face, facing);
    getNormal(facing, normal);
    normalize(normal);
#if DEDICATED && !defined(_MSC_VER)
    const float magnitude = store(info->getMobile()->getSpeedMagnitude()); // ELF 002C4A21
#else
    const float magnitude = info->getMobile()->getSpeedMagnitude();
#endif
    const Vec3 facing3 = info->getFaceing();
    const Vec3& speed = info->getMobile()->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const Real speedDot=tick_arithmetic::forward(speed,facing3);
#else
    const float speedDot = speed.x * facing3.x + speed.y * facing3.y + speed.z * facing3.z;
#endif
    const float sign = speedDot > 0.0f ? 1.0f : (speedDot < 0.0f ? -1.0f : 0.0f);
#if DEDICATED && !defined(_MSC_VER)
    const float signedSpeed=store(wide(sign)*wide(magnitude));
    const auto clampCos=[](Real value) {
        const Real upper=value>wide(1) ? wide(1) : value;
        return upper>wide(-1) ? upper : wide(-1);
    };
    Real targetAngle;
#else
    const float signedSpeed = sign * magnitude;
    const auto clampCos = [](float value) {
        const float upper = value > 1.0f ? 1.0f : value;
        return upper > -1.0f ? upper : -1.0f;
    };
    float targetAngle;
#endif
    float targetSpeed;
    if (moveTo->m_condition64->evaluate(bot))
    {
        vec3ToVec2XZ(moveTo->m_direction, direction);
        targetSpeed = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
        const Real dot=tick_arithmetic::dot2(direction,normal);
        const Real facingDot=tick_arithmetic::dot2(facing,direction);
#else
        const float dot = direction.x * normal.x + direction.y * normal.y;
        const float facingDot=facing.x * direction.x + facing.y * direction.y;
#endif
        if (facingDot > 0.0f)
            targetAngle =
#if DEDICATED && !defined(_MSC_VER)
                libAcosf(store(clampCos(dot)))-wide(1.5707964f); // ELF 002C4B31
#else
std::acos
(clampCos(dot)) - 1.5707964f;
#endif
        else
        {
            const auto clamped = clampCos(dot);
            const float directionSign = clamped > 0.0f ? 1.0f : (clamped < 0.0f ? -1.0f : 0.0f);
#if DEDICATED && !defined(_MSC_VER)
            targetAngle=wide(directionSign)*wide(1.5707964f);
#else
            targetAngle = directionSign * 1.5707964f;
#endif
        }
    }
    else
    {
        Vec2 point = {0.0f, 0.0f};
        ok = moveTo->update(point, done) != 0;
        if (!ok)
        {
            done = true;
            return true;
        }
#if DEDICATED && !defined(_MSC_VER)
        library_argument_arithmetic::tankDirection(point.x, point.y, position.x, position.y,
                                                   direction.x, direction.y);
        // ELF 002C4E47..002C4E70: the sign test sees the live subtraction;
        // the angle and its absolute copy then materialize as floats.
        using namespace bf2x87;
        const Real liveAngle = sub(libAcosf(library_argument_arithmetic::tankAcosArgument( // ELF 002C4E47
            direction.x, direction.y, normal.x, normal.y)), wide(1.5707964f));
        const float angleSign = quietGreater(liveAngle, wide(0)) ? 1.0f
            : (quietGreater(wide(0), liveAngle) ? -1.0f : 0.0f);
        targetAngle = liveAngle;
#else
        direction = {point.x - position.x, point.y - position.y};
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
        if (length > 1e-06f)
        {
            const float inverse = 1.0f / length;
            direction.x *= inverse;
            direction.y *= inverse;
        }
        targetAngle =
std::acos
(clampCos(direction.x * normal.x + direction.y * normal.y)) - 1.5707964f;
        const float angleSign = targetAngle > 0.0f ? 1.0f : (targetAngle < 0.0f ? -1.0f : 0.0f);
#endif
#if DEDICATED && !defined(_MSC_VER)
        const float absoluteAngle=std::fabs(store(targetAngle));
        const float firstDot=store(wide(facing.x)*wide(direction.x));
        const float facingDot=store(wide(facing.y)*wide(direction.y)+wide(firstDot));
#else
        const float absoluteAngle = targetAngle < 0.0f ? -targetAngle : targetAngle;
        const float facingDot = facing.x * direction.x + facing.y * direction.y;
#endif
        normalize(facing);
        if (absoluteAngle > 0.87266463f || facingDot < 0.0f)
#if DEDICATED && !defined(_MSC_VER)
            targetAngle=(wide(angleSign)*wide(0.017453292f))*wide(90);
        targetAngle=wide(store(targetAngle)); // ELF 002C4F70, across getMaxSpeed.
#else
            targetAngle = angleSign * 0.017453292f * 90.0f;
#endif
#if DEDICATED && !defined(_MSC_VER)
        const Real maximum=wide(info->getMobile()->getMaxSpeed());
        targetSpeed=store(wide(moveTo->m_maxSpeed)>maximum ? maximum : wide(moveTo->m_maxSpeed)); // ELF 002C4F98
#else
        const float maximum = info->getMobile()->getMaxSpeed();
        targetSpeed = moveTo->m_maxSpeed > maximum ? maximum : moveTo->m_maxSpeed;
#endif
        if (facingDot < 0.0f)
            targetSpeed = 0.0f;
    }
    io::PlayerInput* const input = bot->getInput();
    float turnInput = (input->mappingFlags & 1ULL) ? input->inputs[0] : 0.0f;
    float throttle = (input->mappingFlags & 8ULL) ? input->inputs[3] : 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    const Real facingDot=tick_arithmetic::dot2(facing,{moveTo->m_state68.y,moveTo->m_state68.z});
    const float previousAngle=libAcosfStored(store(clampCos(facingDot))); // ELF 002C4BDF
    updateAngle(store(targetAngle),previousAngle,turnInput,1.0f,1.0f,0.8f);
#else
    const float facingDot = facing.x * moveTo->m_state68.y + facing.y * moveTo->m_state68.z;
    updateAngle(targetAngle,std::acos(clampCos(facingDot)),turnInput,1.0f,1.0f,0.8f);
#endif
    updateLinear(targetSpeed, signedSpeed, moveTo->m_state68.x, throttle, -0.9f, 1.0f, 1.0f);
    moveTo->m_state68.y = facing.x;
    moveTo->m_state68.z = facing.y;
    moveTo->m_state68.x = signedSpeed;
    io::PlayerInput* const output = bot->getInput();
    if (output->mappingFlags & 1ULL)
        output->inputs[0] = turnInput;
    bot->getInput()->setInput(static_cast<io::PlayerInputMap>(3), throttle);
    ok = true;
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
