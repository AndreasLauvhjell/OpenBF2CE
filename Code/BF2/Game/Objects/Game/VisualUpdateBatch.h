// [CHOSEN, not recovered] openbf2.mt.animJobs (client): the visual updates of one object set, with the skeleton solves on
// the job pool.
//
// Retail calls handleVisualUpdate on one object after the other, and each call solves its own skeleton. The batch walks the
// same list in the same order, but a visual update may hand its skeleton solve over (deferSolve) and go on. The solves then
// run side by side, each on its own skeleton. Work that needs the finished pose (a soldier's item and weapon parts) and
// the updates of objects that hang below such a soldier run after the solves, in list order.
#ifndef GAME_OBJECTS_GAME_VISUALUPDATEBATCH_H
#define GAME_OBJECTS_GAME_VISUALUPDATEBATCH_H

#include <vector>

namespace dice {
namespace anim { class Skeleton; }
namespace hfe {
struct Mat4;
namespace world {

class IObject;

namespace visualbatch {

/// Signature of the entry point RendDX9.dll reaches through mt::Table::visualUpdate. `view` is the camera matrix.
typedef void (*UpdateFn)(IObject* const* objects, unsigned int count, float time, const Mat4* view);

/// Queues skeleton->transform(parent, -1), or transformUsedBones(parent, *usedBones), for the end of the batch.
/// False: no batch runs, or this solve must stay in order; the caller then solves at once.
bool deferSolve(anim::Skeleton* skeleton, const Mat4* parent, const std::vector<int>* usedBones);

/// After a successful deferSolve: finish(object) runs when all solves are done.
void deferFinish(IObject* object, void (*finish)(IObject*));

/// True when the caller runs on another thread than the game thread (a job worker, the spare thread, the draw thread).
/// False before the job pool knows the game thread.
bool offGameThread();

} // namespace visualbatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_VISUALUPDATEBATCH_H
