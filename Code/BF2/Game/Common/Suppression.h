// [CHOSEN, not recovered] Suppression: near misses and close explosions fill a hidden meter, and the
// victim hears and sees a ringing effect that grows with it. No retail image has this.
//
// The server owns the meter. It sends the level to the victim only (openbf2_channel::MSG_SUPPRESSION)
// when it changes; between messages both sides run the same lock-then-linear decay. Bots have a
// server meter only; vanilla clients have none. Soldiers on foot, man-down soldiers and soldiers in
// open vehicle positions can gain it. See docs/suppression.md.

#ifndef GAME_COMMON_SUPPRESSION_H
#define GAME_COMMON_SUPPRESSION_H

#include "../../Math/Vec3.h"

#include <string>

namespace dice {
namespace hfe {
namespace world {
class IObject;
class IPlayer;
} // namespace world

namespace suppression {

/// Local ECGameLogic notification to the renderer: the data is two floats, the effect strength 0..1 and
/// the effect scale (openbf2.suppression.effectScale).
const unsigned int kScreenStrengthEventId = 40;

// ---- Server ----

/// A new number for one shot of a fire component.
unsigned int serverNewShot();

/// A fire component built `projectile` for shot `shot`. All pellets of one shotgun shot get the same
/// number and `pellets` true. One shot then gives one soldier only its largest gain.
void serverShotProjectile(const world::IObject* projectile, unsigned int shot, bool pellets);

/// A projectile moved from `start` to `end` this step near `soldier`. Counts once, in the step that
/// holds the closest approach to a point above `soldierOrigin`. `shooter` may be null (no effect).
void serverNearMiss(world::IObject* soldier, const world::IObject* projectile, world::IPlayer* shooter,
                    const Vec3& start, const Vec3& end, const Vec3& soldierOrigin);

/// An explosion at `distance` from `soldier`; nothing beyond `range`. The amount comes from the
/// template of `sourceProjectile` (null: nothing).
void serverExplosion(world::IObject* soldier, const world::IObject* sourceProjectile,
                     world::IPlayer* shooter, float distance, float range);

/// Sends levels that were held back by the send interval. Call once per server frame.
void serverUpdate();

/// The server meter of this player's soldier, 0 (none) to 1 (full). Hook for a later bot reaction;
/// nothing calls it yet.
float serverLevelFraction(world::IPlayer* player);

/// Forgets all meters.
void serverReset();

/// openbf2.sv.suppression.fillScale 0..5 (default 1): every gain on the server (near misses and
/// explosions, bots too) is multiplied by it before it reaches the meter. 0: nobody gains.
float fillScale();
void setFillScale(float scale);

// ---- Client ----

#if !DEDICATED
/// Takes the latest message from the channel, runs the decay and drives sound and screen. Call once
/// per frame on a joined client and on a listen server.
/// The local soldier's meter as screen and sound show it, 0 (none) to 1 (full): 0 when dead, in a closed seat or on
/// a server without suppression. effectScale() is not part of it. Read by the weapon sway.
float clientLevelFraction();

void clientUpdate();

/// Drops the local meter and turns the effect off.
void clientReset();

/// openbf2.suppression.sound: the sound file that loops while the meter shows. Blank (the default; also
/// "none"): the suppression makes no sound and muffles nothing. It is silent while the retail tinnitus plays.
const std::string& soundFile();
void setSoundFile(const std::string& file);

/// openbf2.suppression.effectScale 0..2 (default 1): how strong the screen blur, the darkening and the
/// sound volume are, together. 0: no effect at all; 2: reaches full strength at half the meter.
float effectScale();
void setEffectScale(float scale);

#endif

} // namespace suppression
} // namespace hfe
} // namespace dice

#endif // GAME_COMMON_SUPPRESSION_H
