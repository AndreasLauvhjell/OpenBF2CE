// [CHOSEN, not recovered] openbf2.mt.domain 1: the threads of the process stay on one group of cores that share an L3 cache (a CCD
// on AMD processors with two of them). Threads that hand data to each other are faster there. The client takes the group with the
// largest cache, the server another one, so a server on the same computer is not in the way.
//
// It is a wish to Windows (CPU Sets, Windows 10 and later), not a hard affinity. Nothing is done when somebody already chose the
// processors (a start bat with /affinity), when there is one group only, or when a group has fewer than four cores.
// Other platforms: nothing is done.
//
// Client only, values 2 to 4: the busiest threads also get a physical core of their own. With value 1 about ten busy threads share the
// cores of one group, so the game thread or the draw thread often has a second thread on the same core and runs a third slower.
//   2 = the game thread and the draw thread each have one core of the group; every other thread shares the rest of the group.
//   3 = as 2, and the threads that translate and send the frame of the DX11/DX12 layer work in the second group, each on its own core.
//   4 = as 3, and the threads that record drawing contexts (openbf2.mt.drawContexts) work in the second group too.
// With one group (or a small second one) 3 and 4 are the same as 2, when the group has at least six cores.
#ifndef CORE_MT_COREGROUP_H
#define CORE_MT_COREGROUP_H

#include "MtSwitches.h"
#include "MtThread.h"

#include <algorithm>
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

/// What a thread does, for openbf2.mt.domain 2 to 4. A thread without a role stays with the rest of the process.
enum ThreadRole
{
    RoleGame,           // the main loop
    RoleDraw,           // bf2-render
    RoleSubmit,         // DX11/DX12 layer: sends the lists to the graphics card
    RoleTranslate,      // DX11/DX12 layer: turns the recorded draws into commands
    RoleRecord,         // DX11/DX12 layer: records lists ahead (several threads)
    RoleContext,        // plays an engine list into a drawing context (several threads)
    RoleCount
};

#if defined(_WIN32)
/// The plan of openbf2.mt.domain 2 to 4: CPU Set ids per role and for all other threads. An empty list: no wish.
struct CorePlan
{
    std::vector<ULONG> role[RoleCount];
    std::vector<ULONG> others;
    DWORD_PTR          game, draw;      // for the log
    bool               valid;
};

/// The logical processors of each physical core in `group`, the fastest cores first (Windows ranks them; equal ones from the
/// highest number down, because interrupts of devices mostly go to the first core).
inline std::vector<DWORD_PTR> coresOfGroup(DWORD_PTR group)
{
    std::vector<DWORD_PTR> cores;
    visitProcessorInformation(RelationProcessorCore, [&cores, group](const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX& info)
    {
        if (info.Processor.GroupCount && info.Processor.GroupMask[0].Group == 0 && (info.Processor.GroupMask[0].Mask & group))
            cores.push_back(static_cast<DWORD_PTR>(info.Processor.GroupMask[0].Mask & group));
    });
    typedef BOOL (WINAPI* Query)(PSYSTEM_CPU_SET_INFORMATION, ULONG, PULONG, HANDLE, ULONG);
    const Query query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetSystemCpuSetInformation"));
    int rank[sizeof(DWORD_PTR) * 8] = {};
    ULONG bytes = 0;
    if (query)
        query(0, 0, &bytes, GetCurrentProcess(), 0);
    std::vector<char> buffer(bytes);
    if (bytes && query(reinterpret_cast<PSYSTEM_CPU_SET_INFORMATION>(&buffer[0]), bytes, &bytes, GetCurrentProcess(), 0))
        for (ULONG offset = 0; offset < bytes;)
        {
            const SYSTEM_CPU_SET_INFORMATION& info = *reinterpret_cast<const SYSTEM_CPU_SET_INFORMATION*>(&buffer[offset]);
            if (info.Type == CpuSetInformation && info.CpuSet.Group == 0 && info.CpuSet.LogicalProcessorIndex < sizeof(DWORD_PTR) * 8)
                rank[info.CpuSet.LogicalProcessorIndex] = info.CpuSet.EfficiencyClass * 256 + info.CpuSet.SchedulingClass;
            offset += info.Size;
        }
    const auto rankOf = [&rank](DWORD_PTR core)
    {
        for (int i = 0; i < static_cast<int>(sizeof(DWORD_PTR) * 8); ++i)
            if (core & (static_cast<DWORD_PTR>(1) << i))
                return rank[i];
        return 0;
    };
    std::sort(cores.begin(), cores.end(), [&rankOf](DWORD_PTR a, DWORD_PTR b)
    {
        const int x = rankOf(a), y = rankOf(b);
        return x != y ? x > y : a > b;
    });
    return cores;
}

