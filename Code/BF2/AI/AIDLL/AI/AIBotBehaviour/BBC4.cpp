// C4 behaviour (infantry "c4" slot of aibehaviours.ai): a bot carrying a C4 kit with charges left
// either blows its placed charge (urgency 100) or places one at an owned control point (500).
// Recovered from libaidll.so (Linux 1.5.3153, ia-32); F-urgency package, see
// docs/macos-ai-behaviour-plan.md.

// static init: ELF 0x1FF760 (__tcf_0 0x1FF7C0, _GLOBAL__I 0x1FF7F0): <iostream>'s Init object only.
#include <iostream>

#include "BBC4.h"

#include "../AIBot/BotMain.h"
#include "../AIBot/SquadManager.h"
#include "../AIBotBehaviourPattern/BBPC4.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIStrategic/SAI.h"
#include "../AIStrategicEntity/AIStrategicObject.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/AIDllFrontier.h"
#include "../Main/AIMain.h"
#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"

#include <vector>

// [CHOSEN, not recovered] Personal mod: improved C4 detonation and claymore / AT mine placement.
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include "../Main/BotMines.h"
#include "../Main/BotMinesAmbush.h"
#include "../AIBot/BotSquad.h"
#include "../AIStrategic/StatusMap.h"
#include <list>
#include "../AIBot/SensedObject.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIStrategicEntity/AIStrategicObjectManager.h"
#include "../../../../Core/OpenBF2BotMines.h"

namespace dice {
namespace hfe {
namespace ai {

// ELF 0x1FEDC0 (C2) / 0x1FEFB0 (C1): base with getMaxNBots, index/queue/pattern, then
// +0x08 = checkPointer(new[getMaxNBots]) and every base urgency = 0.0f (rodata 0x49CB34).
BBC4::BBC4(unsigned char index, unsigned char queue, PlanGenerator* pattern, UrgeCurve* curve, float* modifiers)
    : BotBehaviour(modifiers, curve, static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots())
{
    m_index = index;
    m_queue = queue;
    m_pattern = pattern;
    const int count = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots();
    m_targets = checkPointer(new unsigned int[count]);
    for (int i = 0; i < count; ++i)
        m_urgency[i] = 0.0f;
}

// ELF 0x1FF1A0 (D2) / 0x1FF1F0 (D1) / 0x1FF240 (D0)
BBC4::~BBC4()
{
    if (m_targets)
        delete[] m_targets;
}

namespace {

// [CHOSEN, not recovered] Personal mod: per bot state for C4, mines and ambushes.
struct C4ModState
{
    double lastTick;       // last call while the bot was a soldier
    int    life;           // +1 for every new life (a gap of more than 3 s between soldier calls)
    double lifeStart;
    bool   spawnPending;   // the spawn mine roll is still open for this life
    double mineFailAt;     // last failed mine spot search

    // A running plan (mine / claymore ambush, spec ops C4 plan).
    bool   ambushActive;
    int    ambushLife;
    double ambushStart;
    int    ambushAmmo;     // the weapon's ammo when it started
    int    ambushThrown;
    double ambushLastThrow;
    double ambushCooldownUntil;
    double ambushRejectLogAt;
    botmines::AmbushPlan ambushPlan;
    double ambushTick;     // last calculateAmbush call

