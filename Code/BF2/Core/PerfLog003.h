// [TEMP] [CHOSEN, not recovered] General performance log for the 003 test build (client only). OpenBF2 diagnostic;
// retail has nothing like this. Less detailed than the 004 logging builds, but every row carries a clock and the
// map name, so it can be lined up with the other 003 logs.
//
// What it writes (one text file, one line per event, all lines start with a tag and "t=<s> wall=<hh:mm:ss>"):
//   [row]     every ~2 s: fps, frame ms (avg, worst), sim, render and its parts, present, GPU fence, draws,
//             ghosted vehicle players and fire messages per frame, lens (PiP) active, shadow map size and distance
//   [minute]  every 60 s from the frame times seen in this process: p50, p99, p99.9, 1% low and 0.1% low (as fps),
//             spikes over 33 / 50 / 100 ms, worst frame
//   [context] at start, on a map change and every 60 s: map, d3d9.dll path, d3dx9_NN modules, d3d11/dxgi loaded
//   [threads] / [sys]  every 2 s from a small sampler thread: CPU ms and Mcycles per thread, cores busy (all, ours,
//             other) and clock
// The [row] numbers come from Core/FrameTiming.h (its last finished 2 s snapshot); this log asks for that
// measurement while it is on and releases it when it is off.
//
// Switch: openbf2.debug.perfLog 0|1 (default 1; BF2_PERF003=0 starts with it off).
// File: BF2_PERF003_LOG, else the name of BF2_FRAME_TIMING_LOG with "frame-timing" replaced by "perf003" (so it
// lands in the 003 run folder next to the other logs), else perf-003.log in the working directory.
// No per-object timers; the cost is one clock read per frame and one line per interval.
// [RETIRE-WHEN: 003-perf-baseline-collected] remove together with the 003 log collector entry.

#ifndef CORE_PERFLOG003_H
#define CORE_PERFLOG003_H

#include "PerfLog003Switch.h"

#if !DEDICATED && defined(_WIN32)

#include "ConsoleObjects.h"     // mainConsoleObjects, ConsoleObject (before <windows.h>: its min/max macros)
#include <windows.h>
#include <tlhelp32.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "FrameTiming.h"

namespace dice {
namespace hfe {
namespace perflog003 {

// The FrameTiming user bit of this log (the other bits are taken by the stats overlays and logs).
const frametiming::User kUser = static_cast<frametiming::User>(64);

struct ProcessorPower
{
    ULONG number, maxMhz, currentMhz, mhzLimit, maxIdleState, currentIdleState;
};

struct ThreadPrev
{
    unsigned long long cycles;
    unsigned long long cpu100ns;
};

typedef BOOL    (WINAPI *QueryThreadCycleTimeFn)(HANDLE, PULONG64);
typedef HRESULT (WINAPI *GetThreadDescriptionFn)(HANDLE, PWSTR*);
typedef LONG    (WINAPI *CallNtPowerInformationFn)(int, PVOID, ULONG, PVOID, ULONG);

struct State
{
    State()
        : file(0), tried(false), applied(false), started(false), mapLock(), map(), lastFps(0), lastFrameMs(0),
          lastMaxMs(0), lastRenderMs(0), lastQpc(0), minuteStart(0), spikes33(0), spikes50(0), spikes100(0),
          dropped(0), contextDue(true), processStartSeconds(0), samplerStarted(false)
    {
        QueryPerformanceFrequency(&freq);
        InitializeCriticalSection(&mapLock);
        std::strcpy(map, "-");
        times.reserve(1 << 16);
    }

