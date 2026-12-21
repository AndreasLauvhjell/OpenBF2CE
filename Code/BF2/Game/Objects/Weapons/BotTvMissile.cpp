// [CHOSEN, not recovered] Personal mod: engine side of bot gunners with TV-guided launchers. See
// BotTvMissile.h and AI/AIInterface/OpenBF2AiTvMissileSettings.h. Analysis and design:
// META notes ai/bot-tv-missile-final-analysis.md and ai/handover/heli-tv-missile2-report.md (owner's notes).

#include "BotTvMissile.h"

#include "GenericFireArm.h"
#include "FireComponents/FireComp.h"                                   // IWeaponTargetComp
#include "../CompTemplateBases.h"                                      // TSTVGuided
#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../IPlayer.h"
#include "../../../AI/AIInterface/BFKnowledge/WeaponTemplate.h"
#include "../../../AI/AIInterface/BFKnowledge/WeaponTemplateManager.h"
#include "../../../AI/AIInterface/OpenBF2AiTvMissileSettings.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/Ids.h"
#include "../../../Core/System.h"                                      // WorldPref::getWorldTime
#include "../../../Core/WeakPtr.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#if defined(__has_include)
#  if __has_include("../../../Core/TempLog.h")
#    include "../../../Core/TempLog.h"                                 // openbf2.sv.debug.log (test branches)
#    define BOTTVMISSILE_HAS_TEMPLOG 1
#  endif
#endif

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <list>
#include <map>
#include <random>
#include <set>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace world {
namespace bottv {

namespace {

typedef OpenBF2AiTvMissileSettings Settings;

// Strength slots as the weaponTemplate.setStrength parser numbers them (AI/AIInterface/Module/
// BFConsole.cpp: Infantry 0, LightArmour 1, HeavyArmour 2, NavalArmour 3, Helicopter 4, AirPlane 5).
enum StrengthSlot
{
    SlotInfantry    = 0,
    SlotLightArmour = 1,
    SlotHeavyArmour = 2,
    SlotNavalArmour = 3,
    SlotHelicopter  = 4,
    SlotAirplane    = 5
};

// Seconds after a detonation (or loss) before the impact line is written: queued explosion damage
// arrives a tick or two later.
const double kDamageGrace = 1.0;

// Seconds after which a shot whose missile vanished without a detonation is closed as "gone".
const double kLostAfter = 30.0;

/// One bot TV-missile launch, from the fire to the impact line.
struct Shot
{
    const void* component;            // the launcher's LPTargetComp
    WeakPtr<IObject> missile;
    WeakPtr<IObject> target;          // the AI target latched at launch (root object)
    bool hadTarget;
    unsigned int shotNo;
    int playerId;
    int team;
    std::string bot;
    std::string launcher;
    std::string targetName;
    unsigned int firearmId;           // object ids the damage report may carry as its "weapon"
    unsigned int projectileId;
    Vec3 offset;                      // the aim error, drawn once per launch
    float aimUp;
    float aimDelay;
    std::deque<std::pair<double, Vec3> > history;   // target positions, oldest first
    Vec3 lastSteer;
    bool hasSteer;
    unsigned int steers;
    double launchTime;
    bool ended;                       // detonated or lost
    bool detonated;
    double endTime;
    Vec3 endPosition;
    std::string hitName;              // root template of the hit object, "-" for none
    int hitTeam;
    bool hitIsTarget;
    float missToTarget;               // detonation to the target's position, -1 without target
    float damage;
    float damageTarget;
    std::set<const void*> victims;    // identity only, never dereferenced
};

std::list<Shot>& shots()
{
    static std::list<Shot> list;
    return list;
}

/// AI targets per player id, set by the AIDLL's guided fire plan.
std::map<int, WeakPtr<IObject> >& aiTargets()
{
    static std::map<int, WeakPtr<IObject> > map;
    return map;
}

std::mt19937& rng()
{
    static std::mt19937 generator(static_cast<unsigned int>(std::random_device()()));
    return generator;
}

float uniform(float lo, float hi)
{
    return std::uniform_real_distribution<float>(lo, hi)(rng());
}

/// A uniformly distributed point inside a sphere of the given radius.
Vec3 randomInSphere(float radius)
{
    Vec3 value = { 0.0f, 0.0f, 0.0f };
    if (!(radius > 0.0f))
        return value;
    for (int attempt = 0; attempt < 16; ++attempt)
    {
        value.x = uniform(-1.0f, 1.0f);
        value.y = uniform(-1.0f, 1.0f);
        value.z = uniform(-1.0f, 1.0f);
        if (value.x * value.x + value.y * value.y + value.z * value.z <= 1.0f)
            break;
    }
    value.x *= radius;
    value.y *= radius;
    value.z *= radius;
    return value;
}

float distance(const Vec3& a, const Vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

IPlayerControlObject* findPco(IObject* object)
{
    for (; object; object = object->getParent())
    {
        IPlayerControlObject* const pco = static_cast<IPlayerControlObject*>(
            object->queryInterface(IID_IPlayerControlObject));
        if (pco)
            return pco;
    }
    return 0;
}

/// The team of the vehicle or soldier an object belongs to, 0 for none.
int objectTeam(IObject* object)
{
    IPlayerControlObject* const pco = findPco(object);
    return pco ? pco->getTeam() : 0;
}

std::string templateName(IObject* object)
{
    return object ? object->getTemplate()->getName() : std::string("-");
}

IWeaponTargetComp* targetComp(GenericFireArm* firearm)
{
    return static_cast<IWeaponTargetComp*>(
        firearm->queryComponent(IID_IWeaponTargetComp, IID_IWeaponTargetComp));
}

bool logOn(int side)
{
    const Settings* const s = settingsBlock();
    if (!s || !s->on(side) || s->effective(Settings::kLog, side) == 0.0f)
        return false;
#if defined(BOTTVMISSILE_HAS_TEMPLOG)
    if (!templog::enabled())
        return false;
#endif
    return true;
}

void writeLine(int side, const char* format, ...)
{
    if (!logOn(side))
        return;
    char body[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(body, sizeof(body), format, args);
    va_end(args);
    std::fprintf(stderr, "[tvbot] %s\n", body);
    std::fflush(stderr);
}

void writeImpact(const Shot& shot)
{
    writeLine(shot.team,
              "ev=impact t=%.2f team=%d p=%d bot=%s launcher=%s shot=%u end=%s flight=%.2f steers=%u "
              "src=%s tgt=%s hit=%s hitTeam=%d hitTarget=%d missToTarget=%.1f dmg=%.1f dmgTarget=%.1f "
              "victims=%u pos=%.1f,%.1f,%.1f",
              shot.endTime, shot.team, shot.playerId, shot.bot.c_str(), shot.launcher.c_str(), shot.shotNo,
              shot.detonated ? "detonate" : "gone", shot.endTime - shot.launchTime, shot.steers,
              shot.hadTarget ? "target" : "camera", shot.targetName.c_str(), shot.hitName.c_str(),
              shot.hitTeam, shot.hitIsTarget ? 1 : 0, shot.missToTarget, shot.damage, shot.damageTarget,
              static_cast<unsigned int>(shot.victims.size()),
              shot.endPosition.x, shot.endPosition.y, shot.endPosition.z);
}

/// Closes a shot whose missile is gone without a detonation report.
void markLost(Shot& shot, double now)
{
    shot.ended = true;
    shot.detonated = false;
    shot.endTime = now;
    shot.endPosition = shot.hasSteer ? shot.lastSteer : shot.endPosition;
    shot.hitName = "-";
}

} // anonymous namespace

OpenBF2AiTvMissileSettings* settingsBlock()
{
    static OpenBF2AiTvMissileSettings* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<OpenBF2AiTvMissileSettings*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiTvMissileSettingsName)));
    return cached;
}

