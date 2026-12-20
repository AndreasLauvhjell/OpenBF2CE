// [CHOSEN, not recovered] OpenBF2 multithreading layer: what happens at every frame boundary of the main loop. The program module
// applies the switches, starts or stops the workers of the job pool and publishes the pool for RendDX9.dll.
#ifndef CORE_MT_MTFRAME_H
#define CORE_MT_MTFRAME_H

#include "CoreGroup.h"
#include "MtSwitches.h"
#include "JobPool.h"
#include "MtThread.h"

namespace dice {
namespace hfe {
namespace mt {

inline void frameEnd()
{
    applyCoreGroup(DEDICATED != 0);
    // Frame boundary: apply openbf2.mt.workers (the pool starts or stops its workers) and run the pool self test once.
#if !DEDICATED      // the server's pool is configured by its users (Physics/TerrainPrefill.h): workers=0 here would stop it every tick
    {
        // openbf2.mt.fewCores. The draw that still runs keeps the values it started with: it is waited for.
        static const int cores = JobPool::physicalCores();
        int wanted[ItemCount];
        if (limitedValues(cores, wanted))
        {
            waitForDraw();
            std::memcpy(table().value, wanted, sizeof(wanted));
            ++table().generation;
        }
        JobPool& pool = JobPool::instance();
        pool.configure(value(Workers));
        table().gameThread = currentThreadId();                                     // for RendDX9.dll
        table().poolRun = reinterpret_cast<void*>(&poolRunInOwner);
        table().poolWorkers.store(pool.workers(), std::memory_order_release);
        static bool tested = false;
        if (!tested && pool.workers() > 0)
        {
            tested = true;
            pool.selfTest();
        }
    }
#endif
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_MTFRAME_H
