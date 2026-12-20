// Plane movement plan entry.

// static init: ELF 0x2C2950 (__tcf_0 0x2C29B0, _GLOBAL__I 0x2C29E0): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h"
#include "../AIUtils/LibraryArgumentArithmetic.h"
#include "../AIUtils/PlaneArithmetic.h"

#include "EntryPlaneMoveToDirection.h"

#include "ControlFunctions.h"
#include "VehicleControlInline.h"
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAMoveTo3dDirection.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../../../../Core/Debug.h"
#include "../../../../IO/Input/PlayerInput.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x2C0F60 (C1; C2 0x2C0F40).
EntryPlaneMoveToDirection::EntryPlaneMoveToDirection()
{
}

// ELF 0x2C0FA0 (D1; D2 0x2C0F80, D0 0x2C0FC0).
EntryPlaneMoveToDirection::~EntryPlaneMoveToDirection()
{
}

// ELF 0x2C2A00.
int EntryPlaneMoveToDirection::getTargetId()
{
    return 8;
}

// ELF 0x2C1000.
bool EntryPlaneMoveToDirection::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
    BAPAMoveTo3dDirection* const moveTo = static_cast<BAPAMoveTo3dDirection*>(script);
    Mat4 transform = {{1.0f, 0.0f, 0.0f, 0.0f,
                       0.0f, 1.0f, 0.0f, 0.0f,
                       0.0f, 0.0f, 1.0f, 0.0f,
                       0.0f, 0.0f, 0.0f, 1.0f}};
    Mat4 transpose = transform;
    io::PlayerInput* const input = bot->getInput();
    float yawInput = (input->mappingFlags & 1ULL) ? input->inputs[0] : 0.0f;
    float pitchInput = (input->mappingFlags & 2ULL) ? input->inputs[1] : 0.0f;
    float rollInput = (input->mappingFlags & 4ULL) ? input->inputs[2] : 0.0f;
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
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
        // shipped defect: the completed statement continues through the controls.
    }
    else
        done = false;
    transform = info->getTransformation();
    const Vec3 right = {transform.m[0], transform.m[1], transform.m[2]};
    const Vec3 up = {transform.m[4], transform.m[5], transform.m[6]};
    const Vec3 forward = {transform.m[8], transform.m[9], transform.m[10]};
    transpose.setTranspose(transform);
    const Vec3 position = info->getPosition();
    info->getMobile()->getSpeedMagnitude();
    Vec3 point = moveTo->m_target;
    const Vec3& speed = info->getMobile()->getSpeed();
    const Vec3 lookAhead = {speed.x * 10.0f, speed.y * 10.0f, speed.z * 10.0f};
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Real altitude = info->getAltitude(lookAhead);
    moveTo->m_currentAltitude = store(altitude); // 002C1541: FST, retain ST0 for subtraction.
    float heightError;
    point.y = plane_arithmetic::raisedTarget(moveTo->m_altitude, altitude, position.y, point.y, heightError);
#else
    const float altitude = info->getAltitude(lookAhead);
    moveTo->m_currentAltitude = altitude;
    const float heightError = moveTo->m_altitude - altitude;
    const float desiredHeight = heightError + position.y;
    point.y = desiredHeight > point.y ? desiredHeight : point.y;
#endif
    Vec2 position2, point2, forward2, targetDirection2, normal, targetNormal;
    vec3ToVec2XZ(position, position2);
    vec3ToVec2XZ(point, point2);
    vec3ToVec2XZ(forward, forward2);
    vec3ToVec2XZ(moveTo->m_direction, targetDirection2);
    getNormal(forward2, normal);
#if DEDICATED && !defined(_MSC_VER)
    plane_arithmetic::normalize2(normal);
#else
    vehiclecontrol::normalizeVec2(normal);
#endif
    getNormal(targetDirection2, targetNormal);
#if DEDICATED && !defined(_MSC_VER)
    plane_arithmetic::normalize2(targetNormal);
#else
    vehiclecontrol::normalizeVec2(targetNormal);