bool onForTeam(int team)
{
    const Settings* const s = settingsBlock();
    return s && s->on(team);
}

bool onForAi(IPlayer* player)
{
    return player && player->getIsAIPlayer() && onForTeam(player->getTeam());
}

ai::WeaponTemplate* fallbackWeaponTemplate(GenericFireArm* firearm, const char* site)
{
    Settings* const s = settingsBlock();
    if (!s || !s->anyOn() || !firearm || !ai::WeaponTemplateManager::m_instance)
        return 0;
    IWeaponTargetComp* const target = targetComp(firearm);
    if (!target || target->getTargetSystem() != TSTVGuided)
        return 0;

    const std::string& launcher = firearm->getTemplate()->getName();
    const std::string name = "OpenBF2BotTV_" + launcher;
    ai::WeaponTemplateManager* const manager = ai::WeaponTemplateManager::m_instance;
    ai::WeaponTemplate* weaponTemplate = manager->getTemplate(name);
    if (!weaponTemplate)
    {
        const std::string previous = manager->getActive();
        manager->create(name);
        weaponTemplate = manager->getActiveTemplate();
        manager->setActive(previous);
        if (!weaponTemplate)
            return 0;

        const float minRange = s->values[Settings::kMinRange][0];
        const float maxRange = s->values[Settings::kMaxRange][0];
        weaponTemplate->m_indirect = false;
        weaponTemplate->m_minRange = minRange;
        weaponTemplate->m_maxRange = maxRange > minRange ? maxRange : minRange + 1.0f;
        weaponTemplate->m_allowedDeviation = 3.0f;
        weaponTemplate->m_strengths[SlotInfantry]    = 2;
        weaponTemplate->m_strengths[SlotLightArmour] = 12;
        weaponTemplate->m_strengths[SlotHeavyArmour] = 15;
        weaponTemplate->m_strengths[SlotNavalArmour] = 6;
        weaponTemplate->m_strengths[SlotHelicopter]  = 4;
        weaponTemplate->m_strengths[SlotAirplane]    = 0;
        ++s->codeTemplates;
        writeLine(0, "ev=template name=%s launcher=%s site=%s range=%.0f-%.0f",
                  name.c_str(), launcher.c_str(), site, weaponTemplate->m_minRange, weaponTemplate->m_maxRange);
    }
    return weaponTemplate;
}

