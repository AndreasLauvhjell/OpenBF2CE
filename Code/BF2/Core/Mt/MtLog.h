// [TEMP] [CHOSEN, not recovered] Log of the OpenBF2 multithreading layer. BF2_MT_LOG names the file; without it
// nothing is written. One topology block at the first call, then one row every 10 s with every switch and the
// thread counters. Same style as Core/PerfCache.h. Called once per main loop frame.
// [RETIRE-WHEN: multithread-measured]
#ifndef CORE_MT_MTLOG_H
#define CORE_MT_MTLOG_H

#include "MtSwitches.h"
#include "JobPool.h"
#include "MtThread.h"

namespace dice {
namespace hfe {
namespace mt {

inline void logTopology(std::FILE* file)
{
#if defined(_WIN32)
    DWORD_PTR processMask = 0, systemMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);
    int allowed = 0;
    for (DWORD_PTR m = processMask; m; m >>= 1)
        allowed += static_cast<int>(m & 1);
    std::fprintf(file, "[TEMP mt] topology: logical processors allowed %d, process mask %llx, system mask %llx, "
                       "main thread %lu, fpu control %x mask %x\n",
                 allowed, static_cast<unsigned long long>(processMask), static_cast<unsigned long long>(systemMask),
                 state().mainThreadId.load(), state().fpuControl.load(), state().fpuMask.load());
#else
    std::fprintf(file, "[TEMP mt] topology: not logged on this platform\n");
#endif
}

inline void frameEnd(double nowSeconds)
{
    // Frame boundary: apply openbf2.mt.workers (the pool starts or stops its workers) and run the pool self test once.
    {
        JobPool& pool = JobPool::instance();
        pool.configure(value(Workers));
        static bool tested = false;
        if (!tested && pool.workers() > 0)
        {
            tested = true;
            pool.selfTest();
        }
    }
    static std::FILE* const file = std::getenv("BF2_MT_LOG") ? std::fopen(std::getenv("BF2_MT_LOG"), "a") : 0;
    if (!file)
        return;
    static double windowStart = nowSeconds;
    static unsigned frames = 0;
    static bool topology = false;
    if (!topology)
    {
        topology = true;
        logTopology(file);
    }
    ++frames;
    if (nowSeconds - windowStart < 10.0)
        return;
    const Table& t = table();
    std::fprintf(file, "[TEMP mt] frames %u seconds %.1f generation %d", frames, nowSeconds - windowStart,
                 t.generation);
    for (int i = 0; i < ItemCount; ++i)
        std::fprintf(file, " | %s %d", itemName(i), t.value[i]);
    std::fprintf(file, " | deferred destroys %d draw waits %d lock waits %d", t.deferredDestroys, t.drawWaits, t.lockWaits.load());
    {
        const double perFrame = frames ? 1.0e-6 / frames : 0.0;   // ns in the window -> ms per frame
        std::fprintf(file, " | ring early (cull + objects) ms/frame %.3f wait ms/frame %.3f", table().ringCullNs.exchange(0) * perFrame,
                     table().ringWaitNs.exchange(0) * perFrame);
    }
    {
        const double perFrame = frames ? 1.0 / frames : 0.0;
        std::fprintf(file, " | [TEMP] first-person entries/frame: enqueued main %.2f draw %.2f flushed %.2f", table().fpEnqMain.exchange(0) * perFrame,
                     table().fpEnqDraw.exchange(0) * perFrame, table().fpFlushed.exchange(0) * perFrame);
    }
    {
        const double perFrame = frames ? 1.0 / frames : 0.0;
        std::fprintf(file, " | [TEMP] entries/frame by index(transp,fp,delta):");
        for (int i = 0; i < 8; ++i)
            std::fprintf(file, " %d=%.2f", i, table().enqByIndex[i].exchange(0) * perFrame);
    }
    std::fprintf(file, " | job pool workers %d chunks", JobPool::instance().workers());
    for (int slot = 0; slot < 17; ++slot)
        if (JobPool::instance().chunksRun(slot))
            std::fprintf(file, " [%d]%lu", slot, JobPool::instance().chunksRun(slot));
    std::fprintf(file, " | threads started %d, main-thread violations %d\n", state().started.load(),
                 state().violations.load());
    std::fflush(file);
    frames = 0;
    windowStart = nowSeconds;
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_MTLOG_H