#endif
    const float radius = 80.0f;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002C1700..002C17C4: centre components store without popping;
    // the differences and their squared sum feed FSQRT without a float reload.
    Vec2 targetCentre, centreDifference;
    const Real centreDistance = plane_arithmetic::centreDistance(radius, targetNormal, point2,
        normal, position2, targetCentre, centreDifference);
#else
    const Vec2 targetCentre = {radius * targetNormal.x + point2.x, targetNormal.y * radius + point2.y};
    const Vec2 centreDifference = {targetCentre.x - (normal.x * radius + position2.x),
                                  targetCentre.y - (normal.y * radius + position2.y)};
    const float centreDistance = std::sqrt(centreDifference.x * centreDifference.x + centreDifference.y * centreDifference.y);
#endif
    const float pi = 3.1415927f;
    const float halfPi = 1.5707964f;
    const float twoPi = 6.2831855f;
    // [INFERRED] inline comparison shapes. The cosine clamp maps unordered input to -1.
    const auto clampUnit = [](float value) {
        return -1.0f > value ? -1.0f : (value > 1.0f ? 1.0f : value);
    };
    const auto clampCos = [](float value) {
        const float upper = value > 1.0f ? 1.0f : value;
        return upper > -1.0f ? upper : -1.0f;
    };
#if DEDICATED && !defined(_MSC_VER)
    using plane_arithmetic::cosineArgument;
    const auto unitArgument = [](Real value) {
        const Real lower = quietGreater(wide(-1), value) ? wide(-1) : value;
        return store(quietGreater(lower, wide(1)) ? wide(1) : lower);
    };
#endif
    Vec3 direction;
    float yawTarget;
    // shipped defect: the height slope uses world-position magnitude, not target distance.
    const auto perpendicular = [&]() {
#if DEDICATED && !defined(_MSC_VER)
        return Vec3{normal.x, plane_arithmetic::perpendicularSlope(point.y, position), normal.y};
#else
        return Vec3{normal.x, (point.y - position.y) /
            std::sqrt(position.x * position.x + position.y * position.y + position.z * position.z), normal.y};
#endif
    };
#if DEDICATED && !defined(_MSC_VER)
    if (quietGreater(mul(wide(radius), wide(0.075f)), centreDistance))
#else
    if (radius * 0.075f > centreDistance)
