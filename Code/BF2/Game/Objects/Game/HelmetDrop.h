// [CHOSEN, not recovered] The trigger for the soldier helmet drop. Retail ships the drop itself
// (Soldier::dropHelmetFx) and never starts it. [INFERRED] Header placement; the body is in Soldier.cpp.
#ifndef GAME_OBJECTS_GAME_HELMETDROP_H
#define GAME_OBJECTS_GAME_HELMETDROP_H

#include "../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace world {

class IPlayer;

/// Starts the victim's helmet drop when the killing hit was on the head material. Does nothing on a
/// dedicated server.
/// @param victim   The killed player; may be null. Ignored unless the player's body is a soldier.
/// @param material Surface material of the killing hit, as KilledByData carries it.
/// @param shotDirection The killing hit's direction, as KilledByData carries it (lastHitDirection).
void armHeadKillHelmetDrop(IPlayer* victim, unsigned int material, const Vec3& shotDirection);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_HELMETDROP_H
