// [CHOSEN, not recovered] Drawn soldier transforms for the OpenBF2 client setting openbf2.effects.bloodSync
// 1 and 2 (Game/Main/ClientNetSettings.h). No retail image has it; own-use change, no upstream issue yet.
//
// Why: BF2FrameInterpolator draws every visible soldier blended between the previous and the current
// simulation tick (0-33 ms behind the tick), and the client's own projectile is tested against the
// soldier only after the next tick's prediction has moved it on. The client's local hit (blood,
// GameLogic flinch via Soldier::playDamageAnimations) therefore lands one to two ticks ahead of the
// model the player aimed at. Damage is decided by the server and is not affected.
//
// What: BF2FrameInterpolator::postRender records the transform each root soldier was drawn with
// before it restores the simulation transform. On a pure client, in bloodSync 1 and 2, a projectile
// owned by the local player tests a remote soldier's collision skeleton against that drawn transform
// instead of the tick transform. bloodSync 0 = retail. Not compiled into the dedicated server's behaviour:
// nothing records there, so find() always answers null.
#ifndef GAME_MAIN_DRAWNTRANSFORMS_H
#define GAME_MAIN_DRAWNTRANSFORMS_H

#include "../../Math/Mat4.h"

namespace dice {
namespace hfe {

namespace world { class IObject; }

namespace drawn_transforms {

// Forgets every recorded transform (start of a render's restore pass).
void beginFrame();

// Records the transform object was drawn with in the frame that was just rendered.
void record(const world::IObject* object, const Mat4& drawn);

// The transform object was drawn with in the last rendered frame, or null when it was not drawn
// (outside the view, just spawned, or teleported). The object pointer is only compared, never read.
const Mat4* find(const world::IObject* object);

} // namespace drawn_transforms
} // namespace hfe
} // namespace dice

#endif // GAME_MAIN_DRAWNTRANSFORMS_H