    // Placed spec ops charges that wait for their trigger (C4 flag, C4 bridge in wait mode).
    bool   c4Armed;
    int    c4Kind;
    int    c4Count;
    Vec3   c4Pos[2];
    AIStrategicObject* c4Flag;
    double c4ArmedAt;
    double c4StatusLogAt;
    double c4DetonateUntil;   // > now: keep the retail detonation plan running
    double c4CooldownUntil;
    double c4RejectLogAt;
    IAIObject* c4Bridge;      // bridge segment of the running bridge plan (0 = none)
    Vec3   progressPos;       // position at the last progress check of a running plan
    double progressAt;
    int    routeLife;         // the life the route mine roll belongs to
    int    routeState;        // 0 not rolled, 1 rolled yes (looking for a spot), 2 done / skipped
    double routeRollAt;
    double routeTryAt;
};

C4ModState& modState(unsigned int id)
{
    static std::map<unsigned int, C4ModState> states;
    std::map<unsigned int, C4ModState>::iterator it = states.find(id);
    if (it == states.end())
    {
        C4ModState s;
        std::memset(&s, 0, sizeof(s));
        s.lastTick = -1000.0;
        s.mineFailAt = -1000.0;
        s.routeLife = -1;
        it = states.insert(std::make_pair(id, s)).first;
    }
    return it->second;
}

// Flags armed by any bot, so one flag gets one set of spec ops charges.
std::map<int, unsigned int>& armedFlags()
{
    static std::map<int, unsigned int> flags;
    return flags;
}

// [CHOSEN, not recovered] Bridge segments blocked for spec ops C4 until the stored time
// (no soldier navmesh near the segment, or a bot made no progress towards it).
std::map<IAIObject*, double>& blockedBridges()
{
    static std::map<IAIObject*, double> bridges;
    return bridges;
}

const double BridgeBlockSeconds = 300.0;

bool bridgeBlocked(IAIObject* bridge, double t)
{
    std::map<IAIObject*, double>::iterator it = blockedBridges().find(bridge);
    if (it == blockedBridges().end())
        return false;
    // An entry further ahead than one block is from an earlier round (the clock restarted).
    if (it->second - t > BridgeBlockSeconds + 1.0)
    {
        blockedBridges().erase(it);
        return false;
    }
    return t < it->second;
}

void blockBridge(IAIObject* bridge, double t)
{
    if (bridge)
        blockedBridges()[bridge] = t + BridgeBlockSeconds;
}

// The side's owned control point centres.
void ownedFlags(int side, float height, std::vector<Vec3>& flags)
{
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    for (size_t i = 0; i < objects.size(); ++i)
    {
        AIStrategicObject* const object = objects[i];
        if (object && object->hasObjectTypeFlag(AIStrategicObject::ControlPoint) && object->getStatus(side) == StatusMap::Owned)
            flags.push_back(botmines::flagCentre(object, height));
    }
}

// Nearest control point centre to `from` that is (owned == true) owned by the side or (false) not owned,
// skipping `skip`. Returns false when there is none.
bool nearestFlag(int side, const Vec3& from, bool owned, AIStrategicObject* skip, Vec3& centre)
{
    bool found = false;
    float best = 0.0f;
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    for (size_t i = 0; i < objects.size(); ++i)
    {
        AIStrategicObject* const object = objects[i];
        if (!object || object == skip || !object->hasObjectTypeFlag(AIStrategicObject::ControlPoint))
            continue;
        if ((object->getStatus(side) == StatusMap::Owned) != owned)
            continue;
        const Vec3 c = botmines::flagCentre(object, from.y);
        const float d = botmines::distanceSq(c, from);
        if (!found || d < best)
        {
            found = true;
            best = d;
            centre = c;
        }
    }
    return found;
}

// The side's owned control point whose centre is nearest to `from`, within maxDistance (horizontal), or 0.
AIStrategicObject* nearestOwnedFlagObject(int side, const Vec3& from, float maxDistance)
{
    AIStrategicObject* found = 0;
    float best = maxDistance * maxDistance;
    const std::vector<AIStrategicObject*>& objects = AIStrategicObjectManager::getInstance()->getStrategicObjects();
    for (size_t i = 0; i < objects.size(); ++i)
    {
        AIStrategicObject* const object = objects[i];
        if (!object || !object->hasObjectTypeFlag(AIStrategicObject::ControlPoint) || object->getStatus(side) != StatusMap::Owned)
            continue;
        const float d = botmines::distanceSq(botmines::flagCentre(object, from.y), from);
        if (d < best)
        {
            best = d;
            found = object;
        }
    }
    return found;
}

Vec3 horizontalDirection(const Vec3& from, const Vec3& to)
{
    Vec3 d = botmines::v3(to.x - from.x, 0.0f, to.z - from.z);
    const float l = botmines::horizontalLength(d);
    if (l < 0.01f)
        return botmines::v3(1.0f, 0.0f, 0.0f);
    d.x /= l;
    d.z /= l;
    return d;
}

Vec3 rotate(const Vec3& d, float radians)
{
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return botmines::v3(d.x * c - d.z * s, 0.0f, d.x * s + d.z * c);
}

// An owned flag F with the bot B in the corridor from the enemy V to F (inside angleDeg of the line,
// nearer F than V is). Returns the closest such flag to B.
bool corridorFlag(const std::vector<Vec3>& flags, const Vec3& v, const Vec3& b, float angleDeg, Vec3& flag, float& angleOut)
{
    bool found = false;
    float best = 0.0f;
    const float cosLimit = std::cos(angleDeg * 0.017453293f);
    for (size_t i = 0; i < flags.size(); ++i)
    {
        const Vec3 vf = botmines::v3(flags[i].x - v.x, 0.0f, flags[i].z - v.z);
        const Vec3 vb = botmines::v3(b.x - v.x, 0.0f, b.z - v.z);
        const Vec3 bf = botmines::v3(flags[i].x - b.x, 0.0f, flags[i].z - b.z);
        const float lvf = botmines::horizontalLength(vf);
        const float lvb = botmines::horizontalLength(vb);
        if (lvf < 1.0f || lvb < 1.0f)
            continue;
        const float c = (vf.x * vb.x + vf.z * vb.z) / (lvf * lvb);
        const float d = botmines::horizontalLength(bf);
        if (c < cosLimit || d >= lvf)
            continue;
        if (!found || d < best)
        {
            found = true;
            best = d;
            flag = flags[i];
            angleOut = std::acos(c > 1.0f ? 1.0f : c) * 57.29578f;
        }
    }
    return found;
}

// Enemy soldiers / ground vehicles this bot has seen in the last `seconds`, within radius of point.
int seenEnemiesNear(Bot* bot, int side, double t, double seconds, const Vec3& point, float radius, bool vehiclesOnly,
                    unsigned int& nearestHandle, float& nearest)
{
    int count = 0;
    nearest = -1.0f;
    nearestHandle = 0xFFFFFFFFu;
    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        SensedObject* const so = it->second;
        if (!so || t - so->m_lastSeenTime > seconds)
            continue;
        Information* const target = informationManager->getInformation(it->first);
        if (!target || target->getSide() == side || target->getSide() == 0)
            continue;
        const bool vehicle = target->isOfType(ITGround) && !target->isOfType(ITSoldier) && !target->isOfType(ITAir)
                             && !target->isOfType(ITNaval) && !target->isOfType(ITHelicopter);
        if (vehiclesOnly ? !vehicle : !(vehicle || target->isOfType(ITSoldier)))
            continue;
        const float d = std::sqrt(botmines::distanceSq(target->getPosition(), point));
        if (d >= radius)
            continue;
        ++count;
        if (nearest < 0.0f || d < nearest)
        {
            nearest = d;
            nearestHandle = it->first;
        }
    }
    return count;
}

// The C4 weapon (type 4) of the armament and its index, or 0.
WeaponInfo* findC4(IPIArmament* armament, int& index)
{
    index = -1;
    if (!armament)
        return 0;
    std::vector<unsigned int>& weapons = armament->getWeapons();
    for (unsigned int i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (weapon && weapon->getWeaponType() == 4)
        {
            index = static_cast<int>(i);
            return weapon;
        }
    }
    return 0;
}

} // namespace

// [CHOSEN, not recovered] Personal mod (Core/OpenBF2BotMines.h): with openbf2.sv.ai.c4.improved 0,
// openbf2.sv.ai.mines.enabled 0 and openbf2.sv.ai.mines.ambush 0 this is exactly the recovered body.
// Order for a soldier bot: a running plan (continuePlan), spec ops C4 (calculateC4Improved), ambushes
// (calculateAmbush), spawn mines (calculateMine).
float BBC4::calculateUrgency(Bot* bot, bool active, float modifier)
{
    const BotMineTuning& tuning = *openBf2BotMines;
    if (!active || (!tuning.c4Improved && !tuning.mines && !tuning.ambush))
        return calculateUrgencyRetail(bot, active, modifier);

    const unsigned int id = bot->getBotId();
    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    const bool soldier = info && info->isOfType(ITSoldier) && bot->getPlayer()->getIsAlive() && !bot->getManDown();
    if (!soldier)
        botmines::dropPendingClaims(id);
    else
    {
        // A new life: more than 3 s without a soldier call.
        C4ModState& state = modState(id);
        const double t = botmines::now();
        if (t - state.lastTick > 3.0 || t < state.lastTick)
        {
            ++state.life;
            state.lifeStart = t;
            state.spawnPending = true;
            if (state.c4Armed)
            {
                botmines::log(botmines::fmt("c4 disarm bot=%s id=%u kind=%s reason=died", bot->getName().c_str(), id,
                                            botmines::ambushName(state.c4Kind)));
                if (state.c4Flag)
                    armedFlags().erase(state.c4Flag->getIndex());
                state.c4Armed = false;
            }
        }
        state.lastTick = t;
    }

    float urgency = 0.0f;
    if (!tuning.c4Improved)
        urgency = calculateUrgencyRetail(bot, active, modifier);
    else if (soldier)
        urgency = calculateC4Improved(bot, info);
    if (urgency < 0.001f && (tuning.ambush || tuning.c4Improved) && soldier)
        urgency = calculateAmbush(bot, info);
    if (urgency < 0.001f && tuning.mines && soldier)
        urgency = calculateMine(bot, info);
    if (urgency < 0.001f)
        m_pattern->unInit(bot);
    m_urgency[id] = urgency;
    return m_urgency[id];
}

// [CHOSEN, not recovered] Personal mod. Spec ops C4, in priority order (a plan runs through
// calculateAmbush's bookkeeping):
// 0. Armed charges: flag charges blow when their flag is being taken (friendlies ignored); bridge
//    charges in wait mode blow when an enemy is within 6 m of one (the bot itself 12 m away). The
//    retail BBPC4 detonation plan does it; a status line every 10 s gives the nearest enemy.
// Threat gate for 1 and 2: the squad has a defend order, or the bot is under fire, or it saw an enemy
// within c4.threatRadius of the flag / itself in the last 10 s, or the flag is being taken; never with
// an attack order.
// 1. Intact bridge segment within c4.bridgeRadius: 2 C4 on it, then c4.bridgeWaitChance wait for an
//    enemy on it, else sprint 15 m and blow.
// 2. Inside an owned flag: 1-2 C4 at the infantry / vehicle cap spots, sprint c4.flagEscape toward the
//    nearest other owned flag, look at the flag, lie down.
// 3. An enemy ground vehicle seen within c4.vehicleRadius of the owned flag and no charges on it: sprint
//    to it, plant, sprint away, blow.
float BBC4::calculateC4Improved(Bot* bot, Information* info)
{
    const BotMineTuning& tuning = *openBf2BotMines;
    const unsigned int id = bot->getBotId();
    const int side = bot->getSide();
    const double t = botmines::now();
    C4ModState& state = modState(id);
    BBPC4* const pattern = static_cast<BBPC4*>(m_pattern);

    int c4Index = -1;
    WeaponInfo* const c4 = findC4(info->getArmament(), c4Index);
    if (!c4)
        return 0.0f;
    const Vec3 b = info->getPosition();

    // Retail detonation plan still running.
    if (t < state.c4DetonateUntil)
    {
        pattern->init(bot, true, state.c4Flag);
        return 100.0f;
    }

    // 0. Armed charges.
    if (state.c4Armed)
    {
        unsigned int handle = 0xFFFFFFFFu;
        float nearest = -1.0f;
        for (int i = 0; i < state.c4Count; ++i)
        {
            std::string name;
            float d = -1.0f;
            if (botmines::enemiesNear(state.c4Pos[i], 6.0f, side, name, d) > 0 && (nearest < 0.0f || d < nearest))
                nearest = d;
        }
        const bool takeover = state.c4Kind == botmines::C4Flag && state.c4Flag && state.c4Flag->isEnemyTakingOverBase(side);
        if (t - state.c4StatusLogAt > 10.0)
        {
            state.c4StatusLogAt = t;
            std::string name;
            float d = -1.0f;
            botmines::enemiesNear(state.c4Pos[0], 200.0f, side, name, d);
            botmines::log(botmines::fmt("c4 status bot=%s id=%u kind=%s charges=%d nearestEnemy=%s %.1fm takeover=%d age=%.0fs",
                                        bot->getName().c_str(), id, botmines::ambushName(state.c4Kind), state.c4Count,
                                        name.c_str(), d, takeover ? 1 : 0, t - state.c4ArmedAt));
        }
        const char* reason = 0;
        if (takeover)
            reason = "flag being taken";
        else if (state.c4Kind == botmines::C4Bridge && nearest >= 0.0f
                 && std::sqrt(botmines::distanceSq(b, state.c4Pos[0])) > 12.0f)
            reason = "enemy on the bridge";
        if (reason)
        {
            botmines::log(botmines::fmt("c4 detonate bot=%s id=%u kind=%s reason=%s nearestEnemy=%.1fm bot=%.1fm from charge",
                                        bot->getName().c_str(), id, botmines::ambushName(state.c4Kind), reason, nearest,
                                        std::sqrt(botmines::distanceSq(b, state.c4Pos[0]))));
            if (state.c4Flag)
                armedFlags().erase(state.c4Flag->getIndex());
            state.c4Armed = false;
            state.c4DetonateUntil = t + 3.0;
            state.c4CooldownUntil = t + tuning.ambushCooldown;
            pattern->init(bot, true, state.c4Flag);
            return 100.0f;
        }
        if (t - state.c4ArmedAt > tuning.c4LifeTime)
        {
            botmines::log(botmines::fmt("c4 disarm bot=%s id=%u kind=%s reason=memory timeout", bot->getName().c_str(), id,
                                        botmines::ambushName(state.c4Kind)));
            if (state.c4Flag)
                armedFlags().erase(state.c4Flag->getIndex());
            state.c4Armed = false;
        }
        return 0.0f;
    }

    if (state.ambushActive || c4->getCurrentAmmo() <= 0 || t < state.c4CooldownUntil)
        return 0.0f;

    // Threat gate.
    BotSquad* const squad = bot->getBotSquad();
    const bool attackOrder = squad && squad->hasAttackOrder();
    const bool defendOrder = squad && squad->hasDefendOrder();
    const bool underFire = bot->getIncommingFireTotalStrength() > 0.0f;
    SAI* const sai = IAIMain::m_instance->getSAI(side);
    AIStrategicObject* flag = 0;
    const bool onFlag = sai->isPosInsideOwnedControlPoint(flag, b, 20.0f);
    const Vec3 flagCentre = onFlag ? botmines::flagCentre(flag, b.y) : b;
    unsigned int nearHandle = 0xFFFFFFFFu;
    float nearDistance = -1.0f;
    const int threats = seenEnemiesNear(bot, side, t, 10.0, flagCentre, tuning.c4ThreatRadius, false, nearHandle, nearDistance);
    const bool takeover = onFlag && flag->isEnemyTakingOverBase(side);
    const bool gate = !attackOrder && (defendOrder || underFire || threats > 0 || takeover);
    const int ammo = c4->getCurrentAmmo();

    botmines::AmbushPlan plan;
    std::memset(&plan, 0, sizeof(plan));
    plan.weaponIndex = c4Index;
    plan.target = 0xFFFFFFFFu;
    const char* why = defendOrder ? "defend-order" : (takeover ? "takeover" : (underFire ? "under-fire" : "enemy-near"));

    // 1. Bridge.
    if (gate && tuning.c4BridgeRadius > 0.0f)
    {
        const std::list<AIStrategicObjectManager::BridgeSegment*>& segments =
            AIStrategicObjectManager::getInstance()->getBridgeSegments();
        // [CHOSEN, not recovered] After run 4 (bridge C4 spam, bots stuck at Karkand / Mashtuur bridges):
        // a segment only counts with an enemy seen within c4.threatRadius of it in the last 10 s, with soldier
        // navmesh within 4 m of it, and not blocked (5 min after a failed or reachless attempt).
        const int selfVehicle = info->getMobile()->getVehicleNumber();
        const int selfEquipment = info->getUnit()->getEquipmentType();
        float best = 0.0f;
        IAIObject* bridge = 0;
        Vec3 bridgeStand = b;
        for (std::list<AIStrategicObjectManager::BridgeSegment*>::const_iterator it = segments.begin(); it != segments.end(); ++it)
        {
            if (!*it || (*it)->isDestroyed || !(*it)->m_object)
                continue;
            const Vec3 segment = (*it)->m_object->getPosition();
            const float d = std::sqrt(botmines::distanceSq(segment, b));
            if (d >= tuning.c4BridgeRadius || (bridge && d >= best) || bridgeBlocked((*it)->m_object, t))
                continue;
            unsigned int enemyHandle = 0xFFFFFFFFu;
            float enemyDistance = -1.0f;
            if (seenEnemiesNear(bot, side, t, 10.0, segment, tuning.c4ThreatRadius, false, enemyHandle, enemyDistance) == 0)
                continue;
            Vec3 stand;
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, segment, 4.0f, stand))
            {
                blockBridge((*it)->m_object, t);
                botmines::log(botmines::fmt("c4 bridge-reject bot=%s id=%u reason=no soldier navmesh within 4 m (blocked 5 min) at=%.1f/%.1f/%.1f",
                                            bot->getName().c_str(), id, segment.x, segment.y, segment.z));
                continue;
            }
            best = d;
            bridge = (*it)->m_object;
            bridgeStand = stand;
        }
        if (bridge)
        {
            const Vec3 p = bridge->getPosition();
            const Vec3 back = horizontalDirection(p, b);
            const Vec3 side90 = rotate(back, 1.5707964f);
            plan.stand[0] = bridgeStand;
            state.c4Bridge = bridge;
            const Vec3 second = botmines::v3(p.x + side90.x * 3.0f, p.y, p.z + side90.z * 3.0f);
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, second, 3.0f, plan.stand[1]))
                plan.stand[1] = plan.stand[0];
            for (int i = 0; i < 2; ++i)
                plan.look[i] = botmines::v3(plan.stand[i].x + back.x * 1.5f, plan.stand[i].y - 1.2f, plan.stand[i].z + back.z * 1.5f);
            const bool wait = botmines::random01() < tuning.c4BridgeWaitChance;
            const float escapeDistance = wait ? 20.0f : 15.0f;
            const Vec3 escape = botmines::v3(p.x + back.x * escapeDistance, p.y, p.z + back.z * escapeDistance);
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, escape, 6.0f, plan.escape))
                plan.escape = b;
            plan.kind = botmines::C4Bridge;
            plan.count = ammo >= 2 ? 2 : 1;
            plan.detonate = !wait;
            plan.runTo = plan.stand[0];
            botmines::log(botmines::fmt("c4 bridge bot=%s id=%u gate=%s bridge=%.1fm mode=%s charges=%d",
                                        bot->getName().c_str(), id, why, best, wait ? "wait-for-enemy" : "blow-now", plan.count));
        }
    }

    // 2. Flag.
    if (plan.kind == botmines::AmbushNone && gate && onFlag && armedFlags().find(flag->getIndex()) == armedFlags().end())
    {
        AIStrategicArea* const area = static_cast<AIStrategicArea*>(flag);
        const int selfVehicle = info->getMobile()->getVehicleNumber();
        const int selfEquipment = info->getUnit()->getEquipmentType();
        const Vec3 infantrySpot = area->getOrderPos(0, side);
        const Vec3 vehicleSpot = area->getOrderPos(1, side);
        if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, infantrySpot, 4.0f, plan.stand[0]))
            plan.stand[0] = infantrySpot;
        if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, vehicleSpot, 4.0f, plan.stand[1]))
            plan.stand[1] = plan.stand[0];
        plan.count = (botmines::random01() < 0.5f || ammo < 2) ? 1 : 2;
        for (int i = 0; i < 2; ++i)
            plan.look[i] = botmines::v3(plan.stand[i].x + 1.0f, plan.stand[i].y - 1.2f, plan.stand[i].z);
        Vec3 friendly;
        Vec3 toward;
        if (nearestFlag(side, flagCentre, true, flag, friendly))
            toward = horizontalDirection(flagCentre, friendly);
        else
        {
            Vec3 enemy;
            toward = nearestFlag(side, flagCentre, false, flag, enemy) ? horizontalDirection(enemy, flagCentre)
                                                                       : horizontalDirection(flagCentre, b);
        }
        const Vec3 escape = botmines::v3(flagCentre.x + toward.x * tuning.c4FlagEscape, flagCentre.y,
                                         flagCentre.z + toward.z * tuning.c4FlagEscape);
        if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, escape, 8.0f, plan.escape))
            plan.escape = b;
        plan.faceAt = flagCentre;
        plan.prone = true;
        plan.detonate = false;
        plan.kind = botmines::C4Flag;
        plan.runTo = plan.stand[0];
        armedFlags()[flag->getIndex()] = id;
        botmines::log(botmines::fmt("c4 flag bot=%s id=%u gate=%s flag=%d charges=%d threats=%d nearest=%.1fm",
                                    bot->getName().c_str(), id, why, flag->getIndex(), plan.count, threats, nearDistance));
    }

    // 3. Enemy vehicle at the flag.
    if (plan.kind == botmines::AmbushNone && onFlag && !attackOrder && armedFlags().find(flag->getIndex()) == armedFlags().end())
    {
        unsigned int vehicle = 0xFFFFFFFFu;
        float vehicleDistance = -1.0f;
        if (seenEnemiesNear(bot, side, t, 3.0, flagCentre, tuning.c4VehicleRadius, true, vehicle, vehicleDistance) > 0
            && !botmines::ambushTargetTaken(vehicle, id, t))
        {
            plan.kind = botmines::C4Vehicle;
            plan.target = vehicle;
            plan.count = 1;
            plan.detonate = true;
            botmines::takeAmbushTarget(vehicle, id, t);
            botmines::log(botmines::fmt("c4 vehicle bot=%s id=%u flag=%d target=%u %.1fm from the flag",
                                        bot->getName().c_str(), id, flag->getIndex(), vehicle, vehicleDistance));
        }
    }

    if (plan.kind == botmines::AmbushNone)
    {
        if (onFlag && t - state.c4RejectLogAt > 20.0)
        {
            state.c4RejectLogAt = t;
            botmines::log(botmines::fmt("c4 idle bot=%s id=%u flag=%d attackOrder=%d defendOrder=%d underFire=%d threats=%d takeover=%d armed=%d",
                                        bot->getName().c_str(), id, flag->getIndex(), attackOrder ? 1 : 0, defendOrder ? 1 : 0,
                                        underFire ? 1 : 0, threats, takeover ? 1 : 0,
                                        armedFlags().find(flag->getIndex()) != armedFlags().end() ? 1 : 0));
        }
        return 0.0f;
    }

    state.ambushActive = true;
    state.ambushLife = state.life;
    state.ambushStart = t;
    state.ambushAmmo = ammo;
    state.ambushThrown = 0;
    state.ambushLastThrow = t;
    state.ambushPlan = plan;
    if (plan.kind == botmines::C4Flag)
        state.c4Flag = flag;
    else
        state.c4Flag = 0;
    if (plan.kind != botmines::C4Bridge)
        state.c4Bridge = 0;
    state.progressPos = b;
    state.progressAt = t;
    pattern->initAmbush(bot, plan);
    return 480.0f;
}

