// [CHOSEN, not recovered] Hit effects held back until the server confirms a hit
// (openbf2.effects.bloodSync 2, Game/Main/ClientNetSettings.h). No retail image has this.
//
// On a pure client, a projectile owned by the local player that hits a remote soldier normally
// plays the flinch (Soldier::playDamageAnimations) and the impact (blood and sound) at once, even
// when the server later decides the shot missed. With bloodSync 2 both are stored here
// instead. The server's hit indicator (one bit in the local player's state
// update, Player::setStateSync) then plays every stored entry that is still fresh. Entries older
// than the client's interpolation time + 100 ms (clamped to 150-500 ms) are dropped unplayed.
//
// Limits: the bit is one per state update, not one per hit, and any counted hit sets it, so a stored
// hit can be confirmed by another hit in the same window. A hit the server counted but the local
// projectile missed has no stored entry and plays nothing. With a server that sends hit details
// (CAP_HIT_DETAILS) the effects are held and played from the details, whatever sv.hitIndicator says.
// Without details and with sv.hitIndicator off, nothing is held back (bloodSync 2 acts like 1).
#ifndef GAME_MAIN_PENDINGHITEFFECTS_H
#define GAME_MAIN_PENDINGHITEFFECTS_H

#include "../../Math/Vec3.h"

namespace dice {
namespace hfe {

namespace world { class IObject; }
namespace openbf2_channel { struct HitDetails; struct RealShot; }

namespace pending_hit_effects {

// True when projectile (the projectile root object) belongs to the local player and target is a
// soldier, on a pure client. Only these hits are affected by bloodSync.
bool isLocalHitOnSoldier(world::IObject* projectile, world::IObject* target);

// True when the flinch and the impact must wait for the server: bloodSync is 2 and the server
// sends hit details or hit indicators.
bool holdHitEffects();

// True when projectile is NOT the local player's (a bot's, a remote player's or one without an owner)
// and target is a soldier, on a pure client, while bloodSync is 2 and the server's welcome announced
// CAP_OTHERS_HIT_DETAILS. The caller then plays no flinch and no impact for this hit: the server sends
// the details of every hit it reports (openbf2.sv.hitDetailsToOthers) and playServerHit plays them, so a
// projectile that hits only in the client's own simulation shows nothing ("ghost hits").
bool skipOtherShooterHit(world::IObject* projectile, world::IObject* target);

// Stores a flinch: the soldier and the bone and direction its armor holds for this hit.
void addFlinch(world::IObject* soldier, int bone, const Vec3& direction);

// Stores an impact. contact is the world position; it is kept relative to the soldier's position so
// the effect plays on the soldier where it is when the confirmation arrives.
void addImpact(world::IObject* soldier, int materialA, int materialB, int collisionType,
               const Vec3& contact, const Vec3& normal, const Vec3& direction);

// The server confirmed a hit by the local player, whose ping is pingMs: plays every stored entry
// younger than the interpolation time + 100 ms (clamped to 150-500 ms) and clears all. pingMs is
// logged only.
void confirm(unsigned int pingMs);

// Plays the exact effects of one server-confirmed hit (openbf2_channel::MSG_HIT_DETAILS, dispatched
// by the client's channel listener), also for hits the local projectile missed. When the server's
// welcome announced hit details, these drive the effects and the local store above is only the
// fallback for vanilla servers. Does nothing unless bloodSync is 2.
void playServerHit(const openbf2_channel::HitDetails& details);

// openbf2.sv.realShots: launches one projectile another shooter fired on the server
// (openbf2_channel::MSG_REAL_SHOT, dispatched by the client's channel listener), from that shooter's
// active weapon. Dropped when the shooter is unknown, is the local player, or no longer holds it.
void playRealShot(const openbf2_channel::RealShot& shot);

// Forgets every stored entry (e.g. on a mode change).
void clear();

} // namespace pending_hit_effects
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_PENDINGHITEFFECTS_H
