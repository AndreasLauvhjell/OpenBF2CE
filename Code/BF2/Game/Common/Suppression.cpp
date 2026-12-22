// [CHOSEN, not recovered] Contract in the header.

#include "Suppression.h"

#include "OpenBF2Channel.h"
#include "../Main/Game.h"                              // isDedicated
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/PlayerControlObjectTemplate.h"      // isOpenVehicle
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/Soldier.h"
#include "../Objects/SuppressionCompTemplates.h"
#if !DEDICATED && __has_include("../Objects/Weapons/SwayComponents/DefaultSwayComp.h")
#include "../Objects/Weapons/SwayComponents/DefaultSwayComp.h"   // [CHOSEN, not recovered] the one sway source
#define BF2_SUPPRESSION_HAS_SWAY 1
#endif
#include "../../Core/EventManager.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"                         // g_system - wall clock
#include "../../Scene/Object/PlayerManager.h"
#if !DEDICATED
#include "../../Sound/BfSound.h"
#endif

#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace suppression {

namespace {

const float  kNearMissRadius  = 2.0f;      // metres, the reach of the retail flyby test
const float  kNearMissHeight  = 1.0f;      // metres above the soldier origin (the feet)
const double kSendInterval    = 0.1;       // seconds between two messages to one victim
const float  kPelletShotFactor = 4.0f;     // a shotgun shot counts once, worth this many pellets
const double kShotMemory      = 30.0;      // seconds a gain is remembered, longer than a projectile flies
const double kShotPurge       = 5.0;       // seconds between two removals of old gains

double now()
{
    return g_system ? g_system->getWallClockTime() : 0.0;
}

// A level that is held until holdUntil and then falls linearly. Shared by server and client.
struct Level
{
    double value;
    double holdUntil;
    float  size;
    float  reductionPerSecond;

