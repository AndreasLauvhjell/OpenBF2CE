// [TEMP] [CHOSEN, not recovered] Job trace: which thread did which piece of work, and when. Every 5 s a capture of a few
// frames (client) or ticks (server) goes to jobtrace-client.log or jobtrace-server.log beside the thread log
// (BF2_THREAD_LOG). BF2_JOB_TRACE names another file, "0" turns the trace off. The infrastructure report
// (tools\\perf\\infra_report.py) draws its time lines from it. The spans come from traceSpan() in MtSwitches.h.
//
// File: "capture <n> <hh:mm:ss>", then "thread;name;start;end" in microseconds from the start of the capture.
// Main thread spans named "frame" are the frame or tick limits.
// [RETIRE-WHEN: multithread-measured]
#ifndef CORE_MT_JOBTRACE_H
#define CORE_MT_JOBTRACE_H

#include "MtSwitches.h"

#include <ctime>
#include <string>

namespace dice {
namespace hfe {
namespace mt {

inline std::FILE* openJobTrace(const char* side)
{
    const char* const own = std::getenv("BF2_JOB_TRACE");
    std::string path;
    if (own && *own)
    {
        if (own[0] == '0' && !own[1])
            return 0;
        path = own;
    }
    else
    {
        const char* const threads = std::getenv("BF2_THREAD_LOG");
        if (!threads || !*threads)
            return 0;
        path = threads;
        const std::string::size_type slash = path.find_last_of("\\/");
        path.erase(slash == std::string::npos ? 0 : slash + 1);
        path += std::string("jobtrace-") + side + ".log";
    }
    return std::fopen(path.c_str(), "a");
}

/// Game thread, once at the start of every frame (client) or tick (server).
inline void traceBoundary(const char* side, int framesPerCapture)
{
    static std::FILE* const file = openJobTrace(side);
    if (!file)
        return;
    static TraceBuffer* buffer = 0;
    static int frame = -1;              // frames since the capture started; -1 = none
    static unsigned written = 0;        // events of the last capture that are in the file
    static bool draining = false;
    static int captures = 0;
    static long long captureStart = 0, frameStart = 0;
    const long long now = nowNs();
    if (!buffer)
    {
        buffer = new TraceBuffer;       // never freed: other threads may still look at it
        buffer->on.store(0);
        buffer->count.store(0);
        traceNameThread("main");
        table().trace.store(buffer, std::memory_order_release);
        captureStart = now;
        return;
    }
    if (frame >= 0)
    {
        traceSpan("frame", frameStart, now);
        frameStart = now;
        if (++frame <= framesPerCapture)
            return;
        if (frame == framesPerCapture + 1)
        {
            buffer->on.store(0, std::memory_order_release);
            return;
        }
        if (frame < framesPerCapture + 20)      // a thread may still be writing its last event
            return;
        frame = -1;
        draining = true;
        written = 0;
        char clock[16];
        const std::time_t wall = std::time(0);
        std::strftime(clock, sizeof(clock), "%H:%M:%S", std::localtime(&wall));
        std::fprintf(file, "capture %d %s\n", ++captures, clock);
    }
    if (draining)
    {
        const unsigned all = buffer->count.load(std::memory_order_acquire);
        const unsigned count = all < static_cast<unsigned>(TraceBuffer::Capacity) ? all : static_cast<unsigned>(TraceBuffer::Capacity);
        const Table& t = table();
        for (int n = 0; n < 20 && written < count; ++n, ++written)      // a few per frame: no hitch
        {
            const TraceEvent& e = buffer->events[written];
            const char* thread = "?";
            const int named = t.traceThreadCount.load(std::memory_order_acquire);
            for (int i = 0; i < named && i < 32; ++i)
                if (t.traceThreads[i].id == e.thread)
                    thread = t.traceThreads[i].name;
            std::fprintf(file, "%s;%s;%.1f;%.1f\n", thread, e.name, static_cast<double>(e.start - captureStart) * 1.0e-3,
                         static_cast<double>(e.end - captureStart) * 1.0e-3);
        }
        if (written < count)
            return;
        std::fflush(file);
        draining = false;
    }
    if (now - captureStart < 5000000000LL)
        return;
    captureStart = frameStart = now;
    frame = 0;
    buffer->count.store(0, std::memory_order_relaxed);
    buffer->on.store(1, std::memory_order_release);
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_JOBTRACE_H
