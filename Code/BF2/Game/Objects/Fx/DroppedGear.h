// [CHOSEN, not recovered] Rules for what a dead soldier drops: the falling weapon and the headwear. Retail
// ships both particles and gives each its template lifetime. Client only; the bodies are in Particle.cpp.
// [INFERRED] Header placement.
//
// Console (client, openbf2 object); a mod may set it in Common/Material/OpenBf2_Drops.con, run with the HUD
// scripts:
//   openbf2.drop.weaponTime <seconds>  how long a falling weapon stays; 15 (default), at least 1.
//   openbf2.drop.headwearSpin <rad/s>   head-kill headwear pitch spin from the shot; 8 (default), 0 = retail random.
//   openbf2.drop.headwearSpinYaw <rad/s> yaw spin for a hit 0.12 m beside the head centre; 6 (default).
//   openbf2.drop.headwearSpinMax <rad/s> cap on the headwear spin; 20 (default).
//   openbf2.drop.parachuteWeaponDropOnDeath <0/1>   a soldier killed under a parachute drops his weapon; 1.
//   openbf2.drop.parachuteHeadwearDropOnDeath <0/1> a head kill under a parachute knocks the headwear off; 1.
//   openbf2.drop.hatFloatHeight <metres> lowest point of a floating soft hat above the water; -0.01 (default).
//   openbf2.drop.fullCollision <0/1>     dropped gear collides at any distance from the camera; 1.
//   openbf2.drop.settleDamping <0/1>     a falling weapon loses spin and slide while it touches the ground; 1.
//   openbf2.drop.settleSpinDamping <per second>  strength of the spin damping; 4 (default).
//   openbf2.drop.settleSlideDamping <per second> strength of the slide damping; 3 (default).
//   openbf2.drop.objectRest <0/1>        a falling weapon that holds still on anything rests (sleeps); 1.
//   openbf2.drop.headwearRest <0/1>      the same for dropped hats and helmets; 1. Same seconds and move.
//   openbf2.drop.objectRestSeconds <s>   how long it must hold still; 1 (default).
//   openbf2.drop.objectRestMove <metres> how far it may move and still count as still; 0.1 (default).
//   openbf2.drop.weaponOnDeath <0/1>     a dead soldier drops the weapon; 1.
//   openbf2.drop.headwearOnDeath <0/1>   a head kill knocks the headwear off; 1.
//   openbf2.drop.kitGhost <0/1>          a dead body keeps showing its kit after the kit drops; 1.
//   openbf2.drop.removeOnKitTake <0/1>   taking a dead soldier's kit removes that soldier's dropped weapon; 1.
//   openbf2.drop.removeHeadwearOnKitTake <0/1> the same for the headwear a head kill knocked off; 1.
//   openbf2.drop.weaponRest <0/1>        the clearer name of objectRest; the same value.
//   openbf2.drop.restBlendSeconds <s>    time to turn into the resting pose; 0.3 (default), 0 = instant.
//   openbf2.drop.sleepMaxTurn <deg>      a weapon does not sleep while its turn to the resting pose is larger; 0 = off (default).
//   openbf2.drop.restBlendByAngle <0/1>  restBlendSeconds is the time for a 90 degree turn; smaller turns are quicker; 1.
//   openbf2.drop.restFlat <0/1/2>          a resting weapon is turned into the nearest of its two sides (1,
//                                        default), the nearest of sides, underside and top edge (2), or keeps the
//                                        pose it has (0).
//   openbf2.drop.bipodStand <0/1/2>      a weapon with a bipod may rest standing on bipod and stock when that is
//                                        nearest (1, default); 0 = only the two sides; 2 = always standing (test).
//   openbf2.drop.bipodWeapons <a,b,c>    weapon template names that have a bipod.
#ifndef GAME_OBJECTS_FX_DROPPEDGEAR_H
#define GAME_OBJECTS_FX_DROPPEDGEAR_H

#if !DEDICATED
#include <list>
#include <string>
#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {

class ConsoleObject;

