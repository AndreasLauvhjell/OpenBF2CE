// [CHOSEN, not recovered] Personal mod: engine side of bot gunners with TV-guided launchers
// (AI/AIInterface/OpenBF2AiTvMissileSettings.h, console openbf2.sv.ai.bot.tvMissile*). Retail bots never
// fire these launchers. Every function is a no-op (or answers "vanilla") until the server publishes the
// settings block, and per team while that team's tvMissile switch is 0. Human shooters are never affected.

#ifndef GAME_OBJECTS_WEAPONS_BOTTVMISSILE_H
#define GAME_OBJECTS_WEAPONS_BOTTVMISSILE_H

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {

struct OpenBF2AiTvMissileSettings;

namespace ai { class WeaponTemplate; }

namespace world {

class GenericFireArm;
class IObject;
class IPlayer;

namespace bottv {

/// The published settings block, or null while no tvMissile switch has been set (vanilla).
OpenBF2AiTvMissileSettings* settingsBlock();

/// True when the feature is on for the team (1 or 2; other values read the global switch).
bool onForTeam(int team);

/// True when an AI player's feature is on (null or human player: false).
bool onForAi(IPlayer* player);

/// The AI weapon template for a TV-guided launcher whose own aiTemplate lookup missed. Creates it once
/// per launcher template ("OpenBF2BotTV_<launcher>", range from the switches, armour-heavy strengths)
/// and leaves the console's active weapon template unchanged. Null when the feature is off for every
/// team or the firearm is not TV-guided. `site` names the caller for the log.
ai::WeaponTemplate* fallbackWeaponTemplate(GenericFireArm* firearm, const char* site);

/// True when an AI player in a vehicle seat may select an isSelectable 0 weapon by item index (gunner
/// seats that cycle with specialToggleWeaponInput; the AI selects with PIWeaponSelectN).
bool aiSelectsUnselectable(IPlayer* player, IObject* vehicle);

/// True when the missile camera must stay off for this shooter (an AI player keeps its seat camera).
bool skipProjectileCamera(IPlayer* player);

/// Settings-block service for the AIDLL: the AI target of the bot's current guided fire plan (null =
/// the plan looks at a point). Kept as a weak reference per player id.
void setAiTarget(int playerId, IObject* target);

/// Settings-block service for the AIDLL: one "[tvbot] <text>" line when logging is on for the side.
void logLine(int side, const char* text);

/// A bot fired a TV missile from `firearm`: latches the player's AI target and the aim error for this
/// missile and writes the fire line. `component` identifies the launcher's target component.
void onLaunch(const void* component, GenericFireArm* firearm, IPlayer* player, IObject* projectile);

/// The point the missile of `component` steers to this update, and the vehicle it locks on (null for
/// a point). False when the launch had no AI target: the caller then steers along the camera ray.
bool steerPoint(const void* component, IObject* projectile, Vec3& point, IObject*& lockVehicle);

/// A projectile detonates on the server: closes the matching bot TV shot (hit object = the last
/// object the projectile collided with, null for terrain or a timeout).
void noteDetonate(IObject* projectile, IObject* hitObject, const Vec3& position);

/// Damage reported to the AI collision handler (direct and explosion): adds it to the open bot TV shot
/// of that player whose firearm or projectile object id is `weaponObjectId`.
void noteDamage(IObject* victim, float amount, int playerId, unsigned int weaponObjectId);

/// Writes the impact line of every shot whose detonation (or loss) is older than the damage grace.
void flushShots();

} // namespace bottv
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_BOTTVMISSILE_H
