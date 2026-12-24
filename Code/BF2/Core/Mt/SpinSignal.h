// [CHOSEN, not recovered] OpenBF2 multithreading layer: a condition variable that can wait awake for a short time.
//
// A thread that sleeps on a condition variable needs 20 to 60 us to wake up, and the thread that wakes it pays for a system call. In a frame
// of one millisecond with several hand-overs that is more than the work that is handed over. SpinSignal looks at one number (no lock) for
// `spinUs` microseconds first and sleeps only after that. notify() makes the system call only when somebody really sleeps.
//
// Use it like std::condition_variable: change the state under the mutex, then notify; the condition is tested under the same mutex.
#ifndef CORE_MT_SPINSIGNAL_H
#define CORE_MT_SPINSIGNAL_H

#include "CoreWait.h"       // restOn

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>

namespace dice {
namespace hfe {
namespace mt {

class SpinSignal
{
public:
    SpinSignal() : m_changes(0), m_sleepers(0) {}

    /// After a change of the state, with or without the mutex held.
    void notify()
    {
        m_changes.fetch_add(1, std::memory_order_acq_rel);
        // A waiter counts itself under the mutex before it tests the condition for the last time, so either it saw the change or it is counted here.
        if (m_sleepers.load(std::memory_order_acquire) > 0)
            m_condition.notify_all();
    }

    /// `lock` is held on entry and on return. Returns when ready() holds; it is called with the lock held only.
    template <class Ready>
    void wait(std::unique_lock<std::mutex>& lock, unsigned spinUs, Ready ready)
    {
        if (spin(lock, spinUs, ready))
            return;
        Sleeper sleeper(m_sleepers);
        m_condition.wait(lock, ready);
    }

    /// As wait, but sleeps for `after` at most: returns the answer of ready().
    template <class Ready, class Rep, class Period>
    bool waitFor(std::unique_lock<std::mutex>& lock, unsigned spinUs, const std::chrono::duration<Rep, Period>& after, Ready ready)
    {
        if (spin(lock, spinUs, ready))
            return true;
        Sleeper sleeper(m_sleepers);
        return m_condition.wait_for(lock, after, ready);
    }

private:
    struct Sleeper
    {
        explicit Sleeper(std::atomic<int>& c) : count(c) { count.fetch_add(1, std::memory_order_acq_rel); }
        ~Sleeper() { count.fetch_sub(1, std::memory_order_acq_rel); }
        std::atomic<int>& count;
    };

    template <class Ready>
    bool spin(std::unique_lock<std::mutex>& lock, unsigned spinUs, Ready& ready)
    {
        if (ready())
            return true;
        if (!spinUs)
            return false;
        const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now() + std::chrono::microseconds(spinUs);
        for (;;)
        {
            const unsigned seen = m_changes.load(std::memory_order_acquire);    // under the lock: a change after this moves the number
            lock.unlock();
            bool changed = false, late = false;
            for (unsigned turn = 1; !changed && !late; ++turn)
            {
                const bool rested = restOn(m_changes, seen);
                changed = m_changes.load(std::memory_order_acquire) != seen;
                late = (rested || (turn & 15u) == 0) && std::chrono::steady_clock::now() >= end;
            }
            lock.lock();
            if (ready())
                return true;
            if (late)
                return false;
        }
    }

    // The spinning thread reads the first number only: nothing else shares its cache line. Padding, not alignas: the owners are made with a plain new.
    char                    m_before[64];
    std::atomic<unsigned>   m_changes;
    char                    m_after[64];
    std::atomic<int>        m_sleepers;
    std::condition_variable m_condition;
};

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_SPINSIGNAL_H
