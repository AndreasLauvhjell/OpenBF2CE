#ifndef CORE_MT_WAITCLOCK_H
#define CORE_MT_WAITCLOCK_H

// [TEMP] [CHOSEN, not recovered] BF2_STAGETIMES: how long a thread waits for another one, by kind of wait. The draw thread has its stage table; this is the
// same for the game thread, which has none, so that the slower of the two is known. Each thread keeps and prints its own numbers: no lock, no shared counter.
// RETIRE-WHEN the gap to D3D9 is explained, together with the stage table.

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace mt {

inline bool waitClockOn()
{
    static const bool on = std::getenv("BF2_STAGETIMES") != nullptr;
    return on;
}

class WaitClock
{
public:
    /// The table of the calling thread, in this image.
    static WaitClock& mine() { static thread_local WaitClock clock; return clock; }

    static long long now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

    /// `place` is a string constant. Prints about every five seconds.
    void add(const char* place, long long from, long long to)
    {
        if (!m_start)
            m_start = from;
        int i = 0;
        while (i < m_count && m_places[i].name != place)
            ++i;
        if (i == m_count)
        {
            if (m_count == Places)
                return;
            m_places[m_count].name = place;
            m_places[m_count].ns = 0;
            m_places[m_count].calls = 0;
            ++m_count;
        }
        m_places[i].ns += to - from;
        ++m_places[i].calls;
        if (to - m_start >= 5000000000ll)
            report(to);
    }

private:
    enum { Places = 24 };
    struct Place { const char* name; long long ns; unsigned calls; };

    void report(long long to)
    {
        const double seconds = (to - m_start) * 1e-9;
        char line[1200];
        int used = std::snprintf(line, sizeof line, "[TEMP wait] thread %p, %.1f s:", static_cast<void*>(this), seconds);
        for (int i = 0; i < m_count; ++i)
        {
            if (m_places[i].calls && used > 0 && used < static_cast<int>(sizeof line) - 100)
                used += std::snprintf(line + used, sizeof line - used, " %.60s %.1f ms/s in %.0f/s;", m_places[i].name, m_places[i].ns * 1e-6 / seconds, m_places[i].calls / seconds);
            m_places[i].ns = 0;
            m_places[i].calls = 0;
        }
        std::fprintf(stderr, "%s\n", line);
        std::fflush(stderr);
        m_start = to;
    }

    Place m_places[Places];
    int m_count;
    long long m_start;
};

/// Counts its own lifetime under `place` (a string constant). One test of a flag when BF2_STAGETIMES is not set.
class WaitScope
{
public:
    explicit WaitScope(const char* place) : m_place(waitClockOn() ? place : 0), m_from(m_place ? WaitClock::now() : 0) {}
    ~WaitScope() { if (m_place) WaitClock::mine().add(m_place, m_from, WaitClock::now()); }

private:
    WaitScope(const WaitScope&);
    WaitScope& operator=(const WaitScope&);

    const char* const m_place;
    const long long m_from;
};

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_WAITCLOCK_H
