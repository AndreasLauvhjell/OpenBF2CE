// [CHOSEN, not recovered] Hit effects held back until the server confirms a hit. See
// PendingHitEffects.h.

#include "PendingHitEffects.h"

#include "ClientNetSettings.h"
#include "DrawnTransforms.h"                           // place server hit details on the drawn model

#include "../IGameLogic.h"
#include "../GameLogic/GameLogicCollision.h"           // doImpact
#include "../GameServer/ServerInfo.h"                  // the server's sv.hitIndicator, as received
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/Game/Soldier.h"                   // playDamageAnimations
#include "../Objects/GameLogicComp/IArmorGLComp.h"
#include "../Objects/Projectiles/GenericProjectile.h"
#include "../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"   // the target's team
#include "../../Core/Ids.h"
#include "../../Core/System.h"                         // WorldPref::getWorldTime
#include "../../Core/WeakPtr.h"
#include "../../IO/Network/NetworkManager.h"           // the client's interpolation time (confirm window)
#include "../Common/OpenBF2Channel.h"                  // [CHOSEN, not recovered] server hit details
#include "../GameLogic/Player.h"                       // playRealShot: the shooter's weapon vehicle
#include "../Objects/Weapons/GenericFireArm.h"         // playRealShot: the shooter's firearm
#include "../Objects/Weapons/FireComponents/FireComp.h"
#include "../../Math/Mat4.h"
#include "../../Scene/Object/PlayerManager.h"
#include <cmath>

#include <vector>

