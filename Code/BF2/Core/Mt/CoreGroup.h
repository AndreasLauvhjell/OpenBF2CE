// [CHOSEN, not recovered] openbf2.mt.domain 1: the threads of the process stay on one group of cores that share an L3 cache (a CCD
// on AMD processors with two of them). Threads that hand data to each other are faster there. The client takes the group with the
// largest cache, the server another one, so a server on the same computer is not in the way.
//
// It is a wish to Windows (CPU Sets, Windows 10 and later), not a hard affinity. Nothing is done when somebody already chose the
// processors (a start bat with /affinity), when there is one group only, or when a group has fewer than four cores.
// Other platforms: nothing is done.
// [RETIRE-WHEN: multithread-measured]
#ifndef CORE_MT_COREGROUP_H
#define CORE_MT_COREGROUP_H

#include "MtSwitches.h"
#include "MtThread.h"

#include <cstdio>
#include <vector>

namespace dice {
namespace hfe {
namespace mt {

#if defined(_WIN32)
struct CoreGroup
{
    DWORD_PTR logical;          // processors of the group
    DWORD     cacheBytes;
    int       cores;            // physical
};

template <class Visit> inline void visitProcessorInformation(LOGICAL_PROCESSOR_RELATIONSHIP relation, Visit visit)
{
    DWORD bytes = 0;
    GetLogicalProcessorInformationEx(relation, 0, &bytes);
    if (!bytes)
        return;
    std::vector<char> buffer(bytes);
    if (!GetLogicalProcessorInformationEx(relation, reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(&buffer[0]), &bytes))
        return;
    for (DWORD offset = 0; offset < bytes;)
    {
        const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX& info =
            *reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(&buffer[offset]);
        visit(info);
        offset += info.Size;
    }
}

/// The L3 groups of processor group 0, in the order Windows names them.
inline std::vector<CoreGroup> coreGroups()
{
    std::vector<CoreGroup> groups;
    visitProcessorInformation(RelationCache, [&groups](const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX& info)
    {
        if (info.Cache.Level != 3 || info.Cache.GroupMask.Group != 0)
            return;
        const CoreGroup group = { static_cast<DWORD_PTR>(info.Cache.GroupMask.Mask), info.Cache.CacheSize, 0 };
        groups.push_back(group);
    });
    visitProcessorInformation(RelationProcessorCore, [&groups](const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX& info)
    {
        if (info.Processor.GroupCount == 0 || info.Processor.GroupMask[0].Group != 0)
            return;
        for (std::size_t i = 0; i < groups.size(); ++i)
            if (info.Processor.GroupMask[0].Mask & groups[i].logical)
                ++groups[i].cores;
    });
    return groups;
}

/// The ids Windows uses for the processors in `logical`. Empty where CPU Sets do not exist.
inline std::vector<ULONG> cpuSetIds(DWORD_PTR logical)
{
    typedef BOOL (WINAPI* Query)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
    std::vector<ULONG> ids;
    const Query query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemCpuSetInformation"));
    ULONG bytes = 0;
    if (!query)
        return ids;
    query(0, 0, &bytes, GetCurrentProcess(), 0);
    if (!bytes)
        return ids;
    std::vector<char> buffer(bytes);
    if (!query(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(&buffer[0]), bytes, &bytes, GetCurrentProcess(), 0))
        return ids;
    for (ULONG offset = 0; offset < bytes;)
    {
        const SYSTEM_CPU_SET_INFORMATION& info = *reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(&buffer[offset]);
        if (info.Type == CpuSetInformation && info.CpuSet.Group == 0 && info.CpuSet.LogicalProcessorIndex < sizeof(logical) * 8
            && (logical & (static_cast<DWORD_PTR>(1) << info.CpuSet.LogicalProcessorIndex)))
            ids.push_back(info.CpuSet.Id);
        offset += info.Size;
    }
    return ids;
}
#endif

/// Main thread, once per frame: follows openbf2.mt.domain. One comparison when nothing changed.
inline void applyCoreGroup(bool server)
{
    static int applied = 0;
    const int wanted = value(Domain) == 1 ? 1 : 0;
    if (wanted == applied)
        return;
    applied = wanted;
#if defined(_WIN32)
    typedef BOOL (WINAPI* Set)(HANDLE, const ULONG*, ULONG);
    const Set set = reinterpret_cast<Set>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetProcessDefaultCpuSets"));
    const char* why = 0;
    DWORD_PTR processMask = 0, systemMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);
    const std::vector<CoreGroup> groups = coreGroups();
    if (!set)
        why = "this Windows has no CPU Sets";
    else if (!wanted)
    {
        set(GetCurrentProcess(), 0, 0);
        why = "off, every core";
    }
    else if (processMask != systemMask)
        why = "the processors were already chosen at the start";
    else if (groups.size() < 2)
        why = "one group of cores";
    if (!why)
    {
        std::size_t best = 0;                           // the client: largest cache, the first one of equals
        for (std::size_t i = 1; i < groups.size(); ++i)
            if (groups[i].cacheBytes > groups[best].cacheBytes)
                best = i;
        if (server)
            best = best == groups.size() - 1 ? 0 : groups.size() - 1;
        const std::vector<ULONG> ids = cpuSetIds(groups[best].logical);
        if (groups[best].cores < 4)
            why = "the groups are small";
        else if (ids.empty() || !set(GetCurrentProcess(), &ids[0], static_cast<ULONG>(ids.size())))
            why = "Windows refused";
        else
            std::fprintf(stderr, "[mt] core group %u of %u: %d cores, %lu MB shared cache, processors %llx\n", static_cast<unsigned>(best) + 1u,
                         static_cast<unsigned>(groups.size()), groups[best].cores, static_cast<unsigned long>(groups[best].cacheBytes >> 20),
                         static_cast<unsigned long long>(groups[best].logical));
    }
    if (why)
        std::fprintf(stderr, "[mt] core group: %s\n", why);
#else
    (void)server;
#endif
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_COREGROUP_H