#endif
    {
        direction = perpendicular();
        moveTo->m_state = 2;
        yawTarget = halfPi;
        Debug(DebugTypeError, "AI/AIDLL/AI/AIPlanInterpreter/EntryPlaneMoveToDirection.cpp", 210, "")
            << "We don't think that we are using this code..., check yaw angle.";
    }
    else
    {
        float theta =
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002C2313: stored absolute Y divided by the live centre root.
            libAcosfStored(unitArgument(div(wide(std::fabs(centreDifference.y)), centreDistance))); // ELF 002C2313
#else
std::acos
(clampUnit(clampUnit(std::fabs(centreDifference.y) / centreDistance)));
#endif
        if (centreDifference.x < 0.0f)
            theta = twoPi - theta;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C2385..002C23FE: normal azimuth, wrap and comparison
        // consume the live result. The first azimuth has already spilled.
        Real normalTheta = libAcosf(clampUnit(clampUnit(normal.y))); // ELF 002C2385
        if (normal.x < 0.0f) normalTheta = sub(wide(twoPi), normalTheta);
        Real difference = sub(wide(theta), normalTheta);
        if (quietGreater(wide(0), difference)) difference = -difference;
        if (quietGreater(difference, wide(pi))) difference = sub(wide(twoPi), difference);
        else if (quietGreater(wide(0), difference)) difference = add(difference, wide(twoPi));
        if (moveTo->m_state == 1 || quietGreater(wide(0.18325958f), difference))
#else
        float normalTheta =
std::acos
(clampUnit(clampUnit(normal.y)));
        if (normal.x < 0.0f)
            normalTheta = twoPi - normalTheta;
        float difference = theta - normalTheta;
        if (difference < 0.0f)
            difference = -difference;
        if (difference > pi)
            difference = twoPi - difference;
        else if (difference < 0.0f)
            difference += twoPi;
        if (moveTo->m_state == 1 || 0.18325958f > difference)
#endif
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002C241B..002C24AE: X spills before COSF. Z's scratch
            // store does not pop it before subtracting the current position.
            const float turnX = store(sub(wide(targetCentre.x), mul(libSinf(theta), wide(radius)))); // ELF 002C241B
            const Real turnZ = sub(wide(targetCentre.y), mul(wide(radius), libCosf(theta))); // ELF 002C244B
            (void)store(turnZ);
            direction = {store(sub(wide(turnX), wide(position.x))),
                store(sub(wide(point.y), wide(position.y))), store(sub(turnZ, wide(position.z)))};
#else
            const float sine =
std::sin
(theta);
            const Vec3 turnPoint = {targetCentre.x - sine * radius, point.y,
                                    targetCentre.y - radius *
std::cos
(theta)};
            direction = {turnPoint.x - position.x, turnPoint.y - position.y, turnPoint.z - position.z};
#endif
            Vec2 direction2;
            vec3ToVec2XZ(direction, direction2);
#if DEDICATED && !defined(_MSC_VER)
            plane_arithmetic::normalize2(direction2);
            const Real dot = add(mul(wide(normal.x), wide(direction2.x)), mul(wide(direction2.y), wide(normal.y)));
#else
            vehiclecontrol::normalizeVec2(direction2);
            const float dot = normal.x * direction2.x + direction2.y * normal.y;
#endif
            yawTarget =
#if DEDICATED && !defined(_MSC_VER)
                // ELF 002C25CA: orbit heading result subtracts before storing.
                store(sub(libAcosf(cosineArgument(dot)), wide(halfPi))); // ELF 002C25CA
#else
std::acos
(clampCos(dot)) - halfPi;
#endif
#if DEDICATED && !defined(_MSC_VER)
            plane_arithmetic::normalize(direction);
#else
            vehiclecontrol::normalizeVec3(direction);
#endif
            moveTo->m_state = 1;
        }
        else
        {
            direction = perpendicular();
            yawTarget = halfPi;
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    plane_arithmetic::normalize(direction, true);
#else
    vehiclecontrol::normalizeVec3(direction);
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002C1A0B..002C1B61: subtractions precede the float stores;
    // rollChange also adds the stored current roll before spilling.
    float rollTarget = -store(sub(libAcosf(clampCos(right.y)), wide(halfPi))); // ELF 002C1A0B
#else
    float rollTarget = -(
std::acos
(clampCos(right.y)) - halfPi);
#endif
    const float yawChange =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C1A8A: the Y/X/Z dot clamps before its argument store.
        store(sub(libAcosf(cosineArgument(library_argument_arithmetic::dotYXZ(moveTo->m_forward, right))), wide(halfPi))); // ELF 002C1A8A
#else
std::acos
(clampCos(right.x * moveTo->m_forward.x + right.y * moveTo->m_forward.y + right.z * moveTo->m_forward.z)) - halfPi;
#endif
    const float rollChange =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C1ACE: recompute current roll before adding rollTarget.
        store(add(wide(rollTarget), sub(libAcosf(clampCos(right.y)), wide(halfPi)))); // ELF 002C1ACE
#else
        rollTarget + (
std::acos
(clampCos(right.y)) - halfPi);
#endif
    const float pitchChange =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C1B3C: the Y/X/Z dot clamps before its argument store.
        store(sub(libAcosf(cosineArgument(library_argument_arithmetic::dotYXZ(moveTo->m_forward, up))), wide(halfPi))); // ELF 002C1B3C
#else
std::acos
(clampCos(up.x * moveTo->m_forward.x + up.y * moveTo->m_forward.y + up.z * moveTo->m_forward.z)) - halfPi;
#endif
#if DEDICATED && !defined(_MSC_VER)
    // 002C1B53..002C1BE3: Z stays live through the ASINF argument clamp.
    const Real localZ = add(add(mul(wide(transpose.m[2]), wide(0)), mul(wide(transpose.m[6]), wide(1))),
        mul(wide(transpose.m[10]), wide(0)));
    const Vec3 localUp = {
        store(add(add(mul(wide(transpose.m[0]), wide(0)), mul(wide(transpose.m[4]), wide(1))), mul(wide(transpose.m[8]), wide(0)))),
        store(add(add(mul(wide(transpose.m[1]), wide(0)), mul(wide(transpose.m[5]), wide(1))), mul(wide(transpose.m[9]), wide(0)))), store(localZ)};
#else
    const Vec3 localUp = {transpose.m[0] * 0.0f + transpose.m[4] + transpose.m[8] * 0.0f,
                          transpose.m[1] * 0.0f + transpose.m[5] + transpose.m[9] * 0.0f,
                          transpose.m[2] * 0.0f + transpose.m[6] + transpose.m[10] * 0.0f};
#endif
    const float currentPitch =
#if DEDICATED && !defined(_MSC_VER)
// ELF 002C1BE6: the ASINF result stores at once.
        libAsinfStored(unitArgument(localZ)); // ELF 002C1BE6
#else
std::asin
(clampUnit(localUp.z));
#endif
    float pitchTarget;
    const auto dot = [](const Vec3& a, const Vec3& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    };
#if DEDICATED && !defined(_MSC_VER)
    if (quietGreater(wide(heightError), mul(wide(moveTo->m_altitude), wide(0.1f))))
#else
    if (heightError > moveTo->m_altitude * 0.1f)
#endif
    {
        pitchTarget = -(0.43633232f - currentPitch);
        yawTarget = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C21D9..002C21EA: subtract and divide before the store.
        pitchTarget = store(div(wide(pitchTarget), sub(wide(1.0001f), libSinf(rollTarget)))); // ELF 002C21D9
#else
        pitchTarget /= 1.0001f -
std::sin
(rollTarget);
#endif
    }
    else if (!(0.08726646f > std::fabs(yawTarget)))
    {
        if (!(0.21816616f > std::fabs(yawTarget)))
        {
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002C212F..002C20CC: ATANF is divided by the live absolute
            // up dot, scaled and added to the stored roll before spilling.
            const Real angle = libAtanf(store(library_argument_arithmetic::dotYXZ(direction, right))); // ELF 002C212F
            yawTarget = 0.0f;
            pitchTarget = -halfPi;
            Real upDot = add(add(mul(wide(direction.y), wide(up.y)), mul(wide(direction.x), wide(up.x))),
                mul(wide(direction.z), wide(up.z)));
            if (quietGreater(wide(0), upDot)) upDot = -upDot;
            rollTarget = store(add(mul(div(angle, upDot), wide(0.9f)), mul(wide(0.1f), wide(rollTarget))));
#else
            const float angle =
std::atan
(dot(direction, right));
            yawTarget = 0.0f;
            pitchTarget = -halfPi;
            const float upDot = dot(up, direction);
            const float absoluteUpDot = upDot < 0.0f ? -upDot : upDot;
            rollTarget = (angle / absoluteUpDot) * 0.9f + 0.1f * rollTarget;
#endif
        }
        else
        {
            const float angle =
#if DEDICATED && !defined(_MSC_VER)
                // ELF 002C1FE9: no product or partial-sum stores in the dot.
                store(sub(libAcosf(cosineArgument(library_argument_arithmetic::dotYXZ(direction, up))), wide(halfPi))); // ELF 002C1FE9
#else
std::acos
(clampCos(dot(direction, up))) - halfPi;
#endif
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002C202D..002C2064: the numerator is a stored float; the
            // denominator and selected quotient remain live until the store.
            const float numerator = -(0.43633232f - currentPitch);
            const Real pitch = div(wide(numerator), sub(wide(1.0001f), libSinf(rollTarget))); // ELF 002C202D
            pitchTarget = store(quietGreater(pitch, wide(angle)) ? pitch : wide(angle));
            const Real rightAngle = sub(libAcosf(cosineArgument(library_argument_arithmetic::dotYXZ(direction, right))), wide(halfPi)); // ELF 002C20AB
            rollTarget = store(add(mul(wide(rollTarget), wide(0.9f)), mul(rightAngle, wide(-0.1f))));
#else
            pitchTarget = -(0.43633232f - currentPitch) / (1.0001f -
std::sin
(rollTarget));
            pitchTarget = pitchTarget > angle ? pitchTarget : angle;
            const float rightAngle =
std::acos
(clampCos(dot(direction, right))) - halfPi;
            rollTarget = rightAngle * -0.1f + rollTarget * 0.9f;
#endif
        }
    }
    else
    {
        const float absoluteZ = direction.z < 0.0f ? -direction.z : direction.z;
        const float targetPitch =
#if DEDICATED && !defined(_MSC_VER)
// ELF 002C1C68: the first ATANF result stores before the second call.
            libAtanfStored(store(div(wide(direction.y), wide(absoluteZ)))); // ELF 002C1C68
#else
std::atan
(direction.y / absoluteZ);
#endif
        const float forwardAbsoluteZ = forward.z < 0.0f ? -forward.z : forward.z;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002C1C9E..002C1CBC: subtract the live second ATANF from the
        // stored first sample before the pitch-difference store.
        const float pitchDifference = store(sub(wide(targetPitch), libAtanf(store(div(wide(forward.y), wide(forwardAbsoluteZ)))))); // ELF 002C1C9E
        const float climb = 0.43633232f - currentPitch;
        const Real pitchLimit = add(mul(mul(sub(wide(1), libCosf(std::fabs(rollTarget))), wide(1.2f)), wide(halfPi)), wide(climb)); // ELF 002C1CDF
        pitchTarget = -store(quietGreater(pitchLimit, wide(pitchDifference)) ? wide(pitchDifference) : pitchLimit);
#else
        const float facingPitch =
std::atan
(forward.y / forwardAbsoluteZ);
        const float pitchDifference = targetPitch - facingPitch;
        const float pitchLimit = (1.0f -
std::cos
(std::fabs(rollTarget))) * 1.2f * halfPi + (0.43633232f - currentPitch);
        pitchTarget = -(pitchLimit > pitchDifference ? pitchDifference : pitchLimit);
#endif
#if DEDICATED && !defined(_MSC_VER)
        rollTarget = plane_arithmetic::signedSquare(rollTarget);
        yawTarget = plane_arithmetic::signedSquare(yawTarget);
#else
        const float rollSign = rollTarget > 0.0f ? 1.0f : (rollTarget < 0.0f ? -1.0f : 0.0f);
        rollTarget = rollSign * rollTarget * rollTarget;
        const float yawSign = yawTarget > 0.0f ? 1.0f : (yawTarget < 0.0f ? -1.0f : 0.0f);
        yawTarget = yawSign * yawTarget * yawTarget;
#endif
    }
    updateAngle(yawTarget, yawChange, yawInput, 1.0f, 1.0f, 1.5f);
    updateAngle(pitchTarget, pitchChange, pitchInput, -1.0f, 1.0f, 1.5f);
    updateAngle(rollTarget, rollChange, rollInput, -0.5f, 1.0f, 1.5f);
    io::PlayerInput* output = bot->getInput();
    if (output->mappingFlags & 1ULL)
        output->inputs[0] = yawInput;
    bot->getInput()->setInput(static_cast<io::PlayerInputMap>(1), pitchInput);
    bot->getInput()->setInput(static_cast<io::PlayerInputMap>(2), rollInput);
    bot->getInput()->setInput(static_cast<io::PlayerInputMap>(3), 1.0f);
    ok = true;
    moveTo->m_forward = forward;
    moveTo->m_up = up;
    moveTo->m_right = right;
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
