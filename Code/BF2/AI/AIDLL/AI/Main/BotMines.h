// [CHOSEN, not recovered] Personal mod: helpers for bot C4 detonation and bot claymore / AT mine
// placement at owned control points. Used by AIBotBehaviour/BBC4.cpp (decisions) and
// AIBotBehaviourPattern/BBPC4.cpp (plans); tuning in Core/OpenBF2BotMines.h.
//
// - kindOf: claymore and AT mine weapons are recognised by their weapon template name. The engine only
//   gives a weapon AI information when its template has an aiTemplate (GenericFireArm::init), so the
//   personal mod data adds one with all strengths 0 (Fire never picks them as guns).
// - enemiesNear: alive players of another side whose current vehicle (or soldier) is within a radius;
//   fixed-wing aircraft are skipped like SquadManager::friendliesCloseTo skips them.
// - claims: mines bots have placed or are walking to, per side and control point, so a flag gets at
//   most N of each kind, spaced apart, and two bots never pick the same spot. A claim counts for
//   openbf2.sv.ai.mines.lifeTime seconds (nothing reports a mine's detonation to the AI).
// - findSpot: a point on the soldier navmesh a random distance from the control point centre, biased
//   toward a neighbouring point that is not owned (where the enemy comes from), with a facing that
//   points away from the flag.
// - log: "[AI mine] ..." to stderr (the server log) while openbf2.sv.ai.mines.log is 1 (default 0)
//   and BF2_LOG_BOTS is not 0.

#ifndef AI_AIDLL_AI_MAIN_BOTMINES_H
#define AI_AIDLL_AI_MAIN_BOTMINES_H

#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "AIRandom.h"
#include "CommonSingletonServer.h"
#include "IAIPathfinding.h"
#include "InformationManager.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../../../AIInterface/BFKnowledge/IWeapon.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIStrategicEntity/AIStrategicArea.h"
#include "../AIStrategicEntity/AIStrategicObject.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayerFactory.h"
#include "../../../AIInterface/BFKnowledge/BFGame.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../../Core/OpenBF2BotMines.h"

