// [CHOSEN, not recovered] OpenBF2 multithreading layer, the render thread (step 4 of the plan).
// One long-lived thread that owns the Direct3D calls of the draw stage. This first form is a RENDEZVOUS: the caller
// hands one job over and waits until it is done, so exactly one thread talks to the device at any time (the device is
// created without D3DCREATE_MULTITHREADED, which is allowed as long as the calls never overlap). It proves the thread,
// the device hand-over and the floating point state; it gives no speed-up by itself. The frame ring (the game running
// one frame ahead) comes when every part of the draw stage reads packet data only (see mt-framepacket-worklog.md).
//
// The caller's floating point control word is copied into the render thread before every job: the engine changes it
// (frame begin turns floating point exceptions off), so the word at hand-over time is the one that counts.
#ifndef CORE_MT_RENDERTHREAD_H
#define CORE_MT_RENDERTHREAD_H

#include "CoreGroup.h"      // followCorePlan
#include "MtSwitches.h"     // openDrawGate
#include "CoreWait.h"
#include "MtThread.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

namespace dice {
namespace hfe {
namespace mt {

class RenderThread
{
public:
    typedef void (*Job)(void*);

    static RenderThread& instance()
    {
        static RenderThread thread("bf2-render", true);
        return thread;
    }

    /// [CHOSEN, not recovered] A second thread of the same kind: the packet extract runs on it while the game thread
    /// does the rest of the early phase (openbf2.mt.ringExtractAsync).
    static RenderThread& extract()
    {
        static RenderThread thread("bf2-extract");
        return thread;
    }

    /// The thread that paints the HUD into a list (openbf2.mt.hudJob). [CHOSEN, not recovered] BF2_MT_HUDTHREAD=1 (off by default): a thread
    /// of its own. Without it the extract thread paints. That thread also builds the draw lists of the frame before (openbf2.mt.listJob), so
    /// the game thread had to wait for all of them before it could start the HUD and the object pass of the next frame.
    static RenderThread& hud()
    {
        if (!hudOwn())
            return extract();
        static RenderThread thread("bf2-hud");
        return thread;
    }
    static bool hudOwn()
    {
        static const bool on = [] { const char* e = std::getenv("BF2_MT_HUDTHREAD"); return e && std::atoi(e) > 0; }();
        return on;
    }

    /// Runs job(argument) on the render thread and returns when it has finished. An exception thrown by the job is
    /// rethrown here. Starts the thread on the first call. Call from the thread that owns the frame (the main thread).
    void runAndWait(Job job, void* argument)
    {
        post(job, argument);
        waitIdle();
    }

    /// Hands job(argument) to the render thread and returns at once. The caller must call waitIdle() before it touches
    /// anything the job uses, before the next post, and before shutdown. The job's exception is rethrown by waitIdle().
    void post(Job job, void* argument)
    {
        waitIdle();                                 // one job at a time
        start();
        m_job = job;
        m_argument = argument;
        m_error = std::exception_ptr();
#if defined(_WIN32) && defined(_M_IX86)
        m_fpuWord = currentFpuControl();
#endif
        m_pending.store(true, std::memory_order_release);
        m_state.store(Posted, std::memory_order_release);
        wake();
    }

    /// For code that may run on either thread (present): waits only when called from a thread other than the render thread.
    void waitIdleFromOtherThread()
    {
        if (m_pending.load(std::memory_order_acquire) && currentThreadId() != m_threadId.load())
            waitIdle();
    }

    /// True while a posted job has not been waited for.
    bool pending() const { return m_pending.load(std::memory_order_acquire); }

    /// True when the posted job has ended, or nothing is posted. Owner thread.
    bool finished() const { return !pending() || m_state.load(std::memory_order_acquire) == Done; }

    /// Owner thread: waits until the draw thread has left the game objects (draw phase 3, or setDrawInFlight(false)). Its present and fence
    /// may still run, and so may drawing contexts (BF2_DX_CTXFRAMELATE), as they may after waitIdle: what frees something asks drawInFlight.
    /// Returns as well when the job has ended, also by an exception.
    void waitDrawLeft()
    {
        if (!pending())
            return;
        openDrawGate();                             // as waitIdle
        const WaitScope waitScope("draw thread left the world");      // [TEMP] BF2_STAGETIMES
        for (unsigned spin = 0; !drawHasPassed(3) && !finished(); ++spin)
        {
            if (spin < 20000)
                cpuRelax();
            else
                std::this_thread::yield();
        }
    }

    /// Waits until the posted job has finished (no-op when nothing is posted).
    void waitIdle()
    {
        if (!m_pending.load(std::memory_order_acquire))
            return;
        openDrawGate();                             // a draw that stands at the gate would never end
        {
            const WaitScope waitScope(m_name);      // [TEMP] BF2_STAGETIMES
            waitFor(Done);
        }
        m_state.store(Idle, std::memory_order_relaxed);
        m_pending.store(false, std::memory_order_release);
        ++m_jobs;
        if (m_error)
        {
            const std::exception_ptr error = m_error;
            m_error = std::exception_ptr();
            std::rethrow_exception(error);
        }
    }