    std::FILE*       file;
    bool             tried;
    bool             applied;           // the switch state the FrameTiming user bit was last set to
    bool             started;
    CRITICAL_SECTION mapLock;
    char             map[64];
    LARGE_INTEGER    freq;
    double           lastFps, lastFrameMs, lastMaxMs, lastRenderMs;
    long long        lastQpc;
    long long        minuteStart;
    std::vector<float> times;           // frame times of the current minute, ms
    unsigned         spikes33, spikes50, spikes100;
    unsigned         dropped;           // frames not stored because the minute buffer was full
    bool             contextDue;
    double           processStartSeconds;   // wall clock (seconds since 1601) at process creation
    bool             samplerStarted;
};

inline State& state()
{
    static State s;
    return s;
}

inline unsigned long long toU64(const FILETIME& f)
{
    return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}

// Seconds since the process started, from the process creation time.
inline double uptime()
{
    State& s = state();
    FILETIME created, exited, k, u, now;
    if (s.processStartSeconds == 0.0 && GetProcessTimes(GetCurrentProcess(), &created, &exited, &k, &u))
        s.processStartSeconds = static_cast<double>(toU64(created)) / 1.0e7;
    GetSystemTimeAsFileTime(&now);
    return static_cast<double>(toU64(now)) / 1.0e7 - s.processStartSeconds;
}

// "t=123.456 wall=21:04:09 map=name" into out.
inline void stamp(char* out, size_t size)
{
    State& s = state();
    SYSTEMTIME local;
    GetLocalTime(&local);
    char mapCopy[64];
    EnterCriticalSection(&s.mapLock);
    std::strcpy(mapCopy, s.map);
    LeaveCriticalSection(&s.mapLock);
    _snprintf(out, size, "t=%.3f wall=%02d:%02d:%02d map=%s", uptime(), local.wHour, local.wMinute, local.wSecond,
              mapCopy);
    out[size - 1] = 0;
}

inline void write(const char* line)
{
    State& s = state();
    if (s.file && get())
    {
        std::fputs(line, s.file);
        std::fflush(s.file);
    }
}

// The current text value of a console property of the openbf2 object ("" when it does not exist).
inline std::string consoleValue(const char* name)
{
    if (!mainConsoleObjects)
        return std::string();
    ConsoleObject* const binding = mainConsoleObjects->getConsoleObject("openbf2", name);
    if (!binding)
        return std::string();
    std::string unused;
    return binding->execute(&unused, 0);
}

inline DWORD WINAPI sampler(LPVOID)
{
    State& s = state();
    const HMODULE kernel = GetModuleHandleA("kernel32.dll");
    const QueryThreadCycleTimeFn queryCycles = kernel
        ? reinterpret_cast<QueryThreadCycleTimeFn>(GetProcAddress(kernel, "QueryThreadCycleTime")) : 0;
    const GetThreadDescriptionFn describe = kernel
        ? reinterpret_cast<GetThreadDescriptionFn>(GetProcAddress(kernel, "GetThreadDescription")) : 0;
    const HMODULE power = LoadLibraryA("powrprof.dll");
    const CallNtPowerInformationFn powerInfo = power
        ? reinterpret_cast<CallNtPowerInformationFn>(GetProcAddress(power, "CallNtPowerInformation")) : 0;

    SYSTEM_INFO info;
    GetSystemInfo(&info);
    const unsigned processors = info.dwNumberOfProcessors;
    DWORD_PTR processMask = 0, systemMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);

    std::map<DWORD, ThreadPrev> previous;
    FILETIME idle, kernelTime, userTime;
    GetSystemTimes(&idle, &kernelTime, &userTime);
    unsigned long long lastBusy = (toU64(kernelTime) + toU64(userTime)) - toU64(idle);
    unsigned long long lastProcess = 0;
    {
        FILETIME created, exited, k, u;
        if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &k, &u))
            lastProcess = toU64(k) + toU64(u);
    }
    DWORD lastTick = GetTickCount();

