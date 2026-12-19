// [TEMP] [CHOSEN, not recovered] Log of the OpenBF2 multithreading layer. BF2_MT_LOG names the file; without it
// nothing is written. One topology block at the first call, then one row every 10 s with every switch and the
// thread counters. Same style as Core/PerfCache.h. Called once per main loop frame.
// [RETIRE-WHEN: multithread-measured]
#ifndef CORE_MT_MTLOG_H
#define CORE_MT_MTLOG_H

#include "../LoadLog.h"
#include "AnimProbe.h"
#include "CoreGroup.h"
#include "MtSwitches.h"
#include "JobPool.h"
#include "JobTrace.h"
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
    {
        static bool first = true;       // [TEMP] BF2_LOAD_LOG
        if (first)
            loadlog::mark("first main loop frame");
        first = false;
    }
#if !DEDICATED
    traceBoundary("client", 12);        // [TEMP]
#endif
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
            std::fprintf(stderr, "[mt] %d physical core(s): render %d, workers %d, spare thread lists %d\n", cores,
                         value(Render), value(Workers), value(ListJob));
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
        const double perFrame = frames ? 1.0e-6 / frames : 0.0;
        static const char* const names[8] = { "cull", "sky+light+decal", "weather+undergrowth", "light prep", "object pass", "extract", "nametags", "particles+terrain" };
        std::fprintf(file, " | [TEMP] early phase split ms/frame:");
        for (int i = 0; i < 8; ++i)
            std::fprintf(file, " %s %.3f", names[i], table().ringSplitNs[i].exchange(0) * perFrame);
        std::fprintf(file, " | [TEMP] extract async ms/frame: sweep %.3f join wait %.3f",
                     table().extractAsyncNs[0].exchange(0) * perFrame, table().extractAsyncNs[1].exchange(0) * perFrame);
    }
    {
        const double perFrame = frames ? 1.0e-6 / frames : 0.0;
        const long long draws = table().drawNs[6].exchange(0);
        const double perDraw = draws ? 1.0e-6 / draws : 0.0;
        std::fprintf(file, " | [TEMP] draw thread ms/draw: start-phase1 %.3f phase1-phase2 %.3f phase2-end %.3f present+fence %.3f idle-before %.3f whole drawStage %.3f draws %lld",
                     table().drawNs[0].exchange(0) * perDraw, table().drawNs[1].exchange(0) * perDraw, table().drawNs[2].exchange(0) * perDraw,
                     table().drawNs[3].exchange(0) * perDraw, table().drawNs[4].exchange(0) * perDraw, table().drawNs[5].exchange(0) * perDraw, draws);
        const double perF = frames ? 1.0 / frames : 0.0;
        std::fprintf(file, " | [TEMP] packet extract per frame: entries %.1f object blocks %.1f bone arrays %.1f calls %.2f",
                     table().extractCount[0].exchange(0) * perF, table().extractCount[1].exchange(0) * perF,
                     table().extractCount[2].exchange(0) * perF, table().extractCount[3].exchange(0) * perF);
        (void)perFrame;
    }
    {
        const double perFrame = frames ? 1.0e-6 / frames : 0.0;
        const double visual = animProbeNs(AnimSoldierVisual).exchange(0) * perFrame;
        const double solve = animProbeNs(AnimSkeletonSolve).exchange(0) * perFrame;
        const double sample = animProbeNs(AnimSkeletonSample).exchange(0) * perFrame;
        std::fprintf(file, " | [TEMP] anim ms/frame: soldier visual %.3f, skeleton transform %.3f, of which sample+blend %.3f",
                     visual, solve, sample);
        const double query = animProbeNs(CullQuery).exchange(0) * perFrame;
        const double objects = animProbeNs(CullObjects).exchange(0) * perFrame;
        std::fprintf(file, " | [TEMP] cull ms/frame: grid query %.3f, of which per-object tests %.3f", query, objects);
        std::fprintf(file, " | [TEMP] object pass ms/frame: job half (prepass + workers) %.3f",
                     animProbeNs(PassPrepare).exchange(0) * perFrame);
        const long long passes = table().passCount[0].exchange(0);
        const double perPass = passes ? 1.0 / passes : 0.0;
        std::fprintf(file, " | [TEMP] object jobs: passes %lld, per pass objects %.1f, of which on the game thread %.1f", passes,
                     table().passCount[1].exchange(0) * perPass, table().passCount[2].exchange(0) * perPass);
    }
    {
        const double perFrame = frames ? 1.0e-6 / frames : 0.0;
        std::fprintf(file, " | [TEMP] render split ms/frame:");
        for (int seg = 0; seg < SegCount; ++seg)
            std::fprintf(file, " %s=%.3f;", renderSegName(seg), renderSegNs(seg).exchange(0) * perFrame);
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
