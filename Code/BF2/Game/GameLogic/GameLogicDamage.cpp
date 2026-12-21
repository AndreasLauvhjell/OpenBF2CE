// Damage calculation and server-side application. [INFERRED] source path.

#include "GameLogicDamage.h"

#include <cmath>
#include <cstring>
#include <map>

#include "../../Core/Ids.h"
#include "../../Core/IBase.h"
#include "../../Core/EventManager.h"                      // eventManager->postEvent(cat, id, void*, float)
#include "../../Core/StringUtil.h"
#include "../Utility/Vars.h"
#include "../IGame.h"                                     // game - exitVehicle, the two sends
#include "../IGameLogic.h"                                // gameLogic - getHitIndicationThreshold, killPlayer
#include "../Common/GameEvent.h"                          // PostRemoteEvent
#include "../Common/OpenBF2Channel.h"                     // [CHOSEN, not recovered] kill distance (MSG_KILL_DISTANCE)
#include "../Common/VehicleDestroyedRecord.h"             // [CHOSEN, not recovered] destroyed vehicle record
#include "../Common/KillRecord.h"                         // [CHOSEN, not recovered] kill record
#include "../Common/HeadMaterial.h"                       // [CHOSEN, not recovered] its headshot test
#include "../GameServer/KillfeedPolicy.h"                 // [CHOSEN, not recovered] openbf2.sv.killfeed.*
#include "../GameEvents/KilledByEvent.h"
#include "../GameServer/ServerSettings.h"                 // the four friendly-fire percentages
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ObjectLayoutAccess.h"                // +0x3C armor
#include "../Objects/Game/TargetObject.h"                  // designated-target player id (+0x14C)
#include "../Objects/Game/HelmetDrop.h"                    // [CHOSEN, not recovered] armHeadKillHelmetDrop
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/Projectiles/GenericProjectile.h"      // typed IProjectileObject -> only implementor
#include "../Objects/Base/SimpleObjectTemplate.h"          // [CHOSEN, not recovered] the projectile's material
#include "../../Core/System.h"                             // [CHOSEN, not recovered] WorldPref::getWorldTime
#include "../Python/PythonHost.h"                         // buildArgs, pythonHost()->handleEvent
#include "../../Core/TempBotReactLog.h"                    // [TEMP] BF2_LOG_BOTREACT
#include "../../Core/SimulationTickRate.h"                 // [TEMP]
#include "../../Core/System.h"                             // [TEMP] WorldPref::getTickCount
#include "../Python/PyRef.h"
#include "../../Math/Mat4.h"                              // calcLookAtMatrix
#include "../../Scene/Object/PlayerManager.h"             // playerManager
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "Player.h"                                       // dice::hfe::getPlayer; the +0x264 stamp
#include "../../AI/AIInterface/AIInstance.h"               // ai::g_aiInstance - the team-kill AI event gate
#include "../../AI/AIInterface/BFKnowledge/BFCollisionHandler.h"
#include "../../AI/AIDLL/AI/Main/CommonSingletonServer.h"
#if DEDICATED
#include "../Main/ServerStatusFeed.h"                     // [CHOSEN, not recovered] status screen kill feed
#endif

