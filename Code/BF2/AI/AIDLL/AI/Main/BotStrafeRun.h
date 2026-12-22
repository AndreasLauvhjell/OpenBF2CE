// [CHOSEN, not recovered] Personal mod: StrafeRun for bot attack helicopters and jets.
//
// An attack aircraft (the vehicle's unit equipment type is "Helicopter" or "Plane"; transport
// helicopters are left out) whose pilot picks a ground target is on a strafe run for the next
// 4 s, refreshed on every urgency pass. While it is:
//   - target choice (BBFire3d::updateUrgencyWithTarget, pilot and gunner seats): land vehicles
//     count 2x, a soldier counts 1 + 0.5 per further sensed enemy soldier within 30 m (at most 3x),
//     and a ground target inside a control point the bot's side does not own counts 1.5x more;
//   - fire desire (BBFire3d urgency) is doubled for the pilot and every gunner of that vehicle;
//   - the attack plans (BBPFire3d, BBPHeliFire3d) allow 2x the weapon's aim deviation before they
//     fire, a heli fires its rate-limited weapons twice as often, and a held (burst) trigger keeps
//     firing 0.5 s after the aim leaves the tolerance, which lengthens the bursts;
//   - a jet approaches ground targets at 120 m instead of 200 m.
// Switch: BF2_BOTAIR_STRAFE=0 = retail (read once from the server environment).

#ifndef AI_AIDLL_AI_MAIN_BOTSTRAFERUN_H
#define AI_AIDLL_AI_MAIN_BOTSTRAFERUN_H

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "AISettingsInterfaces.h"
#include "CommonSingletonServer.h"
#include "InformationManager.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../AIStrategicEntity/AIStrategicObject.h"
#include "../AIStrategicEntity/AIStrategicObjectManager.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../Math/Vec3.h"
#include <sstream>