namespace dice {
namespace hfe {
namespace ai {
namespace botmines {

enum MineKind
{
    MineNone     = 0,
    MineClaymore = 1,
    MineAt       = 2
};

inline const char* kindName(MineKind kind)
{
    return kind == MineClaymore ? "claymore" : (kind == MineAt ? "atmine" : "none");
}

inline bool logEnabled()
{
    static int env = -1;
    if (env < 0)
    {
        const char* const value = std::getenv("BF2_LOG_BOTS");
        env = (value && std::strcmp(value, "0") == 0) ? 0 : 1;
    }
    return env == 1 && openBf2BotMines->log;
}

inline void log(const std::string& line)
{
    if (!logEnabled())
        return;
    std::fprintf(stderr, "[AI mine] %s\n", line.c_str());
    std::fflush(stderr);
}

inline std::string fmt(const char* format, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return std::string(buffer);
}

inline double now()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

inline float random01()
{
    return static_cast<float>(static_cast<double>(AIRandom::m_instance->next()) * 2.3283064e-10);
}

inline float distanceSq(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

// Mine kind of a weapon, by its template name (case-insensitive).
inline MineKind kindOf(WeaponInfo* weapon)
{
    if (!weapon)
        return MineNone;
    std::string name = weapon->getName();
    for (std::string::size_type i = 0; i < name.size(); ++i)
        name[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
    if (name.find("claymore") != std::string::npos)
        return MineClaymore;
    if (name.find("at_mine") != std::string::npos || name.find("atmine") != std::string::npos)
        return MineAt;
    return MineNone;
}

// The first mine weapon with ammo in the armament, or 0. weaponIndex receives its armament index.
inline WeaponInfo* findMineWeapon(IPIArmament* armament, MineKind& kind, int& weaponIndex)
{
    kind = MineNone;
    weaponIndex = -1;
    if (!armament)
        return 0;
    std::vector<unsigned int>& weapons = armament->getWeapons();
    for (unsigned int i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        const MineKind k = kindOf(weapon);
        if (k != MineNone && weapon->getCurrentAmmo() > 0)
        {
            kind = k;
            weaponIndex = static_cast<int>(i);
            return weapon;
        }
    }
    return 0;
}

// Alive enemy players (another side than `side`) within radius of position. Returns the count and the
// closest one's name and distance.
inline int enemiesNear(const Vec3& position, float radius, int side, std::string& closestName, float& closest)
{
    int count = 0;
    closest = -1.0f;
    std::vector<int> ids;
    static_cast<const IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment)->getWorldPlayerIds(ids);
    IAIPlayerFactory* const factory = static_cast<IAIPlayerFactory*>(CommonSingletonServer::m_iaiPlayerFactory);
    for (std::vector<int>::iterator it = ids.begin(); it != ids.end(); ++it)
    {
        IAIPlayer* const player = factory->getPlayerFromId(*it);
        if (!player || player->getSide() == side || !player->getIsAlive())
            continue;
        IAIObject* const vehicle = player->getCurrentVehicle();
        if (!vehicle)
            continue;
        Information* const info = informationManager->getInformation(vehicle->getInformation(side));
        if (!info)
            continue;
        if (!info->isOfType(ITHelicopter) && info->isOfType(ITAir))
            continue;
        const float d2 = distanceSq(info->getPosition(), position);
        if (d2 < radius * radius)
        {
            ++count;
            const float d = std::sqrt(d2);
            if (closest < 0.0f || d < closest)
            {
                closest = d;
                closestName = player->getName();
            }
        }
    }
    return count;
}

struct Claim
{
    int      side;
    int      flag;      // AIStrategicObject::getIndex
    MineKind kind;
    Vec3     position;
    Vec3     facing;
    double   time;
    unsigned int bot;
    bool     placed;    // the bot fired the mine at the spot (else it is still walking there)
    int      ammo;      // the weapon's ammo when claimed; a drop means the mine was placed
    const char* rule;   // which rule placed it (spawn, route), for kills per rule
};

inline std::vector<Claim>& claims()
{
    static std::vector<Claim> list;
    return list;
}

inline void pruneClaims(double t)
{
    std::vector<Claim>& list = claims();
    for (std::vector<Claim>::iterator it = list.begin(); it != list.end();)
    {
        if (t - it->time > openBf2BotMines->mineLifeTime || t < it->time)   // a new round restarts the clock
            it = list.erase(it);
        else
            ++it;
    }
}

inline int claimCount(int side, int flag, MineKind kind)
{
    int n = 0;
    const std::vector<Claim>& list = claims();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].side == side && list[i].flag == flag && list[i].kind == kind)
            ++n;
    return n;
}

inline bool claimNear(const Vec3& position, float spacing)
{
    const std::vector<Claim>& list = claims();
    for (size_t i = 0; i < list.size(); ++i)
        if (distanceSq(list[i].position, position) < spacing * spacing)
            return true;
    return false;
}

// The bot's unplaced claim younger than 45 s (it is still walking there), or 0.
inline Claim* pendingClaim(unsigned int bot, double t)
{
    std::vector<Claim>& list = claims();
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].bot == bot && !list[i].placed && t - list[i].time < 45.0)
            return &list[i];
    return 0;
}

// Drops the bot's unplaced claims (it died, left the flag or gave up).
inline void dropPendingClaims(unsigned int bot)
{
    std::vector<Claim>& list = claims();
    for (std::vector<Claim>::iterator it = list.begin(); it != list.end();)
    {
        if (it->bot == bot && !it->placed)
            it = list.erase(it);
        else
            ++it;
    }
}

// Centre of a control point (getControlPointInfo for an area with a control point id, else its 2-D
// centre at the given height).
inline Vec3 flagCentre(AIStrategicObject* object, float height)
{
    Vec3 centre = { 0.0f, height, 0.0f };
    if (!object)
        return centre;
    AIStrategicArea* const area = static_cast<AIStrategicArea*>(object);
    float radius = 0.0f;
    bool active = false;
    if (static_cast<IAIGame*>(CommonSingletonServer::m_iaiGame)->getControlPointInfo(area->m_controlPointId, centre, radius, active))
        return centre;
    centre.x = area->m_centre.x;
    centre.y = height;
    centre.z = area->m_centre.y;
    return centre;
}

// Direction (unit, horizontal) from the flag toward a neighbour not owned by `side`, else toward any
// neighbour, else a random direction. `toward` receives the neighbour index or -1.
inline Vec3 enemyDirection(AIStrategicObject* object, const Vec3& centre, int side, int& toward)
{
    toward = -1;
    AIStrategicArea* const area = static_cast<AIStrategicArea*>(object);
    std::vector<AIStrategicObject*> candidates;
    for (size_t i = 0; i < area->m_neighbours.size(); ++i)
    {
        AIStrategicObject* const n = area->m_neighbours[i];
        if (n && n->getStatus(side) != StatusMap::Owned)
            candidates.push_back(n);
    }
    if (candidates.empty())
        candidates = area->m_neighbours;
    Vec3 dir = { 0.0f, 0.0f, 0.0f };
    if (!candidates.empty())
    {
        size_t pick = static_cast<size_t>(random01() * static_cast<float>(candidates.size()));
        if (pick >= candidates.size())
            pick = candidates.size() - 1;
        const Vec3 other = flagCentre(candidates[pick], centre.y);
        dir.x = other.x - centre.x;
        dir.z = other.z - centre.z;
        toward = candidates[pick]->getIndex();
    }
    float length = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    if (length < 0.01f)
    {
        const float a = random01() * 6.2831853f;
        dir.x = std::sin(a);
        dir.z = std::cos(a);
        length = 1.0f;
    }
    dir.x /= length;
    dir.z /= length;
    return dir;
}

// A navmesh spot between minDist and maxDist from the flag, toward the enemy side (+-40 degrees),
// spaced from every claim. facing receives a horizontal unit vector pointing away from the flag.
inline bool findSpot(Information* self, AIStrategicObject* object, int side, float minDist, float maxDist,
                     Vec3& spot, Vec3& facing, int& toward)
{
    IPIMobile* const mobile = self->getMobile();
    IPIUnit* const unit = self->getUnit();
    if (!mobile || !unit || !IAIPathfinding::instance || !object)
        return false;
    if (maxDist < minDist)
        maxDist = minDist;
    const Vec3 centre = flagCentre(object, self->getPosition().y);
    const Vec3 dir = enemyDirection(object, centre, side, toward);
    const float base = std::atan2(dir.x, dir.z);
    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const float angle = base + (random01() * 2.0f - 1.0f) * 0.7f;
        const float distance = minDist + random01() * (maxDist - minDist);
        const float dx = std::sin(angle);
        const float dz = std::cos(angle);
        const Vec3 nearPoint = { centre.x + dx * (distance - 1.5f), centre.y, centre.z + dz * (distance - 1.5f) };
        const Vec3 farPoint = { centre.x + dx * (distance + 1.5f), centre.y, centre.z + dz * (distance + 1.5f) };
        unsigned int island = 0;
        unsigned int polygon = 0;
        Vec3 candidate = { 0.0f, 0.0f, 0.0f };
        if (!IAIPathfinding::instance->findClosestValidPolygon(island, polygon, candidate, mobile->getVehicleNumber(),
                                                               nearPoint, farPoint, 10, unit->getEquipmentType()))
            continue;
        if (claimNear(candidate, openBf2BotMines->mineSpacing))
            continue;
        spot = candidate;
        float fx = candidate.x - centre.x;
        float fz = candidate.z - centre.z;
        const float fl = std::sqrt(fx * fx + fz * fz);
        if (fl > 0.01f)
        {
            fx /= fl;
            fz /= fl;
        }
        else
        {
            fx = dx;
            fz = dz;
        }
        facing.x = fx;
        facing.y = 0.0f;
        facing.z = fz;
        return true;
    }
    return false;
}