bool aiSelectsUnselectable(IPlayer* player, IObject* vehicle)
{
    if (!onForAi(player) || !vehicle)
        return false;
    return vehicle->getTemplate()->getClassID() != CID_SoldierTemplate;
}

bool skipProjectileCamera(IPlayer* player)
{
    return onForAi(player);
}

void setAiTarget(int playerId, IObject* target)
{
    if (target)
        aiTargets()[playerId] = getRootParent(target)->getWeakPtr();
    else
        aiTargets().erase(playerId);
}

void logLine(int side, const char* text)
{
    writeLine(side, "%s", text ? text : "");
}

void onLaunch(const void* component, GenericFireArm* firearm, IPlayer* player, IObject* projectile)
{
    Settings* const s = settingsBlock();
    if (!s || !onForAi(player) || !firearm)
        return;
    flushShots();
    static unsigned int shotCounter = 0;
    const int team = player->getTeam();
    const double now = WorldPref::getWorldTime();

    // A launch while the previous missile of this launcher still flies closes that one as lost.
    for (std::list<Shot>::iterator it = shots().begin(); it != shots().end(); ++it)
        if (it->component == component && !it->ended)
            markLost(*it, now);

    Shot shot;
    shot.component = component;
    shot.missile = projectile ? projectile->getWeakPtr() : WeakPtr<IObject>();
    std::map<int, WeakPtr<IObject> >::iterator target = aiTargets().find(player->getId());
    IObject* const targetObject = target != aiTargets().end() ? target->second.get() : 0;
    shot.target = targetObject ? targetObject->getWeakPtr() : WeakPtr<IObject>();
    shot.hadTarget = targetObject != 0;
    shot.shotNo = ++shotCounter;
    shot.playerId = player->getId();
    shot.team = team;
    shot.bot = player->getName();
    shot.launcher = firearm->getTemplate()->getName();
    shot.targetName = templateName(targetObject);
    shot.firearmId = firearm->getObjectId();
    shot.projectileId = projectile ? projectile->getObjectId() : 0u;
    shot.offset = randomInSphere(s->effective(Settings::kAimError, team));
    shot.aimUp = s->effective(Settings::kAimUp, team);
    shot.aimDelay = s->effective(Settings::kAimDelay, team);
    shot.lastSteer = targetObject ? targetObject->getAbsolutePosition() : firearm->getAbsolutePosition();
    shot.hasSteer = false;
    shot.steers = 0;
    shot.launchTime = now;
    shot.ended = false;
    shot.detonated = false;
    shot.endTime = now;
    shot.endPosition = projectile ? projectile->getAbsolutePosition() : firearm->getAbsolutePosition();
    shot.hitName = "-";
    shot.hitTeam = 0;
    shot.hitIsTarget = false;
    shot.missToTarget = -1.0f;
    shot.damage = 0.0f;
    shot.damageTarget = 0.0f;
    shots().push_back(shot);

    IObject* const vehicle = player->getVehicle();
    const Vec3 from = firearm->getAbsolutePosition();
    writeLine(team,
              "ev=fire t=%.2f team=%d p=%d bot=%s launcher=%s veh=%s shot=%u src=%s tgt=%s tgtTeam=%d dist=%.1f "
              "err=%.1f delay=%.2f up=%.1f",
              now, team, shot.playerId, shot.bot.c_str(), shot.launcher.c_str(), templateName(vehicle ? getRootParent(vehicle) : 0).c_str(),
              shot.shotNo, shot.hadTarget ? "target" : "camera", shot.targetName.c_str(), objectTeam(targetObject),
              targetObject ? distance(from, targetObject->getAbsolutePosition()) : -1.0f,
              std::sqrt(shot.offset.x * shot.offset.x + shot.offset.y * shot.offset.y + shot.offset.z * shot.offset.z),
              shot.aimDelay, shot.aimUp);
}

