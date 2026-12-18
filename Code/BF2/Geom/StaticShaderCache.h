// [CHOSEN, not recovered] 004H "shaderbits": a small direct table in front of the static mesh technique map.
// staticMeshFindShaderBits is asked for every queued material in every frame (retail does the same).
// Only answers the map itself gave are kept. The map is cleared only when the technique masks are built again;
// that place calls forget().
// Switch: openbf2.perf.cache.shaderbits 0|1 (Core/PerfCache.h); verify mode also asks the map and counts
// differences. One table per thread: the object pass jobs (openbf2.mt.objectJobs) ask from several threads.

#ifndef GEOM_STATICSHADERCACHE_H
#define GEOM_STATICSHADERCACHE_H

#include <atomic>
#include <cstring>
#include "../Core/Mt/MtSwitches.h"
#include "../Core/PerfCache.h"

namespace dice {
namespace hfe {
namespace dx9rend { namespace Ra { class RaShader; } }
namespace geom {
namespace staticshadercache {

const unsigned int kSlots = 256;

struct Slot
{
    unsigned int          bits;
    dx9rend::Ra::RaShader* shader;           // 0 = empty
};

inline std::atomic<unsigned int>& generation()
{
    static std::atomic<unsigned int> value(1);
    return value;
}

inline Slot* slots()
{
    static thread_local Slot table[kSlots];
    static thread_local unsigned int seen = 0;
    const unsigned int now = generation().load(std::memory_order_acquire);
    if (seen != now)                         // forget() was called: every thread drops its table at the next use
    {
        std::memset(table, 0, sizeof(table));
        seen = now;
    }
    return table;
}

inline Slot& slotFor(unsigned int bits)
{
    return slots()[(bits * 2654435761u) >> 24];
}

inline void forget()
{
    generation().fetch_add(1, std::memory_order_acq_rel);
}

inline void keep(unsigned int bits, dx9rend::Ra::RaShader* shader)
{
    Slot& slot = slotFor(bits);
    slot.bits = bits;
    slot.shader = shader;
}

// Returns the kept shader, or 0 when the map has to be asked.
inline dx9rend::Ra::RaShader* find(unsigned int bits)
{
    namespace pc = ::dice::hfe::perfcache;
    static pc::Table& t = pc::table();
    if (!t.on[pc::ShaderBitsKept] || t.verify)
        return 0;
    const Slot& slot = slotFor(bits);
    if (slot.shader && slot.bits == bits)
    {
        if (!::dice::hfe::mt::inParallelRegion())
            ++t.skipped[pc::ShaderBitsKept];
        return slot.shader;
    }
    if (!::dice::hfe::mt::inParallelRegion())
        ++t.done[pc::ShaderBitsKept];
    return 0;
}

// Verify mode: compare the map's answer with the kept one.
inline void check(unsigned int bits, const dx9rend::Ra::RaShader* fromMap)
{
    namespace pc = ::dice::hfe::perfcache;
    static pc::Table& t = pc::table();
    if (!t.on[pc::ShaderBitsKept] || !t.verify)
        return;
    const Slot& slot = slotFor(bits);
    if (slot.shader && slot.bits == bits)
    {
        ++t.skipped[pc::ShaderBitsKept];
        if (slot.shader != fromMap)
            ++t.mismatches[pc::ShaderBitsKept];
    }
    else
        ++t.done[pc::ShaderBitsKept];
}

} // namespace staticshadercache
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_STATICSHADERCACHE_H
