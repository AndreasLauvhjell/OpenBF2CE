// [CHOSEN, not recovered] What the soldier remembers between a blast or a seat exit and the death,
// for the ragdoll switches SW_BLAST_ONCE and SW_SEAT_EXIT (Animation/BoneAnimation/RagDollSettings.h).
// Kept outside Soldier so the retail record layout stays unchanged. Defined in SoldierAnimation.cpp.

#ifndef GAME_OBJECTS_GAME_RAGDOLLDEATH_H
#define GAME_OBJECTS_GAME_RAGDOLLDEATH_H

namespace dice {
namespace hfe {
namespace world {

class IObject;
class Soldier;

namespace ragdoll_death {

/// PlayerControlObject::internalExit: a dead crew member left its seat without an exit animation and
/// stays where it sat, inside the vehicle. The next ragdoll of this soldier ignores the vehicle at first.
void noteSeatExit(Soldier* soldier, IObject* vehicle);

/// Soldier is being destroyed: forget it.
void forget(const Soldier* soldier);

} // namespace ragdoll_death
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_RAGDOLLDEATH_H
