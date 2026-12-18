// [TEMP] [RETIRE-WHEN: server-collision-split-measured] Splits the server's player collision time into candidate
// search, shape tests, terrain and impulse/friction; the rest is the broad phase and loop work. One thread only (the
// dedicated server's simulation). Off unless GameServer sets `active` around the player collision pass, so the other
// collision passes and the client are not counted. One [TEMP collsplit] line per minute in the server log.
// Plan: META\notes\performance\server-collision-mt-analysis.md.
#ifndef PHYSICS_COLLISIONSPLIT_H
#define PHYSICS_COLLISIONSPLIT_H

#include <chrono>
#include <cstdio>

namespace dice {
namespace hfe {
namespace collsplit {

enum Part { Total, Search, Shapes, Terrain, Impulse, Prefill, PartCount };

typedef std::chrono::steady_clock Clock;

struct Data
{
    bool active;
    Clock::duration time[PartCount];
    unsigned long long calls[PartCount];
    unsigned long long candidates;
    unsigned long long used, missed;       // terrain lookups: from the prefill, computed in place
    unsigned ticks;
    Clock::time_point windowStart;
};

inline Data& data()
{
    static Data d;      // zero-initialised
    return d;
}

class Scope
{
public:
    explicit Scope(Part part) : m_part(part), m_on(data().active)
    {
        if (m_on)
            m_start = Clock::now();
    }
    ~Scope()
    {
        if (!m_on)
            return;
        data().time[m_part] += Clock::now() - m_start;
        ++data().calls[m_part];
    }

private:
    Scope(const Scope&);
    Scope& operator=(const Scope&);
    Part m_part;
    bool m_on;
    Clock::time_point m_start;
};

// Times one member call: collsplit::shapes(response)->checkObjectVsObject(...). The temporary lives to the end of the
// full expression, so the call is inside the measured span.
template <class T>
class Timed
{
public:
    explicit Timed(T* target) : m_scope(Shapes), m_target(target) {}
    Timed(const Timed& other) : m_scope(Shapes), m_target(other.m_target) {}
    T* operator->() const { return m_target; }

private:
    Scope m_scope;
    T* m_target;
};

// Once per server tick, after the player collision pass.
inline void endTick(bool log, unsigned long long prefillUsed, unsigned long long prefillMissed)
{
    Data& d = data();
    d.used += prefillUsed;
    d.missed += prefillMissed;
    const Clock::time_point now = Clock::now();
    if (d.ticks == 0)
        d.windowStart = now;
    ++d.ticks;
    if (std::chrono::duration<double>(now - d.windowStart).count() < 60.0)
        return;
    if (log)
    {
        double ms[PartCount];
        for (int i = 0; i < PartCount; ++i)
            ms[i] = std::chrono::duration<double, std::milli>(d.time[i]).count() / d.ticks;
        std::fprintf(stderr,
                     "[TEMP collsplit] ticks %u | ms/tick: total %.3f, search %.3f, shapes %.3f, terrain %.3f, "
                     "impulse %.3f, prefill %.3f, rest %.3f | per tick: searches %.1f, candidates %.1f, shape tests %.1f, "
                     "terrain lookups prefilled %.0f, in place %.0f\n",
                     d.ticks, ms[Total], ms[Search], ms[Shapes], ms[Terrain], ms[Impulse], ms[Prefill],
                     ms[Total] - ms[Search] - ms[Shapes] - ms[Terrain] - ms[Impulse] - ms[Prefill],
                     static_cast<double>(d.calls[Search]) / d.ticks, static_cast<double>(d.candidates) / d.ticks,
                     static_cast<double>(d.calls[Shapes]) / d.ticks,
                     static_cast<double>(d.used) / d.ticks, static_cast<double>(d.missed) / d.ticks);
        std::fflush(stderr);
    }
    const bool active = d.active;
    d = Data();
    d.active = active;
}

} // namespace collsplit
} // namespace hfe
} // namespace dice

#endif // PHYSICS_COLLISIONSPLIT_H
