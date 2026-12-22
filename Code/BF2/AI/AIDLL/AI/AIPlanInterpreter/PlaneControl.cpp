// Fixed-wing flight and attitude controls, recovered from libaidll.so.

// static init: ELF 0x2D0700 (__tcf_0 0x2D0760, _GLOBAL__I 0x2D0790): <iostream>'s Init object only.
#include <iostream>
#include "../../../../Platform/X87Compat.h" // [CHOSEN, not recovered] Native numeric backend policy.

#include "PlaneControl.h"
#include "../AIUtils/TickArithmetic.h"
#include "../AIUtils/MovementTickArithmetic.h"
#include "AerialArithmetic.h"
#include "../AIUtils/PlanArithmetic.h"
#include "../AIUtils/LibraryArgumentArithmetic.h"
#include "../AIUtils/PlaneArithmetic.h"

#include "ControlFunctions.h"
#include "VehicleControlInline.h"
#include "OpenBF2AiBotPlaneLookup.h"
// [CHOSEN, not recovered] personal mod: sortie log reads (behaviour, target, weapon)
#include "../AIBotBehaviour/BotBehaviour.h"
#include "../Main/BotBehaviourManager.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include <string>
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIPathFinding/AerialHeightMap/AerialHeightMap.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTerrain.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"   // [CHOSEN, not recovered] break-off clock
#include <cstdio>
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include <cmath>
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