bool steerPoint(const void* component, IObject* projectile, Vec3& point, IObject*& lockVehicle)
{
    lockVehicle = 0;
    Shot* shot = 0;
    for (std::list<Shot>::iterator it = shots().begin(); it != shots().end(); ++it)
        if (it->component == component && !it->ended && it->missile.get() == projectile)
            shot = &*it;
    if (!shot || !shot->hadTarget)
        return false;

    const double now = WorldPref::getWorldTime();
    IObject* const target = shot->target.get();
    if (target)
    {
        // Record the target's position, then steer to where it was aimDelay seconds ago.
        shot->history.push_back(std::make_pair(now, target->getAbsolutePosition()));
        const double wanted = now - static_cast<double>(shot->aimDelay > 0.0f ? shot->aimDelay : 0.0f);
        while (shot->history.size() > 1 && shot->history[1].first <= wanted)
            shot->history.pop_front();
        const Vec3& delayed = shot->history.front().second;
        point.x = delayed.x + shot->offset.x;
        point.y = delayed.y + shot->aimUp + shot->offset.y;
        point.z = delayed.z + shot->offset.z;
        lockVehicle = target;
    }
    else
    {
        // The target is gone (destroyed or removed): keep flying to the last steer point.
        point = shot->lastSteer;
    }
    shot->lastSteer = point;
    shot->hasSteer = true;
    ++shot->steers;
    return true;
}

void noteDetonate(IObject* projectile, IObject* hitObject, const Vec3& position)
{
    if (shots().empty() || !projectile)
        return;
    for (std::list<Shot>::iterator it = shots().begin(); it != shots().end(); ++it)
    {
        if (it->ended || it->missile.get() != projectile)
            continue;
        Shot& shot = *it;
        shot.ended = true;
        shot.detonated = true;
        shot.endTime = WorldPref::getWorldTime();
        shot.endPosition = position;
        IObject* const hitRoot = hitObject ? getRootParent(hitObject) : 0;
        IObject* const target = shot.target.get();
        shot.hitName = templateName(hitRoot);
        shot.hitTeam = objectTeam(hitRoot);
        shot.hitIsTarget = hitRoot && hitRoot == target;
        shot.missToTarget = target ? distance(position, target->getAbsolutePosition()) : -1.0f;
        return;
    }
}

void noteDamage(IObject* victim, float amount, int playerId, unsigned int weaponObjectId)
{
    if (shots().empty())
        return;
    // Newest first: the open or most recently ended shot of this player and weapon.
    for (std::list<Shot>::reverse_iterator it = shots().rbegin(); it != shots().rend(); ++it)
    {
        if (it->playerId != playerId
            || (weaponObjectId != it->firearmId && weaponObjectId != it->projectileId))
            continue;
        IObject* const root = victim ? getRootParent(victim) : 0;
        it->damage += amount;
        if (root && root == it->target.get())
            it->damageTarget += amount;
        if (root)
            it->victims.insert(root);
        return;
    }
}

void flushShots()
{
    if (shots().empty())
        return;
    const double now = WorldPref::getWorldTime();
    for (std::list<Shot>::iterator it = shots().begin(); it != shots().end();)
    {
        if (!it->ended && !it->missile.get() && now - it->launchTime > 0.1)
            markLost(*it, now);
        else if (!it->ended && now - it->launchTime > kLostAfter)
            markLost(*it, now);
        if (it->ended && now - it->endTime >= kDamageGrace)
        {
            writeImpact(*it);
            it = shots().erase(it);
        }
        else
            ++it;
    }
}

} // namespace bottv
} // namespace world
} // namespace hfe
} // namespace dice