// 1: the active weapon is C4 (openbf2.sv.ai.c4.improved), 2: a mine (openbf2.sv.ai.mines.ambush), else 0.
inline int modSprintWeapon(Information* self)
{
    IPIArmament* const armament = self ? self->getArmament() : 0;
    if (!armament || armament->getActiveWeapon() == -1)
        return 0;
    WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
    if (!weapon)
        return 0;
    if (weapon->getWeaponType() == 4)
        return openBf2BotMines->c4Improved && openBf2BotMines->c4SprintDistance > 0.0f ? 1 : 0;
    if (kindOf(weapon) != MineNone)
        return openBf2BotMines->ambush ? 2 : 0;
    return 0;
}

// Logs sprint start / stop toward (or away from) an object target, once per change per bot.
inline void logSprint(Bot* bot, bool sprinting, int kind, bool away, float pathLeft, unsigned int target)
{
    static std::map<unsigned int, bool> last;
    const unsigned int id = bot->getBotId();
    std::map<unsigned int, bool>::iterator it = last.find(id);
    if (it != last.end() && it->second == sprinting)
        return;
    last[id] = sprinting;
    log(fmt("%s-sprint %s bot=%s id=%u %s target=%u pathLeft=%.1f",
            kind == 1 ? "c4" : "mine", sprinting ? "start" : "stop", bot->getName().c_str(), id,
            away ? "away" : "toward", target, pathLeft));
}