/// `mode` 2 to 4. The same answer in BF2.exe and RendDX9.dll: it depends on the processor only.
inline CorePlan makeCorePlan(int mode)
{
    CorePlan plan;
    plan.valid = false;
    plan.game = plan.draw = 0;
    DWORD_PTR processMask = 0, systemMask = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &processMask, &systemMask);
    if (processMask != systemMask)
        return plan;                                    // the processors were already chosen at the start
    const std::vector<CoreGroup> groups = coreGroups();
    if (groups.empty())
        return plan;
    std::size_t home = 0;                               // as applyCoreGroup chooses it for the client
    for (std::size_t i = 1; i < groups.size(); ++i)
        if (groups[i].cacheBytes > groups[home].cacheBytes)
            home = i;
    std::vector<DWORD_PTR> cores = coresOfGroup(groups[home].logical);
    if (cores.size() < 6)
        return plan;                                    // two reserved cores would leave too few for the rest
    plan.draw = cores[0];
    plan.game = cores[1];
    DWORD_PTR rest = 0;
    for (std::size_t i = 2; i < cores.size(); ++i)
        rest |= cores[i];
    plan.role[RoleDraw] = cpuSetIds(plan.draw);
    plan.role[RoleGame] = cpuSetIds(plan.game);
    plan.others = cpuSetIds(rest);
    if (mode >= 3 && groups.size() > 1)
    {
        std::size_t second = home == 0 ? 1 : 0;
        for (std::size_t i = 0; i < groups.size(); ++i)
            if (i != home && groups[i].cores > groups[second].cores)
                second = i;
        const std::vector<DWORD_PTR> back = coresOfGroup(groups[second].logical);
        if (back.size() >= 4)
        {
            DWORD_PTR tail = 0;
            for (std::size_t i = 2; i < back.size(); ++i)
                tail |= back[i];
            plan.role[RoleSubmit] = cpuSetIds(back[0]);
            plan.role[RoleTranslate] = cpuSetIds(back[1]);
            plan.role[RoleRecord] = cpuSetIds(tail);
            if (mode >= 4)
                plan.role[RoleContext] = cpuSetIds(tail);
        }
    }
    plan.valid = !plan.role[RoleDraw].empty() && !plan.role[RoleGame].empty() && !plan.others.empty();
    return plan;
}
#endif

/// Called by the thread itself, once per frame or job: puts it where openbf2.mt.domain wants a thread with this role. One comparison when
/// nothing changed. Values 0 and 1 take the wish back.
inline void followCorePlan(ThreadRole role)
{
#if defined(_WIN32) && !DEDICATED
    static thread_local int applied = 0;
    const int wanted = value(Domain) >= 2 ? (std::min)(value(Domain), 4) : 0;
    if (wanted == applied)
        return;
    applied = wanted;
    typedef BOOL (WINAPI* Set)(HANDLE, const ULONG*, ULONG);
    const Set set = reinterpret_cast<Set>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "SetThreadSelectedCpuSets"));
    if (!set)
        return;
    CorePlan plan;
    plan.valid = false;
    if (wanted)
        plan = makeCorePlan(wanted);
    if (plan.valid && !plan.role[role].empty())
        set(GetCurrentThread(), &plan.role[role][0], static_cast<ULONG>(plan.role[role].size()));
    else
        set(GetCurrentThread(), 0, 0);
#else
    (void)role;
#endif
}

/// Main thread, once per frame: follows openbf2.mt.domain. One comparison when nothing changed.
inline void applyCoreGroup(bool server)
{
    static int applied = 0;
    const int chosen = value(Domain);
    const int wanted = chosen <= 0 ? 0 : server ? 1 : (std::min)(chosen, 4);
    if (!server)
        followCorePlan(RoleGame);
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
    if (set && wanted >= 2)
    {
        const CorePlan plan = makeCorePlan(wanted);
        if (plan.valid && set(GetCurrentProcess(), &plan.others[0], static_cast<ULONG>(plan.others.size())))
        {
            std::fprintf(stderr, "[mt] core plan %d: draw thread on processors %llx, game thread on %llx, %u processors for the others, layer threads %s, drawing contexts %s\n", wanted,
                         static_cast<unsigned long long>(plan.draw), static_cast<unsigned long long>(plan.game), static_cast<unsigned>(plan.others.size()),
                         plan.role[RoleSubmit].empty() ? "with the others" : "in the second group", plan.role[RoleContext].empty() ? "with the others" : "in the second group");
            return;
        }
        std::fprintf(stderr, "[mt] core plan %d: not possible here, as value 1\n", wanted);
    }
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