// [CHOSEN, not recovered] Personal mod (Andreas 2026-11-18: more claymore / AT mine kills). Once per
// life, a sniper with a claymore or an engineer with an AT mine that is on the move from a friendly
// flag toward an enemy (not owned) flag rolls mines.routeChance (AT, default 0.5) or
// mines.routeClaymoreChance (claymore, default 0.75) when it is at least 40 m
// from the nearest owned flag, at least 60 m from the target flag and moving toward it. On a yes it
// drops the mine where it walks: a claymore on soldier navmesh facing the target flag (+-20 degrees,
// free ground 2.5 / 5 m ahead), an AT mine on vehicle navmesh within 6 m (a road), spacing as the
// flag mines. It looks for a spot every 2 s for 40 s. Log: "[AI mine] route-mine roll|place|no-spot" (openbf2.sv.ai.mines.log).
static float routeMine(Bot* bot, Information* info, BBPC4* pattern, WeaponInfo* mine, botmines::MineKind kind, int weaponIndex)
{
    const BotMineTuning& tuning = *openBf2BotMines;
    const unsigned int id = bot->getBotId();
    const int side = bot->getSide();
    const double t = botmines::now();
    C4ModState& state = modState(id);
    // Run 6 (Andreas): snipers drop the claymore on the way more often (mines.routeClaymoreChance, 0.75).
    const float routeChance = kind == botmines::MineClaymore ? tuning.routeClaymoreChance : tuning.routeMineChance;
    if (state.routeLife != state.life)
    {
        state.routeLife = state.life;
        state.routeState = 0;
    }
    if (state.routeState == 2 || !mine || mine->getCurrentAmmo() <= 0 || routeChance <= 0.0f
        || t - state.lifeStart < 10.0 || !info->getMobile() || !info->getUnit())
        return 0.0f;

    const Vec3 b = info->getPosition();
    Vec3 friendly;
    if (nearestFlag(side, b, true, 0, friendly) && std::sqrt(botmines::distanceSq(friendly, b)) < 40.0f)
        return 0.0f;
    // The target: the squad's attacked area, else the nearest flag the side does not own.
    AIStrategicObject* target = 0;
    SquadMember* const member = bot->getSquadMember();
    SquadCoordinator* const squad = member ? member->getSquad() : 0;
    if (squad && squad->squadHasMission() && squad->isSquadAssignedToAnyArea())
    {
        AIStrategicArea* const area = squad->getSquadStrategicAreaAssignment();
        if (area && area->getStatus(side) != StatusMap::Owned)
            target = area;
    }
    Vec3 enemy;
    if (target)
        enemy = botmines::flagCentre(target, b.y);
    else if (!nearestFlag(side, b, false, 0, enemy))
        return 0.0f;
    const float enemyDistance = std::sqrt(botmines::distanceSq(enemy, b));
    if (enemyDistance < 60.0f)
        return 0.0f;
    const Vec3& speed = info->getMobile()->getSpeed();
    const float flatSpeed = std::sqrt(speed.x * speed.x + speed.z * speed.z);
    const Vec3 toEnemy = horizontalDirection(b, enemy);
    if (flatSpeed < 1.0f || (speed.x * toEnemy.x + speed.z * toEnemy.z) / flatSpeed < 0.5f)
        return 0.0f;   // not on the move toward the enemy flag (yet)

    if (state.routeState == 0)
    {
        const float roll = botmines::random01();
        const bool go = roll < routeChance;
        state.routeState = go ? 1 : 2;
        state.routeRollAt = t;
        state.routeTryAt = -1000.0;
        botmines::log(botmines::fmt("route-mine roll bot=%s id=%u kind=%s roll=%.2f chance=%.2f toEnemyFlag=%.0fm -> %s",
                                    bot->getName().c_str(), id, botmines::kindName(kind), roll, routeChance,
                                    enemyDistance, go ? "place" : "skip"));
        if (!go)
            return 0.0f;
    }
    if (t - state.routeRollAt > 40.0)
    {
        state.routeState = 2;
        botmines::log(botmines::fmt("route-mine no-spot bot=%s id=%u kind=%s (40 s without %s)", bot->getName().c_str(), id,
                                    botmines::kindName(kind), kind == botmines::MineClaymore ? "free soldier navmesh" : "a road"));
        return 0.0f;
    }
    if (t - state.routeTryAt < 2.0)
        return 0.0f;
    state.routeTryAt = t;

    const int selfVehicle = info->getMobile()->getVehicleNumber();
    const int selfEquipment = info->getUnit()->getEquipmentType();
    Vec3 spot;
    Vec3 facing = toEnemy;
    if (kind == botmines::MineClaymore)
    {
        if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, b, 2.0f, spot))
            return 0.0f;
        facing = rotate(toEnemy, (botmines::random01() * 2.0f - 1.0f) * 0.3490659f);
        for (int step = 1; step <= 2; ++step)
        {
            const Vec3 probe = botmines::v3(spot.x + facing.x * 2.5f * step, spot.y, spot.z + facing.z * 2.5f * step);
            Vec3 hit;
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, probe, 1.0f, hit)
                || botmines::distanceSq(hit, probe) >= 1.5f * 1.5f + std::fabs(hit.y - probe.y) * std::fabs(hit.y - probe.y))
                return 0.0f;
        }
    }
    else if (!botmines::snapToNavmesh(1, selfEquipment, b, 6.0f, spot))   // vehicle navmesh = map 1 [INFERRED]
        return 0.0f;
    if (botmines::claimNear(spot, tuning.mineSpacing))
        return 0.0f;

    botmines::Claim claim;
    std::memset(&claim, 0, sizeof(claim));
    claim.position = spot;
    claim.facing = facing;
    claim.side = side;
    claim.flag = target ? target->getIndex() : -1;
    claim.kind = kind;
    claim.time = t;
    claim.bot = id;
    claim.placed = false;
    claim.rule = "route";
    claim.ammo = mine->getCurrentAmmo();
    botmines::claims().push_back(claim);
    state.routeState = 2;
    botmines::log(botmines::fmt("route-mine place bot=%s id=%u kind=%s weapon=%s targetFlag=%d spot=%.1f/%.1f/%.1f facing=%.2f/%.2f toEnemyFlag=%.0fm",
                                bot->getName().c_str(), id, botmines::kindName(kind), mine->getName().c_str(), claim.flag,
                                spot.x, spot.y, spot.z, facing.x, facing.z, enemyDistance));
    pattern->initMine(bot, 0, weaponIndex, spot, facing);
    return 500.0f;
}