inline Vec3 v3(float x, float y, float z)
{
    Vec3 v = { x, y, z };
    return v;
}

inline float horizontalLength(const Vec3& v)
{
    return std::sqrt(v.x * v.x + v.z * v.z);
}

// Nearest valid navmesh point within `radius` of `point` for the given vehicle / equipment numbers.
inline bool snapToNavmesh(int vehicleNumber, int equipmentType, const Vec3& point, float radius, Vec3& out)
{
    if (!IAIPathfinding::instance)
        return false;
    unsigned int island = 0;
    unsigned int polygon = 0;
    const Vec3 nearPoint = v3(point.x - radius, point.y, point.z);
    const Vec3 farPoint = v3(point.x + radius, point.y, point.z);
    if (!IAIPathfinding::instance->findClosestValidPolygon(island, polygon, out, vehicleNumber, nearPoint, farPoint, 10,
                                                           equipmentType))
        return false;
    const float dx = out.x - point.x;
    const float dz = out.z - point.z;
    return dx * dx + dz * dz <= radius * radius * 4.0f;
}

// Ambush bookkeeping: one bot per target at a time, and a cooldown per bot.
struct AmbushTargetClaim
{
    unsigned int bot;
    double       time;
};

inline std::map<unsigned int, AmbushTargetClaim>& ambushTargets()
{
    static std::map<unsigned int, AmbushTargetClaim> targets;
    return targets;
}

inline bool ambushTargetTaken(unsigned int target, unsigned int bot, double t)
{
    std::map<unsigned int, AmbushTargetClaim>& targets = ambushTargets();
    std::map<unsigned int, AmbushTargetClaim>::iterator it = targets.find(target);
    return it != targets.end() && it->second.bot != bot && t - it->second.time < 25.0 && t >= it->second.time;
}

inline void takeAmbushTarget(unsigned int target, unsigned int bot, double t)
{
    AmbushTargetClaim claim = { bot, t };
    ambushTargets()[target] = claim;
}

} // namespace botmines
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_BOTMINES_H
