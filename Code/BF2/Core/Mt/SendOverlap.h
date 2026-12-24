// [CHOSEN, not recovered] openbf2.mt.aiThread (dedicated server): the AI of the next tick runs while this tick's packets
// are sent.
//
// GameServer::update builds the state masks of the tick as before. Then the send stage (connection timers, scope pass and
// packets) runs on its own thread, and the game thread runs the AI pass that the next simulateFrame would have run. The AI
// keeps the game thread, its random numbers and its whole time budget; nothing is cut.
//
// The send stage reads players, vehicles and the per-connection queues. Every function through which the AI changes the
// game (an order, a radio message, a spawn, damage, an event) calls beforeWorldChange() first. That waits until the send
// stage is done, so the change happens at once and with its normal result, as in a server without this switch.
//
// Difference from the serial order: the AI pass no longer sees what the next tick's received packets and
// gameLogic->update change (spawns, deaths, tickets); it sees them one tick later. Bot input is used in the same tick as
// before.
#ifndef CORE_MT_SENDOVERLAP_H
#define CORE_MT_SENDOVERLAP_H

#if DEDICATED

#include "MtSwitches.h"
#include "MtThread.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace dice {
namespace hfe {
namespace mt {

class SendOverlap
{
public:
    typedef void (*Fn)(void* context);

    static SendOverlap& instance()
    {
        static SendOverlap overlap;
        return overlap;
    }

    /// Game thread. Runs fn(context) on the send thread; wait() must follow before `context` dies. readsWorld false: fn reads only
    /// its own copies, so beforeWorldChange() does not wait for it.
    void start(Fn fn, void* context, bool readsWorld = true)
    {
        if (!m_thread.joinable())
            m_thread = startEngineThread("bf2-send", [this]() { threadMain(); });
        m_fn = fn;
        m_context = context;
        m_readsWorld = readsWorld;
        m_running.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_posted = true;
        }
        m_condition.notify_one();
    }

    bool running() const        { return m_running.load(std::memory_order_acquire); }
    bool readsWorld() const     { return m_readsWorld; }        // game thread only
    static bool onSendThread()  { return sendThreadFlag(); }

    /// Game thread. Returns when the send stage is done; its writes are visible then.
    void wait()
    {
        unsigned int spins = 0, awake = 0;
        while (running())
        {
            if (!waitTurn(m_running, true, awake) && ++spins > 64)
                std::this_thread::yield();
        }
    }

private:
    SendOverlap() : m_fn(0), m_context(0), m_readsWorld(true), m_running(false), m_posted(false), m_stop(false) {}
    ~SendOverlap()
    {
        if (!m_thread.joinable())
            return;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_condition.notify_one();
        m_thread.join();
    }
    SendOverlap(const SendOverlap&);
    SendOverlap& operator=(const SendOverlap&);

    static bool& sendThreadFlag() { static thread_local bool flag = false; return flag; }

    void threadMain()
    {
        sendThreadFlag() = true;
        for (;;)
        {
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_condition.wait(lock, [this]() { return m_posted || m_stop; });
                if (m_stop)
                    return;
                m_posted = false;
            }
            m_fn(m_context);
            m_running.store(false, std::memory_order_release);
        }
    }

    Fn                      m_fn;
    void*                   m_context;
    bool                    m_readsWorld;   // game thread only
    std::atomic<bool>       m_running;
    bool                    m_posted;       // under m_mutex
    bool                    m_stop;         // under m_mutex
    std::mutex              m_mutex;
    std::condition_variable m_condition;
    std::thread             m_thread;
};

/// True on the thread that runs the send stage beside the AI. It must not change the world.
inline bool onSendThread() { return SendOverlap::onSendThread(); }

/// First line of every function that changes what the send stage reads, or that uses a shared scratch list. Costs one load
/// when no send stage overlaps. counts the waits for the log.
inline void beforeWorldChange()
{
    SendOverlap& overlap = SendOverlap::instance();
    if (overlap.running() && !SendOverlap::onSendThread() && overlap.readsWorld())
    {
        table().lockWaits.fetch_add(1, std::memory_order_relaxed);
        overlap.wait();
    }
}

} // namespace mt
} // namespace hfe
} // namespace dice

#else

namespace dice { namespace hfe { namespace mt { inline void beforeWorldChange() {} inline bool onSendThread() { return false; } } } }

#endif // DEDICATED

#endif // CORE_MT_SENDOVERLAP_H