    for (;;)
    {
        Sleep(2000);
        const DWORD tickNow = GetTickCount();
        const double dt = static_cast<double>(tickNow - lastTick) / 1000.0;
        lastTick = tickNow;
        if (dt <= 0.0)
            continue;

        char head[160];
        stamp(head, sizeof(head));
        std::string line = std::string("[threads] ") + head;
        char piece[160];
        _snprintf(piece, sizeof(piece), " dt=%.2f |", dt);
        line += piece;
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot != INVALID_HANDLE_VALUE)
        {
            THREADENTRY32 entry;
            entry.dwSize = sizeof(entry);
            const DWORD pid = GetCurrentProcessId();
            for (BOOL ok = Thread32First(snapshot, &entry); ok; ok = Thread32Next(snapshot, &entry))
            {
                if (entry.th32OwnerProcessID != pid)
                    continue;
                const HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ThreadID);
                if (!thread)
                    continue;
                FILETIME created, exited, k, u;
                unsigned long long cycles = 0, cpu = 0;
                if (GetThreadTimes(thread, &created, &exited, &k, &u))
                    cpu = toU64(k) + toU64(u);
                if (queryCycles)
                {
                    ULONG64 value = 0;
                    if (queryCycles(thread, &value))
                        cycles = value;
                }
                char name[64] = "";
                if (describe)
                {
                    PWSTR wide = 0;
                    if (SUCCEEDED(describe(thread, &wide)) && wide)
                    {
                        WideCharToMultiByte(CP_ACP, 0, wide, -1, name, sizeof(name) - 1, 0, 0);
                        for (char* c = name; *c; ++c)
                            if (*c == ' ')
                                *c = '_';
                        LocalFree(wide);
                    }
                }
                CloseHandle(thread);
                ThreadPrev& before = previous[entry.th32ThreadID];
                const double cpuMs = static_cast<double>(cpu - before.cpu100ns) / 10000.0;
                const double mega = static_cast<double>(cycles - before.cycles) / 1.0e6;
                before.cpu100ns = cpu;
                before.cycles = cycles;
                if (cpuMs > 0.0 || mega > 0.0)
                {
                    _snprintf(piece, sizeof(piece), " %lu %s cpu %.1f cyc %.1f |",
                              static_cast<unsigned long>(entry.th32ThreadID), name[0] ? name : "-", cpuMs, mega);
                    piece[sizeof(piece) - 1] = 0;
                    line += piece;
                }
            }
            CloseHandle(snapshot);
        }
        line += "\n";

        GetSystemTimes(&idle, &kernelTime, &userTime);
        const unsigned long long busyNow = (toU64(kernelTime) + toU64(userTime)) - toU64(idle);
        unsigned long long processNow = lastProcess;
        {
            FILETIME created, exited, k, u;
            if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &k, &u))
                processNow = toU64(k) + toU64(u);
        }
        const double perSecond = 1.0e7 * dt;
        const double busyCores = static_cast<double>(busyNow - lastBusy) / perSecond;
        const double oursCores = static_cast<double>(processNow - lastProcess) / perSecond;
        lastBusy = busyNow;
        lastProcess = processNow;

        double minMhz = 0.0, maxMhz = 0.0, sumMhz = 0.0, oursSum = 0.0;
        unsigned oursCount = 0;
        if (powerInfo && processors && processors <= 256)
        {
            std::vector<ProcessorPower> states(processors);
            if (powerInfo(11 /* ProcessorInformation */, 0, 0, &states[0],
                          static_cast<ULONG>(processors * sizeof(ProcessorPower))) == 0)
            {
                minMhz = 1.0e9;
                for (unsigned i = 0; i < processors; ++i)
                {
                    const double mhz = static_cast<double>(states[i].currentMhz);
                    if (mhz < minMhz) minMhz = mhz;
                    if (mhz > maxMhz) maxMhz = mhz;
                    sumMhz += mhz;
                    if (i < sizeof(DWORD_PTR) * 8 && (processMask & (static_cast<DWORD_PTR>(1) << i)))
                    {
                        oursSum += mhz;
                        ++oursCount;
                    }
                }
            }
        }
        char sys[400];
        _snprintf(sys, sizeof(sys),
                  "[sys] %s dt=%.2f busy %.2f ours %.2f other %.2f | mhz min %.0f avg %.0f max %.0f | ours mhz avg %.0f\n",
                  head, dt, busyCores, oursCores, busyCores - oursCores, minMhz,
                  processors ? sumMhz / processors : 0.0, maxMhz, oursCount ? oursSum / oursCount : 0.0);
        sys[sizeof(sys) - 1] = 0;
        line += sys;
        write(line.c_str());   // one write per sample, so it cannot interleave with the main thread's lines
        (void)s;
    }
}

inline void open()
{
    State& s = state();
    if (s.tried)
        return;
    s.tried = true;
    char path[512];
    char frameLog[512];
    DWORD n = GetEnvironmentVariableA("BF2_PERF003_LOG", path, sizeof(path));
    if (n == 0 || n >= sizeof(path))
    {
        n = GetEnvironmentVariableA("BF2_FRAME_TIMING_LOG", frameLog, sizeof(frameLog));
        std::string derived;
        if (n > 0 && n < sizeof(frameLog))
        {
            derived = frameLog;
            const std::string::size_type at = derived.find("frame-timing");
            if (at != std::string::npos)
                derived.replace(at, 12, "perf003");
            else
                derived += ".perf003.log";
        }
        else
            derived = "perf-003.log";
        std::strncpy(path, derived.c_str(), sizeof(path) - 1);
        path[sizeof(path) - 1] = 0;
    }
    s.file = std::fopen(path, "w");
    std::fprintf(stderr, "[perf003] log %s: %s\n", s.file ? "open" : "FAILED to open", path);
    std::fflush(stderr);
    if (s.file)
    {
        std::fprintf(s.file,
            "# [TEMP] BF2 general performance log (003). Every line: tag, t=<s since process start>,"
            " wall=<local time>, map=<name>.\n"
            "# [row]: ms per frame unless noted. [minute]: percentiles of every frame of the last minute.\n"
            "# [context]: graphics modules. [threads]/[sys]: CPU per thread and machine load, every 2 s.\n");
        std::fflush(s.file);
    }
}

