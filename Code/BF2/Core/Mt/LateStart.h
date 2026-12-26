// [CHOSEN, not recovered] openbf2.gfx.lowLatency 0|1: the client starts a frame as late as it can without making the graphics card wait.
//
// When the card is the slow part, frames queue up before it, and the mouse was read before the queue. The picture then shows a mouse
// movement two or three frames late. A frame that starts later waits less in the queue: the frame rate stays, the delay gets shorter.
//
// The game thread counts the frames it starts (started) and waits before it reads the messages of the next one (Game/Main/BF2.cpp). The
// renderer reports when the card finished a frame (Pilot, fed by Platform/Gfx11/d9/FrameFinishWatch.h). From these the start time follows:
//     the time the card will have finished all frames under way, minus the time a frame needs from its start until the card has all of it.
// When the processor is the slow part, that time has passed already and nothing waits. Frames shorter than Shortest are left alone.
//
// BF2.exe and RendDX9.dll are separate images: the shared part is published as Core/PerfCache.h does it. Times are nanoseconds.
#ifndef CORE_MT_LATESTART_H
#define CORE_MT_LATESTART_H

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if !DEDICATED && defined(_WIN32)
#  define BF2_LATESTART_SHARED 1
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char*, char*, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetEnvironmentVariableA(const char*, const char*);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#  define BF2_LATESTART_SHARED 0
#endif

namespace dice {
namespace hfe {
namespace latestart {

typedef long long Time;

inline Time now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

enum { Starts = 32, Results = 8, FarBehind = 8 };
const Time Shortest = 2000000;           // frames shorter than 2 ms have no delay worth a wait
const Time Millisecond = 1000000;

/// What the renderer knows after a finished frame.
struct Result
{
    std::atomic<unsigned> frame;         // number of the frame
    std::atomic<Time> finishedAt;
    std::atomic<Time> gap;               // from one finished frame to the next
    std::atomic<Time> lead;              // how long before the card gets free a frame has to start
};

struct Shared
{
    std::atomic<int> on;
    std::atomic<unsigned> started;       // number of the newest frame, 0 = none
    std::atomic<Time> startedAt[Starts];
    std::atomic<Time> period;            // of the frame rate limit, 0 = no limit
    std::atomic<unsigned> results;       // how many were published; the newest is result[(results - 1) % Results]
    Result result[Results];
};

inline void initialise(Shared& s)
{
    const char* const start = std::getenv("BF2_LOWLATENCY");
    s.on.store(start ? std::atoi(start) : 0);
}

inline Shared& shared()
{
#if BF2_LATESTART_SHARED
    static Shared* const found = []() -> Shared*
    {
        char value[64] = { 0 };
        const unsigned long n = GetEnvironmentVariableA("BF2_LATESTART_TABLE", value, sizeof(value));
        void* p = 0;
        unsigned long owner = 0;
        unsigned long size = 0;
        // The process id guards against a restarted game that inherited its parent's variable, the size against an image of another build.
        if (n > 0 && n < sizeof(value) && std::sscanf(value, "%lu %lu %p", &owner, &size, &p) == 3
            && owner == GetCurrentProcessId() && size == sizeof(Shared) && p)
            return static_cast<Shared*>(p);
        static Shared own;               // static storage: all zero
        initialise(own);
        std::snprintf(value, sizeof(value), "%lu %lu %p", GetCurrentProcessId(), static_cast<unsigned long>(sizeof(Shared)), static_cast<void*>(&own));
        SetEnvironmentVariableA("BF2_LATESTART_TABLE", value);
        return &own;
    }();
    return *found;
#else
    static Shared own;
    static const bool ready = (initialise(own), true);
    (void)ready;
    return own;
#endif
}

inline bool enabled() { return shared().on.load(std::memory_order_relaxed) != 0; }

/// Game thread, when a frame starts (its clock is read). `period`: of the frame rate limit, 0 without one.
inline void frameStarts(Time at, Time period)
{
    Shared& s = shared();
    unsigned number = s.started.load(std::memory_order_relaxed) + 1;
    if (!number)
        number = 1;
    s.startedAt[number % Starts].store(at, std::memory_order_relaxed);
    s.period.store(period, std::memory_order_relaxed);
    s.started.store(number, std::memory_order_release);
}

/// The number of the frame that the calling thread draws. The draw thread runs a frame behind the game thread, so the number travels with
/// the draw (as the camera does). 0: the frame that was started last.
inline unsigned& drawNumber() { static thread_local unsigned number = 0; return number; }

inline unsigned currentNumber()
{
    const unsigned number = drawNumber();
    return number ? number : shared().started.load(std::memory_order_acquire);
}

/// When the next frame should start, 0 = at once. Game thread.
inline Time nextStart(Time at)
{
    const Shared& s = shared();
    const unsigned started = s.started.load(std::memory_order_relaxed);
    if (!started)
        return 0;
    Time start = 0;
    // The engine waits for the frame rate limit after it has read the messages. The same wait here brings newer messages. The last part is left
    // to the engine, so that the limit stays exact.
    if (const Time period = s.period.load(std::memory_order_relaxed))
        start = s.startedAt[started % Starts].load(std::memory_order_relaxed) + period - Millisecond / 5;

    const unsigned results = s.results.load(std::memory_order_acquire);
    if (results)
    {
        const Result& r = s.result[(results - 1) % Results];
        const Time gap = r.gap.load(std::memory_order_relaxed);
        const Time finishedAt = r.finishedAt.load(std::memory_order_relaxed);
        const unsigned underWay = started - r.frame.load(std::memory_order_relaxed);
        // gap 0: the renderer sees no reason to wait. An old result: loading, or nothing is drawn.
        if (gap && underWay <= FarBehind && at - finishedAt < gap * 4)
        {
            Time start2 = finishedAt + gap * static_cast<Time>(underWay) - r.lead.load(std::memory_order_relaxed);
            if (start2 > at + gap)
                start2 = at + gap;       // a wrong guess costs one frame at most
            if (start2 > start)
                start = start2;
        }
    }
    return start > at ? start : 0;
}

/// Finds the lead. One thread, one call for each finished frame, in order.
///
/// The slack of a frame is the time between the card getting all of it and the card finishing the frame before. A slack below zero means that the
/// card stood still, so the lead grows at once by what was missing. A slack above the margin is delay for nothing, so the lead shrinks step by step.
/// The margin follows how much the slack changes from frame to frame.
class Pilot
{
public:
    void finished(unsigned frame, Time startedAt, Time sentAt, Time finishedAt)
    {
        const unsigned frames = frame - m_frame;
        const Time before = m_finishedAt;
        const bool follows = before && frames >= 1 && frames <= FarBehind && finishedAt >= before && finishedAt - before < LongStop && startedAt && startedAt <= sentAt;
        m_frame = frame;
        m_finishedAt = finishedAt;
        if (!follows)
        {
            m_gaps = 0;
            silent();
            return;
        }
        m_gap[m_gaps++ % Gaps] = (finishedAt - before) / static_cast<Time>(frames);
        if (m_gaps < 3)
            return;
        const Time gap = middleGap();
        if (gap < Shortest)
        {
            silent();
            return;
        }
        const Time slack = before - sentAt;
        const Time wanted = Millisecond + 2 * m_change;
        m_change += ((slack > wanted ? slack - wanted : wanted - slack) - m_change) / 32;
        if (m_change > gap / 4)
            m_change = gap / 4;          // the first frames have a long queue: that is no change from frame to frame
        const Time lead = before - startedAt;                    // what this frame really had
        const Time error = slack - (Millisecond + 2 * m_change);
        if (!m_lead)
            m_lead = lead;
        if (error < 0)
        {
            if (lead - error > m_lead)
                m_lead = lead - error;
        }
        else
        {
            if (lead < m_lead)
                m_lead = lead;
            m_lead -= (error < gap ? error : gap) / 10;
        }
        publish(gap);
    }