namespace dice {
namespace hfe {

namespace world {

namespace {
// the TU's one tunable (static initialiser 0x80E1790). It lives in this TU, not
// GameLogicExplosion's (whose header lists it "alongside" - the initialiser says otherwise).
int* const g_showDamageIndicatorForAll = Vars::getInt("show-damage-ndicator-for-all", 1);   // sic

// a debug byte read by calcDamage, ArmorGLComp::damage and GenericFireArm, written
// by nothing in this image. [CHOSEN name]
const bool g_damageDebugLocalPlayer = false;

IArmorGLComp* findArmor(IObject* start, IObject*& owner)
{
    for (IObject* o = start; o; o = o->getParent())
        if (IObjectComponent* c = object_detail::LayoutAccess::armorComponent(o))
        {
            owner = o;
            return static_cast<IArmorGLComp*>(c);
        }
    owner = 0;
    return 0;
}
IPlayerControlObject* findPco(IObject* start)
{
    for (IObject* o = start; o; o = o->getParent())
        if (void* p = o->queryInterface(IID_IPlayerControlObject))
            return static_cast<IPlayerControlObject*>(p);
    return 0;
}

#if DEDICATED
// [CHOSEN, not recovered] Adds the kill the clients are about to be told about to the dedicated
// server's status screen (Game/Main/ServerStatusFeed.h). credited is the weapon, or the vehicle on a
// vehicle kill, whose template name the line shows. metres is the shot distance (negative: none);
// material is the killing hit's surface material; the headshot test is the one the kill record and the
// client kill feed use (isHeadMaterial, Game/Common/HeadMaterial.h).
void reportKillToStatusFeed(IPlayer* attacker, IPlayer* victim, IObject* credited, bool teamKill,
                            float metres, int material)
{
    const bool headshot = isHeadMaterial(static_cast<unsigned short>(material));
    const IObjectTemplate* const creditedTemplate = credited ? credited->getTemplate() : 0;
    status_feed::addKill(attacker ? attacker->getName() : std::string(),
                         attacker ? attacker->getTeam() : 0,
                         victim->getName(), victim->getTeam(),
                         creditedTemplate ? creditedTemplate->getName() : std::string(),
                         teamKill, metres, headshot);
}
#endif

// Typed laser-assist access without a partial projectile-interface vtable.
// Reads the designated target and its replicated designating-player ID.
IObject* projectileObjectGetDesignatedTarget(void* projectileObject)
{
    IProjectileObject* const projectile = static_cast<IProjectileObject*>(projectileObject);
    return static_cast<GenericProjectile*>(projectile)->getTargetObject();
}

int designatedTargetGetPlayerId(IObject* target)
{
    return static_cast<TargetObject*>(target)->getTargetPlayerId();
}

// [CHOSEN, not recovered] A commander's shot is an artillery shot (killfeed-artillery-kill-rule.md): the shell
// starts far from the target, so its launch-to-target distance is no shot distance. It is never recorded for
// statistics; the kill distance message still carries it (without shot marks) and the client hides it unless
// openbf2.hud.killfeed.artillerydistance is on.
bool isArtilleryAttacker(IPlayer* attacker)
{
    return attacker && attacker->getIsCommander();
}

// [CHOSEN, not recovered] The shot distance to a target's root object. Only damage that came from a
// projectile has one: retail hands serverGiveDamage the projectile itself as the source object (bullets
// from serverHandleCollisionForProjectile, which also passes getStartPos() as the position - Linux bf2
// 0x489F20 amd64; explosions from GameLogicExplosion with the exploding projectile). The distance runs
// from the projectile's launch position (muzzle, throw or launch point), returned in shotPosition - not
// from getStartPos(), which ricochet and penetration move to the surface. False for a crash, a fall or
// scripted damage.
bool shotDistance(IObject* sourceObject, IObject* targetRoot, Vec3& shotPosition, float& metres)
{
    if (!sourceObject || !targetRoot)
        return false;
    IObject* const sourceRoot = getRootParent(sourceObject);
    void* const face = sourceRoot ? sourceRoot->queryInterface(IID_IProjectileObject) : 0;
    if (!face)
        return false;
    GenericProjectile* const projectile = static_cast<GenericProjectile*>(static_cast<IProjectileObject*>(face));
    const Vec3 start = projectile->getLaunchPos();
    const Vec3& at = targetRoot->getAbsolutePosition();
    const float dx = at.x - start.x;
    const float dy = at.y - start.y;
    const float dz = at.z - start.z;
    shotPosition = start;
    metres = std::sqrt(dx * dx + dy * dy + dz * dz);
    return true;
}

// [CHOSEN, not recovered] Kill feed shot flags: what one projectile did before it hit (see the header).
struct ShotMarks
{
    float  launchTime;     // GenericProjectile::getWorldLaunchTime, guards against a reused object address
    double noted;          // world time of the last mark, for expiry
    bool   wallbang;
    bool   ricochet;
};
const double kShotMarkLifetimeSeconds = 30.0;   // longer than any bullet's time to live

std::map<const IObject*, ShotMarks>& shotMarks()
{
    static std::map<const IObject*, ShotMarks> marks;
    return marks;
}

GenericProjectile* projectileOf(IObject* object)
{
    IObject* const root = object ? getRootParent(object) : 0;
    void* const face = root ? root->queryInterface(IID_IProjectileObject) : 0;
    return face ? static_cast<GenericProjectile*>(static_cast<IProjectileObject*>(face)) : 0;
}

// The marks of `projectile`, created on first use; stale entries go first.
ShotMarks& marksFor(IObject* root, GenericProjectile* projectile)
{
    const double now = WorldPref::getWorldTime();
    std::map<const IObject*, ShotMarks>& marks = shotMarks();
    static double lastPrune = 0.0;
    if (now - lastPrune > 1.0 || now < lastPrune)   // at most once a second; a new round resets world time
    {
        lastPrune = now;
        for (std::map<const IObject*, ShotMarks>::iterator it = marks.begin(); it != marks.end();)
        {
            if (now - it->second.noted > kShotMarkLifetimeSeconds || now < it->second.noted)
                marks.erase(it++);
            else
                ++it;
        }
    }
    ShotMarks& entry = marks[root];
    if (entry.noted == 0.0 || entry.launchTime != projectile->getWorldLaunchTime())
    {
        entry.launchTime = projectile->getWorldLaunchTime();
        entry.wallbang = false;
        entry.ricochet = false;
    }
    entry.noted = now;
    return entry;
}

// Andreas' rule: only bullets carry the flags - projectiles whose material is Bullet_small_arms (38) or
// Bullet_50caliber (39) in Common/Material/materialManagerDefine.con.
bool isBulletProjectile(IObject* root)
{
    // queryImplementation is not const; the template is only read.
    IObjectTemplate* const objectTemplate = root ? const_cast<IObjectTemplate*>(root->getTemplate()) : 0;
    SimpleObjectTemplate* const simple = objectTemplate ? static_cast<SimpleObjectTemplate*>(
        objectTemplate->queryImplementation(CID_SimpleObjectTemplate)) : 0;
    const int material = simple ? simple->getMaterial() : -1;
    return material == 38 || material == 39;
}

// KillDistance::flags for a kill by sourceObject; 0 for anything but a marked bullet.
// The marks of the bullet behind a kill, whatever the kill feed policy (statistics use these); empty for
// anything but a marked bullet.
ShotMarks recordedMarksFor(IObject* sourceObject)
{
    ShotMarks none = {0.0f, 0.0, false, false};
    GenericProjectile* const projectile = projectileOf(sourceObject);
    IObject* const root = projectile ? getRootParent(sourceObject) : 0;
    if (!root || !isBulletProjectile(root))
        return none;
    std::map<const IObject*, ShotMarks>::const_iterator it = shotMarks().find(root);
    if (it == shotMarks().end() || it->second.launchTime != projectile->getWorldLaunchTime())
        return none;
    return it->second;
}

unsigned char shotFlagsFor(IObject* sourceObject)
{
    const ShotMarks marks = recordedMarksFor(sourceObject);
    const killfeed_policy::KillfeedPolicy& policy = killfeed_policy::killfeedPolicy();
    unsigned char flags = 0;
    if (marks.wallbang && policy.wallbangShow) flags |= openbf2_channel::kKillDistanceWallbang;
    if (marks.ricochet && policy.ricochetShow) flags |= openbf2_channel::kKillDistanceRicochet;
    return flags;
}

// [CHOSEN, not recovered] openbf2.sv.killfeed.distance.show: the shot distance of a kill, sent over the OpenBF2
// extension channel (Game/Common/OpenBF2Channel.h) to every client that announced CAP_KILL_DISTANCE,
// just before the retail KilledByEvent of the same kill.
void sendKillDistanceFor(IPlayer* attacker, const KilledByData& data, IObject* sourceObject, IObject* victimRoot)
{
    Vec3 shotPosition;
    float metres = 0.0f;
    if (data.killerPlayerId == data.victimPlayerId
        || !shotDistance(sourceObject, victimRoot, shotPosition, metres))
        return;
    openbf2_channel::KillDistance message;
    message.version        = openbf2_channel::kKillDistanceVersion;
    message.victimPlayerId = data.victimPlayerId;
    message.killerPlayerId = data.killerPlayerId;
    // [CHOSEN, not recovered] wallbang / ricochet; an artillery kill carries no mark
    message.flags          = isArtilleryAttacker(attacker) ? 0 : shotFlagsFor(sourceObject);
    message.metres         = metres;
    openbf2_channel::sendKillDistance(message);
}

// [CHOSEN, not recovered] openbf2.sv.killfeed.destroyedvehicle.show: tells every client that announced CAP_KILL_VEHICLE
// that this kill destroyed the victim's vehicle (vehicleRoot), just before the retail KilledByEvent.
void sendKillVehicleFor(const KilledByData& data, IObject* vehicleRoot)
{
    if (!vehicleRoot || data.killerPlayerId == data.victimPlayerId)
        return;
    openbf2_channel::KillVehicle message;
    message.version        = openbf2_channel::kKillVehicleVersion;
    message.victimPlayerId = data.victimPlayerId;
    message.killerPlayerId = data.killerPlayerId;
    message.flags          = openbf2_channel::kKillVehicleDestroyed;
    message.templateId     = vehicleRoot->getTemplate()->getId();
    openbf2_channel::sendKillVehicle(message);
}

// [CHOSEN, not recovered] The vehicle whose own explosion did this damage, or null. When a vehicle is wrecked, and
// again when its wreck is destroyed, ArmorGLComp::updateStatus (Linux ia32 0x082194A0, amd64 0x005B34B0) first sets
// the armor's destroyed flag and then calls GameLogic::handleExplosion with the vehicle itself as the source
// projectile, its last hit player as the attacker and no weapon or vehicle. GameLogicExplosion::
// serverUpdateExplosionDamage (ia32 0x080E22D0, amd64 0x0048F6D0) hands that source unchanged to giveDamage as
// sourceObject. So: a source that is a player control object (not a soldier, ladder or parachute), not a
// projectile, whose armor counts as destroyed, and no weapon. The victim's own vehicle (its occupants) is not
// counted: those deaths come with the vehicle itself. bf2_w32ded has no symbols here [UNRESOLVED].
IObject* explodingVehicleOf(IObject* sourceObject, IObject* weapon, IObject* victimRoot)
{
    if (!sourceObject || weapon)
        return 0;
    IObject* const root = getRootParent(sourceObject);
    if (!root || root == victimRoot || root->queryInterface(IID_IProjectileObject)
        || !root->queryInterface(IID_IPlayerControlObject))
        return 0;
    const unsigned int classId = root->getTemplate()->getClassID();
    if (classId == CID_SoldierTemplate || classId == CID_LadderContainerTemplate || classId == CID_ParachuteTemplate)
        return 0;
    IObject* owner = 0;
    IArmorGLComp* const armor = findArmor(root, owner);
    return armor && armor->isDestroyed() ? root : 0;
}

// [CHOSEN, not recovered] The wreck a dying occupant sits in, or null. Used for the "destroyed vehicle" mark of an
// occupant who dies after the vehicle's hit points already reached zero: the blast of its own wreck (ArmorGLComp::
// updateStatus sets the armor's destroyed flag, then handleExplosion; see explodingVehicleOf), a crash, a burn-out or
// a later shell. In serverGiveDamage the kill event (game vtable slot 0x94) is sent before killPlayer (slot 0x6C)
// in the same loop (Linux ia32 0x080DFFF0, amd64 0x0048C400), so the victim still sits in the vehicle here.
// A soldier on foot, a ladder and a parachute are no vehicle. The mark only picks the icon of this kill line.
IObject* destroyedVehicleOf(IPlayer* victim)
{
    IObject* const vehicle = victim ? victim->getVehicle() : 0;
    IObject* const root = vehicle ? getRootParent(vehicle) : 0;
    if (!root || !root->queryInterface(IID_IPlayerControlObject))
        return 0;
    const unsigned int classId = root->getTemplate()->getClassID();
    if (classId == CID_SoldierTemplate || classId == CID_LadderContainerTemplate || classId == CID_ParachuteTemplate)
        return 0;
    IObject* owner = 0;
    IArmorGLComp* const armor = findArmor(root, owner);
    return armor && armor->isDestroyed() ? root : 0;
}

// [CHOSEN, not recovered] openbf2.sv.killfeed.vehicleexplosion.show: tells every client that announced
// CAP_KILL_EXPLOSION that this kill came from the explosion of `exploding`, just before the retail KilledByEvent.
void sendKillExplosionFor(const KilledByData& data, IObject* exploding)
{
    if (!exploding || data.killerPlayerId == data.victimPlayerId)
        return;
    openbf2_channel::KillExplosion message;
    message.version        = openbf2_channel::kKillExplosionVersion;
    message.victimPlayerId = data.victimPlayerId;
    message.killerPlayerId = data.killerPlayerId;
    message.reserved       = 0;
    message.templateId     = exploding->getTemplate()->getId();
    openbf2_channel::sendKillExplosion(message);
}

// [CHOSEN, not recovered] A template's name for the statistics records; empty without one.
std::string recordTemplateName(const IObjectTemplate* objectTemplate)
{
    return objectTemplate ? std::string(objectTemplate->getName()) : std::string();
}

// [CHOSEN, not recovered] The name of what the attacker used, picked as fillKilledByData picks the kill
// event's vehicle: the default soldier while a child soldier is active, else the root of `vehicle`.
std::string attackerVehicleName(IPlayer* attacker, IObject* vehicle)
{
    if (!vehicle)
        return std::string();
    IPlayerControlObject* const attackerPco = attacker ? findPco(attacker->getVehicle()) : 0;
    if (attackerPco && attackerPco->isChildSoldierActive())
    {
        IObject* const soldier = attacker->getDefaultVehicle();
        return soldier ? recordTemplateName(soldier->getTemplate()) : std::string();
    }
    return recordTemplateName(getRootParent(vehicle)->getTemplate());
}

// [CHOSEN, not recovered] The script event OpenBF2PlayerKilled (statistics, bots included, whatever the kill
// feed settings) for the kill just reported through retail's PlayerKilled, with the same weapon.
void raiseKillRecord(IPlayer* attacker, IPlayer* victim, IObject* sourceObject, IObject* victimRoot,
                     IObject* killerWeapon, IObject* vehicle, int material)
{
    KillRecord record;
    record.attackerId      = attacker ? attacker->getId() : -1;
    record.victimId        = victim->getId();
    record.weaponTemplate  = killerWeapon ? recordTemplateName(killerWeapon->getTemplate()) : std::string();
    record.vehicleTemplate = attackerVehicleName(attacker, vehicle);
    record.headshot        = isHeadMaterial(static_cast<unsigned short>(material));
    record.shotPosition    = Vec3();
    record.metres          = 0.0f;
    record.hasShot         = attacker && attacker != victim && !isArtilleryAttacker(attacker)
        && shotDistance(sourceObject, victimRoot, record.shotPosition, record.metres);
    record.victimPosition  = victimRoot->getAbsolutePosition();
    const ShotMarks marks  = recordedMarksFor(sourceObject);   // [CHOSEN, not recovered] wallbang / ricochet
    record.wallbang        = record.hasShot && marks.wallbang;
    record.ricochet        = record.hasShot && marks.ricochet;
    IObject* const exploding = explodingVehicleOf(sourceObject, killerWeapon, victimRoot);
    record.vehicleExplosion = exploding != 0;
    record.explodingVehicleTemplate = exploding ? recordTemplateName(exploding->getTemplate()) : std::string();
    python::raiseOpenBF2PlayerKilled(victim, attacker, record);
}

// [CHOSEN, not recovered] A vehicle destroyed with an enemy of the attacker inside (an empty or own-team
// vehicle counts for nothing). Soldiers, ladders and parachutes are player control objects too and are
// skipped. One record goes to the scripts (OpenBF2VehicleDestroyed, bots included, whatever the kill feed
// settings) and fills the attacker's "You destroyed" line, queued so it follows the step's kill events.
void recordVehicleDestroyed(IPlayer* attacker, const std::list<IPlayer*>& occupants, IObject* sourceObject,
                            IObject* vehicleRoot, IObject* killerWeapon, IObject* vehicle)
{
    if (!attacker || !vehicleRoot)
        return;
    const unsigned int classId = vehicleRoot->getTemplate()->getClassID();
    if (classId == CID_SoldierTemplate || classId == CID_LadderContainerTemplate || classId == CID_ParachuteTemplate)
        return;
    int enemiesInside = 0;
    for (std::list<IPlayer*>::const_iterator it = occupants.begin(); it != occupants.end(); ++it)
        if ((*it)->getTeam() != attacker->getTeam())
            ++enemiesInside;
    if (!enemiesInside)
        return;

    VehicleDestroyedRecord record;
    record.attackerId      = attacker->getId();
    record.templateId      = vehicleRoot->getTemplate()->getId();
    record.templateName    = vehicleRoot->getTemplate()->getName();
    record.shotPosition    = Vec3();
    record.metres          = 0.0f;
    record.hasShot         = !isArtilleryAttacker(attacker)
        && shotDistance(sourceObject, vehicleRoot, record.shotPosition, record.metres);
    record.vehiclePosition = vehicleRoot->getAbsolutePosition();
    record.enemiesInside   = enemiesInside;
    record.weaponTemplate  = killerWeapon ? recordTemplateName(killerWeapon->getTemplate()) : std::string();
    record.vehicleTemplate = attackerVehicleName(attacker, vehicle);

    openbf2_channel::VehicleDestroyed message;
    message.version        = openbf2_channel::kVehicleDestroyedVersion;
    message.killerPlayerId = static_cast<unsigned char>(record.attackerId);
    message.flags          = static_cast<unsigned char>(
        record.hasShot ? openbf2_channel::kVehicleDestroyedHasDistance : 0);
    message.reserved       = 0;
    message.templateId     = record.templateId;
    message.metres         = record.metres;
    openbf2_channel::queueVehicleDestroyed(message);

    python::raiseOpenBF2VehicleDestroyed(attacker, vehicleRoot, record);
}
} // namespace

// [CHOSEN, not recovered] Kill feed shot flags (see the header). Only bullets are tracked.
void noteProjectileWallPenetration(IObject* projectile)
{
    GenericProjectile* const typed = projectileOf(projectile);
    IObject* const root = typed ? getRootParent(projectile) : 0;
    if (root && isBulletProjectile(root))
        marksFor(root, typed).wallbang = true;
}

void noteProjectileRicochet(IObject* projectile)
{
    GenericProjectile* const typed = projectileOf(projectile);
    IObject* const root = typed ? getRootParent(projectile) : 0;
    if (root && isBulletProjectile(root))
        marksFor(root, typed).ricochet = true;
}

void fillKilledByData(KilledByData& data, IPlayer* killer, IPlayer* victim, IObject* weapon,
                      IObject* vehicle, IArmorGLComp* armor, int material, bool vehicleKill)
{
    data.victimPlayerId = static_cast<unsigned char>(victim->getId());            // +0x54
    data.field04 = static_cast<unsigned short>(material);
    if (killer)
    {
        data.killerPlayerId = static_cast<unsigned char>(killer->getId());
        data.isKillerPlayerAlive = true;
    }
    else
        data.isKillerPlayerAlive = false;
    if (!vehicleKill && weapon)
        data.someObjTemplateId = weapon->getTemplate()->getId();                  // +0x0C
    if (vehicle)
    {
        IPlayerControlObject* killerPco = 0;
        if (killer)
            killerPco = findPco(killer->getVehicle());                            // +0x48
        if (killerPco && killerPco->isChildSoldierActive())                       // +0x140
            data.vehicleTemplateId = killer->getDefaultVehicle()->getTemplate()->getId();   // +0x08
        else
            data.vehicleTemplateId = getRootParent(vehicle)->getTemplate()->getId();
    }
    if (armor)
    {
        data.lastHitBoneIndex = static_cast<unsigned char>(armor->getLastHitBoneIndex());   // +0xB8
        data.lastHitDirection = armor->getLastHitDirection();                     // +0xC0
    }
}

float GameLogicDamage::calcDamage(IObject* object, float damage, int team, bool splash,
                                  bool noFriendlyFireMod)
{
    if (g_damageDebugLocalPlayer)
    {
        const std::list<IPlayer*>& players = playerManager->getPlayers();        // +0x3C
        for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
        {
            IPlayer* p = getPlayer(*it);
            if (p->getDefaultVehicle() == object                                   // +0xA4
                || (*it)->getVehicle() == object                                   // +0x48
                || getRootParent((*it)->getVehicle()) == object)
            {
                if (*it == playerManager->getLocalHumanPlayer())                  // +0x30
                    return 0.0f;
            }
        }
    }

    IObject* root = getRootParent(object);
    IPlayerControlObject* pco = findPco(object);
    float mod = 1.0f;
    if (pco && (!pco->getVehicleMod(static_cast<VehicleMod>(4))                  // +0xE4
                || !pco->getVehicleMod(static_cast<VehicleMod>(5))))
    {
        if (pco->getVehicleMod(static_cast<VehicleMod>(4)))
            mod = 0.9f;
        else
            mod = pco->getVehicleMod(static_cast<VehicleMod>(5)) ? 1.1f : 1.0f;
    }

    bool soldierLike = false;
    const IObjectTemplate* rootTemplate = root->getTemplate();
    if (rootTemplate
        && (rootTemplate->getClassID() == CID_SoldierTemplate
            || root->getTemplate()->getClassID() == CID_LadderContainerTemplate))
        soldierLike = true;

    if (team <= 0 || noFriendlyFireMod || !pco)
        return damage * mod;

    const bool sameTeam = pco->getTeam() == team;                                // +0x98
    int percent;
    if (splash)
    {
        if (soldierLike && sameTeam)
            percent = serverSettings->m_soldierSplashFriendlyFire;                // +0x88
        else if (!soldierLike && sameTeam)
            percent = serverSettings->m_vehicleSplashFriendlyFire;                // +0x8C
        else
            return damage * mod;
    }
    else
    {
        if (soldierLike && sameTeam)
            percent = serverSettings->m_soldierFriendlyFire;                      // +0x80
        else if (!soldierLike && sameTeam)
            percent = serverSettings->m_vehicleFriendlyFire;                      // +0x84
        else
            return damage * mod;
    }
    damage = static_cast<float>(percent) / 100.0f * damage;
    return damage * mod;
}

// serverGiveDamage - 0x80DFFF0, 5,396 B. See the header block for the shape; the comments below
// mark the places where the raw overrode the decompile.
void GameLogicDamage::serverGiveDamage(IObject* object, float damage, IPlayer* attacker,
                                       std::list<WeakPtr<IPlayer> >* assistList, IObject* sourceObject,
                                       int team, IObject* weapon, IObject* vehicle, Vec3 position,
                                       Vec3 direction, int material, bool lastDamageType, bool /*unused*/,
                                       bool canTK, bool vehicleKill)
{
    IObject* owner = 0;
    IArmorGLComp* armor = findArmor(object, owner);
    if (!owner || !armor || armor->isInvunerable() || owner->isObjectDestroyed())   // +0x108, slot 15
        return;

    // the team filter and the last-hit record
    IPlayer* credited = attacker;
    bool stampLastHit = true;
    if (team > 0)
    {
        if (!attacker)
            stampLastHit = false;
        else if (attacker->getTeam() != team)                                     // +0xE8
        {
            attacker = 0;
            credited = 0;
        }
    }
    if (stampLastHit && credited)
    {
        armor->setLastHitPlayer(credited);                                        // +0xCC
        armor->setLastHitWeapon(weapon);                                          // +0xDC
        armor->setLastHitVehicle(vehicle);                                        // +0xE4
        armor->setLastHitCanTK(canTK);                                            // +0xD4
        armor->setLastDamageType(lastDamageType ? 1 : 0);                         // +0xEC
    }

    IObject* root = getRootParent(owner);
    const Vec3& rootPos = root->getAbsolutePosition();                            // +0x6C
    Vec3 hitPlace;
    hitPlace.x = position.x - rootPos.x;
    hitPlace.y = position.y - rootPos.y;
    hitPlace.z = position.z - rootPos.z;
    armor->setLastHitPlace(hitPlace);                                             // +0xC4
    armor->setLastHitDirection(direction, false);                                 // +0xBC
    if (!const_cast<IObjectTemplate*>(owner->getTemplate())->queryImplementation(CID_SimpleObjectTemplate))
        return;

    // the victims
    bool teamKill = false;
    IPlayer* seatPlayer = 0;
    bool fullDestroy = false;
    std::list<IPlayer*> victims;
    std::map<IPlayer*, int> assists;
    bool dies = false;
    bool wreckDies = false;
    const bool wasDamaged = armor->getStatus() != 0;                              // +0x5C
    bool soldier = owner->getTemplate()->getClassID() == CID_SoldierTemplate;
    // [CHOSEN, not recovered] openbf2.sv.killfeed.destroyedvehicle.show: the damaged object itself is a vehicle, read
    // before retail reuses `soldier` for a soldier riding outside his default vehicle.
    const bool vehicleHit = !soldier;

    IPlayerControlObject* pco = findPco(owner);
    if (pco)
    {
        std::map<int, IPlayerControlObject*>* pcos = pco->getPcos();              // +0x60
        IPlayer* occupant = pco->getOccupingPlayer();                             // +0x10
        // [TEMP] [CHOSEN, not recovered] BF2_LOG_BOTREACT: a bot damaged an enemy soldier. Read only.
        // [RETIRE-WHEN: bot-aim-tickrate-verified]
        if (soldier && occupant && attacker && damage > 0.0f && attacker->getIsAIPlayer()
            && attacker->getTeam() != occupant->getTeam() && tempbotreact::enabled())
            tempbotreact::hit(attacker->getId(), WorldPref::getTickCount(), tickrate::ticksPerSecond());
        if (occupant)
        {
            if (*g_showDamageIndicatorForAll || soldier)
            {
                const float norm = damage / armor->getMaxHitPoints();             // +0x84
                armor->accumulateDamageNorm(norm);                                // +0x110
                if (!attacker || attacker == occupant || attacker->getTeam() != occupant->getTeam() || canTK)
                {
                    const float accumulated = armor->getAccumulatedDamageNorm();  // +0x114
                    if (accumulated > gameLogic->getHitIndicationThreshold())     // +0x284
                    {
                        armor->resetAccumulatedDamageNorm();                      // +0x118
                        // [PLATFORM] ELF +0x1E0 / PE +0x1DC. The ignored float return is
                        // intentional: both retail callers discard it with `fstp st`.
                        occupant->updateHitFromDirection(hitPlace);
                        if (occupant->getId() == 255)
                            eventManager->postEvent(ECHud, 52, 0, 0.0f);          // +0x14
                    }
                }
                else
                    armor->resetAccumulatedDamageNorm();
                if (soldier)
                {
                    fullDestroy = occupant->getDefaultVehicle() != occupant->getVehicle();   // +0xA4, +0x48
                    soldier = !fullDestroy;
                }
            }
        }

        if (!soldier)
        {
            const float hitPoints = armor->getHitPoints();                        // +0x3C
            if (hitPoints - damage > 0.001f)
                fullDestroy = false;
            else
                dies = true;
        }
        else if (armor->getStatus() != 1)
        {
            if (armor->getHitPoints() - damage <= 0.0f)
                dies = true;
        }
        if (soldier)
        {
            const float after = armor->getHitPoints() - damage;
            if (-armor->getMaxWreckHitPoints() >= after)                          // +0x88
                wreckDies = true;
        }

        for (std::map<int, IPlayerControlObject*>::iterator it = pcos->begin(); it != pcos->end(); ++it)
        {
            seatPlayer = getPlayer(it->second->getOccupingPlayer());              // +0x10
            if (!seatPlayer)
                continue;

            if (!dies)
            {
                if (wreckDies)
                    victims.push_back(seatPlayer);
            }
            else if (seatPlayer->getIsAlive() != true)                            // +0x6C
                game->exitVehicle(seatPlayer, true, true);                        // +0xA8
            else if (!attacker)
            {
                seatPlayer->getIsManDown();                                       // +0x100 - result unused
                victims.push_back(seatPlayer);
            }
            else if (seatPlayer->getIsManDown())
                victims.push_back(seatPlayer);
            else
            {
                if (attacker->getTeam() == seatPlayer->getTeam())
                {
                    teamKill = true;
                    if (canTK && attacker != seatPlayer)
                    {
                        // raw 0x80E11EB: `mov [ecx+264h], eax` - Player +0x264 <- killerId + 256
                        static_cast<Player*>(seatPlayer)->m_field264 = attacker->getId() + 256;
                        if (ai::g_aiInstance)
                        {
                            int ids[3] = { attacker->getId(), seatPlayer->getId(), 0 };
                            eventManager->postEvent(ECAI, 11, ids, 0.0f);         // raw 0x80E1255
                        }
                    }
                }
                else
                {
                    if (assistList)
                    {
                        for (std::list<WeakPtr<IPlayer> >::iterator a = assistList->begin();
                             a != assistList->end(); ++a)
                        {
                            if (IPlayer* p = a->get())
                            {
                                const int value = a == assistList->begin() ? 3 : 2;
                                assists.insert(std::make_pair(p, value));
                            }
                        }
                    }
                    if (sourceObject)
                    {
                        if (void* projectile = sourceObject->queryInterface(IID_IProjectileObject))
                        {
                            if (IObject* target = projectileObjectGetDesignatedTarget(projectile))   // +0xC8
                            {
                                const Vec3& a = owner->getAbsolutePosition();
                                const Vec3& b = target->getAbsolutePosition();
                                const float dy = a.y - b.y, dx = a.x - b.x, dz = a.z - b.z;
                                if (sqrtf(dy * dy + dx * dx + dz * dz) < 10.0f)
                                {
                                    IPlayer* designator =
                                        playerManager->getPlayerFromId(designatedTargetGetPlayerId(target));   // +0x20
                                    if (designator && designator != attacker)
                                        assists.insert(std::make_pair(designator, 1));
                                }
                            }
                        }
                    }
                }

                // Selects at most one assist; each ledger entry replaces the candidate, even when skipped later.
                std::list<DamageFromPlayer>* ledger = armor->getDamageFromPlayers();   // +0xF4
                std::map<int, float> byId;
                float best = 0.0f;
                IPlayer* candidate = 0;
                for (std::list<DamageFromPlayer>::iterator r = ledger->begin(); r != ledger->end(); ++r)
                {
                    candidate = r->player.get();
                    if (!candidate || candidate == attacker)
                        continue;
                    if (candidate->getTeam() != seatPlayer->getTeam())
                    {
                        std::map<int, float>::iterator f = byId.find(candidate->getId());
                        if (f == byId.end())
                        {
                            byId.insert(std::make_pair(candidate->getId(), r->amount));
                            if (r->amount > best)
                                best = r->amount;
                        }
                        else
                        {
                            f->second = r->amount + f->second;
                            if (candidate->getId() == f->first)
                                best = f->second;
                            else if (f->second > best)
                            {
                                best = f->second;
                                candidate = playerManager->getPlayerFromId(f->first);
                            }
                        }
                    }
                }
                armor->getTeamDamagePlayers()->clear();                           // +0xFC
                ledger->clear();
                if (candidate)
                {
                    const float norm = best / armor->getMaxHitPoints();
                    if (norm >= 0.5f)
                        assists.insert(std::make_pair(candidate, 2));
                }
                victims.push_back(seatPlayer);
            }

            // The Falcon "Damage" envelope's inputs (BF2.exe 0x5E64A3..0x5E66A2, ledger N2 17b): the
            // look-at frame from the owner to the hit and the owner's three rows. As in the ELF, the calls
            // stay and the haptic block itself is gone (archived device, Code/Archive/NovintFalcon).
            {
                Mat4 lookAt = Mat4::getIdentity();
                owner->getAbsoluteTransformation();                               // +0x84 (row 2)
                owner->getAbsoluteTransformation();                               // (row 0)
                const Mat4& ownerTransform = owner->getAbsoluteTransformation();  // (row 1)
                Vec3 up = { 0.0f, 1.0f, 0.0f };
                calcLookAtMatrix(lookAt, owner->getAbsolutePosition(), position, up);
                IPlayer* const localPlayer = playerManager->getLocalHumanPlayer(); // +0x30
                (void) localPlayer; (void) ownerTransform;
                if (attacker && seatPlayer && attacker != seatPlayer)
                {
                    seatPlayer->getTeam();
                    attacker->getTeam();
                }
            }
        }
    }

    // the AI collision handler
    ai::IBFCollisionHandler* collisionHandler;
    if (attacker && weapon &&
        (collisionHandler = static_cast<ai::IBFCollisionHandler*>(
            ai::CommonSingletonServer::m_iBFCollisionHandler)) && seatPlayer)
    {
        Vec3 pos = position;
        const unsigned int weaponId = weapon->getObjectId();                       // +0x10
        // ..539 / bf2_w32ded.exe 0x58763F..684: the registered IBFCollisionHandler, the same
        // variable (w32ded 0x8B7030, BF2.exe 0xA38688) every other engine report reads. Vec3 is
        // BY value (mangling and PE's twelve stack bytes); GCC passes its copy
        // indirectly. The typed call preserves the native compiler's ABI.
        collisionHandler->handleProjectileDamage(owner, damage, seatPlayer->getId(), weaponId, pos);
    }

    // a vehicle that just died: Python event 24
    if (dies && !wasDamaged)
    {
        if (owner->queryInterface(IID_IPlayerControlObject))
        {
            python::PyRef args = python::buildArgs(owner, attacker);
            python::pythonHost()->handleEvent(static_cast<ScriptEvent>(24), args.get());
        }
    }

    // the kills
    for (std::list<IPlayer*>::iterator v = victims.begin(); v != victims.end(); ++v)
    {
        IPlayer* victim = *v;
        if (!victim->getIsManDown())                                              // +0x100
        {
            if (teamKill && !canTK)
                continue;
            if (attacker && attacker->getScoreData())                             // +0x174 - twice, unused
                attacker->getScoreData();
            IObject* killerWeapon = (vehicle && vehicleKill) ? 0 : weapon;
            {
                python::PyRef args = python::buildArgs(victim, attacker, killerWeapon, assists, vehicle);
                python::pythonHost()->handleEvent(static_cast<ScriptEvent>(1), args.get());
            }
            // [CHOSEN, not recovered] the same kill with its details, for the statistics scripts.
            raiseKillRecord(attacker, victim, sourceObject, root, killerWeapon, vehicle, material);
            KilledByData data;
            std::memset(&data, 0, sizeof(data));
            fillKilledByData(data, attacker, victim, weapon, vehicle, armor, material, vehicleKill);
            // [CHOSEN, not recovered] openbf2.sv.killfeed.distance.show: the distance goes first, in the same
            // per-connection queue, so the client holds it when the kill event builds its line.
            if (attacker && killfeed_policy::killfeedSendsDistance())
                sendKillDistanceFor(attacker, data, sourceObject, root);
            // [CHOSEN, not recovered] openbf2.sv.killfeed.destroyedvehicle.show: this damage hit the vehicle and took
            // its hit points to zero (retail's `dies` on a non-soldier owner), so the victim died with it.
            // The same mark when the vehicle was already destroyed before this kill (its own blast, a crash, a burn-out,
            // artillery): the occupant's line then shows the destroyed icon too. Empty vehicles have no victim, so
            // they still give no line.
            if (attacker && killfeed_policy::killfeedSendsVehicle())
            {
                if (vehicleHit && dies)
                    sendKillVehicleFor(data, root);
                else if (IObject* const wreck = destroyedVehicleOf(victim))
                    sendKillVehicleFor(data, wreck);
            }
#if DEDICATED
            // [CHOSEN, not recovered] the same kill on the dedicated server's status screen, with the shot
            // distance of the kill feed and the kill record (negative: none).
            {
                Vec3 shotPosition;
                float metres = -1.0f;
                if (attacker)
                    shotDistance(sourceObject, root, shotPosition, metres);   // metres unchanged when false
                reportKillToStatusFeed(attacker, victim, (vehicle && vehicleKill) ? vehicle : weapon, teamKill,
                                       metres, material);
            }
#endif
            // [CHOSEN, not recovered] openbf2.sv.killfeed.vehicleexplosion.show: the blast of a destroyed vehicle.
            if (attacker)
                sendKillExplosionFor(data, explodingVehicleOf(sourceObject, weapon, root));
            KilledByEvent* event = new KilledByEvent(data);
            game->sendGameEventToAllConnected(event);                             // +0x94
            eventManager->postEvent(ECGameLogic, 3, &data, 0.0f);                 // raw 0x80E093A..
            // [CHOSEN, not recovered] The notification above serves a hosting client; so does this
            // helmet drop. It does nothing on a dedicated server.
            armHeadKillHelmetDrop(victim, data.field04, data.lastHitDirection);
            for (std::map<IPlayer*, int>::iterator a = assists.begin(); a != assists.end(); ++a)
            {
                IPlayer* player = a->first;
                int score = a->second;
                PostRemoteEvent* remote = new PostRemoteEvent(static_cast<EventCategory>(0), 9,
                                                              player->getId(), &score, 4, 0.0f);
                game->sendGameEventIfConnected(player->getId(), remote);          // +0x98
            }
        }
        if (!soldier || wreckDies)
            gameLogic->killPlayer(victim, true, attacker == 0);                   // +0x6C
    }

    // [CHOSEN, not recovered] once per vehicle, under retail's own event 24 condition; `victims` holds the
    // occupants who were still alive when it died.
    if (dies && !wasDamaged && vehicleHit && owner->queryInterface(IID_IPlayerControlObject))
        recordVehicleDestroyed(attacker, victims, sourceObject, root,
                               (vehicle && vehicleKill) ? 0 : weapon, vehicle);

    // the armor takes it
    IPlayer* perpetrator = 0;
    if (attacker)
    {
        IObject* dummy = 0;
        IArmorGLComp* attackerArmor = findArmor(attacker->getVehicle(), dummy);   // +0x48
        perpetrator = attackerArmor == armor ? 0 : attacker;
    }
    armor->damage(damage, perpetrator);                                           // +0x40
    if (fullDestroy)
        armor->fullDestroy();                                                     // +0x100
}

} // namespace world
} // namespace hfe
} // namespace dice
