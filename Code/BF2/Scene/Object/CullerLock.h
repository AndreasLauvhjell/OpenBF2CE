// One lock for every culler (QuadTreeCuller, BinTreeCuller). [CHOSEN, not recovered]
// A culler keeps its query scratch (predicator, origin, radius, output, generation) and its tree in the object. With
// openbf2.mt.render 4 the draw thread queries the cullers (static and dynamic objects) while the game thread queries, inserts
// and moves objects, so every public entry takes this lock. Recursive: updateObject calls destroyObject and createObject.
// Client only; the server runs these on one thread. The lock covers the tree as well as the scratch: a per-call scratch alone
// would not stop a traversal from walking a list that another thread erases from.
#ifndef SCENE_OBJECT_CULLERLOCK_H
#define SCENE_OBJECT_CULLERLOCK_H

#include "../../Core/BuildConfig.h"

#if !DEDICATED
#  include <mutex>
#  include "../../Core/Mt/MtSwitches.h"
#endif

namespace dice {
namespace hfe {
namespace world {

#if !DEDICATED
inline std::recursive_mutex& cullerMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}

class CullerLock
{
public:
    CullerLock()
    {
        if (!cullerMutex().try_lock())
        {
            ::dice::hfe::mt::countLockWait();       // the other thread was inside a query or an insert
            cullerMutex().lock();
        }
    }
    ~CullerLock() { cullerMutex().unlock(); }
private:
    CullerLock(const CullerLock&);
    CullerLock& operator=(const CullerLock&);
};
#else
struct CullerLock {};
#endif

} // namespace world
} // namespace hfe
} // namespace dice

#endif // SCENE_OBJECT_CULLERLOCK_H