    /// Stops and joins the thread. Safe to call more than once. Must run before the image that holds this code unloads.
    void shutdown()
    {
        if (!m_started)
            return;
#if defined(_WIN32)
        // [CHOSEN, not recovered] At process exit the loader ends every other thread before it runs this destructor (DLL detach). A job still
        // posted then is never finished, and waitIdle would wait for ever (dump BF2-perf (3).DMP, 2026-12-18: exit hung in waitIdle).
        // A thread that has already ended cannot answer: forget the job and leave.
        if (m_thread.joinable() && ::WaitForSingleObject(m_thread.native_handle(), 0) == WAIT_OBJECT_0)
        {
            m_thread.detach();
            m_pending.store(false, std::memory_order_release);
            m_started = false;
            return;
        }
#endif
        try { waitIdle(); }
        catch (...) { std::fprintf(stderr, "[mt] render thread: a job threw an exception that shutdown discarded\n"); }
        m_state.store(Quit, std::memory_order_release);
        wake();
        if (m_thread.joinable())
            m_thread.join();
        m_started = false;
        m_state.store(Idle, std::memory_order_relaxed);
    }

    unsigned long jobs() const { return m_jobs; }
    unsigned long threadId() const { return m_threadId.load(); }

private:
    enum State { Idle = 0, Posted = 1, Done = 2, Quit = 3 };

    explicit RenderThread(const char* name, bool longSpin = false) : m_name(name), m_longSpin(longSpin), m_state(Idle), m_job(0), m_argument(0), m_fpuWord(0), m_started(false), m_pending(false), m_jobs(0), m_threadId(0) {}
    ~RenderThread() { shutdown(); }
    RenderThread(const RenderThread&);
    RenderThread& operator=(const RenderThread&);

    static bool listSplit()
    {
        static const bool on = [] { const char* e = std::getenv("BF2_DX_LISTSPLIT"); return (e && std::atoi(e) > 0) || hudOwn(); }();
        return on;
    }

    void start()
    {
        if (m_started)
            return;
        m_started = true;
        m_state.store(Idle, std::memory_order_relaxed);
        m_thread = std::thread([this]() { run(); });
    }

    void run()
    {
        enterEngineThread(m_name);
        m_threadId = currentThreadId();
        for (;;)
        {
            waitFor(Posted, true);
            const int now = m_state.load(std::memory_order_acquire);
            if (now == Quit)
                return;
#if defined(_WIN32) && defined(_M_IX86)
            applyFpuControl(m_fpuWord, state().fpuMask.load());
#endif
            if (m_longSpin)
                followCorePlan(RoleDraw);       // openbf2.mt.domain 2 to 4
            try
            {
                m_job(m_argument);
            }
            catch (...)
            {
                m_error = std::current_exception();
            }
            m_state.store(Done, std::memory_order_release);
            wake();
        }
    }

    // Spin briefly, then yield, then sleep on the condition variable with a short timeout (so a lost wake-up costs
    // at most one millisecond).
    void waitFor(int wanted, bool orQuit = false)
    {
        long long spinStart = 0;
        for (unsigned spin = 0;; ++spin)
        {
            const int s = m_state.load(std::memory_order_acquire);
            if (s == wanted || (orQuit && s == Quit))
                return;
            if (coreWait() && spin < 2200)
            {
                // The same times as below, but the thread stands still until the state is written.
                if (!spinStart)
                    spinStart = nowNs();
                if (nowNs() - spinStart < ((m_longSpin || listSplit()) && value(TailOverlap) && value(Render) >= 6 ? 400000 : 30000))
                {
                    restOn(m_state, s);
                    continue;
                }
                spin = 2200;
            }
            if (spin < 2000)
            {
                cpuRelax();                 // a spinning thread must not slow its SMT sibling
                continue;
            }
            // openbf2.mt.tailOverlap: a sleeping thread needs 50 to 100 us to wake, twice per frame. The hand-off is
            // normally closer than that, so spin for up to 0.4 ms. Not on the menu (no frame ring), and for the extract thread
            // only with BF2_DX_LISTSPLIT=1: the draw waits for the lists that it builds.
            if ((m_longSpin || listSplit()) && value(TailOverlap) && value(Render) >= 6)
            {
                if (spin == 2000)
                    spinStart = nowNs();
                if ((spin & 63u) != 0 || nowNs() - spinStart < 400000)
                {
                    cpuRelax();
                    continue;
                }
                spin = 2200;
            }
            if (spin < 2200)
            {
                std::this_thread::yield();
                continue;
            }
            std::unique_lock<std::mutex> lock(m_mutex);
            // The state is tested again under the lock: wake() takes the same lock after the state change, so a wake-up
            // between the test above and this wait cannot be lost (it would cost the full timeout).
            m_condition.wait_for(lock, std::chrono::milliseconds(1), [this, wanted, orQuit]()
            {
                const int now = m_state.load(std::memory_order_acquire);
                return now == wanted || (orQuit && now == Quit);
            });
        }
    }

    void wake()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_condition.notify_all();
    }

    // m_state is written by both threads at every hand-off: its own cache line. What the game thread alone writes
    // (job, argument, pending flag, counters) starts a second line.
    const char*                 m_name;
    const bool                  m_longSpin;
    alignas(64) std::atomic<int> m_state;
    alignas(64) Job             m_job;
    void*                       m_argument;
    unsigned int                m_fpuWord;
    std::exception_ptr          m_error;
    bool                        m_started;
    std::atomic<bool>           m_pending;            // read by waitIdleFromOtherThread on either thread
    unsigned long               m_jobs;
    std::atomic<unsigned long>  m_threadId;
    std::thread                 m_thread;
    std::mutex                  m_mutex;
    std::condition_variable     m_condition;
};

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_RENDERTHREAD_H