inline double percentile(std::vector<float>& v, double fraction)
{
    if (v.empty())
        return 0.0;
    size_t index = static_cast<size_t>(fraction * static_cast<double>(v.size()));
    if (index >= v.size())
        index = v.size() - 1;
    std::nth_element(v.begin(), v.begin() + index, v.end());
    return v[index];
}

// Mean of the slowest `fraction` of the frames, as a frame rate.
inline double lowFps(std::vector<float>& v, double fraction)
{
    if (v.empty())
        return 0.0;
    size_t count = static_cast<size_t>(fraction * static_cast<double>(v.size()));
    if (count < 1)
        count = 1;
    std::nth_element(v.begin(), v.end() - count, v.end());
    double sum = 0.0;
    for (size_t i = v.size() - count; i < v.size(); ++i)
        sum += v[i];
    const double mean = sum / static_cast<double>(count);
    return mean > 0.0 ? 1000.0 / mean : 0.0;
}

inline void writeContext()
{
    char head[160];
    stamp(head, sizeof(head));
    std::string line = std::string("[context] ") + head;
    char path[MAX_PATH] = "";
    const HMODULE d3d9 = GetModuleHandleA("d3d9.dll");
    if (d3d9)
        GetModuleFileNameA(d3d9, path, MAX_PATH);
    line += std::string(" | d3d9.dll ") + (path[0] ? path : "not loaded");
    line += " | d3dx9:";
    bool any = false;
    for (int version = 24; version <= 43; ++version)
    {
        char name[32];
        _snprintf(name, sizeof(name), "d3dx9_%d.dll", version);
        if (GetModuleHandleA(name))
        {
            line += std::string(" ") + name;
            any = true;
        }
    }
    if (!any)
        line += " none";
    line += std::string(" | d3d11 ") + (GetModuleHandleA("d3d11.dll") ? "loaded" : "no");
    line += std::string(" dxgi ") + (GetModuleHandleA("dxgi.dll") ? "loaded" : "no");
    line += std::string(" | shadow map ") + consoleValue("shadows.mapSize") + " distance " + consoleValue("shadows.distance");
    line += "\n";
    write(line.c_str());
}

// Sets the map name of every following line. Called when the client starts loading a level.
inline void setMap(const std::string& name)
{
    State& s = state();
    EnterCriticalSection(&s.mapLock);
    std::strncpy(s.map, name.empty() ? "-" : name.c_str(), sizeof(s.map) - 1);
    s.map[sizeof(s.map) - 1] = 0;
    LeaveCriticalSection(&s.mapLock);
    s.contextDue = true;
}