namespace {
// [INFERRED] Local names for the inline vector/scalar operations in
// ELF 0x2CDB00, 0x2CE3C0, 0x2CE6D0 and 0x2CF9F0.
float clampPlane(float value, float minimum, float maximum)
{
    return value < minimum ? minimum : (value > maximum ? maximum : value);
}
#if DEDICATED && !defined(_MSC_VER)
bf2x87::Real clampPlaneLive(bf2x87::Real value, float minimum, float maximum)
{
    return bf2x87::quietGreater(bf2x87::wide(minimum), value) ? bf2x87::wide(minimum)
        : bf2x87::quietGreater(value, bf2x87::wide(maximum)) ? bf2x87::wide(maximum) : value;
}
#endif

float planeSign(float value)
{
    return value > 0.0f ? 1.0f : (value < 0.0f ? -1.0f : 0.0f);
}

float dotPlane(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 crossPlane(const Vec3& a, const Vec3& b)
{
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vec3 rotatePlane(const Mat4& matrix, const Vec3& value)
{
    return Vec3{matrix.m[0] * value.x + matrix.m[4] * value.y + matrix.m[8] * value.z,
                matrix.m[1] * value.x + matrix.m[5] * value.y + matrix.m[9] * value.z,
                matrix.m[2] * value.x + matrix.m[6] * value.y + matrix.m[10] * value.z};
}

Mat4 planeIdentity()
{
    Mat4 matrix = {};
    matrix.m[0] = matrix.m[5] = matrix.m[10] = matrix.m[15] = 1.0f;
    return matrix;
}

// [CHOSEN, not recovered] Personal mod (openbf2.sv.ai.bot.plane* flight switches, sortie log);
// defined above towardsDirection.
float planeFlightSwitch(int kind, Bot* bot);
float clampedProbeAltitude(Information* equipment, const Vec3& direction);
OpenBF2AiPlaneSortieStats::Entry* noteSortieControl(Bot* bot, Information* equipment,
                                                    io::PlayerInput* input, bool aiming);
void planeBreakOff(Bot* bot, Information* equipment, IPIMobile* mobile, const Mat4& transformation,
                   float heightError, float clearance, Vec3& direction);
bool towardsDirectionLevelled(const Vec3& wanted, float, io::PlayerInput* input,
                              const Mat4& transformation, float heightError, float clearance,
                              bool takingOff, const Vec3&, const Vec3&, const Vec3&,
                              IPIMobile* mobile, IPIControlInfo* controls, float throttle,
                              float speed, bool aiming, float levelOnPullUp,
                              OpenBF2AiPlaneSortieStats::Entry* log);

float planeMappedInput(io::PlayerInput* input, io::PlayerInputMap control)
{
    const int index = static_cast<int>(control);
    if (index < 64 && ((input->mappingFlags >> (static_cast<unsigned int>(index) & 63)) & 1ULL))
        return input->inputs[index];
    return 0.0f;
}

float planeImpulse(float value)
{
    if (value < 0.0f && value > -0.15f)
        return -0.15f;
    if (value > 0.0f && value < 0.15f)
        return 0.15f;
    return value;
}

#if DEDICATED && !defined(_MSC_VER)
float planeLogResponse(bf2x87::Real value)
{
    const bool negative = !(value >= bf2x87::wide(0));
    const float argument = plane_arithmetic::logArgument(value, negative);
    if (negative)
        // ELF 002CF593 (roll) / 002CF558 (turn): store, then flip the sign bit.
        return -bf2x87::libLog10fStored(argument); // ELF 002CF593 / 002CF558
    // ELF 002CF1C0 (roll) / 002CF1F2 (turn): the complete argument stores once.
    return bf2x87::libLog10fStored(argument); // ELF 002CF1F2 / 002CF1C0
}
#else
float planeLogResponse(float value)
{
    return value < 0.0f ? -std::log10(1.0f - value * 9.0f)
                        : std::log10(1.0f + value * 9.0f);
}
#endif
}

// ELF 0x2CDB00
bool PlaneControl::towardsPoint(Bot* bot, Information* equipment, Vec3 target, float,
                                const Vec3& previousForward, const Vec3& previousRight,
                                const Vec3& previousUp, float clearance, io::PlayerInput* input)
{
    IPIMobile* mobile = equipment->getMobile();
    IPIControlInfo* controls = equipment->getControlInfo();
    const Vec3 position = equipment->getPosition();
    const Vec3 velocity = mobile->getSpeed();
    Vec3 direction = {0.0f, 0.0f, 0.0f};
    const Mat4& transformation = equipment->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
    using bf2x87::wide;
    using bf2x87::store;
    using R=bf2x87::Real;
    const R dx=wide(transformation.m[12])-wide(target.x),dz=wide(transformation.m[14])-wide(target.z);
    const float horizontalDistanceSq=store(dx*dx+dz*dz); // ELF 002CDBD1
#else
    const float dx = transformation.m[12] - target.x;
    const float dz = transformation.m[14] - target.z;
    const float horizontalDistanceSq = dx * dx + dz * dz;
#endif
    if (horizontalDistanceSq < 10000.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        target.y=movement_tick_arithmetic::raisedHeight(target.y,AerialHeightMap::m_instance->getGroundHeight(target),
            clearance,transformation.m[13],horizontalDistanceSq);
#else
        const float ground = AerialHeightMap::m_instance->getGroundHeight(target) + clearance;
        const float floor = ground > transformation.m[13] ? ground : transformation.m[13];
        const float raised = (target.y - floor) * horizontalDistanceSq * 0.0001f + floor;
        if (raised > target.y)
            target.y = raised;
#endif
    }
    Vec3 prediction = velocity;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CDC16 keeps the magnitude live after its non-popping float store.
    const CoordinateScalar liveSpeed = mobile->getSpeedMagnitude();
    const float speed = bf2x87::store(liveSpeed);
    if (speed > 0.00001f)
    {
        const bf2x87::Real inverse = bf2x87::wide(1.0f) / bf2x87::wide(liveSpeed);
        prediction.x = bf2x87::store(bf2x87::wide(prediction.x) * inverse);
        prediction.y = bf2x87::store(bf2x87::wide(prediction.y) * inverse);
        prediction.z = bf2x87::store(bf2x87::wide(prediction.z) * inverse);
    }
#else
    const float speed = mobile->getSpeedMagnitude();
    if (speed > 0.00001f)
    {
        const float inverse = 1.0f / speed;
        prediction.x *= inverse;
        prediction.y *= inverse;
        prediction.z *= inverse;
    }
#endif
    // [CHOSEN, not recovered] planeLookAheadTime T > 0: the terrain probe is speed * T long instead of
    // vanilla's 100 m, and the steep test (-0.5 * length) and the horizontal probe scale with it.
    const float lookAheadTime = planeFlightSwitch(OpenBF2AiBotPlaneSettings::kLookAheadTime, bot);
    const float probeLength = lookAheadTime > 0.0f ? speed * lookAheadTime : 100.0f;
    const float steepLimit = lookAheadTime > 0.0f ? probeLength * -0.5f : -50.0f;
#if DEDICATED && !defined(_MSC_VER)
    prediction={store(wide(prediction.x)*wide(probeLength)),store(wide(prediction.y)*wide(probeLength)),store(wide(probeLength)*wide(prediction.z))};
#else
    prediction.x *= probeLength;
    prediction.y *= probeLength;
    prediction.z *= probeLength;
#endif
    const bool takingOff = !bot->isAirBorn();
#if DEDICATED && !defined(_MSC_VER)
    if (takingOff && equipment->getAltitude()>wide(50) && wide(speed)/wide(mobile->getMaxSpeed())>wide(.5f))
#else
    if (takingOff && equipment->getAltitude() > 50.0f && speed / mobile->getMaxSpeed() > 0.5f)
#endif
        bot->event_airborn();
    // [CHOSEN, not recovered] sortie log (read-only, no steering effect)
    OpenBF2AiPlaneSortieStats::Entry* const sortieLog = noteSortieControl(bot, equipment, input, false);
    // [CHOSEN, not recovered] planeLookAheadTime T > 0 only: the probe samples are clamped to the
    // AerialHeightMap grid (clampedProbeAltitude), so the longer probe cannot read height 0 or the
    // neighbouring row outside the grid. T = 0 keeps vanilla's unclamped Information::getAltitude.
    const bool clampProbe = lookAheadTime > 0.0f;
#if DEDICATED && !defined(_MSC_VER)
    float altitude;
    if (clampProbe)
        altitude = clampedProbeAltitude(equipment, prediction);
    else
        altitude=store(equipment->getAltitude(prediction)); // ELF 002CDCD0
#else
    float altitude = clampProbe ? clampedProbeAltitude(equipment, prediction) : equipment->getAltitude(prediction);
#endif
    if (prediction.y < steepLimit)
    {
        Vec3 horizontal = {velocity.x, 0.0f, velocity.z};
#if DEDICATED && !defined(_MSC_VER)
        tick_arithmetic::normal3(horizontal);
        horizontal={store(wide(horizontal.x)*wide(probeLength)),store(wide(horizontal.y)*wide(probeLength)),store(wide(probeLength)*wide(horizontal.z))};
#else
        vehiclecontrol::normalizeVec3(horizontal);
        horizontal.x *= probeLength;
        horizontal.y *= probeLength;
        horizontal.z *= probeLength;
#endif
#if DEDICATED && !defined(_MSC_VER)
        if (clampProbe)
        {
            const float clampedAltitude = clampedProbeAltitude(equipment, horizontal);
            if (!(clampedAltitude > altitude))
                altitude = clampedAltitude;
        }
        else
            altitude = plane_arithmetic::sampledAltitude(altitude, equipment->getAltitude(horizontal));
#else
        const float horizontalAltitude = clampProbe ? clampedProbeAltitude(equipment, horizontal)
                                                    : equipment->getAltitude(horizontal);
        if (!(horizontalAltitude > altitude))     // 0x2CDDEA..0x2CDDF4: unordered keeps the sample
            altitude = horizontalAltitude;
#endif
    }
    if (takingOff)
    {
        target = static_cast<BotMain*>(bot)->getTakeOffPosition();
        const Vec3& zero = Vec3::getZero();
#if DEDICATED && !defined(_MSC_VER)
        if (bf2x87::abs(wide(target.x)-wide(zero.x))<=wide(1.1920929e-07f)
            && bf2x87::abs(wide(target.y)-wide(zero.y))<=wide(1.1920929e-07f)
            && bf2x87::abs(wide(target.z)-wide(zero.z))<=wide(1.1920929e-07f))
#else
        if (std::fabs(target.x - zero.x) <= 1.1920929e-07f
            && std::fabs(target.y - zero.y) <= 1.1920929e-07f
            && std::fabs(target.z - zero.z) <= 1.1920929e-07f)
#endif
        {
            Vec3 forward = equipment->getFaceing();
            forward.y = 0.0f;
#if DEDICATED && !defined(_MSC_VER)
            tick_arithmetic::normal3(forward);
            target={store(wide(forward.x)*wide(500)+wide(position.x)),
                    store((wide(forward.y)*wide(500)+wide(position.y))+wide(200)),
                    store(wide(500)*wide(forward.z)+wide(position.z))};
#else
            vehiclecontrol::normalizeVec3(forward);
            target = Vec3{forward.x * 500.0f + position.x,
                          forward.y * 500.0f + position.y + 200.0f,
                          forward.z * 500.0f + position.z};
#endif
            static_cast<BotMain*>(bot)->setTakeOffPosition(target);
        }
    }
#if DEDICATED && !defined(_MSC_VER)
    const R tx=wide(target.x)-wide(position.x),ty=wide(target.y)-wide(position.y),tz=wide(target.z)-wide(position.z);
    direction={store(tx),store(ty),store(tz)};
    const float distance=store(bf2x87::rootFloat((ty*ty+tx*tx)+tz*tz)); // ELF 002CDE96..002CDEA8
#else
    direction = Vec3{target.x - position.x, target.y - position.y, target.z - position.z};
    const float distance = std::sqrt(dotPlane(direction, direction));
#endif
    if (distance > 0.0001f)
    {
#if DEDICATED && !defined(_MSC_VER)
        const R inverse=wide(1)/wide(distance);
        direction={store(wide(direction.x)*inverse),store(wide(direction.y)*inverse),store(inverse*wide(direction.z))};
#else
        const float inverse = 1.0f / distance;
        direction.x *= inverse;
        direction.y *= inverse;
        direction.z *= inverse;
#endif
    }
    else
    {
        const Mat4& current = equipment->getTransformation();
        direction = Vec3{current.m[8], current.m[9], current.m[10]};
    }
#if DEDICATED && !defined(_MSC_VER)
    const float heightError=store(wide(clearance)-wide(altitude));
#else
    const float heightError = clearance - altitude;
#endif
    IAITerrain* terrain = static_cast<IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    if (!takingOff && terrain->isInsideCombatArea(bot->getPlayer()))
    {
        bool reverse = direction.y < -0.7f;
        if (!reverse && horizontalDistanceSq < 250000.0f)
        {
            const Mat4& current = equipment->getTransformation();
#if DEDICATED && !defined(_MSC_VER)
            reverse=wide(.5f)>(wide(current.m[9])*wide(direction.y)+wide(direction.x)*wide(current.m[8]))+
                             wide(direction.z)*wide(current.m[10]);
#else
            reverse = direction.x * current.m[8] + current.m[9] * direction.y
                    + direction.z * current.m[10] < 0.5f;
#endif
        }
        if (reverse)
        { direction.x = -direction.x; direction.z = -direction.z; }
    }
    // [CHOSEN, not recovered] towardsDirection with the side's planeLevelOnPullUp (0 = vanilla).
    return towardsDirectionLevelled(direction, distance, input, transformation, heightError, clearance,
                             false, previousForward, previousRight, previousUp, mobile, controls,
                             1.0f, speed, false,
                             planeFlightSwitch(OpenBF2AiBotPlaneSettings::kLevelOnPullUp, bot), sortieLog);
}

// ELF 0x2CE3C0
bool PlaneControl::aimAtDirection(Bot* bot, Information* equipment, const Vec3& wanted,
                                  float distance, float throttle, float clearance,
                                  const Vec3& previousForward, const Vec3& previousRight,
                                  const Vec3& previousUp, io::PlayerInput* input)
{
    IPIMobile* mobile = equipment->getMobile();
    if (!mobile)
        return false;
    const Mat4& transformation = equipment->getTransformation();
    const Vec3& velocity = mobile->getSpeed();
#if DEDICATED && !defined(_MSC_VER)
    const float speed = plan_arithmetic::planeSpeed(velocity);
    auto lowest = bf2x87::wide(999999.0f);
#else
    const float speed = std::sqrt(dotPlane(velocity, velocity));
    float lowest = 999999.0f;
#endif
    for (int i = 0; i < 5; ++i)
    {
        const float step = static_cast<float>(i);
#if DEDICATED && !defined(_MSC_VER)
        const Vec3 sample = {aerial_arithmetic::sample(velocity.x,step,.25f,transformation.m[12]),
                             aerial_arithmetic::sample(velocity.y,step,.25f,transformation.m[13]),
                             aerial_arithmetic::sample(velocity.z,step,.25f,transformation.m[14])};
        const float previous = bf2x87::store(lowest);
        const float ground = AerialHeightMap::m_instance->getGroundHeight(sample);
        lowest = plan_arithmetic::planeMinimum(previous,sample.y,bf2x87::wide(ground));
#else
        const Vec3 sample = {step * velocity.x * 0.25f + transformation.m[12],
                             velocity.y * step * 0.25f + transformation.m[13],
                             velocity.z * step * 0.25f + transformation.m[14]};
        const float aboveGround = sample.y - AerialHeightMap::m_instance->getGroundHeight(sample);
        if (lowest > aboveGround)
            lowest = aboveGround;
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    const float heightError = plan_arithmetic::planeHeightError(clearance,lowest);
#else
    const float heightError = (clearance - lowest) + (clearance - lowest);
#endif
    IPIControlInfo* controls = equipment->getControlInfo();
    const bool takingOff = !bot->isAirBorn();
    Vec3 direction = wanted;
    if (takingOff)
    {
        direction.y = 0.3333f;
#if DEDICATED && !defined(_MSC_VER)
        if (equipment->getAltitude() > 50.0f
            && bf2x87::wide(speed) / bf2x87::wide(mobile->getMaxSpeed()) > bf2x87::wide(0.5f))
#else
        if (equipment->getAltitude() > 50.0f && speed / mobile->getMaxSpeed() > 0.5f)
#endif
            bot->event_airborn();
    }
    // [CHOSEN, not recovered] sortie log (read-only, no steering effect)
    OpenBF2AiPlaneSortieStats::Entry* const sortieLog = noteSortieControl(bot, equipment, input, true);
    // [CHOSEN, not recovered] planeBreakOffTime / planeBreakOffDist: an air attack run turns away
    // before it reaches its target (0 = vanilla).
    if (!takingOff)
        planeBreakOff(bot, equipment, mobile, transformation, heightError, clearance, direction);
    const Mat4& current = equipment->getTransformation();
    // [CHOSEN, not recovered] towardsDirection with the side's planeLevelOnPullUp (0 = vanilla).
    return towardsDirectionLevelled(direction, distance, input, current, heightError, clearance, takingOff,
                             previousForward, previousRight, previousUp, mobile, controls,
                             throttle, speed, true,
                             planeFlightSwitch(OpenBF2AiBotPlaneSettings::kLevelOnPullUp, bot), sortieLog);
}

// ELF 0x2CE6D0
bool PlaneControl::towardsDirection(const Vec3& wanted, float distance, io::PlayerInput* input,
                                    const Mat4& transformation, float heightError, float clearance,
                                    bool takingOff, const Vec3& previousForward,
                                    const Vec3& previousRight, const Vec3& previousUp,
                                    IPIMobile* mobile, IPIControlInfo* controls, float throttle,
                                    float speed, bool aiming)
{
    // [CHOSEN, not recovered] The recovered body lives in towardsDirectionLevelled; 0 = vanilla.
    return towardsDirectionLevelled(wanted, distance, input, transformation, heightError, clearance,
                                    takingOff, previousForward, previousRight, previousUp, mobile,
                                    controls, throttle, speed, aiming, 0.0f, 0);
}

namespace {
// [CHOSEN, not recovered] Personal mod: one bot jet flight switch for the bot's side
// (OpenBF2AiBotPlaneSettings; 0 = vanilla while the server has not published the block).
float planeFlightSwitch(int kind, Bot* bot)
{
    return openbf2plane::effective(kind, bot->getSide());
}

// [CHOSEN, not recovered] Personal mod: the AerialHeightMap ground height under `position`, or
// noAgl() for a level without a cached grid or a position outside it (getGroundHeight has no bounds
// check).
float sortieGridHeight(const Vec3& position)
{
    const AerialHeightMap* const grid = AerialHeightMap::m_instance;
    if (!grid || !grid->m_heights)
        return OpenBF2AiPlaneSortieStats::noAgl();
    const float cellX = (position.x - grid->m_origin.x) / grid->m_cellSize;
    const float cellZ = (position.z - grid->m_origin.y) / grid->m_cellSize;
    if (!(cellX >= 0.0f && cellZ >= 0.0f && cellX < static_cast<float>(grid->m_width)
          && cellZ < static_cast<float>(grid->m_height)))
        return OpenBF2AiPlaneSortieStats::noAgl();
    return AerialHeightMap::m_instance->getGroundHeight(position);
}

// [CHOSEN, not recovered] Personal mod (planeLookAheadTime > 0 only): InformationReal::getAltitude's
// probe walk (the start, then every tenth of `direction` after skipping the first tenth; the lowest
// height above the AerialHeightMap ground), with each sample's x/z clamped to the grid inset by half a
// cell, so a sample past the map edge reads the edge cell instead of height 0 or the neighbouring row.
// Without a cached grid it is the unclamped Information::getAltitude.
float clampedProbeAltitude(Information* equipment, const Vec3& direction)
{
    AerialHeightMap* const grid = AerialHeightMap::m_instance;
    if (!grid || !grid->m_heights || grid->m_width <= 0 || grid->m_height <= 0)
#if DEDICATED && !defined(_MSC_VER)
        return bf2x87::store(equipment->getAltitude(direction));
#else
        return equipment->getAltitude(direction);
#endif
    const float half = grid->m_cellSize * 0.5f;
    const float minX = grid->m_origin.x + half;
    const float minZ = grid->m_origin.y + half;
    const float maxX = grid->m_origin.x + static_cast<float>(grid->m_width) * grid->m_cellSize - half;
    const float maxZ = grid->m_origin.y + static_cast<float>(grid->m_height) * grid->m_cellSize - half;
    struct Sampler
    {
        AerialHeightMap* grid;
        float minX, minZ, maxX, maxZ;
        float altitude(const Vec3& probe) const
        {
            Vec3 clamped = probe;
            if (!(clamped.x >= minX)) clamped.x = minX;   // NaN reads the min edge
            if (!(clamped.x <= maxX)) clamped.x = maxX;
            if (!(clamped.z >= minZ)) clamped.z = minZ;
            if (!(clamped.z <= maxZ)) clamped.z = maxZ;
            return grid->getAltitude(clamped);
        }
    };
    const Sampler sampler = {grid, minX, minZ, maxX, maxZ};

    const float length = static_cast<float>(std::sqrt(
        static_cast<double>(direction.x) * direction.x +
        static_cast<double>(direction.y) * direction.y +
        static_cast<double>(direction.z) * direction.z));
    Vec3 probe = equipment->getPosition();
    float lowest = sampler.altitude(probe);
    const float stepX = static_cast<float>(direction.x * 0.1);
    const float stepY = static_cast<float>(direction.y * 0.1);
    const float stepZ = static_cast<float>(direction.z * 0.1);
    const double stepLength = length * 0.1;
    const float step = static_cast<float>(stepLength);
    float travelled = step;
    probe.x = static_cast<float>(static_cast<double>(stepX) + probe.x);
    probe.y = static_cast<float>(static_cast<double>(stepY) + probe.y);
    probe.z = static_cast<float>(static_cast<double>(stepZ) + probe.z);
    if (stepLength < length)
    {
        double next;
        do
        {
            probe.x = static_cast<float>(static_cast<double>(stepX) + probe.x);
            probe.y = static_cast<float>(static_cast<double>(stepY) + probe.y);
            probe.z = static_cast<float>(static_cast<double>(stepZ) + probe.z);
            const float altitude = sampler.altitude(probe);
            if (lowest >= altitude)
                lowest = altitude;
            next = static_cast<double>(travelled) + step;
            travelled = static_cast<float>(next);
        }
        while (next < length);
    }
    return lowest;
}

// [CHOSEN, not recovered] Personal mod: the firing target's kind for the sortie log.
const char* sortieTargetKind(Bot* bot)
{
    const unsigned int handle = bot->getFiringTarget();
    if (handle == 0xFFFFFFFFu || !informationManager)
        return "none";
    const Information* const target = informationManager->getInformation(handle);
    if (!target)
        return "none";
    return target->isOfType(ITAir) || target->isOfType(ITHelicopter) ? "air" : "ground";
}

// [CHOSEN, not recovered] Personal mod: one control tick of a bot jet for the server's sortie log
// (OpenBF2AiPlaneSortieStats). Read-only for the bot: it reads the bot's behaviour, firing target,
// position and fire input and writes only the log block. Returns the bot's entry for the control
// values written by towardsDirectionLevelled, or null outside the dedicated server or with no open
// sortie. `aiming` is true for aimAtDirection (PlaneAimAt), false for towardsPoint (PlaneMoveTo and
// PlaneMoveToObject). The name lookups run only when the behaviour or the plan changes.
OpenBF2AiPlaneSortieStats::Entry* noteSortieControl(Bot* bot, Information* equipment,
                                                    io::PlayerInput* input, bool aiming)
{
    typedef OpenBF2AiPlaneSortieStats Stats;
    Stats* const stats = openbf2plane::sortieStats();
    if (!stats)
        return 0;
    const int id = bot->getPlayerId();
    if (id < 0 || id >= Stats::kMaxPlayers)
        return 0;
    Stats::Entry& entry = stats->players[id];
    if (entry.sortieId == 0)
        return 0;

    const double now = stats->clock;
    const double gap = now - entry.controlTime;
    const float dt = entry.controlTime > 0.0 && gap > 0.0 && gap <= Stats::controlGap() ? static_cast<float>(gap)
                                                                                      : 0.0f;
    entry.controlTime = now;
    entry.controlDt = dt;
    if (entry.vehicle[0] == '-')
        Stats::copy(entry.vehicle, equipment->getName().c_str());

    const Vec3& position = equipment->getPosition();
    const IAITerrain* const ground = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
    const float agl = ground ? position.y - ground->getTerrainAltitude(position.x, position.z) : 0.0f;
    const bool airborne = bot->isAirBorn();
    entry.lastAgl = agl;
    entry.airborne = airborne;
    entry.ahm = sortieGridHeight(position);
    if (airborne && ground && agl < entry.minAgl)
        entry.minAgl = agl;

    // the AI's own behaviour name (BotMain::getActiveBehaviour, BotBehaviourManager::getBehaviourName)
    const BotBehaviour* const active = static_cast<BotMain*>(bot)->getActiveBehaviour();
    const int behaviourId = active ? active->getIndex() : -1;
    if (behaviourId + 1 != entry.behaviourIdPlus1)
    {
        entry.behaviourIdPlus1 = behaviourId + 1;
        std::string name("-");
        if (active && BotBehaviourManager::m_instance)
            name = BotBehaviourManager::m_instance->getBehaviourName(behaviourId);
        entry.behaviourKind = name == "Fire" ? 1 : (name == "Idle" ? 2 : 0);
        Stats::copy(entry.behaviour, name.empty() ? "-" : name.c_str());
    }
    if (airborne && entry.behaviourKind == 1)
        entry.attackSec += dt;
    else if (airborne && entry.behaviourKind == 2)
        entry.idleSec += dt;
    if (entry.plan[0] != (aiming ? 'a' : 'm'))
        Stats::copy(entry.plan, aiming ? "aimAt" : "moveTo");
    Stats::copy(entry.target, sortieTargetKind(bot));

    // the attack pass: a run of aimAtDirection ticks
    const int team = bot->getSide();
    if (aiming)
    {
        if (entry.passOpen && now - entry.passLastAim > Stats::passGap())
            stats->endPass(id, team, "timeout", "timeout");
        if (!entry.passOpen)
        {
            ++entry.passes;
            entry.passOpen = true;
            entry.passPulledUp = false;
            entry.passReleased = false;
            entry.passStart = now;
            entry.passStartAgl = agl;
            Stats::copy(entry.passTarget, entry.target);
        }
        entry.passLastAim = now;
        if (entry.altitudeHigh)
            entry.passPulledUp = true;
        if (!entry.passReleased && planeMappedInput(input, io::PIFire) > 0.0f)
        {
            entry.passReleased = true;
            entry.passReleaseTime = now;
            entry.passReleaseAgl = agl;
            Stats::copy(entry.passWeapon, "-");
            if (IPIArmament* const armament = equipment->getArmament())
                if (WeaponInfoManager::m_instance)
                    if (const WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(
                            armament->getWeapon(armament->getActiveWeapon())))
                        Stats::copy(entry.passWeapon, weapon->getName().c_str());
        }
    }
    else if (entry.passOpen)
        stats->endPass(id, team, "abort", entry.passPulledUp ? "pullUp" : "moveTo");
    return &entry;
}

// [CHOSEN, not recovered] Personal mod: one bot's break-off state, indexed by player id (AIDLL-local;
// not part of the shared sortie block).
struct PlaneBreakOffState
{
    bool active;                // the bot is flying a break-off
    unsigned int target;        // the firing target it broke off from
    double lastTime;            // game time of the last aim tick that looked at this state, 0 = none
    double until;               // game time at which the break-off ends at the latest
    double openingSince;        // game time since which the distance has been growing, 0 = closing
};

enum { kBreakOffPlayers = 256 };

/// A distance growing for this long (seconds) ends the break-off.
const double kBreakOffOpening = 0.5;

/// An aim tick after a gap longer than this (seconds) starts with no break-off.
const double kBreakOffGap = 1.0;

PlaneBreakOffState g_planeBreakOff[kBreakOffPlayers];

// [CHOSEN, not recovered] Personal mod (openbf2.sv.ai.bot.planeBreakOffTime / Dist / Hold): replaces the
// attack steering `direction` of aimAtDirection while the bot breaks off from an air target.
// The firing target (Bot::getFiringTarget, which BBFire3d::initializeGenerator sets to the same handle
// the attack plan aims at) must be a jet or a helicopter (ITAir / ITHelicopter, as the sortie log's
// tgt=air). The bot breaks off when the two are closing and the distance is below
// max(planeBreakOffDist, closingSpeed * planeBreakOffTime). While it lasts the bot steers along its own
// forward with the line-of-sight component removed, plus half a unit up; when it is already pulling up
// from low altitude (the altitude factor of towardsDirection is above 0) along forward plus up. It ends
// after planeBreakOffHold seconds or once the distance has grown for kBreakOffOpening seconds, and the
// attack run resumes on the same target. With both trigger switches 0 nothing is read or changed.
void planeBreakOff(Bot* bot, Information* equipment, IPIMobile* mobile, const Mat4& transformation,
                   float heightError, float clearance, Vec3& direction)
{
    const int side = bot->getSide();
    const float triggerTime = openbf2plane::effective(OpenBF2AiBotPlaneSettings::kBreakOffTime, side);
    const float triggerDistance = openbf2plane::effective(OpenBF2AiBotPlaneSettings::kBreakOffDist, side);
    if (!(triggerTime > 0.0f) && !(triggerDistance > 0.0f))
        return;
    const int id = bot->getPlayerId();
    if (id < 0 || id >= kBreakOffPlayers || !informationManager || !CommonSingletonServer::m_iBFTimer)
        return;
    PlaneBreakOffState& state = g_planeBreakOff[id];
    const double now = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    const unsigned int handle = bot->getFiringTarget();
    if (state.lastTime <= 0.0 || now - state.lastTime > kBreakOffGap || now < state.lastTime
        || handle != state.target)
        state.active = false;
    state.lastTime = now;
    state.target = handle;

    Information* const target = handle != 0xFFFFFFFFu ? informationManager->getInformation(handle) : 0;
    const bool helicopter = target && target->isOfType(ITHelicopter);
    if (!target || !(helicopter || target->isOfType(ITAir)))
    {
        state.active = false;
        return;
    }

    const Vec3& own = equipment->getPosition();
    const Vec3& other = target->getPosition();
    Vec3 sight = {other.x - own.x, other.y - own.y, other.z - own.z};
    const float distance = std::sqrt(dotPlane(sight, sight));
    if (!(distance > 0.001f))
        return;
    const float inverse = 1.0f / distance;
    sight.x *= inverse;
    sight.y *= inverse;
    sight.z *= inverse;
    const Vec3& ownVelocity = mobile->getSpeed();
    Vec3 relative = {-ownVelocity.x, -ownVelocity.y, -ownVelocity.z};
    if (IPIMobile* const targetMobile = target->getMobile())
    {
        const Vec3& targetVelocity = targetMobile->getSpeed();
        relative.x += targetVelocity.x;
        relative.y += targetVelocity.y;
        relative.z += targetVelocity.z;
    }
    const float closing = -dotPlane(relative, sight);   // -d(distance)/dt

    // the same test as towardsDirection's altitude factor > 0 (heightError / (clearance - 10) > 0)
    const float ratio = heightError / (clearance - 10.0f);
    const bool low = ratio > 0.0f;

    if (state.active)
    {
        if (closing < 0.0f)
        {
            if (state.openingSince <= 0.0)
                state.openingSince = now;
        }
        else
            state.openingSince = 0.0;
        if (now >= state.until || (state.openingSince > 0.0 && now - state.openingSince >= kBreakOffOpening))
            state.active = false;
    }
    else if (closing > 0.0f)
    {
        const float timed = closing * triggerTime;
        const float limit = triggerDistance > timed ? triggerDistance : timed;
        if (distance < limit)
        {
            const float hold = openbf2plane::effective(OpenBF2AiBotPlaneSettings::kBreakOffHold, side);
            state.active = true;
            state.until = now + (hold > 0.0f ? hold : 0.0f);
            state.openingSince = 0.0;

            OpenBF2AiPlaneSortieStats* const stats = openbf2plane::sortieStats();
            if (stats)
            {
                stats->endPass(id, side, "breakOff", "breakOff");
                if (stats->logPlane)
                {
                    const IAITerrain* const ground = static_cast<const IAITerrain*>(CommonSingletonServer::m_iaiTerrain);
                    const float agl = ground ? own.y - ground->getTerrainAltitude(own.x, own.z) : 0.0f;
                    std::fprintf(stderr,
                                 "[AI plane] ev=breakOff t=%.1f p=%d team=%d veh=%s tgt=%s dist=%.0f closing=%.0f "
                                 "agl=%.0f mode=%s\n",
                                 stats->clock, id, side, equipment->getName().c_str(), helicopter ? "heli" : "jet",
                                 distance, closing, agl, low ? "climb" : "side");
                }
            }
        }
    }
    if (!state.active)
        return;

    const Vec3 forward = {transformation.m[8], transformation.m[9], transformation.m[10]};
    Vec3 away = forward;
    if (!low)
    {
        const float along = dotPlane(forward, sight);
        away = Vec3{forward.x - sight.x * along, forward.y - sight.y * along, forward.z - sight.z * along};
        if (!(dotPlane(away, away) > 1.0e-6f))
        {
            // flying straight at the target: turn to the level side of the line of sight
            away = Vec3{-sight.z, 0.0f, sight.x};
            if (!(dotPlane(away, away) > 1.0e-6f))
                away = Vec3{1.0f, 0.0f, 0.0f};
        }
        vehiclecontrol::normalizeVec3(away);
        away.y += 0.5f;
    }
    else
        away.y += 1.0f;
    vehiclecontrol::normalizeVec3(away);
    direction = away;
}

// ELF 0x2CE6D0 body. [CHOSEN, not recovered] Moved out of PlaneControl::towardsDirection to take
// levelOnPullUp (the side's planeLevelOnPullUp; towardsDirection has no bot), applied at the roll input.
bool towardsDirectionLevelled(const Vec3& wanted, float, io::PlayerInput* input,
                              const Mat4& transformation, float heightError, float clearance,
                              bool takingOff, const Vec3&, const Vec3&, const Vec3&,
                              IPIMobile* mobile, IPIControlInfo* controls, float throttle,
                              float speed, bool aiming, float levelOnPullUp,
                              OpenBF2AiPlaneSortieStats::Entry* log)
{
    static bool useAngle = true; // ELF .data 0x4BDD44; only read at 0x2CF088.
    const Vec3 up = {transformation.m[4], transformation.m[5], transformation.m[6]};
    const Vec3 right = {transformation.m[0], transformation.m[1], transformation.m[2]};
    const Vec3 forward = {transformation.m[8], transformation.m[9], transformation.m[10]};
    Vec3 direction = wanted;
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    plane_arithmetic::normalize(direction);
#else
    vehiclecontrol::normalizeVec3(direction);
#endif
    const Vec3 worldUp = {0.0f, 1.0f, 0.0f};
#if DEDICATED && !defined(_MSC_VER)
    Vec3 levelRight = plane_arithmetic::cross(worldUp, forward);
    plane_arithmetic::normalize(levelRight, true);
    const Vec3 levelUp = plane_arithmetic::cross(forward, levelRight);
    const bool behind = quietGreater(wide(0), library_argument_arithmetic::dotYXZ(forward, direction));
#else
    Vec3 levelRight = crossPlane(worldUp, forward);
    vehiclecontrol::normalizeVec3(levelRight);
    const Vec3 levelUp = crossPlane(forward, levelRight);
    const bool behind = dotPlane(forward, direction) < 0.0f;
#endif
    Mat4 inverse = planeIdentity();
    inverse.setInverse(transformation);
#if DEDICATED && !defined(_MSC_VER)
    const Vec3 rotation = plane_arithmetic::rotation(inverse, mobile->getRotationalSpeed());
    const float upright = plane_arithmetic::upright(up, levelUp);
    float bank = store(library_argument_arithmetic::dotYXZ(levelUp, right));
    const float altitudeFactor = plane_arithmetic::altitudeFactor(heightError, clearance);
#else
    const Vec3 rotation = rotatePlane(inverse, mobile->getRotationalSpeed());
    const float upright = dotPlane(up, levelUp);
    float bank = dotPlane(right, levelUp);
    const float ratio = heightError / (clearance - 10.0f);
    const float altitudeFactor = clampPlane(planeSign(ratio) * ratio * ratio, 0.0f, 1.0f);
#endif
    const float blend = 1.0f - altitudeFactor;
    float pitch = altitudeFactor + altitudeFactor;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CEC71..002CEC94: all four operations precede the climb store.
    const Real exponential = libExpf(plane_arithmetic::expArgument(speed)); // ELF 002CEC71
    const float climb = store(add(mul(div(sub(exponential, wide(1)), wide(9)), wide(-0.833f)), wide(0.333f)));
#else
    const float speedFraction = clampPlane(speed / 43.0f, 0.0f, 1.0f);
    const float exponential = std::exp(clampPlane((1.0f - speedFraction) * 2.302585125f, -10.0f, 10.0f));
    const float climb = ((exponential - 1.0f) / 9.0f) * -0.833f + 0.333f;
#endif
    const float maxClimb = controls->getMaxClimbAngle();
    const float climbLimit = clampPlane(climb, -1.0f, maxClimb);
#if DEDICATED && !defined(_MSC_VER)
    Real pitchLimit = plane_arithmetic::pitchLimit(levelUp.y, forward.y, climbLimit);
#else
    float pitchLimit = 1.0f;
    if (levelUp.y > 0.0f)
    {
        if (forward.y > 0.0f)
            pitchLimit = climbLimit < 0.0f ? (1.0f - levelUp.y) * climbLimit : climbLimit * levelUp.y;
        else
            pitchLimit = climbLimit / levelUp.y;
    }
#endif
    if (!(throttle > pitch))
        throttle = pitch;
#if DEDICATED && !defined(_MSC_VER)
    const Real wantedPitch = library_argument_arithmetic::dotYXZ(levelUp, direction);
#else
    const float wantedPitch = dotPlane(levelUp, direction);
#endif
    if (!(wantedPitch > pitchLimit))
        pitchLimit = wantedPitch;
#if DEDICATED && !defined(_MSC_VER)
    pitch = store(add(mul(pitchLimit, wide(blend)), wide(pitch))); // 002CEDAC
    Real yaw = wide(0);
    if (!takingOff) {
        const Real wantedYaw = library_argument_arithmetic::dotYXZ(levelRight, direction);
        yaw = behind ? (quietGreater(wantedYaw, wide(0)) ? wide(1)
            : quietGreater(wide(0), wantedYaw) ? wide(-1) : wide(0)) : wantedYaw;
    }
    if (aiming && pitch < 0 && quietGreater(library_argument_arithmetic::dotYXZ(forward, direction), wide(0.9f))
        && quietGreater(wide(0.1f), yaw)) {
        yaw = wide(store(yaw)); // 002CF733: this branch spills yaw across LOG10F.
        // ELF 002CF766..002CF7D3: clamp and negation precede the pitch store.
        pitch = store(-clampPlaneLive(libLog10f(library_argument_arithmetic::planePitchLogArgument(pitch)), 0.3f, 1.0f)); // ELF 002CF766
    }
#else
    pitch += pitchLimit * blend;
    float yaw = 0.0f;
    if (!takingOff)
    {
        const float wantedYaw = dotPlane(levelRight, direction);
        yaw = behind ? planeSign(wantedYaw) : wantedYaw;
    }
    if (aiming && pitch < 0.0f && dotPlane(forward, direction) > 0.9f && yaw < 0.1f)
        pitch = -clampPlane(
std::log10
(1.0f - pitch * 18.0f), 0.3f, 1.0f);
#endif
    bool climbClamped = false;   // [CHOSEN, not recovered] sortie log climbLimitSec only
    if (climbLimit < forward.y)
    {
#if DEDICATED && !defined(_MSC_VER)
        yaw = wide(store(yaw)); // 002CF6C8: the second conditional yaw spill.
        // ELF 002CF6D3..002CF706: live negation and selection before the pitch store.
        const Real limited = -libLog10f(library_argument_arithmetic::planeClimbLogArgument(forward.y, climbLimit)); // ELF 002CF6D3
        climbClamped = quietGreater(wide(pitch), limited);   // [CHOSEN, not recovered] sortie log only
        pitch = store(quietGreater(wide(pitch), limited) ? limited : wide(pitch));
#else
        const float limited = -std::log10(1.0f + (forward.y - climbLimit) * 9.0f);
        if (limited < pitch)
        {
            pitch = limited;
            climbClamped = true;
        }
#endif
    }
#if DEDICATED && !defined(_MSC_VER)
    pitch = store(clampPlaneLive(add(wide(pitch), clampPlaneLive(wide(rotation.x), -1, 1)), -1, 1));
    yaw = wide(store(clampPlaneLive(sub(yaw, mul(clampPlaneLive(wide(rotation.y), -1, 1), wide(0.1f))), -1, 1)));
#else
    pitch = clampPlane(pitch + clampPlane(rotation.x, -1.0f, 1.0f), -1.0f, 1.0f);
    yaw = clampPlane(yaw - clampPlane(rotation.y, -1.0f, 1.0f) * 0.1f, -1.0f, 1.0f);
#endif
    const float maxRoll = controls->getMaxRollAngle();
#if DEDICATED && !defined(_MSC_VER)
    const auto inputs = plane_arithmetic::controlInputs(up, right, levelRight, levelUp, upright, pitch, yaw);
    bank = plane_arithmetic::adjustedBank(upright, bank);
    // 002CF072/002CF07A: these inputs spill across ASINF.
    const float pitchInput = store(inputs.pitch), yawInput = store(inputs.yaw);
#else
    const float pitchInput = -(dotPlane(up, levelRight) * yaw + upright * pitch) * 4.0f;
    const float pitchBank = dotPlane(right, levelUp) * pitch;
    const float yawInput = pitchBank + pitchBank + dotPlane(right, levelRight) * yaw;
    if (upright < 0.0f)
        bank = planeSign(bank) * 2.0f - bank;
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 002CF083..002CF181: no angle, wanted-bank or sum spill before clamping.
    const Real angle = libAsinf(store(clampPlaneLive(yaw, -1, 1))); // ELF 002CF083
    const Real wantedBank = useAngle ? mul(angle, wide(3)) : add(yaw, yaw);
    const Real rollInput = add(mul(wide(clampPlane(rotation.z, -1.0f, 1.0f)), wide(0.5f)),
        add(wide(bank), clampPlaneLive(wantedBank, -maxRoll, maxRoll)));
    const float roll = planeImpulse(clampPlane(planeLogResponse(clampPlaneLive(rollInput, -1.0f, 1.0f)), -1.0f, 1.0f));
#else
    const float angle = std::asin(clampPlane(yaw, -1.0f, 1.0f));
    const float wantedBank = useAngle ? angle * 3.0f : yaw + yaw;
    // [CHOSEN, not recovered] planeLevelOnPullUp 1: the clamped wanted bank shrinks with the climb
    // demand (blend = 1 - altitudeFactor), so a low jet levels its wings and the elevator climbs.
    float clampedBank = clampPlane(wantedBank, -maxRoll, maxRoll);
    if (levelOnPullUp == 1.0f)
        clampedBank *= blend;
    // 0x2CF0F8 then 0x2CF14B: bank + clamped wanted bank first, then the half rotation added.
    const float rollInput = clampPlane(rotation.z, -1.0f, 1.0f) * 0.5f
                          + (bank + clampedBank);
    const float roll = planeImpulse(clampPlane(planeLogResponse(clampPlane(rollInput, -1.0f, 1.0f)), -1.0f, 1.0f));
#endif
    const float turn = planeImpulse(clampPlane(planeLogResponse(clampPlane(yawInput, -1.0f, 1.0f)), -1.0f, 1.0f));
    const float pitchOutput = clampPlane(clampPlane(pitchInput, -1.0f, 1.0f), -1.0f, 1.0f);
    const float throttleOutput = clampPlane(throttle, 0.0f, 1.0f);
    input->setInput(controls->getDriveThrottleControl(), throttleOutput);
    input->setInput(controls->getDrivePitchControl(), pitchOutput);
    input->setInput(controls->getDriveRollControl(), roll);
    input->setInput(controls->getDriveTurnControl(), turn);
    // [CHOSEN, not recovered] Personal mod: the values just set, for the server's sortie log only.
    if (log)
    {
        log->wantedBank = clampedBank;
        log->altitudeFactor = altitudeFactor;
        log->throttle = throttleOutput;
        log->stickPitch = pitchOutput;
        log->stickRoll = roll;
        const bool high = altitudeFactor > 0.5f;
        if (high && !log->altitudeHigh)
            ++log->pullUps;
        log->altitudeHigh = high;
        if (climbClamped)
            log->climbLimitSec += log->controlDt;
    }
    return true;
}
} // namespace

// ELF 0x2CF9F0
int PlaneControl::roll(float wantedRoll, float, io::PlayerInput* input, const Mat4& transformation,
                       float, bool takingOff, const Vec3& referenceForward,
                       const Vec3& referenceRight, const Vec3& referenceUp, const Vec3&,
                       const Vec3& previousRight, const Vec3& previousUp,
                       IPIControlInfo* controls, float throttle, bool left, bool& wrapped)
{
    Mat4 transpose = planeIdentity();
    float turnInput = planeMappedInput(input, controls->getDriveTurnControl());
    float pitchInput = planeMappedInput(input, controls->getDrivePitchControl());
    float rollInput = planeMappedInput(input, controls->getDriveRollControl());
    const Vec3 up = {transformation.m[4], transformation.m[5], transformation.m[6]};
    const Vec3 right = {transformation.m[0], transformation.m[1], transformation.m[2]};
    transpose.setTranspose(transformation);
    const float halfPi = 1.570796371f;
    const float pi = 3.141592741f;
    const float twoPi = 6.283185482f;
    const float firstPitch =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFCA7: the clamped wide dot stores at 002CFCA4.
        bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(up, referenceForward)), bf2x87::wide(halfPi))); // ELF 002CFCA7
#else
std::acos
(clampPlane(clampPlane(dotPlane(up, referenceForward), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
    // The second pitch sample uses the same current up vector, as shipped.
    const float secondPitch =
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFD10: the same current-up dot is recomputed before the call.
        bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(up, referenceForward)), bf2x87::wide(halfPi))); // ELF 002CFD10
#else
std::acos
(clampPlane(clampPlane(dotPlane(up, referenceForward), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
    const Vec3 worldUp = {0.0f, 1.0f, 0.0f};
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    const Vec3 localUp = {
        store(add(add(mul(wide(transpose.m[4]), wide(1)), mul(wide(transpose.m[0]), wide(0))), mul(wide(transpose.m[8]), wide(0)))),
        store(add(add(mul(wide(transpose.m[5]), wide(1)), mul(wide(transpose.m[1]), wide(0))), mul(wide(transpose.m[9]), wide(0)))),
        store(add(add(mul(wide(transpose.m[6]), wide(1)), mul(wide(transpose.m[2]), wide(0))), mul(wide(transpose.m[10]), wide(0))))};
#else
    const Vec3 localUp = rotatePlane(transpose, worldUp);
#endif
    const float elevation =
#if DEDICATED && !defined(_MSC_VER)
// ELF 002CFDCE: ASINF stores at 002CFDDA.
bf2x87::libAsinfStored // ELF 002CFDCE
#else
std::asin
#endif
(clampPlane(localUp.z, -1.0f, 1.0f));
    float pitchDemand;
    float pitchChange = 0.0f;
    float yawDemand = 0.0f;
    float yawChange = 0.0f;
    float rollDemand;
    float rollChange = 0.0f;
    if (takingOff)
    {
        throttle = 1.0f;
        const float maxClimb = controls->getMaxClimbAngle();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002D0273..002D02B0: both differences and the quotient are live at the clamp.
        const Real climb = div(sub(wide(maxClimb), wide(elevation)), sub(wide(1.00001f), bf2x87::abs(wide(right.y))));
        pitchDemand = -store(quietGreater(climb, wide(halfPi)) ? wide(halfPi) : climb);
#else
        float climb = (maxClimb - elevation) / (1.00001f - std::fabs(right.y));
        if (climb > halfPi)
            climb = halfPi;
        pitchDemand = -climb;
#endif
        float angle =
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002D02EC: subtract before the float store.
            bf2x87::store(bf2x87::sub(bf2x87::libAcosf(clampPlane(clampPlane(right.y, -1.0f, 1.0f), -1.0f, 1.0f)), bf2x87::wide(halfPi))); // ELF 002D02EC
#else
std::acos
(clampPlane(clampPlane(right.y, -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
        if (up.y < 0.0f)
            angle = planeSign(angle) * pi - angle;
        // 0x2D02FC/0x2D032C store the angle as the roll change, 0x2D0345 its negation as the demand.
        rollChange = angle;
        rollDemand = -angle;
        // The take-off arm leaves the caller's wrapped flag untouched.
    }
    else
    {
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFE0D..002CFE58: current pitch spills before the previous product is subtracted.
        pitchDemand = store(mul(wide(firstPitch), wide(up.y)));
        pitchChange = store(sub(wide(pitchDemand), mul(wide(previousUp.y), wide(secondPitch))));
        const Real liveYawDemand = mul(sub(wide(1), wide(up.y)), wide(firstPitch));
        yawDemand = store(liveYawDemand);
        yawChange = store(sub(liveYawDemand, mul(sub(wide(1), wide(previousUp.y)), wide(secondPitch))));
#else
        pitchDemand = firstPitch * up.y;
        pitchChange = pitchDemand - previousUp.y * secondPitch;
        yawDemand = (1.0f - up.y) * firstPitch;
        yawChange = yawDemand - (1.0f - previousUp.y) * secondPitch;
#endif
        float angle =
#if DEDICATED && !defined(_MSC_VER)
            // ELF 002CFEA6: the dot is clamped live before the argument store.
            bf2x87::store(bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(right, referenceUp)), bf2x87::wide(halfPi))); // ELF 002CFEA6
#else
std::acos
(clampPlane(clampPlane(dotPlane(right, referenceUp), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
#endif
#if DEDICATED && !defined(_MSC_VER)
        if (quietGreater(wide(0), library_argument_arithmetic::dotYXZ(referenceRight, right)))
#else
        if (dotPlane(referenceRight, right) < 0.0f)
#endif
            angle = twoPi - angle;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 002CFF55..002CFFB0: quadrant correction and subtraction from
        // the stored current angle precede the first result store.
        // 002CFF6C..002CFF8E: the quadrant test reads the unstored dot product.
        bf2x87::Real previous = bf2x87::sub(bf2x87::libAcosf(library_argument_arithmetic::clampedDotArgument(previousRight, referenceUp)), bf2x87::wide(halfPi)); // ELF 002CFF55
        const bf2x87::Real quadrant = bf2x87::add(bf2x87::add(
            bf2x87::mul(bf2x87::wide(previousRight.y), bf2x87::wide(referenceRight.y)),
            bf2x87::mul(bf2x87::wide(previousRight.x), bf2x87::wide(referenceRight.x))),
            bf2x87::mul(bf2x87::wide(previousRight.z), bf2x87::wide(referenceRight.z)));
        if (bf2x87::quietGreater(bf2x87::wide(0.0f), quadrant))
            previous = bf2x87::sub(bf2x87::wide(twoPi), previous);
        // 002CFFB0: FST keeps the change; the left turn's wrap test at 002CFFCA
        // reads that register, the right turn's (002D0218) the stored float.
        const bf2x87::Real liveRollChange = bf2x87::sub(bf2x87::wide(angle), previous);
        rollChange = bf2x87::store(liveRollChange);
#else
        float previous =
std::acos
(clampPlane(clampPlane(dotPlane(previousRight, referenceUp), -1.0f, 1.0f), -1.0f, 1.0f)) - halfPi;
        if (dotPlane(referenceRight, previousRight) < 0.0f)
            previous = twoPi - previous;
        rollChange = angle - previous;
#endif
        rollDemand = angle - wantedRoll;
#if DEDICATED && !defined(_MSC_VER)
        if (left ? bf2x87::quietGreater(bf2x87::wide(-pi), liveRollChange) : rollChange > pi)
#else
        if (left ? rollChange < -pi : rollChange > pi)
#endif
        {
            rollChange = left ? twoPi + rollChange : twoPi - rollChange;
            wrapped = true;
        }
        else
            wrapped = false;
    }
    const float pitchScale = controls->getPitchScale();
    const float pitchLookAhead = controls->getPitchLookAhead();
    const float pitchSensitivity = controls->getPitchSensitivity();
    updateAngle(pitchDemand, pitchChange, pitchInput, pitchSensitivity, pitchLookAhead, pitchScale);
    const float rollScale = controls->getRollScale();
    const float rollLookAhead = controls->getRollLookAhead();
    const float rollSensitivity = controls->getRollSensitivity();
    updateAngle(rollDemand, rollChange, rollInput, rollSensitivity, rollLookAhead, rollScale);
    if (takingOff)
        turnInput = 0.0f;
    else
    {
        const float yawScale = controls->getYawScale();
        const float yawLookAhead = controls->getYawLookAhead();
        const float yawSensitivity = controls->getYawSensitivity();
        updateAngle(yawDemand, yawChange, turnInput, yawSensitivity, yawLookAhead, yawScale);
    }
    input->setInput(controls->getDriveThrottleControl(), throttle);
    input->setInput(controls->getDrivePitchControl(), pitchInput);
    input->setInput(controls->getDriveRollControl(), rollInput);
    input->setInput(controls->getDriveTurnControl(), turnInput);
    return 1;
}

// ELF 0x2D03E0 (listing; Ghidra cross-check). On the ground (BotMain +0x1A4 isAirBorn false) and
// slower than 0.1 (IPIMobile +0x24, asked before `move` is tested), moving releases inputs 0, 2,
// 1 and 3. Look releases 4 and 5; trigger 8, 31, 14..30, 38, 37, 10, 32 and 47. The information
// is not null-tested. Returns 1.
int PlaneControl::resetControls(Bot* bot, Information* equipment, io::PlayerInput* input, bool move, bool look, bool trigger)
{
    IPIMobile* const mobile = equipment->getMobile();                     // +0x38
    if (!bot->isAirBorn() && mobile->getSpeedMagnitude() < 0.1f && move)
    {
        input->setInput(static_cast<io::PlayerInputMap>(0), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(2), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(1), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(3), 0.0f);
    }
    if (look)
    {
        input->setInput(static_cast<io::PlayerInputMap>(4), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(5), 0.0f);
    }
    if (trigger)
    {
        input->setInput(static_cast<io::PlayerInputMap>(8), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(31), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(14), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(15), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(16), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(17), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(18), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(19), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(20), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(21), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(22), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(23), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(24), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(25), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(26), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(27), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(28), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(29), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(30), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(38), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(37), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(10), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(32), 0.0f);
        input->setInput(static_cast<io::PlayerInputMap>(47), 0.0f);
    }
    return 1;
}

} // namespace ai
} // namespace hfe
} // namespace dice