// [CHOSEN, not recovered] Personal mod. Right after spawning on any owned flag, main base included
// (within 80 m of its centre), a sniper
// with a claymore or an engineer with an AT mine rolls mines.spawnChance once per life:
// - claymore: a soldier navmesh spot within 20 m of the flag's infantry order position (the cap spot
//   bots walk to), facing the nearest enemy flag +-30 degrees, with soldier navmesh 2.5 and 5 m ahead
//   so it is not thrown into a wall;
// - AT mine: a vehicle navmesh spot within 10 m of the flag's vehicle order position, toward the nearest
//   enemy flag.
// The bot walks there and places it (mine plan). Mines placed stay counted for spacing for
// mines.lifeTime; an unplaced claim is dropped after 45 s or on death.
float BBC4::calculateMine(Bot* bot, Information* info)
{
    const BotMineTuning& tuning = *openBf2BotMines;
    const unsigned int id = bot->getBotId();
    const int side = bot->getSide();
    const double t = botmines::now();
    C4ModState& state = modState(id);
    BBPC4* const pattern = static_cast<BBPC4*>(m_pattern);

    {
        std::vector<botmines::Claim>& list = botmines::claims();
        for (std::vector<botmines::Claim>::iterator it = list.begin(); it != list.end();)
        {
            if (!it->placed && t - it->time >= 45.0)
            {
                botmines::log(botmines::fmt("mine gave-up botId=%u kind=%s flag=%d spot=%.1f/%.1f/%.1f",
                                            it->bot, botmines::kindName(it->kind), it->flag,
                                            it->position.x, it->position.y, it->position.z));
                it = list.erase(it);
            }
            else
                ++it;
        }
    }
    botmines::pruneClaims(t);

    botmines::MineKind kind = botmines::MineNone;
    int weaponIndex = -1;
    WeaponInfo* const mine = botmines::findMineWeapon(info->getArmament(), kind, weaponIndex);

    botmines::Claim* const pending = botmines::pendingClaim(id, t);
    if (pending)
    {
        const int ammo = mine && kind == pending->kind ? mine->getCurrentAmmo() : 0;
        if (ammo < pending->ammo)
        {
            pending->placed = true;
            pending->time = t;
            const Vec3& self = info->getPosition();
            botmines::log(botmines::fmt("mine placed bot=%s id=%u kind=%s rule=%s flag=%d at=%.1f/%.1f/%.1f (%.1fm from spot) ammoLeft=%d",
                                        bot->getName().c_str(), id, botmines::kindName(pending->kind),
                                        pending->rule ? pending->rule : "flag", pending->flag,
                                        self.x, self.y, self.z, std::sqrt(botmines::distanceSq(self, pending->position)), ammo));
            pending->position = self;
            return 0.0f;
        }
        if (!mine || kind != pending->kind)
        {
            botmines::dropPendingClaims(id);
            return 0.0f;
        }
        pattern->initMine(bot, 0, weaponIndex, pending->position, pending->facing);
        return 500.0f;
    }

    if (!state.spawnPending)
        return routeMine(bot, info, static_cast<BBPC4*>(m_pattern), mine, kind, weaponIndex);
    if (t - state.lifeStart > 10.0)
    {
        state.spawnPending = false;
        return 0.0f;
    }
    if (!mine)
    {
        state.spawnPending = false;
        return 0.0f;
    }
    // [CHOSEN, not recovered] Run 4 (Andreas: every flag they spawn on): the nearest owned control point
    // within 80 m of its centre, main bases included (SAI::isPosInsideOwnedControlPoint also needs the
    // point to be "active" and the spawn inside max(radius, margin)).
    AIStrategicObject* const object = nearestOwnedFlagObject(side, info->getPosition(), 80.0f);
    if (!object)
        return 0.0f;   // not (yet) on an owned flag: keep the roll open for the first 10 s
    state.spawnPending = false;
    const float roll = botmines::random01();
    const bool go = roll < tuning.spawnMineChance;
    botmines::log(botmines::fmt("spawn-mine roll bot=%s id=%u kind=%s flag=%d roll=%.2f chance=%.2f -> %s",
                                bot->getName().c_str(), id, botmines::kindName(kind), object->getIndex(), roll,
                                tuning.spawnMineChance, go ? "place" : "skip"));
    if (!go)
        return 0.0f;

    AIStrategicArea* const area = static_cast<AIStrategicArea*>(object);
    const Vec3 centre = botmines::flagCentre(object, info->getPosition().y);
    Vec3 enemy;
    const Vec3 enemyDir = nearestFlag(side, centre, false, object, enemy) ? horizontalDirection(centre, enemy)
                                                                          : rotate(botmines::v3(1.0f, 0.0f, 0.0f), botmines::random01() * 6.2831853f);
    const int selfVehicle = info->getMobile()->getVehicleNumber();
    const int selfEquipment = info->getUnit()->getEquipmentType();

    botmines::Claim claim;
    std::memset(&claim, 0, sizeof(claim));
    bool found = false;
    for (int attempt = 0; attempt < 12 && !found; ++attempt)
    {
        if (kind == botmines::MineClaymore)
        {
            const Vec3 base = area->getOrderPos(0, side);
            const float r = botmines::random01() * 20.0f;
            const Vec3 offset = rotate(botmines::v3(1.0f, 0.0f, 0.0f), botmines::random01() * 6.2831853f);
            Vec3 spot;
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, botmines::v3(base.x + offset.x * r, base.y, base.z + offset.z * r),
                                         2.0f, spot))
                continue;
            const Vec3 facing = rotate(enemyDir, (botmines::random01() * 2.0f - 1.0f) * 0.5235988f);
            bool clear = true;
            for (int step = 1; step <= 2 && clear; ++step)
            {
                const Vec3 probe = botmines::v3(spot.x + facing.x * 2.5f * step, spot.y, spot.z + facing.z * 2.5f * step);
                Vec3 hit;
                clear = botmines::snapToNavmesh(selfVehicle, selfEquipment, probe, 1.0f, hit)
                        && botmines::distanceSq(hit, probe) < 1.5f * 1.5f + std::fabs(hit.y - probe.y) * std::fabs(hit.y - probe.y);
            }
            if (!clear || botmines::claimNear(spot, tuning.mineSpacing))
                continue;
            claim.position = spot;
            claim.facing = facing;
            found = true;
        }
        else
        {
            const Vec3 base = area->getOrderPos(1, side);
            const Vec3 dir = rotate(enemyDir, (botmines::random01() * 2.0f - 1.0f) * 0.7853982f);
            // Run 6: 36 % of AT spawn mines found no spot within 10 m; search 20 m (Andreas).
            const float r = botmines::random01() * 20.0f;
            Vec3 spot;
            // Vehicle navmesh: map 1 (AIPathfinding.ai creates Infantry then Vehicle) [INFERRED].
            if (!botmines::snapToNavmesh(1, selfEquipment, botmines::v3(base.x + dir.x * r, base.y, base.z + dir.z * r), 3.0f, spot))
                continue;
            if (botmines::claimNear(spot, tuning.mineSpacing))
                continue;
            claim.position = spot;
            claim.facing = dir;
            found = true;
        }
    }
    if (!found)
    {
        state.mineFailAt = t;
        botmines::log(botmines::fmt("spawn-mine no-spot bot=%s id=%u kind=%s flag=%d", bot->getName().c_str(), id,
                                    botmines::kindName(kind), object->getIndex()));
        return 0.0f;
    }
    claim.side = side;
    claim.flag = object->getIndex();
    claim.kind = kind;
    claim.time = t;
    claim.bot = id;
    claim.placed = false;
    claim.ammo = mine->getCurrentAmmo();
    claim.rule = "spawn";
    botmines::claims().push_back(claim);
    botmines::log(botmines::fmt("spawn-mine place bot=%s id=%u kind=%s weapon=%s flag=%d spot=%.1f/%.1f/%.1f facing=%.2f/%.2f",
                                bot->getName().c_str(), id, botmines::kindName(kind), mine->getName().c_str(), claim.flag,
                                claim.position.x, claim.position.y, claim.position.z, claim.facing.x, claim.facing.z));
    pattern->initMine(bot, object, weaponIndex, claim.position, claim.facing);
    return 500.0f;
}