namespace dice {
namespace hfe {
namespace pending_hit_effects {

namespace {

// The most entries kept; older ones are dropped first. A burst of full-auto fire stays far below.
const size_t kMaxEntries = 64;
// No entry can be confirmed later than this, whatever the ping.
const double kMaxAgeSeconds = 0.5;
const double kMinAgeSeconds = 0.15;

struct Entry
{
    WeakPtr<world::IObject> soldier;
    double time;
    bool   impact;            // false: a flinch
    int    bone;              // flinch
    Vec3   direction;         // flinch: the armor's hit direction; impact: the projectile direction
    int    materialA;         // impact
    int    materialB;
    int    collisionType;
    Vec3   offset;            // impact: contact - soldier position
    Vec3   normal;
};

std::vector<Entry>& entries()
{
    static std::vector<Entry> value;
    return value;
}

// Drops entries older than maxAge seconds.
void dropOlderThan(double now, double maxAge)
{
    std::vector<Entry>& list = entries();
    size_t kept = 0;
    for (size_t i = 0; i < list.size(); ++i)
    {
        if (now - list[i].time <= maxAge)
        {
            if (kept != i)
                list[kept] = list[i];
            ++kept;
        }
    }
    list.resize(kept);
}

void push(const Entry& entry)
{
    dropOlderThan(entry.time, kMaxAgeSeconds);
    std::vector<Entry>& list = entries();
    if (list.size() >= kMaxEntries)
        list.erase(list.begin());
    list.push_back(entry);
}

// Whether the connected server sends hit indicators. Without them a held-back effect never plays.
bool serverSendsHitIndicator()
{
    return serverInfo && serverInfo->m_block.hitIndicator != 0;
}

void playFlinch(const Entry& entry, world::IObject* soldier)
{
    world::IArmorGLComp* const armor =
        static_cast<world::IArmorGLComp*>(soldier->getArmorComponent());
    if (!armor || armor->isDestroyed())
        return;
    // Puts back what checkSoldierVsPoint wrote for this hit; later hits may have overwritten it.
    armor->setLastHitBoneIndex(entry.bone, true);
    armor->setLastHitDirection(entry.direction, true);
    static_cast<world::Soldier*>(soldier)->playDamageAnimations();
}

void playImpact(const Entry& entry, world::IObject* soldier)
{
    const Vec3& at = soldier->getAbsolutePosition();
    Vec3 contact;
    contact.x = at.x + entry.offset.x;
    contact.y = at.y + entry.offset.y;
    contact.z = at.z + entry.offset.z;
    const Vec3 noRotation = { 0.0f, 0.0f, 0.0f };
    // No projectile (it may be gone): the under-water test was made when the entry was stored, so
    // it is skipped here. No face, so no decal, as for any soldier hit.
    world::GameLogicCollision::doImpact(entry.materialA, entry.materialB,
                                        static_cast<world::MaterialCollisionType>(entry.collisionType),
                                        contact, entry.normal, entry.direction,
                                        0, soldier, 0, 0, noRotation, true);
}

// True when the connected server's welcome announced hit details: then the details, not the local
// store, drive the effects, and a hit bit only clears what the local store still holds. False for a
// vanilla server and before the welcome: the local store and the hit bit are the fallback.
bool serverSendsDetails()
{
    return (openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_HIT_DETAILS) != 0;
}

} // namespace

void playServerHit(const openbf2_channel::HitDetails& details)
{
    if (details.version != openbf2_channel::kHitDetailsVersion)
        return;                                       // a future layout: ignore, never misread
    if (!(client_net_settings::bloodSync() == 2))
        return;                                       // retail behaviour: local effects only
    world::IObject* const soldier =
        io::networkManager ? io::networkManager->getObject(details.victimNetId) : 0;
    if (!soldier || !soldier->getTemplate()
        || soldier->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return;
    Entry entry = Entry();
    entry.bone = details.bone;
    entry.direction.x = details.direction[0];
    entry.direction.y = details.direction[1];
    entry.direction.z = details.direction[2];
    // The details are in the victim's local frame at the hit. Put them on the transform the soldier
    // was last drawn with (frame-interpolated), else its simulation transform, so the blood sits on
    // the model the player sees now. playImpact adds entry.offset to the simulation position.
    const Mat4* const drawn = drawn_transforms::find(soldier);
    const Mat4& frame = drawn ? *drawn : soldier->getAbsoluteTransformation();
    Vec3 contact;
    contact.x = frame.m[12];
    contact.y = frame.m[13];
    contact.z = frame.m[14];
    Vec3 normal = { 0.0f, 0.0f, 0.0f };
    for (int axis = 0; axis < 3; ++axis)
    {
        const float* const row = &frame.m[axis * 4];
        contact.x += details.offset[axis] * row[0];
        contact.y += details.offset[axis] * row[1];
        contact.z += details.offset[axis] * row[2];
        normal.x  += details.normal[axis] * row[0];
        normal.y  += details.normal[axis] * row[1];
        normal.z  += details.normal[axis] * row[2];
    }
    const Vec3& at = soldier->getAbsolutePosition();
    entry.offset.x = contact.x - at.x;
    entry.offset.y = contact.y - at.y;
    entry.offset.z = contact.z - at.z;
    entry.normal = normal;
    entry.materialA = details.materialA;
    entry.materialB = details.materialB;
    entry.collisionType = details.collisionType;
    playImpact(entry, soldier);
    playFlinch(entry, soldier);
}

// [CHOSEN, not recovered] openbf2.sv.realShots, client: launches one projectile another shooter fired
// on the server, from that shooter's active weapon with the sent template id, at the server's
// position and velocity. FireComp::launchProjectile made no copy of it (clientReceivesRealShots).
// Dropped when the shooter is unknown, is the local player, or no longer holds that weapon.
void playRealShot(const openbf2_channel::RealShot& shot)
{
    if (shot.version != openbf2_channel::kRealShotVersion || !world::playerManager)
        return;
    world::IPlayer* const shooter = world::playerManager->getPlayerFromId(shot.shooterId);
    if (!shooter || !openbf2_channel::clientReceivesRealShots(shooter))
        return;
    world::IPlayerControlObject* const pco = static_cast<Player*>(shooter)->getWeaponVehicle();
    if (!pco)
        return;

    world::GenericFireArm* firearm = 0;
    for (int i = 0; i <= 2 && !firearm; ++i)
    {
        world::IObject* const weapon = pco->getActiveWeapon(i);
        if (weapon && weapon->getTemplate() && weapon->getTemplate()->getId() == shot.weaponTemplateId
            && weapon->queryInterface(world::IID_IWeaponObject))
            firearm = static_cast<world::GenericFireArm*>(weapon);
    }
    world::IWeaponFireComp* const fireFace = firearm ? firearm->getFireCompForRealShot() : 0;
    if (!fireFace)
        return;

    // The projectile's frame from its velocity: row 2 forward (as FireComp::launchProjectile reads
    // the muzzle), row 0 right, row 1 up, row 3 the origin.
    const Vec3 velocity = { shot.velocity[0], shot.velocity[1], shot.velocity[2] };
    const float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y
                                  + velocity.z * velocity.z);
    if (!(speed > 0.001f))
        return;
    const Vec3 forward = { velocity.x / speed, velocity.y / speed, velocity.z / speed };
    Vec3 up = { 0.0f, 1.0f, 0.0f };
    if (std::fabs(forward.y) > 0.99f)
    {
        up.y = 0.0f;
        up.z = 1.0f;
    }
    Vec3 right = { up.y * forward.z - up.z * forward.y,
                   up.z * forward.x - up.x * forward.z,
                   up.x * forward.y - up.y * forward.x };
    const float rightLength = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
    right.x /= rightLength;
    right.y /= rightLength;
    right.z /= rightLength;
    const Vec3 trueUp = { forward.y * right.z - forward.z * right.y,
                          forward.z * right.x - forward.x * right.z,
                          forward.x * right.y - forward.y * right.x };
    Mat4 transform = Mat4::getIdentity();
    transform.m[0]  = right.x;   transform.m[1]  = right.y;   transform.m[2]  = right.z;
    transform.m[4]  = trueUp.x;  transform.m[5]  = trueUp.y;  transform.m[6]  = trueUp.z;
    transform.m[8]  = forward.x; transform.m[9]  = forward.y; transform.m[10] = forward.z;
    transform.m[12] = shot.origin[0];
    transform.m[13] = shot.origin[1];
    transform.m[14] = shot.origin[2];

    // FireComp is the sole retail implementor of IWeaponFireComp.
    static_cast<world::FireComp*>(fireFace)->launchServerShot(transform, velocity);
}

bool isLocalHitOnSoldier(world::IObject* projectile, world::IObject* target)
{
    if (!projectile || !target || !gameLogic || gameLogic->isServer())
        return false;
    if (!target->getTemplate() || target->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return false;
    world::IProjectileObject* const proj = static_cast<world::IProjectileObject*>(
        projectile->queryInterface(world::IID_IProjectileObject));
    if (!proj)
        return false;
    world::IPlayer* const owner = static_cast<world::GenericProjectile*>(proj)->getPlayer();
    if (!owner || owner->getIsRemote())
        return false;
    // The server never sets the hit indicator for a hit on a teammate or an unteamed soldier (the
    // team rule in GameLogicCollision::serverHandleCollisionForProjectile). An unteamed hit can
    // never be confirmed: it plays at once. [CHOSEN, not recovered] A teammate hit is held too when
    // the server announced CAP_TEAM_HIT_DETAILS (it then sends hit details, but no hit indicator, for
    // it); against any other server it plays at once.
    {
        world::IPlayerControlObject* const pco = static_cast<world::IPlayerControlObject*>(
            target->queryInterface(world::IID_IPlayerControlObject));
        if (!pco || !pco->getTeam())
            return false;
        if (pco->getTeam() == owner->getTeam()
            && !(openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_TEAM_HIT_DETAILS))
            return false;
    }
    return true;
}

bool skipOtherShooterHit(world::IObject* projectile, world::IObject* target)
{
    if (client_net_settings::bloodSync() != 2
        || !(openbf2_channel::clientServerCapabilities() & openbf2_channel::CAP_OTHERS_HIT_DETAILS))
        return false;
    if (!projectile || !target || !gameLogic || gameLogic->isServer())
        return false;
    if (!target->getTemplate() || target->getTemplate()->getClassID() != world::CID_SoldierTemplate)
        return false;
    world::IProjectileObject* const proj = static_cast<world::IProjectileObject*>(
        projectile->queryInterface(world::IID_IProjectileObject));
    if (!proj)
        return false;
    world::IPlayer* const owner = static_cast<world::GenericProjectile*>(proj)->getPlayer();
    // The local player's own hit is handled by isLocalHitOnSoldier / holdHitEffects instead.
    return !owner || owner->getIsRemote();
}

bool holdHitEffects()
{
    // Server hit details play through playServerHit whatever sv.hitIndicator says, so the local
    // effects must wait for them too; only the hit-bit fallback needs the indicator.
    return client_net_settings::bloodSync() == 2 && (serverSendsDetails() || serverSendsHitIndicator());
}

void addFlinch(world::IObject* soldier, int bone, const Vec3& direction)
{
    Entry entry = Entry();
    entry.soldier = soldier->getWeakPtr();
    entry.time = WorldPref::getWorldTime();
    entry.impact = false;
    entry.bone = bone;
    entry.direction = direction;
    push(entry);
}

void addImpact(world::IObject* soldier, int materialA, int materialB, int collisionType,
               const Vec3& contact, const Vec3& normal, const Vec3& direction)
{
    const Vec3& at = soldier->getAbsolutePosition();
    Entry entry = Entry();
    entry.soldier = soldier->getWeakPtr();
    entry.time = WorldPref::getWorldTime();
    entry.impact = true;
    entry.direction = direction;
    entry.materialA = materialA;
    entry.materialB = materialB;
    entry.collisionType = collisionType;
    entry.offset.x = contact.x - at.x;
    entry.offset.y = contact.y - at.y;
    entry.offset.z = contact.z - at.z;
    entry.normal = normal;
    push(entry);
}

void confirm(unsigned int pingMs)
{
    std::vector<Entry>& list = entries();
    const double now = WorldPref::getWorldTime();
    // The confirmation needs the round trip plus the server's input queue plus up to one packet
    // interval. The client's auto-adjusted interpolation time (packet interval + action-buffer
    // depth) already tracks exactly that, so it is the base; 100 ms margin on top. pingMs (the
    // local player's ping as the client holds it) is only logged: 2 x ping + 150 ms, the first
    // window, leaves out the server's input queue and is likely too short at 50 ms ping.
    const int interpMs = io::networkManager ? io::networkManager->getInterpolationTime() : 150;
    double window = (static_cast<double>(interpMs) + 100.0) * 0.001;
    window = window < kMinAgeSeconds ? kMinAgeSeconds : (window > kMaxAgeSeconds ? kMaxAgeSeconds : window);
    if (serverSendsDetails())
    {
        // The server's hit details play the exact effects (playServerHit); the local store is only
        // the fallback for servers without them, so it is dropped here unplayed.
        list.clear();
        return;
    }
    if (list.empty())
        return;
    dropOlderThan(now, window);

    // Swap out first: playing an effect must not see a half-cleared list.
    std::vector<Entry> fresh;
    fresh.swap(list);
    for (size_t i = 0; i < fresh.size(); ++i)
    {
        world::IObject* const soldier = fresh[i].soldier.get();
        if (!soldier)
            continue;                                 // deleted since the hit
        if (fresh[i].impact)
            playImpact(fresh[i], soldier);
        else
            playFlinch(fresh[i], soldier);
    }
}

void clear()
{
    entries().clear();
}

} // namespace pending_hit_effects
} // namespace hfe
} // namespace dice