    /// Nothing waits until frames are measured again.
    void silent()
    {
        m_lead = 0;
        if (m_told)
            publish(0);
        m_told = false;
    }

private:
    enum { Gaps = 15 };
    static const Time LongStop = 250 * Millisecond;

    Time middleGap() const
    {
        Time sorted[Gaps];
        const unsigned count = m_gaps < Gaps ? m_gaps : static_cast<unsigned>(Gaps);
        for (unsigned i = 0; i < count; ++i)
        {
            unsigned at = i;
            for (; at && sorted[at - 1] > m_gap[i]; --at)
                sorted[at] = sorted[at - 1];
            sorted[at] = m_gap[i];
        }
        return sorted[count / 2];
    }

    void publish(Time gap)
    {
        Shared& s = shared();
        const unsigned count = s.results.load(std::memory_order_relaxed);
        Result& r = s.result[count % Results];
        r.frame.store(m_frame, std::memory_order_relaxed);
        r.finishedAt.store(m_finishedAt, std::memory_order_relaxed);
        r.gap.store(gap, std::memory_order_relaxed);
        r.lead.store(m_lead, std::memory_order_relaxed);
        s.results.store(count + 1 ? count + 1 : 1, std::memory_order_release);
        m_told = true;
    }

    unsigned m_frame = 0;
    Time m_finishedAt = 0;
    Time m_gap[Gaps] = {};
    unsigned m_gaps = 0;
    Time m_change = Millisecond / 2;
    Time m_lead = 0;
    bool m_told = false;
};

} // namespace latestart
} // namespace hfe
} // namespace dice

#endif // CORE_MT_LATESTART_H
