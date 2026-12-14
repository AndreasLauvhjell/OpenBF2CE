// [TEMP] [CHOSEN, not recovered] Detailed cost logs of the 004 performance builds.
//
// Off unless an environment variable names the log file: BF2_DRAW_LOG (RendDX9: draws per shader and one
// captured frame with every draw call), BF2_DETAIL_LOG (executables: update, physics and collision cost per
// object template) and BF2_BOT_LOG (AI library: what every bot does). Each image writes its own file. The callers are one
// thread per image (the main loop), so nothing here locks.
// [RETIRE-WHEN: server-tick-health-measured]

#ifndef CORE_DETAILLOG_H
#define CORE_DETAILLOG_H

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

// The one user32 call, declared as <windows.h> declares it (no <windows.h> here: its macros).
#if defined(_WIN32)
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int);
#endif

namespace dice {
namespace hfe {
namespace detaillog {

typedef std::chrono::steady_clock Clock;

inline double seconds()
{
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

inline double wallSeconds()     // seconds since midnight UTC, to match logs of different processes
{
    const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return (ms % 86400000) / 1000.0;
}

inline std::FILE* openFromEnv(const char* variable)
{
    const char* const path = std::getenv(variable);
    return path && *path ? std::fopen(path, "a") : 0;
}

inline std::FILE* file()
{
#if defined(BF2_IMAGE_RENDDX9)
    static std::FILE* const f = openFromEnv("BF2_DRAW_LOG");      // RendDX9.dll: the draws
#else
    static std::FILE* const f = openFromEnv("BF2_DETAIL_LOG");    // the executables: objects
#endif
    return f;
}

inline std::FILE* botFile()
{
    static std::FILE* const f = openFromEnv("BF2_BOT_LOG");
    return f;
}

struct Cost
{
    Cost() : calls(0), units(0), ms(0.0), maxMs(0.0), frameMs(0.0), frameCalls(0) {}
    std::string        name;
    unsigned long long calls, units;        // units: triangles for draws
    double             ms, maxMs;
    double             frameMs;             // this frame only, for the hitch dump
    unsigned           frameCalls;
};

enum Kind { KindShader = 0, KindUpdate, KindPhysics, KindCollision, KindSetup, KindCount };

struct State
{
    State() : frames(0), windowStart(seconds()), lastCapture(seconds()), lastFrame(0.0), capturing(false),
              lastDrawValid(false) {}
    std::map<const void*, Cost> costs[KindCount];
    unsigned                    frames;
    double                      windowStart, lastCapture, lastFrame;
    bool                        capturing;
    std::vector<Cost*>          touched;        // buckets used in this frame
    std::map<const void*, Cost> sinceMark;      // draws since the last stage or pass mark
    std::map<std::pair<const void*, const void*>, Cost> passCosts;   // (shader, stage)
    Clock::time_point           lastDrawEnd;
    bool                        lastDrawValid;
};

inline State& state()
{
    static State s;
    return s;
}

inline void add(Kind kind, const void* key, const std::string& name, unsigned long long units, double ms)
{
    Cost& c = state().costs[kind][key];
    if (c.calls == 0)
        c.name = name;
    ++c.calls;
    c.units += units;
    c.ms += ms;
    if (ms > c.maxMs)
        c.maxMs = ms;
    if (c.frameCalls++ == 0)
        state().touched.push_back(&c);
    c.frameMs += ms;
}

/// Times its scope and adds it to one named bucket.
class Scope
{
public:
    Scope(Kind kind, const void* key, const std::string& name)
        : m_on(file() != 0), m_kind(kind), m_key(key), m_name(m_on ? &name : 0)
    {
        if (m_on)
            m_start = Clock::now();
    }
    ~Scope()
    {
        if (m_on)
            add(m_kind, m_key, *m_name, 0, std::chrono::duration<double, std::milli>(Clock::now() - m_start).count());
    }

private:
    bool               m_on;
    Kind               m_kind;
    const void*        m_key;
    const std::string* m_name;
    Clock::time_point  m_start;
};

/// One draw call: `key` identifies the shader or the draw path.
inline void draw(const void* key, const std::string& name, unsigned prims, unsigned verts, Clock::time_point start)
{
    State& s = state();
    const Clock::time_point end = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(end - start).count();
    add(KindShader, key, name, prims, ms);
    Cost& pass = s.sinceMark[key];
    if (pass.calls == 0)
        pass.name = name;
    ++pass.calls;
    pass.units += prims;
    pass.ms += ms;
    // The time between the previous draw and this one: traversal, state and parameter setup.
    double before = 0.0;
    if (s.lastDrawValid)
    {
        before = std::chrono::duration<double, std::milli>(start - s.lastDrawEnd).count();
        add(KindSetup, key, name, 0, before);
    }
    s.lastDrawEnd = end;
    s.lastDrawValid = true;
    if (s.capturing)
        std::fprintf(file(), "[TEMP draw] %s prims %u verts %u us %.1f before %.1f\n", name.c_str(), prims, verts,
                     ms * 1000.0, before * 1000.0);
}

/// In a captured frame: the draws above this line belong to this stage or pass.
inline void mark(const char* stage)
{
    if (!file())
        return;
    State& s = state();
    for (std::map<const void*, Cost>::iterator it = s.sinceMark.begin(); it != s.sinceMark.end(); ++it)
    {
        if (!it->second.calls)
            continue;
        Cost& c = s.passCosts[std::make_pair(it->first, static_cast<const void*>(stage))];
        if (c.calls == 0)
            c.name = std::string(stage) + ": " + it->second.name;
        c.calls += it->second.calls;
        c.units += it->second.units;
        c.ms += it->second.ms;
        it->second.calls = it->second.units = 0;
        it->second.ms = 0.0;
    }
    s.lastDrawValid = false;
    if (s.capturing)
        std::fprintf(file(), "[TEMP stage] %s\n", stage);
}

/// The local player, once a second, and a marker when Scroll Lock or Pause is pressed.
inline bool playerDue()
{
    static double last = 0.0;
    if (!file() || seconds() - last < 1.0)
        return false;
    last = seconds();
    return true;
}

inline void marker()
{
#if defined(_WIN32)
    static int count = 0;
    static bool down = false;
    if (!file())
        return;
    const bool pressed = (GetAsyncKeyState(0x91) & 0x8000) != 0 || (GetAsyncKeyState(0x13) & 0x8000) != 0;
    if (pressed && !down)
    {
        std::fprintf(file(), "[TEMP marker] at %.3f number %d\n", wallSeconds(), ++count);
        std::fflush(file());
    }
    down = pressed;
#endif
}

/// The frame that just ended took more than 30 ms: write what was measured inside it.
inline void hitch(double frameMs)
{
    static const char* const kinds[KindCount] = { "draw", "update", "physics", "collision", "setup" };
    State& s = state();
    std::fprintf(file(), "[TEMP hitchframe] at %.3f frameMs %.1f buckets %u\n", wallSeconds(), frameMs,
                 static_cast<unsigned>(s.touched.size()));
    for (int k = 0; k < KindCount; ++k)
        for (std::map<const void*, Cost>::const_iterator it = s.costs[k].begin(); it != s.costs[k].end(); ++it)
            if (it->second.frameCalls && it->second.frameMs >= 0.3)
                std::fprintf(file(), "[TEMP hitchcost] %s calls %u ms %.3f name %s\n", kinds[k], it->second.frameCalls,
                             it->second.frameMs, it->second.name.c_str());
}

/// Once per main loop frame (client) or tick (server): writes the window every 10 s and asks for one
/// captured frame every 30 s.
inline void frameEnd()
{
    std::FILE* const f = file();
    if (!f)
        return;
    State& s = state();
    const double now = seconds();
    if (s.capturing)
    {
        std::fprintf(f, "[TEMP capture] end\n");
        s.capturing = false;
    }
    ++s.frames;
    if (s.lastFrame > 0.0 && (now - s.lastFrame) * 1000.0 > 30.0)
        hitch((now - s.lastFrame) * 1000.0);
    s.lastFrame = now;
    for (std::size_t i = 0; i < s.touched.size(); ++i)
    {
        s.touched[i]->frameCalls = 0;
        s.touched[i]->frameMs = 0.0;
    }
    s.touched.clear();
    s.lastDrawValid = false;
    if (now - s.windowStart >= 10.0)
    {
        static const char* const kinds[KindCount] = { "draw", "update", "physics", "collision", "setup" };
        std::fprintf(f, "[TEMP window] at %.3f seconds %.1f frames %u\n", wallSeconds(), now - s.windowStart,
                     s.frames);
        for (int k = 0; k < KindCount; ++k)
        {
            for (std::map<const void*, Cost>::const_iterator it = s.costs[k].begin(); it != s.costs[k].end(); ++it)
                std::fprintf(f, "[TEMP cost] %s calls %llu units %llu ms %.3f max %.3f name %s\n", kinds[k],
                             it->second.calls, it->second.units, it->second.ms, it->second.maxMs,
                             it->second.name.c_str());
            s.costs[k].clear();
        }
        for (std::map<std::pair<const void*, const void*>, Cost>::const_iterator it = s.passCosts.begin();
             it != s.passCosts.end(); ++it)
            std::fprintf(f, "[TEMP cost] pass calls %llu units %llu ms %.3f max 0 name %s\n", it->second.calls,
                         it->second.units, it->second.ms, it->second.name.c_str());
        s.passCosts.clear();
        std::fflush(f);
        s.frames = 0;
        s.windowStart = now;
    }
    if (now - s.lastCapture >= 30.0)
    {
        s.lastCapture = now;
        s.capturing = true;
        std::fprintf(f, "[TEMP capture] begin at %.3f\n", wallSeconds());
    }
}

} // namespace detaillog
} // namespace hfe
} // namespace dice

#endif // CORE_DETAILLOG_H