    double at(double time) const
    {
        if (time <= holdUntil)
            return value;
        const double left = value - reductionPerSecond * (time - holdUntil);
        return left > 0.0 ? left : 0.0;
    }
};

const world::IObjectTemplate* templateOf(const world::IObject* object)
{
    return object ? object->getTemplate() : 0;
}

template <class Component>
const Component* componentOf(const world::IObject* object, unsigned int interfaceId)
{
    world::IObjectTemplate* const objectTemplate =
        const_cast<world::IObjectTemplate*>(templateOf(object));
    return objectTemplate
        ? static_cast<const Component*>(objectTemplate->queryComponent(interfaceId))
        : 0;
}

// ---- Server state ----

struct Meter
{
    const world::IObject* soldier;       // identity only: a new soldier starts empty
    Level  level;
    double lastSent;
    bool   unsent;
};

std::map<int, Meter>& meters()
{
    static std::map<int, Meter> value;
    return value;
}

bool isListenHost(world::IPlayer* player)
{
    return !isDedicated() && world::playerManager->getLocalHumanPlayer() == player;
}

// The shot a projectile object was last built for. Projectile objects are reused: each launch
// writes its entry again.
struct Shot
{
    unsigned int id;
    bool         pellets;
};

std::map<const world::IObject*, Shot>& shots()
{
    static std::map<const world::IObject*, Shot> value;
    return value;
}

// What a shot has given one victim: (shot, victim id).
struct Given
{
    float  amount;
    double time;
};

typedef std::map<std::pair<unsigned int, int>, Given> GivenMap;

GivenMap& given()
{
    static GivenMap value;
    return value;
}

// Null: no fire component built the projectile.
const Shot* shotOf(const world::IObject* projectile)
{
    const std::map<const world::IObject*, Shot>::const_iterator it = shots().find(projectile);
    return it == shots().end() ? 0 : &it->second;
}

// One shot gives one victim only its largest amount: another pellet, a second step that sees the same
// pass, or the explosion after a near miss adds only what exceeds the earlier amount. Returns that
// part, 0 for nothing. Without a shot all of `amount` counts.
float claimGain(const Shot* shot, int victim, float amount, double time)
{
    if (!shot)
        return amount;
    const std::pair<unsigned int, int> key(shot->id, victim);
    const GivenMap::iterator it = given().find(key);
    if (it == given().end())
    {
        const Given first = {amount, time};
        given()[key] = first;
        return amount;
    }
    it->second.time = time;
    if (!(amount > it->second.amount))
        return 0.0f;
    const float part = amount - it->second.amount;
    it->second.amount = amount;
    return part;
}

void purgeGiven(double time)
{
    static double next = 0.0;
    if (time < next)
        return;
    next = time + kShotPurge;
    for (GivenMap::iterator it = given().begin(); it != given().end();)
    {
        if (time - it->second.time > kShotMemory)
            given().erase(it++);
        else
            ++it;
    }
}

// True when fire can reach `body`: on foot or man-down (no parent object), or in a position whose
// template says ObjectTemplate.isOpenVehicle - the flag Player::hasGasCloudImmunity reads (ELF
// 0x080F6810, PE bf2_w32ded 0x004760D0). Ladders and open seats set it, closed seats do not.
bool isExposed(world::IPlayer* player, const world::IObject* body)
{
    if (!body->getParent())
        return true;
    const world::IObject* const position = static_cast<world::IObject*>(player->getVehicle());
    if (position == body)
        return true;
    const world::IObjectTemplate* const positionTemplate = templateOf(position);
    if (!positionTemplate)
        return false;
    const world::IPlayerControlObjectTemplate* const control =
        static_cast<const world::IPlayerControlObjectTemplate*>(
            positionTemplate->queryInterface(world::IID_IPlayerControlObjectTemplate));
    return control
        && static_cast<const world::PlayerControlObjectTemplate*>(control)->getIsOpenVehicle();
}

// The player whose body `soldier` is, if it can gain suppression now; else null. Bots always can,
// a joined human needs the channel capability.
world::IPlayer* victimOf(world::IObject* soldier)
{
    const world::IObjectTemplate* const soldierTemplate = templateOf(soldier);
    if (!soldierTemplate || soldierTemplate->getClassID() != world::CID_SoldierTemplate)
        return 0;
    world::IPlayer* const player = static_cast<world::Soldier*>(soldier)->getOccupingPlayer();
    if (!player || !player->getIsAlive()                  // man-down is still alive
        || static_cast<world::IObject*>(player->getDefaultVehicle()) != soldier)
        return 0;
    if (!isExposed(player, soldier))
        return 0;
    if (!player->getIsAIPlayer() && !isListenHost(player)
        && !(openbf2_channel::serverClientCapabilities(player->getId()) & openbf2_channel::CAP_SUPPRESSION))
        return 0;
    return player;
}

bool isTeammate(world::IPlayer* shooter, world::IPlayer* victim)
{
    return shooter && shooter != victim && shooter->getTeam() == victim->getTeam();
}

void send(world::IPlayer* victim, Meter& meter, double time)
{
    meter.lastSent = time;
    meter.unsent = false;
    if (victim->getIsAIPlayer())
        return;                                          // a bot meter stays on the server
    openbf2_channel::SuppressionMessage message = openbf2_channel::SuppressionMessage();
    message.version            = openbf2_channel::kSuppressionVersion;
    message.level              = static_cast<float>(meter.level.at(time));
    message.size               = meter.level.size;
    message.lockSeconds        = meter.level.holdUntil > time
                               ? static_cast<float>(meter.level.holdUntil - time) : 0.0f;
    message.reductionPerSecond = meter.level.reductionPerSecond;
    if (isListenHost(victim))
        openbf2_channel::clientHandleSuppression(&message);   // the host has no connection to itself
    else
        openbf2_channel::sendSuppression(victim->getId(), message);
}

// openbf2.sv.suppression.fillScale: every server gain is multiplied by it (default 1).
float& fillScaleSetting()
{
    static float value = 1.0f;
    return value;
}

// minHold: seconds this gain is held at least. A later, shorter gain does not cut an older hold.
void add(world::IObject* soldier, world::IPlayer* victim, float amount, float minHold = 0.0f)
{
    // The kit decides; a soldier template may carry the meter for soldiers whose kit has none.
    world::Soldier* const body = static_cast<world::Soldier*>(soldier);
    const world::SuppressionMeterCompTemplate* settings =
        componentOf<world::SuppressionMeterCompTemplate>(
            static_cast<world::IObject*>(body->getKit()), world::IID_ISuppressionMeterCompTemplate);
    if (!settings)
        settings = componentOf<world::SuppressionMeterCompTemplate>(
            soldier, world::IID_ISuppressionMeterCompTemplate);

    const float size = settings ? settings->getSize()
                                : world::SuppressionMeterCompTemplate::kDefaultSize;
    const float lockTime = settings ? settings->getLockTime()
                                    : world::SuppressionMeterCompTemplate::kDefaultLockTime;
    const int reduction = settings ? settings->getReductionPerSecond()
                                   : world::SuppressionMeterCompTemplate::kDefaultReductionPerSecond;

    const double time = now();
    std::map<int, Meter>::iterator it = meters().find(victim->getId());
    if (it == meters().end() || it->second.soldier != soldier)
    {
        Meter fresh = Meter();
        fresh.soldier = soldier;
        fresh.lastSent = time - kSendInterval;
        meters()[victim->getId()] = fresh;
        it = meters().find(victim->getId());
    }
    Meter& meter = it->second;
    double value = meter.level.at(time) + amount;
    if (value > size)
        value = size;
    meter.level.value              = value;
    const double holdUntil         = time + (minHold > lockTime ? minHold : lockTime);
    if (holdUntil > meter.level.holdUntil)
        meter.level.holdUntil      = holdUntil;
    meter.level.size               = size;
    meter.level.reductionPerSecond = static_cast<float>(reduction);
    meter.unsent                   = true;
    if (time - meter.lastSent >= kSendInterval)
        send(victim, meter, time);
}

#if !DEDICATED
// ---- Client state ----

const float  kShownRisePerSecond = 4.0f;   // the effect rises to full strength in 0.25 s at the fastest
const float  kShownStep          = 0.005f; // smaller changes are not forwarded
const char* const kSoundProperty = "openbf2SuppressionRinging";
// The file travels inside the property name, so ISoundEngine stays as it is (BfSoundEngine::setProperty).
const char* const kSoundFileProperty = "openbf2SuppressionRingingSound:";

float& effectScaleSetting()
{
    static float value = 1.0f;
    return value;
}

std::string& soundFileSetting()
{
    static std::string value;
    return value;
}

struct ClientMeter
{
    const world::IObject* soldier;       // identity only; null: no meter
    Level  level;
    float  shown;                        // the strength sound and screen play now, 0..1
    float  forwarded;                    // the last value given to them
    float  forwardedScale;               // the effect scale given with it
    double lastUpdate;
};

ClientMeter& clientMeter()
{
    static ClientMeter value = ClientMeter();
    return value;
}

void forward(ClientMeter& meter)
{
    const float scale = effectScaleSetting();
    const bool off = meter.shown <= 0.0f && meter.forwarded > 0.0f;
    const float change = meter.shown - meter.forwarded;
    if (!off && change < kShownStep && change > -kShownStep && scale == meter.forwardedScale)
        return;
    meter.forwarded = meter.shown;
    meter.forwardedScale = scale;
    if (g_bfSound)
    {
        const float volume = meter.shown * scale;
        g_bfSound->setProperty(kSoundFileProperty + soundFileSetting(), 0.0f);
        g_bfSound->setProperty(kSoundProperty, volume > 1.0f ? 1.0f : volume);
    }
    if (eventManager)
    {
        static float screenStrength[2];   // queued events keep the pointer
        screenStrength[0] = meter.shown;
        screenStrength[1] = scale;
        eventManager->postEvent(ECGameLogic, kScreenStrengthEventId, screenStrength, 0.0f);
    }
}
#endif // !DEDICATED

} // namespace

