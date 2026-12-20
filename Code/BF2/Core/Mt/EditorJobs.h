// [CHOSEN, not recovered] OpenBF2 multithreading layer, the level editor's part: the long operations of BF2Editor (the
// lightmap trace, packing a level, compiling the terrain) on the job pool of JobPool.h.
//
// The editor has one setting, the environment variable BF2_EDITOR_MT: "name=value" pairs, comma separated.
//   workers=N   worker threads beside the main thread. Default: physical cores minus one, at most 16. 0 = everything serial.
//   <name>=0    takes one operation back to the serial path. The names are in the code that reads them (editorOption).
// Every operation writes the same bytes with and without its threads.
//
// BF2Editor.exe starts the pool (startEditorPool) and publishes it in the shared table, so RendDX9.dll finds it.
// The game does not call startEditorPool: there editorJobs() is false and the code below it stays serial.
#ifndef CORE_MT_EDITORJOBS_H
#define CORE_MT_EDITORJOBS_H

#include "JobPool.h"

#include <atomic>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace mt {

/// The value of `name` in BF2_EDITOR_MT, or `fallback`.
inline int editorOption(const char* name, int fallback)
{
    const char* const text = std::getenv("BF2_EDITOR_MT");
    if (!text)
        return fallback;
    const std::size_t length = std::strlen(name);
    for (const char* p = text; (p = std::strstr(p, name)) != 0; p += length)
        if ((p == text || p[-1] == ',') && p[length] == '=')
            return std::atoi(p + length + 1);
    return fallback;
}

/// BF2Editor.exe, main thread, once at start. Returns the number of workers.
inline int startEditorPool()
{
    // [CHOSEN, not recovered] The game client's default setup (render thread, frame packet, rings, automatic workers) is not for
    // the editor: it draws on its own thread and its pool follows BF2_EDITOR_MT. Unless BF2_MT names them, they go back to 0
    // here, before the first frame.
    if (!std::getenv("BF2_MT"))
    {
        static const Item clientOnly[] = { Packet, Render, Workers, NametagUpdate, TerrainCullEarly, ObjectsEarly, RingObjects,
                                           RingUpdate, RingWeather, RingUndergrowth, RingParticles, RingTerrain, RingSafe,
                                           RingView, RingNametags };
        for (std::size_t i = 0; i < sizeof(clientOnly) / sizeof(clientOnly[0]); ++i)
            table().value[clientOnly[i]] = table().chosen[clientOnly[i]] = 0;
        ++table().generation;
    }
    JobPool& pool = JobPool::instance();
    int workers = editorOption("workers", -1);
    if (workers < 0)
        workers = JobPool::physicalCores() - 1;
    pool.configure(workers < 0 ? 0 : workers);              // configure() caps it
    table().gameThread = currentThreadId();
    table().poolRun = reinterpret_cast<void*>(&poolRunInOwner);
    table().poolWorkers.store(pool.workers(), std::memory_order_release);
    return pool.workers();
}

/// BF2Editor.exe only: the thread that posts jobs while the main thread draws (App/LongTask.h), or 0. One thread posts at a
/// time: the main thread posts none while this is set.
inline std::atomic<unsigned long>& editorJobOwner()
{
    static std::atomic<unsigned long> owner(0);
    return owner;
}

/// True when the operation `name` may run on the pool now (the thread that owns the engine only).
inline bool editorJobs(const char* name)
{
    const unsigned long owner = editorJobOwner().load(std::memory_order_acquire);
    return sharedPoolWorkers() > 0 && (owner ? owner == currentThreadId() : onGameThread()) && editorOption(name, 1) != 0;
}

/// Runs fn over [0, count): on the pool when `parallel`, else on this thread.
inline void editorFor(bool parallel, unsigned count, unsigned minChunk, JobPool::RangeFn fn, void* context, const char* name)
{
    if (parallel && count > minChunk)
        sharedParallelFor(count, minChunk, fn, context, name);
    else if (count)
        fn(context, 0, count);
}

/// As editorFor, but every thread takes one item at a time: for a few items of very different size (largest first).
inline void editorEach(bool parallel, unsigned count, JobPool::RangeFn fn, void* context, const char* name)
{
    struct Drain { std::atomic<unsigned> next; unsigned count; JobPool::RangeFn fn; void* context; } drain;
    drain.next.store(0);
    drain.count = count;
    drain.fn = fn;
    drain.context = context;
    if (!parallel || count < 2)
    {
        if (count)
            fn(context, 0, count);
        return;
    }
    sharedParallelFor(static_cast<unsigned>(sharedPoolWorkers()) + 1u, 1u,
                      [](void* c, unsigned, unsigned) {
                          Drain& d = *static_cast<Drain*>(c);
                          for (unsigned i; (i = d.next.fetch_add(1)) < d.count;)
                              d.fn(d.context, i, i + 1);
                      },
                      &drain, name);
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_EDITORJOBS_H
