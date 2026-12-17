// One lock for the in-game HUD (Meme) node tree. [CHOSEN, not recovered]
// openbf2.mt.render 4: the draw thread paints the tree (Ref2System::paint) while the game thread updates it (Ref2System::update,
// preUpdate). Without the lock the paint sees half-updated nodes (flicker) or nodes that are being created or destroyed.
// Recursive, client only. The game thread waits at most one paint (about 0.6 ms) when the two meet.
// Other writers of the tree (event handlers that run outside update) are not covered.
#ifndef CORE_MT_HUDLOCK_H
#define CORE_MT_HUDLOCK_H

#include "../BuildConfig.h"
#include "MtSwitches.h"

#if !DEDICATED
#  include <mutex>
#endif

namespace dice {
namespace hfe {
namespace mt {

#if !DEDICATED
inline std::recursive_mutex& hudMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}

/// Holds the HUD lock for the scope.
class HudLock
{
public:
    HudLock()
    {
        if (!hudMutex().try_lock())
        {
            countLockWait();
            hudMutex().lock();
        }
    }
    ~HudLock() { hudMutex().unlock(); }
private:
    HudLock(const HudLock&);
    HudLock& operator=(const HudLock&);
};
#else
class HudLock {};
#endif

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_HUDLOCK_H
