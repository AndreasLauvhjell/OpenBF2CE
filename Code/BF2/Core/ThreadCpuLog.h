// [TEMP] [CHOSEN, not recovered] 004L: CPU time per thread and machine noise, for the comparison of single-thread
// and multithread builds. OpenBF2 diagnostic; retail has nothing like this.
//
// BF2_THREAD_LOG names the log file. Without it nothing happens (poke() is one flag test). One small sampler
// thread wakes every 2 seconds and writes one "[threads]" line and one "[sys]" line:
//   [threads] at <wall s> dt <s> | <tid> <name> cpu <ms> cyc <Mcycles> | ...  (this interval, per thread)
//   [sys] at <wall s> dt <s> busy <cores> ours <cores> other <cores> | mhz min <> avg <> max <> | ours mhz avg <>
// busy = all processes, ours = this process, other = busy - ours, all in cores (1.0 = one logical processor).
// mhz = the clock of the logical processors from the power manager; "ours" = those in this process' affinity mask.
// Windows only. The sampler thread inherits the process affinity; it works about 1 ms per interval.
// [RETIRE-WHEN: multithread-baseline-measured]

#ifndef CORE_THREADCPULOG_H
#define CORE_THREADCPULOG_H

#if defined(_WIN32)
#include <windows.h>
#include <tlhelp32.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace dice {
namespace hfe {
namespace threadcpu {

// The layout of PROCESSOR_POWER_INFORMATION (winnt.h declares it only with powrprof.h), written here so the header
// needs no SDK header beyond windows.h.
struct ProcessorPower
{
    ULONG number, maxMhz, currentMhz, mhzLimit, maxIdleState, currentIdleState;
};

struct Prev
{
    unsigned long long cycles;
    unsigned long long cpu100ns;
};

typedef BOOL  (WINAPI *QueryThreadCycleTimeFn)(HANDLE, PULONG64);
typedef HRESULT (WINAPI *GetThreadDescriptionFn)(HANDLE, PWSTR*);
typedef LONG  (WINAPI *CallNtPowerInformationFn)(int, PVOID, ULONG, PVOID, ULONG);

inline double wall()
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned long long t = (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return static_cast<double>((t / 10000ULL) % 86400000ULL) / 1000.0;     // seconds since midnight UTC
}

inline unsigned long long toU64(const FILETIME& f)
{
    return (static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime;
}

inline DWORD WINAPI sampler(LPVOID parameter)
{
    std::FILE* const file = static_cast<std::FILE*>(parameter);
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

    std::map<DWORD, Prev> previous;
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

        // Per thread.
        std::fprintf(file, "[threads] at %.3f dt %.2f |", wall(), dt);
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
                unsigned long long cycles = 0;
                unsigned long long cpu = 0;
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
                Prev& before = previous[entry.th32ThreadID];
                const double cpuMs = static_cast<double>(cpu - before.cpu100ns) / 10000.0;
                const double mega = static_cast<double>(cycles - before.cycles) / 1.0e6;
                before.cpu100ns = cpu;
                before.cycles = cycles;
                if (cpuMs > 0.0 || mega > 0.0)
                    std::fprintf(file, " %lu %s cpu %.1f cyc %.1f |", static_cast<unsigned long>(entry.th32ThreadID),
                                 name[0] ? name : "-", cpuMs, mega);
            }
            CloseHandle(snapshot);
        }
        std::fprintf(file, "\n");

        // Whole machine.
        GetSystemTimes(&idle, &kernelTime, &userTime);
        const unsigned long long busyNow = (toU64(kernelTime) + toU64(userTime)) - toU64(idle);
        unsigned long long processNow = lastProcess;
        {
            FILETIME created, exited, k, u;
            if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &k, &u))
                processNow = toU64(k) + toU64(u);
        }
        const double perSecond = 1.0e7 * dt;                      // 100 ns units per interval and core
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
        std::fprintf(file, "[sys] at %.3f dt %.2f busy %.2f ours %.2f other %.2f | mhz min %.0f avg %.0f max %.0f |"
                           " ours mhz avg %.0f\n",
                     wall(), dt, busyCores, oursCores, busyCores - oursCores, minMhz,
                     processors ? sumMhz / processors : 0.0, maxMhz, oursCount ? oursSum / oursCount : 0.0);
        std::fflush(file);
    }
}

// Called once per frame from the main loop. The first call with BF2_THREAD_LOG set starts the sampler.
inline void poke()
{
    static bool tried = false;
    if (tried)
        return;
    tried = true;
    char path[512];
    const DWORD n = GetEnvironmentVariableA("BF2_THREAD_LOG", path, sizeof(path));
    if (n == 0 || n >= sizeof(path))
        return;
    std::FILE* const file = std::fopen(path, "w");
    if (!file)
        return;
    std::fprintf(file, "# BF2 thread CPU time. main thread id %lu. [threads]: per thread, this interval: cpu ms and"
                       " Mcycles. [sys]: cores busy (all, ours, other) and clock in MHz.\n",
                 static_cast<unsigned long>(GetCurrentThreadId()));
    std::fflush(file);
    CreateThread(0, 0, sampler, file, 0, 0);
}

} } }

#else   // not Windows

namespace dice { namespace hfe { namespace threadcpu {
inline void poke() {}
} } }

#endif

#endif