namespace world {

class IObject;

/// openbf2.drop.weaponTime. A new value applies to weapons dropped after it is set.
float droppedWeaponTime();
void  setDroppedWeaponTime(float seconds);

/// Keeps a dropped headwear particle alive past its template lifetime, until releaseDroppedHeadwear or until
/// something else destroys it. Does nothing for an object that is not a particle.
void holdDroppedHeadwear(IObject* headwear);

/// Destroys the headwear with this object id if it is held; does nothing for any other id.
void releaseDroppedHeadwear(int objectId);

/// openbf2.drop.headwearSpin / headwearSpinYaw / headwearSpinMax, in radians per second.
float droppedHeadwearSpin();
void  setDroppedHeadwearSpin(float value);
float droppedHeadwearSpinYaw();
void  setDroppedHeadwearSpinYaw(float value);
float droppedHeadwearSpinMax();
void  setDroppedHeadwearSpinMax(float value);
/// openbf2.drop.parachuteWeaponDropOnDeath / parachuteHeadwearDropOnDeath, 0 or 1.
int   parachuteWeaponDropOnDeath();
void  setParachuteWeaponDropOnDeath(int value);
int   parachuteHeadwearDropOnDeath();
void  setParachuteHeadwearDropOnDeath(int value);

/// openbf2.drop.hatFloatHeight (metres, -0.5 to 0.5), fullCollision and settleDamping (0 or 1).
float droppedHatFloatHeight();
void  setDroppedHatFloatHeight(float value);
int   droppedGearFullCollision();
void  setDroppedGearFullCollision(int value);
int   droppedGearSettleDamping();
void  setDroppedGearSettleDamping(int value);

/// openbf2.drop.settleSpinDamping / settleSlideDamping, per second.
float droppedWeaponSpinDamping();
void  setDroppedWeaponSpinDamping(float value);
float droppedWeaponSlideDamping();
void  setDroppedWeaponSlideDamping(float value);

/// openbf2.drop.objectRest (0 or 1), objectRestSeconds and objectRestMove (metres).
int   droppedGearObjectRest();
void  setDroppedGearObjectRest(int value);
float droppedGearObjectRestSeconds();
void  setDroppedGearObjectRestSeconds(float value);
float droppedGearObjectRestMove();
void  setDroppedGearObjectRestMove(float value);

/// openbf2.drop.headwearRest, 0 or 1.
int   droppedHeadwearRest();
void  setDroppedHeadwearRest(int value);

/// openbf2.drop.removeOnKitTake, 0 or 1.
int   droppedWeaponRemoveOnKitTake();
void  setDroppedWeaponRemoveOnKitTake(int value);
/// openbf2.drop.sleepMaxTurn (0 to 90 degrees) and restBlendByAngle (0 or 1).
float droppedGearSleepMaxTurn();
void  setDroppedGearSleepMaxTurn(float value);
int   droppedGearRestBlendByAngle();
void  setDroppedGearRestBlendByAngle(int value);

/// openbf2.drop.removeHeadwearOnKitTake, 0 or 1; restBlendSeconds, 0 to 3.
int   droppedHeadwearRemoveOnKitTake();
void  setDroppedHeadwearRemoveOnKitTake(int value);
float droppedGearRestBlendSeconds();
void  setDroppedGearRestBlendSeconds(float value);
/// A dead body's kit dropped: remember the falling weapon and headwear that body left (0 = none).
void  noteKitGear(unsigned int kitObjectId, unsigned int soldierObjectId, unsigned int weaponObjectId,
                  unsigned int headwearObjectId);
/// A soldier took the kit: remove that gear. forgetKitGear drops the tie when the kit goes away.
void  takeKitGear(unsigned int kitObjectId);
void  forgetKitGear(unsigned int kitObjectId);
/// Makes the body forget a removed gear object id (Soldier.cpp).
void  forgetSoldierDroppedGear(unsigned int soldierObjectId, unsigned int gearObjectId);

/// openbf2.drop.restFlat (0, 1 or 2), bipodStand (0 to 2) and bipodWeapons (comma separated).
int   droppedWeaponRestFlat();
void  setDroppedWeaponRestFlat(int value);
int   droppedWeaponBipodStand();
void  setDroppedWeaponBipodStand(int value);
std::string droppedBipodWeapons();
void  setDroppedBipodWeapons(const std::string& value);
/// Tells which weapon a new falling weapon object was, for the bipod pose.
void  noteDroppedWeapon(unsigned int objectId, const std::string& weaponName);

/// openbf2.drop.weaponOnDeath / headwearOnDeath / kitGhost, 0 or 1. A change applies to later deaths.
int   droppedWeaponOnDeath();
void  setDroppedWeaponOnDeath(int value);
int   droppedHeadwearOnDeath();
void  setDroppedHeadwearOnDeath(int value);
int   droppedKitGhost();
void  setDroppedKitGhost(int value);

/// True for dropped gear that the client's distance culler must not skip (openbf2.drop.fullCollision).
bool droppedGearNeedsCollision(const IObject* object);

/// Records where a bullet this client simulates hit a head (GenericProjectile::handleCollision), keyed by the
/// object id of the hit object's root (the soldier, or the vehicle a gunner sits in).
void recordHeadImpact(unsigned int rootObjectId, const Vec3& point);
/// The head impact recorded for this root within the last 1.5 s; false when none.
bool findHeadImpact(unsigned int rootObjectId, Vec3& point);

/// Removes the kit geometry a dead body shows for the dropped kit with this object id (Soldier.cpp).
/// Does nothing when no body shows that kit.
void releaseKitGhost(unsigned int kitObjectId);

} // namespace world
} // namespace hfe
} // namespace dice

/// The openbf2.drop.* console bindings, registered by Core/ModuleRegistry.cpp.
namespace dice {
namespace hfe {
std::list<ConsoleObject*>& droppedGearConsoleObjects();
} // namespace hfe
} // namespace dice
#endif

#endif // GAME_OBJECTS_FX_DROPPEDGEAR_H