// Called once per frame from the main loop, after frametiming::endFrame().
inline void frame()
{
    State& s = state();
    const bool wanted = get();
    if (wanted != s.applied)
    {
        s.applied = wanted;
        frametiming::setUser(kUser, wanted);   // the [row] lines need FrameTiming's snapshot
        if (wanted)
            s.contextDue = true;
    }
    if (!wanted)
    {
        s.lastQpc = 0;      // do not count the time while the log was off as one long frame
        return;
    }
    if (!s.started)
    {
        s.started = true;
        open();
        if (s.file && !s.samplerStarted)
        {
            s.samplerStarted = true;
            CreateThread(0, 0, sampler, 0, 0, 0);
        }
    }
    if (!s.file)
        return;

    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    const long long nowTicks = counter.QuadPart;
    if (s.lastQpc != 0)
    {
        const double ms = static_cast<double>(nowTicks - s.lastQpc) * 1000.0 / static_cast<double>(s.freq.QuadPart);
        if (s.times.size() < s.times.capacity())
            s.times.push_back(static_cast<float>(ms));
        else
            ++s.dropped;
        if (ms > 33.3) ++s.spikes33;
        if (ms > 50.0) ++s.spikes50;
        if (ms > 100.0) ++s.spikes100;
    }
    s.lastQpc = nowTicks;
    if (s.minuteStart == 0)
        s.minuteStart = nowTicks;

    if (s.contextDue)
    {
        s.contextDue = false;
        writeContext();
    }

    // A new 2 s row when FrameTiming has finished another interval.
    const frametiming::Snapshot* const snap = frametiming::snapshot();
    if (snap && (snap->fps != s.lastFps || snap->frameMs != s.lastFrameMs || snap->maxFrameMs != s.lastMaxMs
                 || snap->renderMs != s.lastRenderMs))
    {
        s.lastFps = snap->fps;
        s.lastFrameMs = snap->frameMs;
        s.lastMaxMs = snap->maxFrameMs;
        s.lastRenderMs = snap->renderMs;
        char head[160];
        stamp(head, sizeof(head));
        const std::string lens = consoleValue("renderer.pipScopeZoomFov");
        const bool lensOn = !lens.empty() && std::atof(lens.c_str()) > 0.0;
        char line[900];
        _snprintf(line, sizeof(line),
            "[row] %s | fps %.1f frame %.3f max %.2f | sim %.3f render %.3f cull %.3f shadow %.3f objdrw %.3f"
            " opaque %.3f transp %.3f 1stpers %.3f ntags %.3f hudpnt %.3f present %.3f fence %.3f | draws %u"
            " | vplayr %.1f firemsg %.2f | lens %d | shadowmap %s shadowdist %s\n",
            head, snap->fps, snap->frameMs, snap->maxFrameMs,
            snap->sectionMs[frametiming::SecSimulation], snap->renderMs,
            snap->sectionMs[frametiming::SecRCull], snap->sectionMs[frametiming::SecRShadows],
            snap->sectionMs[frametiming::SecRObjects], snap->sectionMs[frametiming::SecROpaque],
            snap->sectionMs[frametiming::SecRTransparent], snap->sectionMs[frametiming::SecRFirstPerson],
            snap->sectionMs[frametiming::SecRNametags], snap->sectionMs[frametiming::SecRHudPaint],
            snap->presentMs, snap->fenceMs, snap->drawCalls,
            snap->perFrame[frametiming::CntVehiclePlayers], snap->perFrame[frametiming::CntFireMessages],
            lensOn ? 1 : 0, consoleValue("shadows.mapSize").c_str(), consoleValue("shadows.distance").c_str());
        line[sizeof(line) - 1] = 0;
        write(line);
    }

    // The minute summary.
    if (static_cast<double>(nowTicks - s.minuteStart) / static_cast<double>(s.freq.QuadPart) >= 60.0)
    {
        char head[160];
        stamp(head, sizeof(head));
        char line[600];
        const size_t frames = s.times.size();
        const double p50 = percentile(s.times, 0.50);
        const double p99 = percentile(s.times, 0.99);
        const double p999 = percentile(s.times, 0.999);
        const double low1 = lowFps(s.times, 0.01);
        const double low01 = lowFps(s.times, 0.001);
        double worst = 0.0;
        for (size_t i = 0; i < frames; ++i)
            if (s.times[i] > worst)
                worst = s.times[i];
        _snprintf(line, sizeof(line),
            "[minute] %s | frames %lu (not stored %u) | p50 %.2f p99 %.2f p99.9 %.2f ms | 1%%low %.1f 0.1%%low %.1f fps"
            " | spikes >33ms %u >50ms %u >100ms %u | worst %.1f ms\n",
            head, static_cast<unsigned long>(frames), s.dropped, p50, p99, p999, low1, low01, s.spikes33, s.spikes50,
            s.spikes100, worst);
        line[sizeof(line) - 1] = 0;
        write(line);
        s.times.clear();
        s.spikes33 = s.spikes50 = s.spikes100 = 0;
        s.dropped = 0;
        s.minuteStart = nowTicks;
        s.contextDue = true;
    }
}

} } }

#else   // dedicated server or not Windows

#include <string>

namespace dice { namespace hfe { namespace perflog003 {
inline void frame() {}
inline void setMap(const std::string&) {}
} } }

#endif

#endif