unsigned int serverNewShot()
{
    static unsigned int last = 0;
    return ++last;
}

void serverShotProjectile(const world::IObject* projectile, unsigned int shot, bool pellets)
{
    const Shot value = {shot, pellets};
    shots()[projectile] = value;
}

void serverNearMiss(world::IObject* soldier, const world::IObject* projectile, world::IPlayer* shooter,
                    const Vec3& start, const Vec3& end, const Vec3& soldierOrigin)
{
    const world::ProjectileSuppressionCompTemplate* const component =
        componentOf<world::ProjectileSuppressionCompTemplate>(
            projectile, world::IID_IProjectileSuppressionCompTemplate);
    if (!component || !(component->getNearMiss() > 0.0f) || !shooter)
        return;

    // Closest approach of this step's path to the point above the soldier. A closest approach
    // outside (0, 1] belongs to another step, so one pass counts once.
    const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
    const float lengthSquared = dx * dx + dy * dy + dz * dz;
    if (!(lengthSquared > 0.0f))
        return;
    const float cx = soldierOrigin.x - start.x;
    const float cy = soldierOrigin.y + kNearMissHeight - start.y;
    const float cz = soldierOrigin.z - start.z;
    const float fraction = (cx * dx + cy * dy + cz * dz) / lengthSquared;
    if (!(fraction > 0.0f) || fraction > 1.0f)
        return;
    const float ox = fraction * dx - cx, oy = fraction * dy - cy, oz = fraction * dz - cz;
    if (ox * ox + oy * oy + oz * oz > kNearMissRadius * kNearMissRadius)
        return;

    world::IPlayer* const victim = victimOf(soldier);
    if (!victim || victim == shooter)
        return;
    if (isTeammate(shooter, victim))
        return;
    const Shot* const shot = shotOf(projectile);
    const float amount = component->getNearMiss() * (shot && shot->pellets ? kPelletShotFactor : 1.0f)
                         * fillScaleSetting();
    const float part = claimGain(shot, victim->getId(), amount, now());
    if (!(part > 0.0f))
        return;
    add(soldier, victim, part);
}

