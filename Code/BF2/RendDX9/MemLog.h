// [TEMP] [CHOSEN, not recovered] Process memory snapshots at level-load boundaries.
//
// OpenBF2 diagnostic; retail has nothing like it. Windows client only (RendDX9.dll on Windows):
// every function compiles to nothing elsewhere. Read-only: changes no game state.
//
// One line per snapshot, prefix [MEMLOG], written to RendDX9Rebuilt.log and, when BF2_LOG_MEMLOG
// names a file, to that file too (flushed, wall clock in microseconds). BF2_MEMLOG=0 turns it off;
// it is on by default in this test tree. openbf2.debug.log cannot reach this image (its switch lives in
// BF2.exe), so BF2_MEMLOG is the gate here.
//
// Fields: private bytes, working set, peak working set, pagefile usage (GetProcessMemoryInfo,
// bound at run time from kernel32 so no import library changes), total / free virtual address space
// of the process (GlobalMemoryStatusEx), the largest free virtual block and the free block count
// (a VirtualQuery walk, a few thousand calls, only at level boundaries), and the D3D9 available
// texture memory (IDirect3DDevice9::GetAvailableTextureMem) when a device is passed.
//
// [RETIRE-WHEN: oom-third-map-diagnosed] test tree only; remove after the third-level-load
// out-of-memory crash is understood (META/notes/performance/d3dx9-43-oom-third-map-2026-12-02.md).

#ifndef BF2_RENDDX9_MEMLOG_H
#define BF2_RENDDX9_MEMLOG_H

#if !DEDICATED && defined(_WIN32)

#include <windows.h>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../../RendDX9Abi/Frontier.h"   // ::renddx9abi::logf
#include "../../RendDX9Abi/D3dx9Sdk.h"   // IDirect3DDevice9
#include "../Core/TempLog.h"           // global test-log switch (BF2_LOG_ALL)

namespace dice {
namespace hfe {
namespace dx9rend {
namespace memlog {

// Same layout as PROCESS_MEMORY_COUNTERS (psapi.h); declared here so no psapi import is needed.
struct ProcessCounters
{
    DWORD  cb;
    DWORD  PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
};

// PROCESS_MEMORY_COUNTERS_EX adds PrivateUsage.
struct ProcessCountersEx
{
    ProcessCounters base;
    SIZE_T          PrivateUsage;
};

inline bool enabled()
{
    static int value = -1;
    if (value < 0)
    {
        const char* const env = std::getenv("BF2_MEMLOG");
        value = (!::dice::hfe::templog::logAllRequested() || (env && env[0] == '0')) ? 0 : 1;   // global switch BF2_LOG_ALL
    }
    return value != 0;
}

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_MEMLOG");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (out)
    {
        std::fprintf(out, "# [TEMP] [MEMLOG] process memory at level boundaries. us = wall clock in microseconds\n");
        std::fflush(out);
    }
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline unsigned long long mb(unsigned long long bytes) { return bytes / (1024ull * 1024ull); }

// Writes one snapshot. label names the boundary; level is the level directory or map name (may be
// null); device may be null.
inline void snapshot(const char* label, const char* level, IDirect3DDevice9* device)
{
    if (!enabled())
        return;

    typedef BOOL (WINAPI* GetProcessMemoryInfoFn)(HANDLE, ProcessCountersEx*, DWORD);
    static GetProcessMemoryInfoFn getInfo = 0;
    static bool resolved = false;
    if (!resolved)
    {
        resolved = true;
        const HMODULE kernel = ::GetModuleHandleA("kernel32.dll");
        if (kernel)
            getInfo = reinterpret_cast<GetProcessMemoryInfoFn>(::GetProcAddress(kernel, "K32GetProcessMemoryInfo"));
    }

    ProcessCountersEx counters;
    std::memset(&counters, 0, sizeof(counters));
    counters.base.cb = sizeof(counters);
    const bool haveCounters = getInfo && getInfo(::GetCurrentProcess(), &counters, sizeof(counters)) != 0;

    MEMORYSTATUSEX status;
    std::memset(&status, 0, sizeof(status));
    status.dwLength = sizeof(status);
    const bool haveStatus = ::GlobalMemoryStatusEx(&status) != 0;

    // Free virtual address space: walk the user range with VirtualQuery.
    SYSTEM_INFO system;
    ::GetSystemInfo(&system);
    unsigned long long largestFree = 0;
    unsigned long long totalFree = 0;
    unsigned int freeBlocks = 0;
    unsigned int regions = 0;
    {
        const char* address = static_cast<const char*>(system.lpMinimumApplicationAddress);
        const char* const end = static_cast<const char*>(system.lpMaximumApplicationAddress);
        MEMORY_BASIC_INFORMATION info;
        while (address < end && ::VirtualQuery(address, &info, sizeof(info)) == sizeof(info))
        {
            ++regions;
            if (info.State == MEM_FREE)
            {
                ++freeBlocks;
                totalFree += info.RegionSize;
                if (info.RegionSize > largestFree)
                    largestFree = info.RegionSize;
            }
            const char* const next = static_cast<const char*>(info.BaseAddress) + info.RegionSize;
            if (next <= address)
                break;
            address = next;
        }
    }

    long long textureMemMb = -1;
    if (device)
        textureMemMb = static_cast<long long>(device->GetAvailableTextureMem() / (1024u * 1024u));

    const long long us = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());

    char line[640];
    std::snprintf(line, sizeof(line),
        "[MEMLOG] %s level=%s privateMB=%llu workingSetMB=%llu peakWorkingSetMB=%llu pagefileMB=%llu "
        "vmTotalMB=%llu vmFreeApiMB=%llu vmFreeWalkMB=%llu largestFreeBlockMB=%llu freeBlocks=%u regions=%u "
        "d3dAvailTexMemMB=%lld%s",
        label ? label : "?", level && *level ? level : "-",
        mb(haveCounters ? counters.PrivateUsage : 0),
        mb(haveCounters ? counters.base.WorkingSetSize : 0),
        mb(haveCounters ? counters.base.PeakWorkingSetSize : 0),
        mb(haveCounters ? counters.base.PagefileUsage : 0),
        mb(haveStatus ? status.ullTotalVirtual : 0), mb(haveStatus ? status.ullAvailVirtual : 0),
        mb(totalFree), mb(largestFree), freeBlocks, regions, textureMemMb,
        haveCounters ? "" : " (no process counters)");

    ::renddx9abi::logf("%s", line);

    std::FILE* const out = file();
    if (out)
    {
        std::fprintf(out, "us=%lld %s\n", us, line);
        std::fflush(out);
    }
}

// Call once per rendered frame: a snapshot about every 30 s of play.
inline void periodic(IDirect3DDevice9* device)
{
    if (!enabled())
        return;
    static unsigned long long last = 0;
    const unsigned long long now = ::GetTickCount64();
    if (last == 0)
    {
        last = now;
        return;
    }
    if (now - last < 30000ull)
        return;
    last = now;
    snapshot("play30s", 0, device);
}

} // namespace memlog
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#else

#include "../../RendDX9Abi/D3dx9Sdk.h"

namespace dice { namespace hfe { namespace dx9rend { namespace memlog {
inline void snapshot(const char*, const char*, IDirect3DDevice9*) {}
inline void periodic(IDirect3DDevice9*) {}
} } } }

#endif

#endif // BF2_RENDDX9_MEMLOG_H