// [CHOSEN, not recovered] Personal mod (Main/BotMinesAmbush.h). An engineer with AT mines or a
// sniper with claymores reacts to enemies it has seen in the last 2 s:
// - engineer, ground vehicle closer than mines.ambushCloseMax: close attack (sprint at it, throw);
// - engineer, ground vehicle mines.ambushRoadMin..Max away driving toward an owned flag, bot in the
//   corridor (mines.ambushAngle), vehicle navmesh every 10 m along the line, the bot can get there
//   2 s before the vehicle: road block (1-3 mines across the line, sprint 15 m to the side);
// - sniper, soldier mines.ambushMin..Max away coming toward an owned flag, bot in the corridor and on
//   soldier navmesh: 1-2 claymores 3 m ahead facing the enemy, sprint 10 m toward the flag, lie down.
// One bot per target, mines.ambushCooldown between a bot's ambushes, urgency 450 while running.
float BBC4::calculateAmbush(Bot* bot, Information* info)
{
    const BotMineTuning& tuning = *openBf2BotMines;
    const unsigned int id = bot->getBotId();
    const int side = bot->getSide();
    const double t = botmines::now();
    C4ModState& state = modState(id);
    BBPC4* const pattern = static_cast<BBPC4*>(m_pattern);
    IPIArmament* const armament = info->getArmament();
    if (!armament)
        return 0.0f;

    // A running ambush: count throws, end it when done, stale or interrupted.
    if (state.ambushActive)
    {
        const botmines::AmbushPlan& plan = state.ambushPlan;
        WeaponInfo* const weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(plan.weaponIndex));
        const bool c4Plan = plan.kind >= botmines::C4Bridge;
        const int ammo = weapon && (c4Plan ? weapon->getWeaponType() == 4 : botmines::kindOf(weapon) != botmines::MineNone)
                             ? weapon->getCurrentAmmo() : 0;
        const int thrown = state.ambushAmmo - ammo;
        if (thrown > state.ambushThrown)
        {
            state.ambushThrown = thrown;
            state.ambushLastThrow = t;
            const Vec3& self = info->getPosition();
            botmines::log(botmines::fmt("ambush throw bot=%s id=%u kind=%s %d/%d at=%.1f/%.1f/%.1f ammoLeft=%d",
                                        bot->getName().c_str(), id, botmines::ambushName(plan.kind), thrown, plan.count,
                                        self.x, self.y, self.z, ammo));
        }
        // Time after the last throw the plan still needs: escape sprint, lying down, detonation.
        const double tail = plan.prone ? 9.0 : (plan.detonate ? 7.0 : (plan.kind == botmines::AmbushClaymore ? 6.0 : 4.0));
        // [CHOSEN, not recovered] Bridge plans: before the first charge the bot must get 2 m closer
        // (or 2 m anywhere) every 10 s, else the plan ends and the bridge is blocked for 5 min.
        bool stuck = false;
        if (plan.kind == botmines::C4Bridge && state.ambushThrown == 0)
        {
            const Vec3& self = info->getPosition();
            if (std::sqrt(botmines::distanceSq(self, state.progressPos)) >= 2.0f)
            {
                state.progressPos = self;
                state.progressAt = t;
            }
            else if (t - state.progressAt > 10.0)
                stuck = true;
        }
        const char* reason = 0;
        if (state.ambushLife != state.life)
            reason = "died";
        else if (t - state.ambushTick > 6.0)
            reason = "not evaluated for 6 s (another behaviour or a vehicle)";
        else if (stuck)
            reason = "no progress for 10 s";
        else if (state.ambushThrown >= plan.count && t - state.ambushLastThrow > tail)
            reason = "done";
        // Run 11: a close attack's plan (one throw at the vehicle) was rebuilt after the throw and threw
        // again, 5 AT mines for count 1. It ends as soon as its throws are out.
        else if (plan.kind == botmines::AmbushClose && state.ambushThrown >= plan.count)
            reason = "done (close attack thrown)";
        else if (t - state.ambushStart > 40.0)
            reason = "timeout";
        else if ((plan.kind == botmines::AmbushClose || plan.kind == botmines::C4Vehicle)
                 && !informationManager->getInformation(plan.target))
            reason = "target gone";
        state.ambushTick = t;
        if (reason)
        {
            const Vec3& self = info->getPosition();
            botmines::log(botmines::fmt("ambush end bot=%s id=%u kind=%s reason=%s thrown=%d/%d after=%.1fs at=%.1f/%.1f/%.1f",
                                        bot->getName().c_str(), id, botmines::ambushName(plan.kind), reason,
                                        state.ambushThrown, plan.count, t - state.ambushStart, self.x, self.y, self.z));
            state.ambushActive = false;
            state.ambushCooldownUntil = t + tuning.ambushCooldown;
            // One bridge plan per segment every 5 min, whatever the outcome.
            if (plan.kind == botmines::C4Bridge)
            {
                blockBridge(state.c4Bridge, t);
                state.c4Bridge = 0;
            }
            // Spec ops charges that wait for a trigger become armed.
            if (state.ambushLife == state.life && state.ambushThrown > 0
                && (plan.kind == botmines::C4Flag || (plan.kind == botmines::C4Bridge && !plan.detonate)))
            {
                state.c4Armed = true;
                state.c4Kind = plan.kind;
                state.c4Count = state.ambushThrown > 2 ? 2 : state.ambushThrown;
                state.c4Pos[0] = plan.stand[0];
                state.c4Pos[1] = plan.stand[1];
                state.c4ArmedAt = t;
                state.c4StatusLogAt = t;
                botmines::log(botmines::fmt("c4 armed bot=%s id=%u kind=%s charges=%d at=%.1f/%.1f/%.1f",
                                            bot->getName().c_str(), id, botmines::ambushName(plan.kind), state.c4Count,
                                            plan.stand[0].x, plan.stand[0].y, plan.stand[0].z));
            }
            else if (plan.kind == botmines::C4Flag && state.c4Flag)
                armedFlags().erase(state.c4Flag->getIndex());
            return 0.0f;
        }
        // [CHOSEN, not recovered] Run 8: the pattern rebuilds its plan from this every few seconds, and a
        // rebuilt plan started again at the first throw, so a sniper threw a second claymore on top of
        // the first (thrown=2/1). The rebuilt plan only holds the throws that are left; with none left
        // the bot runs straight to the escape point.
        const bool throwList = plan.kind == botmines::AmbushRoad || plan.kind == botmines::AmbushClaymore
                               || plan.kind == botmines::C4Bridge || plan.kind == botmines::C4Flag;
        if (throwList && state.ambushThrown > 0)
        {
            botmines::AmbushPlan rest = plan;
            const int done = state.ambushThrown < 3 ? state.ambushThrown : 3;
            rest.count = plan.count - state.ambushThrown;
            if (rest.count <= 0)
            {
                rest.count = 0;
                rest.stand[0] = plan.escape;
            }
            else
            {
                for (int i = 0; i + done < 3; ++i)
                {
                    rest.stand[i] = plan.stand[i + done];
                    rest.look[i] = plan.look[i + done];
                }
            }
            pattern->initAmbush(bot, rest);
        }
        else
            pattern->initAmbush(bot, plan);
        return c4Plan ? 480.0f : 450.0f;
    }
    state.ambushTick = t;
    if (!tuning.ambush)
        return 0.0f;

    botmines::MineKind kind = botmines::MineNone;
    int weaponIndex = -1;
    WeaponInfo* const mine = botmines::findMineWeapon(armament, kind, weaponIndex);
    if (!mine || t < state.ambushCooldownUntil)
        return 0.0f;

    const Vec3 b = info->getPosition();
    std::vector<Vec3> flags;
    ownedFlags(side, b.y, flags);

    IPIMobile* const selfMobile = info->getMobile();
    IPIUnit* const selfUnit = info->getUnit();
    if (!selfMobile || !selfUnit)
        return 0.0f;
    const int selfVehicle = selfMobile->getVehicleNumber();
    const int selfEquipment = selfUnit->getEquipmentType();

    botmines::AmbushPlan best;
    std::memset(&best, 0, sizeof(best));
    float bestDistance = 0.0f;
    float bestAngle = 0.0f;
    const char* bestName = "";
    std::string rejectReason;

    const std::map<unsigned int, SensedObject*>& sensed = bot->getSensedObjects();
    for (std::map<unsigned int, SensedObject*>::const_iterator it = sensed.begin(); it != sensed.end(); ++it)
    {
        SensedObject* const so = it->second;
        if (!so || t - so->m_lastSeenTime > 2.0)
            continue;
        Information* const target = informationManager->getInformation(it->first);
        if (!target || target->getSide() == side || target->getSide() == 0)
            continue;
        const Vec3 v = target->getPosition();
        const float distance = std::sqrt(botmines::distanceSq(v, b));
        IPIMobile* const targetMobile = target->getMobile();
        const Vec3 speed = targetMobile ? targetMobile->getSpeed() : botmines::v3(0.0f, 0.0f, 0.0f);
        const float speedH = botmines::horizontalLength(speed);

        botmines::AmbushPlan plan;
        std::memset(&plan, 0, sizeof(plan));
        plan.weaponIndex = weaponIndex;
        plan.target = it->first;
        float angle = 0.0f;

        if (kind == botmines::MineAt)
        {
            if (!target->isOfType(ITGround) || target->isOfType(ITSoldier) || target->isOfType(ITAir)
                || target->isOfType(ITNaval) || target->isOfType(ITHelicopter))
                continue;
            if (botmines::ambushTargetTaken(it->first, id, t))
                continue;
            if (distance <= tuning.ambushCloseMax)
            {
                plan.kind = botmines::AmbushClose;
                plan.count = 1;
            }
            else if (distance >= tuning.ambushRoadMin && distance <= tuning.ambushRoadMax)
            {
                Vec3 flag;
                if (!corridorFlag(flags, v, b, tuning.ambushAngle, flag, angle))
                    continue;
                Vec3 dir = botmines::v3(flag.x - v.x, 0.0f, flag.z - v.z);
                const float lineLength = botmines::horizontalLength(dir);
                dir.x /= lineLength;
                dir.z /= lineLength;
                if (speedH < 1.5f || (speed.x * dir.x + speed.z * dir.z) / speedH < 0.3f)
                {
                    rejectReason = "vehicle not driving toward the flag";
                    continue;
                }
                IPIUnit* const targetUnit = target->getUnit();
                if (!targetMobile || !targetUnit)
                    continue;
                const int vehicleNumber = targetMobile->getVehicleNumber();
                const int equipment = targetUnit->getEquipmentType();
                const float projection = (b.x - v.x) * dir.x + (b.z - v.z) * dir.z;
                bool meshOk = true;
                Vec3 snapped;
                for (float s = 10.0f; s <= projection + 10.0f && s < lineLength; s += 10.0f)
                {
                    if (!botmines::snapToNavmesh(vehicleNumber, equipment, botmines::v3(v.x + dir.x * s, v.y, v.z + dir.z * s),
                                                 6.0f, snapped))
                    {
                        meshOk = false;
                        break;
                    }
                }
                if (!meshOk)
                {
                    rejectReason = "no vehicle navmesh toward the flag";
                    continue;
                }
                float s = projection > 30.0f ? projection : 30.0f;
                bool inTime = false;
                for (int step = 0; step < 10 && s < lineLength - 5.0f; ++step, s += 10.0f)
                {
                    const Vec3 p = botmines::v3(v.x + dir.x * s, v.y, v.z + dir.z * s);
                    const float botTime = std::sqrt(botmines::distanceSq(p, b)) / 6.5f;
                    const float vehicleTime = s / (speedH > 3.0f ? speedH : 3.0f);
                    if (botTime + 2.0f < vehicleTime)
                    {
                        inTime = true;
                        break;
                    }
                }
                if (!inTime)
                {
                    rejectReason = "cannot reach the road before the vehicle";
                    continue;
                }
                if (!botmines::snapToNavmesh(vehicleNumber, equipment, botmines::v3(v.x + dir.x * s, v.y, v.z + dir.z * s),
                                             6.0f, plan.runTo))
                {
                    rejectReason = "road point off the vehicle navmesh";
                    continue;
                }
                const Vec3 perp = botmines::v3(-dir.z, 0.0f, dir.x);
                const float y = plan.runTo.y - 0.3f;
                plan.look[0] = botmines::v3(plan.runTo.x - perp.x * 3.5f, y, plan.runTo.z - perp.z * 3.5f);
                plan.look[1] = botmines::v3(plan.runTo.x - dir.x * 3.0f, y, plan.runTo.z - dir.z * 3.0f);
                plan.look[2] = botmines::v3(plan.runTo.x + perp.x * 3.5f, y, plan.runTo.z + perp.z * 3.5f);
                const float sideSign = ((b.x - plan.runTo.x) * perp.x + (b.z - plan.runTo.z) * perp.z) >= 0.0f ? 1.0f : -1.0f;
                const Vec3 escape = botmines::v3(plan.runTo.x + perp.x * sideSign * 15.0f, plan.runTo.y,
                                                 plan.runTo.z + perp.z * sideSign * 15.0f);
                if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, escape, 6.0f, plan.escape))
                    plan.escape = b;
                plan.kind = botmines::AmbushRoad;
                plan.count = 1 + static_cast<int>(botmines::random01() * 3.0f);
                for (int i = 0; i < 3; ++i)
                    plan.stand[i] = plan.runTo;
            }
            else
                continue;
        }
        else if (kind == botmines::MineClaymore)
        {
            if (!target->isOfType(ITSoldier) || distance < tuning.ambushMin || distance > tuning.ambushMax)
                continue;
            if (botmines::ambushTargetTaken(it->first, id, t))
                continue;
            Vec3 flag;
            if (!corridorFlag(flags, v, b, tuning.ambushAngle, flag, angle))
                continue;
            const Vec3 vf = botmines::v3(flag.x - v.x, 0.0f, flag.z - v.z);
            if (speedH < 0.5f || speed.x * vf.x + speed.z * vf.z <= 0.0f)
            {
                rejectReason = "soldier not coming toward the flag";
                continue;
            }
            Vec3 onMesh;
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, b, 2.0f, onMesh))
            {
                rejectReason = "bot not on soldier navmesh";
                continue;
            }
            Vec3 toEnemy = botmines::v3(v.x - b.x, 0.0f, v.z - b.z);
            const float le = botmines::horizontalLength(toEnemy);
            toEnemy.x /= le;
            toEnemy.z /= le;
            const Vec3 ahead = botmines::v3(b.x + toEnemy.x * 3.0f, b.y, b.z + toEnemy.z * 3.0f);
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, ahead, 2.0f, plan.runTo))
                plan.runTo = b;
            const Vec3 perp = botmines::v3(-toEnemy.z, 0.0f, toEnemy.x);
            // Side steps between the claymores, so they do not land together. Run 8: 3-6 m ended up
            // 1.7-4 m apart (the move counts as arrived early), so 5-8 m (Andreas 2026-11-19).
            plan.stand[0] = plan.runTo;
            float side = botmines::random01() < 0.5f ? -1.0f : 1.0f;
            const float sideStep = 5.0f + botmines::random01() * 3.0f;
            const Vec3 second = botmines::v3(plan.runTo.x + perp.x * sideStep * side, plan.runTo.y,
                                             plan.runTo.z + perp.z * sideStep * side);
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, second, 2.0f, plan.stand[1]))
            {
                side = -side;
                plan.stand[1] = botmines::v3(plan.runTo.x + perp.x * sideStep * side, plan.runTo.y,
                                             plan.runTo.z + perp.z * sideStep * side);
            }
            plan.stand[2] = plan.stand[1];
            // The first claymore faces the enemy; the second is turned 30 degrees out to the side it
            // stepped to, so the pair covers a wider fan and one soldier is less likely to set off both.
            const float c30 = 0.866f;
            const float s30 = 0.5f;
            const Vec3 outward = botmines::v3(toEnemy.x * c30 + perp.x * side * s30, 0.0f, toEnemy.z * c30 + perp.z * side * s30);
            plan.look[0] = botmines::v3(plan.stand[0].x + toEnemy.x * 10.0f, plan.stand[0].y, plan.stand[0].z + toEnemy.z * 10.0f);
            plan.look[1] = botmines::v3(plan.stand[1].x + outward.x * 10.0f, plan.stand[1].y, plan.stand[1].z + outward.z * 10.0f);
            plan.prone = true;
            plan.faceAt = v;
            Vec3 toFlag = botmines::v3(flag.x - plan.runTo.x, 0.0f, flag.z - plan.runTo.z);
            const float lf = botmines::horizontalLength(toFlag);
            if (lf > 0.1f)
            {
                toFlag.x /= lf;
                toFlag.z /= lf;
            }
            const Vec3 escape = botmines::v3(plan.runTo.x + toFlag.x * 10.0f, plan.runTo.y, plan.runTo.z + toFlag.z * 10.0f);
            if (!botmines::snapToNavmesh(selfVehicle, selfEquipment, escape, 4.0f, plan.escape))
                plan.escape = b;
            plan.kind = botmines::AmbushClaymore;
            plan.count = 1 + static_cast<int>(botmines::random01() * 2.0f);
        }
        else
            continue;

        if (plan.count > 3)
            plan.count = 3;
        const int ammoNow = mine->getCurrentAmmo();
        if (plan.count > ammoNow)
            plan.count = ammoNow;
        // Close beats road beats claymore; within a kind the nearest target wins.
        const bool better = best.kind == botmines::AmbushNone
                            || (plan.kind == botmines::AmbushClose && best.kind != botmines::AmbushClose)
                            || (plan.kind == best.kind && distance < bestDistance);
        if (better)
        {
            best = plan;
            bestDistance = distance;
            bestAngle = angle;
            bestName = target->isOfType(ITSoldier) ? "soldier" : "vehicle";
        }
    }

    if (best.kind == botmines::AmbushNone)
    {
        if (!rejectReason.empty() && t - state.ambushRejectLogAt > 10.0)
        {
            state.ambushRejectLogAt = t;
            botmines::log(botmines::fmt("ambush reject bot=%s id=%u kind=%s reason=%s", bot->getName().c_str(), id,
                                        botmines::kindName(kind), rejectReason.c_str()));
        }
        return 0.0f;
    }

    state.ambushActive = true;
    state.ambushLife = state.life;
    state.ambushStart = t;
    state.ambushTick = t;
    state.ambushAmmo = mine->getCurrentAmmo();
    state.ambushThrown = 0;
    state.ambushLastThrow = t;
    state.ambushPlan = best;
    botmines::takeAmbushTarget(best.target, id, t);
    botmines::log(botmines::fmt("ambush trigger bot=%s id=%u kind=%s target=%s(%u) distance=%.1fm angle=%.0fdeg count=%d bot=%.1f/%.1f/%.1f",
                                bot->getName().c_str(), id, botmines::ambushName(best.kind), bestName, best.target,
                                bestDistance, bestAngle, best.count, b.x, b.y, b.z));
    pattern->initAmbush(bot, best);
    return 450.0f;
}

