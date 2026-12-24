// [CHOSEN, not recovered] OpenBF2 multithreading layer, the job pool (step 5 of the plan).
// A small pool of long-lived worker threads and one entry point, parallelFor: the range [0, count) is cut into chunks,
// workers and the calling thread take chunks from one atomic counter, and the call returns when every chunk is done.
// Workers block between frames (condition variable) and spin only for a short time after a job was posted.
//
// Rules (plan, section 5): jobs touch plain data only, never the Direct3D device or an effect; results go into
// per-index slots and are applied by the caller in index order; no locks and no allocation inside a job; random numbers
// need a per-job seed. `workers 0` runs everything on the calling thread (the serial path). Switch
// openbf2.mt.shuffle 1 runs the chunks in a fixed pseudo-random order to expose order dependence.
// Counters and cursors sit on their own cache lines (mt::Padded, alignas(64)).
#ifndef CORE_MT_JOBPOOL_H
#define CORE_MT_JOBPOOL_H

#include "MtSwitches.h"
#include "CoreWait.h"
#include "MtThread.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

namespace dice {
namespace hfe {
namespace mt {

class JobPool
{
public:
    /// fn(context, begin, end) handles the items [begin, end). It may run on any thread, in any order.
    typedef void (*RangeFn)(void* context, unsigned begin, unsigned end);

    static JobPool& instance()
    {
        static JobPool pool;
        return pool;
    }

    /// Main thread, once per frame: applies openbf2.mt.workers (0 = serial). The count is capped by the logical
    /// processors the process may use, minus two (main and render thread).
    void configure(int wanted)
    {
        int allowed = allowedProcessors();
        if (wanted < 0)
            wanted = autoWorkers();      // -1 = auto: physical cores minus two, at most 3, none below 4 cores
        int cap = allowed - 2;
        if (cap < 0)
            cap = 0;
        if (cap > 16)
            cap = 16;
        if (wanted > cap)
            wanted = cap;
        if (wanted < 0)
            wanted = 0;
        if (wanted == static_cast<int>(m_threads.size()))
            return;
        stopWorkers();
        startWorkers(wanted);
        std::fprintf(stderr, "[mt] job pool: %d worker(s) (wanted %d, processors allowed %d, physical cores %d)\n", wanted, wanted, allowed, physicalCores());
    }

    int workers() const { return static_cast<int>(m_threads.size()); }

    /// Physical cores this process may use (SMT siblings count once). Falls back to the logical count when the
    /// processor information is not available. Group 0 only (up to 64 logical processors).
    static int physicalCores()
    {
#if defined(_WIN32)
        DWORD_PTR processMask = 0, systemMask = 0;
        GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);
        DWORD bytes = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, 0, &bytes);
        if (bytes)
        {
            std::vector<char> buffer(bytes);
            if (GetLogicalProcessorInformationEx(RelationProcessorCore,
                    reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(&buffer[0]), &bytes))
            {
                int cores = 0;
                for (DWORD offset = 0; offset < bytes;)
                {
                    const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX* info =
                        reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(&buffer[offset]);
                    if (info->Relationship == RelationProcessorCore && info->Processor.GroupCount > 0
                        && (info->Processor.GroupMask[0].Mask & processMask))
                        ++cores;
                    offset += info->Size;
                }
                if (cores > 0)
                    return cores;
            }
        }
#endif
        return allowedProcessors();
    }

    /// The automatic worker count: physical cores minus two (main and render), at most 3, none below 4 cores.
    static int autoWorkers()
    {
        const int cores = physicalCores();
        if (cores < 4)
            return 0;
        return (std::min)(cores - 2, 3);
    }