namespace dice {
namespace hfe {
namespace ai {
namespace strafe {

inline bool enabled()
{
    static int state = -1;
    if (state < 0)
    {
        const char* const value = std::getenv("BF2_BOTAIR_STRAFE");
        state = (value && std::strcmp(value, "0") == 0) ? 0 : 1;
    }
    return state == 1;
}

inline double now()
{
    return static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

// Strafe runs by vehicle (the primary object's handle) -> end time.
inline std::map<unsigned int, double>& runs()
{
    static std::map<unsigned int, double> table;
    return table;
}

// The vehicle a seat belongs to (the seat itself for the pilot's primary object).
inline Information* vehicleOf(Bot* bot)
{
    Information* const seat = informationManager->getInformation(bot->getCurrentEquipment());
    if (!seat)
        return 0;
    // Run 13: no strafe-start and no strafe-skip at all, so this never gave an aircraft. The seat's
    // primary object is not the aircraft here; prefer whichever of the two is an aircraft.
    if (seat->isOfType(ITAir))
        return seat;
    Information* const primary = informationManager->getInformation(seat->getPrimaryObject(bot->getSide()));
    if (primary && primary->isOfType(ITAir))
        return primary;
    return seat;
}

// Attack helicopters and jets only (unit equipment type "Helicopter" or "Plane").
inline bool isAttackAircraft(Information* vehicle)
{
    if (!vehicle || !vehicle->isOfType(ITAir) || !vehicle->getUnit())
        return false;
    IAISettings* const settings = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings);
    const int type = vehicle->getUnit()->getEquipmentType();
    if (type < 0)
        return false;
    // Run 12 had no strafe-start at all; accept every aircraft except transport helicopters.
    return settings->getVehicle(type) != "TransportHelicopter";
}

// The pilot chose `target`: start or refresh the vehicle's strafe run on a ground target.
inline void notePilotTarget(Bot* bot, unsigned int target)
{
    if (!enabled())
        return;
    Information* const vehicle = vehicleOf(bot);
    Information* const targetInfo = informationManager->getInformation(target);
    const char* skip = 0;
    if (!vehicle)
        skip = "noVehicle";
    else if (!targetInfo)
        skip = "noTarget";
    else if (!vehicle->isOfType(ITAir))
        skip = "notAircraft";
    else if (targetInfo->isOfType(ITAir))
        skip = "airTarget";
    else if (!isAttackAircraft(vehicle))
        skip = "transport";
    if (skip)
    {
        return;
    }
    double& end = runs()[vehicle->getHandle()];
    const double t = now();
    end = t + 4.0;
}

// Whether the bot's vehicle (pilot or gunner seat) is on a strafe run.
inline bool active(Bot* bot)
{
    if (!enabled())
        return false;
    Information* const vehicle = vehicleOf(bot);
    if (!vehicle)
        return false;
    std::map<unsigned int, double>::iterator it = runs().find(vehicle->getHandle());
    return it != runs().end() && it->second > now();
}

// Afterburner window (BF2_BOTAIR_BURNER): the 7 s after the vehicle's strafe run ended, and while
// a missile lock on the vehicle is seen plus 7 s (the flare action clears the lock status after
// about 1 s, so it is remembered here).
inline std::map<unsigned int, double>& lockSeen()
{
    static std::map<unsigned int, double> table;
    return table;
}

inline bool burnerActive(Bot* bot)
{
    Information* const vehicle = vehicleOf(bot);
    if (!vehicle)
        return false;
    const double t = now();
    const unsigned int handle = vehicle->getHandle();
    if (vehicle->getUnit() && vehicle->getUnit()->getMissileLockStatus() > 0)
        lockSeen()[handle] = t;
    std::map<unsigned int, double>::iterator lock = lockSeen().find(handle);
    if (lock != lockSeen().end() && t - lock->second < 7.0)
        return true;
    std::map<unsigned int, double>::iterator run = runs().find(handle);
    return run != runs().end() && t >= run->second && t - run->second < 7.0;
}

// Target weight for an attack aircraft seat (1 = retail). `primary` is the target's primary object.
inline float targetFactor(Bot* bot, Information* primary, const Vec3& targetPosition)
{
    if (!enabled() || !primary || primary->isOfType(ITAir) || !isAttackAircraft(vehicleOf(bot)))
        return 1.0f;
    float factor = 1.0f;
    if (primary->isOfType(ITSoldier))
    {
        int neighbours = 0;
        const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
        for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
        {
            Information* const other = informationManager->getInformation(it->second->m_handle);
            if (!other || other == primary || other->getSide() == bot->getSide() || !other->isOfType(ITSoldier))
                continue;
            const Vec3& p = other->getPosition();
            const float dx = p.x - targetPosition.x;
            const float dz = p.z - targetPosition.z;
            if (dx * dx + dz * dz < 30.0f * 30.0f)
                ++neighbours;
        }
        factor = 1.0f + 0.5f * static_cast<float>(neighbours);
        if (factor > 3.0f)
            factor = 3.0f;
    }
    else if (primary->getMobile())
    {
        factor = 2.0f;   // land vehicle
    }

    // Inside a control point the bot's side does not own.
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    for (std::vector<AIStrategicObject*>::const_iterator it = objects.begin(); it != objects.end(); ++it)
    {
        AIStrategicObject* const object = *it;
        if (!object || object->getType() != 0 || object->getSide() == bot->getSide())
            continue;
        Vec3 flag;
        float radius = 0.0f;
        if (!static_cast<AIStrategicArea*>(object)->getControlPointPosAndRadius(flag, radius))
            continue;
        const float reach = radius > 20.0f ? radius * 1.2f : 25.0f;
        const float dx = flag.x - targetPosition.x;
        const float dz = flag.z - targetPosition.z;
        if (dx * dx + dz * dz < reach * reach)
        {
            factor *= 1.5f;
            break;
        }
    }
    return factor;
}

} // namespace strafe
} // namespace ai
} // namespace hfe
} // namespace dice

#endif