// ELF 0x1FF290 (249 insns). [CHOSEN, not recovered] renamed from calculateUrgency for the personal
// mod wrapper above; the body is unchanged.
float BBC4::calculateUrgencyRetail(Bot* bot, bool active, float)
{
    if (!active)
    {
        // 0x1FF2B9: `cmpb $0,0x10(%ebp); jne` - an inactive call only clears the slot.
        m_urgency[bot->getBotId()] = 0.0f;
        return m_urgency[bot->getBotId()];
    }

    // 0x1FF2F5: the bot's current equipment through the information pool (inlined lookup).
    Information* info = informationManager->getInformation(bot->getCurrentEquipment());
    float urgency = 0.0f;                         // -0x168
    bool placed = false;                          // -0x169
    AIStrategicObject* object = 0;                // -0x160
    SAI* sai = IAIMain::m_instance->getSAI(bot->getSide());   // IAIMain +0x3C

    // 0x1FF36E: `testb $0x20,0x6(%esi)` - type flag 0x200000 of the equipment, then the
    // behaviour's own isApplicable (slot +0x34).
    if (info && info->isOfType(ITSoldier) && isApplicable(info, bot))
    {
        // 0x1FF41E: the first weapon of type 4 (C4); w keeps the last lookup when none matches.
        std::vector<unsigned int>& weapons = info->getArmament()->getWeapons();
        WeaponInfo* weapon = 0;
        for (unsigned int i = 0; i < weapons.size(); ++i)
        {
            weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
            if (weapon && weapon->getWeaponType() == 4)
                break;
        }

        // 0x1FF4A4: Bot::getC4 (+0x158) by value (sret, BotMain 0x188880).
        const Bot::C4State c4 = bot->getC4();
        const Vec3 position = info->getPosition();   // slot +0x30, copied

        if (c4.isPlaced)
        {
            object = c4.object;
            if (c4.placementType == 0)
            {
                // 0x1FF505: a hostile takeover of the area the charge lies in, then no friendly
                // within 15 m (rodata 0x49CDC4) of the charge: blow it.
                AIStrategicObject* takeover = 0;
                Vec2 takeoverPosition = { 0.0f, 0.0f };
                if (sai->hostileTakeoveInProgress(takeover, takeoverPosition) && c4.object
                    && c4.object->getIndex() == takeover->getIndex())
                {
                    if (!SquadManager::m_instance->friendliesCloseTo(c4.position, 15.0f, bot->getSide()))
                    {
                        urgency = 100.0f;                 // rodata 0x49CB5C
                        placed = true;
                    }
                }
            }
        }
        else
        {
            // 0x1FF5F0: charges left (WeaponInfo slot +0x14) and inside an owned control point
            // (10 m, rodata 0x49CC88): place one, urgency 500 (rodata 0x49F500, cmovne).
            placed = false;
            if (weapon->getCurrentAmmo() > 0)
            {
                if (sai->isPosInsideOwnedControlPoint(object, position, 10.0f))
                    urgency = 500.0f;
            }
        }
    }

    // 0x1FF378: `flds 0.001; flds urgency; fxch; fucompi; jbe init` - init unless urgency < 0.001.
    if (urgency < 0.001f)
        m_pattern->unInit(bot);
    else
        static_cast<BBPC4*>(m_pattern)->init(bot, placed, object);

    m_urgency[bot->getBotId()] = urgency;
    return m_urgency[bot->getBotId()];
}

// ELF 0x1FF690: alive, not man down, and an armament holding a type-4 weapon with ammo.
bool BBC4::isApplicable(Information* info, Bot* bot)
{
    IPIArmament* armament = info->getArmament();   // +0x2C, read first
    if (!bot->getPlayer()->getIsAlive())
        return false;
    if (bot->getManDown())
        return false;
    if (!armament)
        return false;

    std::vector<unsigned int>& weapons = armament->getWeapons();
    for (unsigned int i = 0; i < weapons.size(); ++i)
    {
        WeaponInfo* weapon = WeaponInfoManager::m_instance->getInformation(weapons[i]);
        if (weapon && weapon->getWeaponType() == 4 && weapon->getCurrentAmmo() > 0)
            return true;
    }
    return false;
}

} // namespace ai
} // namespace hfe
} // namespace dice