    /// Not reentrant and not safe for two calling threads at once: one thread (the game thread) posts jobs. A job function must not
    /// throw (a worker would terminate the process).
    /// Splits [0, count) into chunks of at least minChunk items and runs fn over them. Returns when all are done.
    /// name: for the job trace (, a string literal).
    void parallelFor(unsigned count, unsigned minChunk, RangeFn fn, void* context, const char* name = "job")
    {
        if (!count)
            return;
        if (minChunk == 0)
            minChunk = 1;
        const unsigned threads = static_cast<unsigned>(m_threads.size()) + 1u;
        const bool shuffle = value(Shuffle) != 0;
        if (m_threads.empty() && !shuffle)
        {
            fn(context, 0, count);
            return;
        }
        unsigned chunk = (count + threads * 4u - 1u) / (threads * 4u);
        if (chunk < minChunk)
            chunk = minChunk;
        if (shuffle)
            chunk = minChunk;
        const unsigned chunks = (count + chunk - 1u) / chunk;

        // Order of the chunks: 0..n-1, or a fixed pseudo-random permutation in shuffle mode.
        m_order.resize(chunks);
        for (unsigned i = 0; i < chunks; ++i)
            m_order[i] = i;
        if (shuffle)
        {
            unsigned seed = 2463534242u;
            for (unsigned i = chunks; i > 1; --i)
            {
                seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;     // xorshift32
                std::swap(m_order[i - 1], m_order[seed % i]);
            }
        }

        m_fn = fn;
        m_name = name;
        m_context = context;
        m_count = count;
        m_chunk = chunk;
        m_chunks = chunks;
        m_next.value.store(0, std::memory_order_relaxed);
        if (spinUs())
        {
            // The gate is closed and nobody is inside, so the fields above had no reader.
            m_gate.value.store(0, std::memory_order_release);
            m_generation.value.fetch_add(1, std::memory_order_seq_cst);
            if (m_sleepers.load(std::memory_order_seq_cst) > 0)
            {
                { const std::lock_guard<std::mutex> lock(m_mutex); }    // a worker between its last test and its sleep holds it
                m_condition.notify_all();
            }
            runChunks(0);
            m_gate.value.fetch_or(kGateClosed, std::memory_order_acq_rel);
            int gate;
            for (unsigned spin = 0; (gate = m_gate.value.load(std::memory_order_acquire)) != kGateClosed; ++spin)
            {
                if (spin < 4000)
                    restOn(m_gate.value, gate);
                else
                    std::this_thread::yield();
            }
            return;
        }
        m_acks.value.store(0, std::memory_order_relaxed);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_generation.value.fetch_add(1, std::memory_order_release);
        }
        m_condition.notify_all();

        runChunks(0);                                           // the caller works too

        // Every worker acknowledges every job, so none is still inside this one when the next job rewrites its fields.
        while (m_acks.value.load(std::memory_order_acquire) != static_cast<unsigned>(m_threads.size()))
            std::this_thread::yield();
    }

    /// Chunks run per thread since the pool started (slot 0 is the calling thread). For the [mt] log.
    unsigned long chunksRun(int slot) const
    {
        return (slot >= 0 && slot < 17) ? m_stats[slot].value : 0;
    }

    /// Startup check: the same sum of squares serially and with the pool, in order and shuffled. Returns true if equal.
    bool selfTest()
    {
        std::vector<unsigned long long> serial(4096), parallel(4096);
        for (unsigned i = 0; i < serial.size(); ++i)
            serial[i] = static_cast<unsigned long long>(i) * i + 7u;
        struct Ctx { std::vector<unsigned long long>* out; };
        Ctx ctx = { &parallel };
        parallelFor(static_cast<unsigned>(parallel.size()), 16u,
                    [](void* c, unsigned b, unsigned e) {
                        std::vector<unsigned long long>& out = *static_cast<Ctx*>(c)->out;
                        for (unsigned i = b; i < e; ++i)
                            out[i] = static_cast<unsigned long long>(i) * i + 7u;
                    },
                    &ctx);
        const bool same = (serial == parallel);
        std::fprintf(stderr, "[mt] job pool self test: %s (%d workers)\n", same ? "ok" : "FAILED", workers());
        return same;
    }

private:
    JobPool() : m_fn(0), m_name("job"), m_context(0), m_count(0), m_chunk(1), m_chunks(0), m_quit(false), m_sleepers(0)
    {
        m_generation.value.store(0, std::memory_order_relaxed);
        m_gate.value.store(kGateClosed, std::memory_order_relaxed);
    }
    ~JobPool() { stopWorkers(); }
    JobPool(const JobPool&);
    JobPool& operator=(const JobPool&);

