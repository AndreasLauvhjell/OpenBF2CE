// Boat movement plan entry.

// static init: ELF 0x2B31E0 (__tcf_0 0x2B3240, _GLOBAL__I 0x2B3270): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"

#include "EntryBoatMoveToDirection.h"

#include "ControlFunctions.h"
#include "VehicleControlInline.h"
#include "../AIUtils/TickArithmetic.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAMoveToDirection.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2B2660 (C1; C2 0x2B2640).
EntryBoatMoveToDirection::EntryBoatMoveToDirection()
{
}

// ELF 0x2B26A0 (D1; D2 0x2B2680, D0 0x2B26C0).
EntryBoatMoveToDirection::~EntryBoatMoveToDirection()
{
}

// ELF 0x2B3290.
int EntryBoatMoveToDirection::getTargetId()
{
    return 8;
}

// ELF 0x2B2700.
bool EntryBoatMoveToDirection::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using R=bf2x87::Real;
    InformationManager* const manager=informationManager;
#endif
    BAPAMoveToDirection* const moveTo = static_cast<BAPAMoveToDirection*>(script);
    Vec2 position = {0.0f, 0.0f};
    Vec2 facing = {0.0f, 0.0f};
    Vec2 normal = {0.0f, 0.0f};
    Vec2 point = {0.0f, 0.0f};
    Vec2 targetFacing = {0.0f, 0.0f};
    Vec2 targetNormal = {0.0f, 0.0f};
    Information* const info =
#if DEDICATED && !defined(_MSC_VER)
        manager->getInformation(bot->getCurrentEquipment());
#else
        informationManager->getInformation(bot->getCurrentEquipment());
#endif
    if (!info)
    {
        done = true;
        ok = false;
        return true;
    }
    if (moveTo->isFinished(bot))
    {
        done = true;
        ok = true;
        return true;
    }
    done = false;
    const Mat4 transformation = info->getTransformation();
    const Vec3 forward = {transformation.m[8], transformation.m[9], transformation.m[10]};
    const Vec3 position3 = info->getPosition();
#if DEDICATED && !defined(_MSC_VER)
    const float magnitude = bf2x87::store(info->getMobile()->getSpeedMagnitude()); // ELF 002B2A19
#else
    const float magnitude = info->getMobile()->getSpeedMagnitude();
#endif
    const Vec3& speed = info->getMobile()->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const R speedDot=tick_arithmetic::forward(speed,forward);
#else
    const float speedDot = forward.x * speed.x + forward.y * speed.y + forward.z * speed.z;
#endif
    const float sign = speedDot > 0.0f ? 1.0f : (speedDot < 0.0f ? -1.0f : 0.0f);
#if DEDICATED && !defined(_MSC_VER)
    const float signedSpeed=bf2x87::store(wide(sign)*wide(magnitude));
#else
    const float signedSpeed = sign * magnitude;
#endif
    const float radius = info->getMobile()->getTurnRadius();
    // The shipped caller stores only al and continues regardless of the update result.
    ok = static_cast<unsigned char>(moveTo->update(point, done)) != 0;
    vec3ToVec2XZ(position3, position);
    vec3ToVec2XZ(forward, facing);
    vec3ToVec2XZ(moveTo->m_direction, targetFacing);
    getNormal(facing, normal);
#if DEDICATED && !defined(_MSC_VER)
    tick_arithmetic::carNormal(normal);
    getNormal(targetFacing,targetNormal);
    tick_arithmetic::carNormal(targetNormal);
    const R x=(wide(radius)*wide(targetNormal.x)+wide(point.x))
             -(wide(radius)*wide(normal.x)+wide(position.x));
    const R y=(wide(radius)*wide(targetNormal.y)+wide(point.y))
             -(wide(radius)*wide(normal.y)+wide(position.y));
    Vec2 direction={bf2x87::store(x),bf2x87::store(y)};
    const R length=bf2x87::rootFloat(x*x+y*y);
    if (length>wide(1e-05f)) {
        const R inverse=wide(1)/length;
        direction.x=bf2x87::store(wide(direction.x)*inverse);
        direction.y=bf2x87::store(inverse*wide(direction.y));
    }
#else
    vehiclecontrol::normalizeVec2(normal);
    getNormal(targetFacing, targetNormal);
    vehiclecontrol::normalizeVec2(targetNormal);
    Vec2 direction = {(radius * targetNormal.x + point.x) - (radius * normal.x + position.x),
                      (radius * targetNormal.y + point.y) - (radius * normal.y + position.y)};
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y);
    if (length > 1e-05f)
    {
        const float inverse = 1.0f / length;
        direction.x *= inverse;
        direction.y *= inverse;
    }
#endif
    const auto clampCos = [](float value) {
        if (value < -1.0f) return -1.0f;
        if (value > 1.0f) return 1.0f;
        return value;
    };
    float targetAngle = 0.0f;
    if (length <
#if DEDICATED && !defined(_MSC_VER)
        wide(radius)*wide(.2f)
#else
        radius * 0.2f
#endif
    )
        moveTo->unimplementedDirectionSlot11(2);
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        const float argument=bf2x87::store(tick_arithmetic::clamp(tick_arithmetic::dot2(direction,normal)));
        R angle=bf2x87::libAcosf(argument)-wide(1.5707964f); // ELF 002B2D97
        if (wide(0)>tick_arithmetic::dot2(direction,facing))
            angle=wide(tick_arithmetic::sign(angle))*wide(3.1415927f)-angle;
        targetAngle=bf2x87::store(angle);
#else
        targetAngle = std::acos(clampCos(direction.x * normal.x + direction.y * normal.y)) - 1.5707964f;
        if (direction.x * facing.x + direction.y * facing.y < 0.0f)
        {
            const float angleSign = targetAngle > 0.0f ? 1.0f : (targetAngle < 0.0f ? -1.0f : 0.0f);
            targetAngle = angleSign * 3.1415927f - targetAngle;
        }
#endif
        if (moveTo->unimplementedDirectionSlot10() == 1 || std::fabs(targetAngle) < 0.18325958f)
            moveTo->unimplementedDirectionSlot11(1);
        else
            targetAngle = -1.5707964f;
    }
    const float maximum = info->getMobile()->getMaxSpeed();
    info->getMobile()->getVehicleNumber();
    io::PlayerInput* const input = bot->getInput();
    float turnInput = (input->mappingFlags & 1ULL) ? input->inputs[0] : 0.0f;
    float throttle = (input->mappingFlags & 8ULL) ? input->inputs[3] : 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    const Vec2 previous={moveTo->m_state68.y,moveTo->m_state68.z};
    const float previousArgument=bf2x87::store(tick_arithmetic::clamp(tick_arithmetic::dot2(normal,previous)));
    updateAngle(targetAngle,bf2x87::store(bf2x87::libAcosf(previousArgument)-wide(1.5707964f)), // ELF 002B2F57
                turnInput,1,1,1.5f);
#else
    const float previousDot = normal.x * moveTo->m_state68.y + normal.y * moveTo->m_state68.z;
    updateAngle(targetAngle, std::acos(clampCos(previousDot)) - 1.5707964f, turnInput, 1.0f, 1.0f, 1.5f);
#endif
    updateLinear(maximum, signedSpeed, moveTo->m_state68.x, throttle, -1.0f, 1.0f, 1.0f);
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
