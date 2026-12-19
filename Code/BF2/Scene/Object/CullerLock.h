// One lock for every culler (QuadTreeCuller, BinTreeCuller). [CHOSEN, not recovered]
// A culler keeps its query scratch (predicator, origin, radius, output, generation) and its tree in the object. With
// openbf2.mt.render 4 the draw thread queries the cullers (static and dynamic objects) while the game thread queries, inserts
// and moves objects, so every public entry takes this lock. Recursive: updateObject calls destroyObject and createObject.
// The server takes it only while the send stage runs beside the AI (openbf2.mt.groupMasksAside: a job searches for open
// spawn points while the AI searches, too). At all other times one thread alone runs these there. The lock covers the tree as well as the scratch: a per-call scratch alone
// would not stop a traversal from walking a list that another thread erases from.
#ifndef SCENE_OBJECT_CULLERLOCK_H
#define SCENE_OBJECT_CULLERLOCK_H

#include "../../Core/BuildConfig.h"

#include <mutex>
#include "../../Core/Mt/MtSwitches.h"

namespace dice {
namespace hfe {
namespace world {

inline std::recursive_mutex& cullerMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}

#if !DEDICATED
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
class CullerLock
{
public:
    CullerLock() : m_on(::dice::hfe::mt::inParallelRegion()) { if (m_on) cullerMutex().lock(); }
    ~CullerLock() { if (m_on) cullerMutex().unlock(); }
private:
    CullerLock(const CullerLock&);
    CullerLock& operator=(const CullerLock&);
    const bool m_on;        // the region starts and ends on the game thread, outside every query
};
#endif

} // namespace world
} // namespace hfe
} // namespace dice

#endif // SCENE_OBJECT_CULLERLOCK_H