    static int allowedProcessors()
    {
#if defined(_WIN32)
        DWORD_PTR processMask = 0, systemMask = 0;
        GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);
        int count = 0;
        for (DWORD_PTR m = processMask; m; m >>= 1)
            count += static_cast<int>(m & 1);
        return count ? count : 1;
#else
        const unsigned n = std::thread::hardware_concurrency();
        return n ? static_cast<int>(n) : 1;
#endif
    }

    void startWorkers(int count)
    {
        m_quit = false;
        (void)count;
        const unsigned first = m_generation.value.load(std::memory_order_acquire);
        for (std::size_t i = 0; i < 17; ++i)
            m_stats[i].value = 0;
        for (int i = 0; i < count; ++i)
        {
            m_threads.push_back(std::thread([this, i, first]() { workerMain(i + 1, first); }));
        }
    }

    void stopWorkers()
    {
        if (m_threads.empty())
            return;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_quit = true;
            m_generation.value.fetch_add(1, std::memory_order_release);
        }
        m_condition.notify_all();
        for (std::size_t i = 0; i < m_threads.size(); ++i)
            m_threads[i].join();
        m_threads.clear();
        m_quit = false;
    }

    void runChunks(int slot)
    {
        for (;;)
        {
            const unsigned index = m_next.value.fetch_add(1, std::memory_order_relaxed);
            if (index >= m_chunks)
                return;
            const unsigned chunkIndex = m_order[index];
            const unsigned begin = chunkIndex * m_chunk;
            const unsigned end = (std::min)(begin + m_chunk, m_count);
            m_fn(m_context, begin, end);
            ++m_stats[slot].value;

        }
    }

    // [CHOSEN, not recovered] BF2_MT_POOLFAST=1 (or a number of microseconds; off by default). Without it a worker sleeps about 40 us after a job, and the caller waits at the end of every job until
    // each worker has woken up and answered, also when no work was left for it: 50 to 100 us for each job after a pause, several times in a frame of one millisecond. With it a worker that comes
    // too late is not waited for (a gate counts who is inside), and the workers wait awake for longer, so that the next job of the frame finds them ready.
    static unsigned spinUs()
    {
        static const unsigned us = [] {
            const char* const e = std::getenv("BF2_MT_POOLFAST");
            const unsigned v = e ? static_cast<unsigned>(std::strtoul(e, 0, 10)) : 0u;
            return v == 1u ? (physicalCores() >= 8 ? 200u : 50u) : v > 2000u ? 2000u : v;
        }();
        return us;
    }

    void workerMainFast(int slot, unsigned seen)
    {
        for (;;)
        {
            const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::microseconds(spinUs());
            for (unsigned turn = 1; m_generation.value.load(std::memory_order_acquire) == seen; ++turn)
            {
                const bool rested = restOn(m_generation.value, seen);
                if ((rested || (turn & 31u) == 0) && std::chrono::steady_clock::now() >= end)
                {
                    std::unique_lock<std::mutex> lock(m_mutex);
                    m_sleepers.fetch_add(1, std::memory_order_seq_cst);
                    m_condition.wait(lock, [this, seen]() { return m_generation.value.load(std::memory_order_seq_cst) != seen; });
                    m_sleepers.fetch_sub(1, std::memory_order_relaxed);
                    break;
                }
            }
            seen = m_generation.value.load(std::memory_order_acquire);
            if (m_quit)
                return;
            int inside = m_gate.value.load(std::memory_order_acquire);
            bool entered = false;
            while (!entered && !(inside & kGateClosed))
                entered = m_gate.value.compare_exchange_weak(inside, inside + 1, std::memory_order_acq_rel, std::memory_order_acquire);
            if (entered)            // the job of this moment, which may be newer than `seen`
            {
                runChunks(slot);
                m_gate.value.fetch_sub(1, std::memory_order_acq_rel);
            }
        }
    }

    void workerMain(int slot, unsigned first)
    {
        char name[24];
        std::snprintf(name, sizeof(name), "bf2-job-%d", slot);
        enterEngineThread(name);
        if (spinUs())
        {
            workerMainFast(slot, first);
            return;
        }
        unsigned seen = first;   // generation read by the starter BEFORE the thread existed: a job posted before this thread runs is not missed
        for (;;)
        {
            // Short spin after a job (the next job of the frame usually follows soon), then block.
            unsigned generation = seen;
            for (unsigned spin = 0; spin < 4000 && generation == seen; ++spin)
            {
                generation = m_generation.value.load(std::memory_order_acquire);
                cpuRelax();             // a spinning worker must not slow its SMT sibling
            }
            if (generation == seen)
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_condition.wait(lock, [this, seen]() { return m_generation.value.load(std::memory_order_acquire) != seen; });
                generation = m_generation.value.load(std::memory_order_acquire);
            }
            seen = generation;
            if (m_quit)
                return;
            runChunks(slot);
            m_acks.value.fetch_add(1, std::memory_order_release);
        }
    }

    RangeFn                  m_fn;
    const char*              m_name;
    void*                    m_context;
    unsigned                 m_count;
    unsigned                 m_chunk;
    unsigned                 m_chunks;
    std::vector<unsigned>    m_order;
    Padded<std::atomic<unsigned> > m_next;       // the next chunk to take: its own cache line
    Padded<std::atomic<unsigned> > m_acks;       // workers that have finished this job: its own cache line
    Padded<std::atomic<unsigned> > m_generation; // moves with every job; waiting workers read it: its own cache line
    enum { kGateClosed = 0x40000000 };
    Padded<std::atomic<int> > m_gate;            // BF2_MT_POOLFAST: how many workers are inside the job; kGateClosed: no more may enter
    std::atomic<bool>        m_quit;
    std::atomic<int>         m_sleepers;         // BF2_MT_POOLFAST: workers at the condition variable
    std::vector<std::thread> m_threads;
    Padded<unsigned long>    m_stats[17];        // chunks run per thread (slot 0 = caller), each on its own cache line
    std::mutex               m_mutex;
    std::condition_variable  m_condition;
};

// The pool lives in the program module. RendDX9.dll has its own JobPool::instance(), with no workers, so code that can
// be in the DLL uses the functions below. The program fills the table fields each frame (MtFrame.h).
typedef void (*PoolRunFn)(unsigned count, unsigned minChunk, JobPool::RangeFn fn, void* context, const char* name);

inline void poolRunInOwner(unsigned count, unsigned minChunk, JobPool::RangeFn fn, void* context, const char* name)
{
    JobPool::instance().parallelFor(count, minChunk, fn, context, name);
}

inline bool onGameThread()      { return table().gameThread == currentThreadId(); }
inline int sharedPoolWorkers()  { return table().poolRun ? table().poolWorkers.load(std::memory_order_acquire) : 0; }

/// Game thread only, and only when sharedPoolWorkers() is above 0.
inline void sharedParallelFor(unsigned count, unsigned minChunk, JobPool::RangeFn fn, void* context, const char* name = "job")
{
    reinterpret_cast<PoolRunFn>(table().poolRun)(count, minChunk, fn, context, name);
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_JOBPOOL_H