void serverExplosion(world::IObject* soldier, const world::IObject* sourceProjectile,
                     world::IPlayer* shooter, float distance, float range)
{
    const world::ProjectileSuppressionCompTemplate* const component =
        componentOf<world::ProjectileSuppressionCompTemplate>(
            sourceProjectile, world::IID_IProjectileSuppressionCompTemplate);
    if (!component || !(component->getExplosion() > 0.0f) || !(distance < range))
        return;
    world::IPlayer* const victim = victimOf(soldier);
    if (!victim)
        return;
    if (isTeammate(shooter, victim))                     // the own explosion counts
        return;
    const float amount = component->getExplosion() * (1.0f - distance / range) * fillScaleSetting();
    if (!(amount > 0.0f))                                // fillScale 0: no gain and no hold
        return;
    const Shot* const shot = shotOf(sourceProjectile);
    const float part = claimGain(shot, victim->getId(), amount, now());
    add(soldier, victim, part, component->getExplosionHold());   // the hold applies even without a part
}

void serverUpdate()
{
    const double time = now();
    purgeGiven(time);
    for (std::map<int, Meter>::iterator it = meters().begin(); it != meters().end();)
    {
        Meter& meter = it->second;
        world::IPlayer* const player = world::playerManager->getPlayerFromId(it->first);
        if (!player || !player->getIsAlive()
            || (!meter.unsent && meter.level.at(time) <= 0.0))
        {
            meters().erase(it++);
            continue;
        }
        if (meter.unsent && time - meter.lastSent >= kSendInterval)
            send(player, meter, time);
        ++it;
    }
}

float serverLevelFraction(world::IPlayer* player)
{
    if (!player || !player->getIsAlive())
        return 0.0f;
    const std::map<int, Meter>::const_iterator it = meters().find(player->getId());
    if (it == meters().end()
        || static_cast<world::IObject*>(player->getDefaultVehicle()) != it->second.soldier)
        return 0.0f;
    return static_cast<float>(it->second.level.at(now()) / it->second.level.size);
}

void serverReset()
{
    meters().clear();
    shots().clear();
    given().clear();
}

float fillScale() { return fillScaleSetting(); }
void setFillScale(float scale) { fillScaleSetting() = scale < 0.0f ? 0.0f : (scale > 5.0f ? 5.0f : scale); }

#if !DEDICATED
void clientUpdate()
{
    ClientMeter& meter = clientMeter();
    const double time = now();
    const double elapsed = time - meter.lastUpdate;
    meter.lastUpdate = time;

    world::IPlayer* const player =
        world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    const world::IObject* const body =
        player ? static_cast<world::IObject*>(player->getDefaultVehicle()) : 0;
    const bool living = body && player->getIsAlive();     // man-down keeps the meter

    openbf2_channel::SuppressionMessage message;
    const bool received = openbf2_channel::clientTakeSuppression(message);
    if (received && living)
    {
        meter.soldier                  = body;
        meter.level.value              = message.level;
        meter.level.holdUntil          = time + message.lockSeconds;
        meter.level.size               = message.size;
        meter.level.reductionPerSecond = message.reductionPerSecond;
    }
    if (meter.soldier && (!living || meter.soldier != body))
        meter.soldier = 0;                               // death or a new soldier

    float target = 0.0f;
    if (meter.soldier)
    {
        const double level = meter.level.at(time);
        if (level <= 0.0)
            meter.soldier = 0;
        else if (isExposed(player, body))
            target = static_cast<float>(level / meter.level.size);   // silent in a closed seat
    }
    if (target > 1.0f)
        target = 1.0f;

    const float rise = elapsed > 0.0 ? static_cast<float>(elapsed) * kShownRisePerSecond : 0.0f;
    meter.shown = !meter.soldier ? 0.0f
                : (target > meter.shown + rise ? meter.shown + rise : target);
    forward(meter);
}

float clientLevelFraction() { return clientMeter().shown; }

// [CHOSEN, not recovered] Suppression gives the weapon sway one source: the local meter (0..1). The sway turns it
// into its own factor (suppressionSwayFactor, openbf2.sway.suppression); the deviation never reads suppression, so
// the meter counts once. Absent sway: nothing to link.
static void linkSwaySource()
{
#ifdef BF2_SUPPRESSION_HAS_SWAY
    world::setSwaySuppressionSource(&clientLevelFraction);
#endif
}

void clientReset()
{
    linkSwaySource();
    ClientMeter& meter = clientMeter();
    meter.soldier = 0;
    meter.shown = 0.0f;
    forward(meter);
}

float effectScale() { return effectScaleSetting(); }
void setEffectScale(float scale) { effectScaleSetting() = scale < 0.0f ? 0.0f : (scale > 2.0f ? 2.0f : scale); }

const std::string& soundFile() { return soundFileSetting(); }
void setSoundFile(const std::string& file) { soundFileSetting() = file == "none" ? std::string() : file; }

#endif // !DEDICATED

} // namespace suppression
} // namespace hfe
} // namespace dice
