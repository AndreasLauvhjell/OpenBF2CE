// [CHOSEN, not recovered] 004H "shaderbits": a small direct table in front of the static mesh technique map.
// staticMeshFindShaderBits is asked for every queued material in every frame (retail does the same).
// Only answers the map itself gave are kept. The map is cleared only when the technique masks are built again;
// that place calls forget().
// Switch: openbf2.perf.cache.shaderbits 0|1 (Core/PerfCache.h); verify mode also asks the map and counts
// differences. Render thread only.

#ifndef GEOM_STATICSHADERCACHE_H
#define GEOM_STATICSHADERCACHE_H

#include <cstring>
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

inline Slot* slots()
{
    static Slot table[kSlots];
    return table;
}

inline Slot& slotFor(unsigned int bits)
{
    return slots()[(bits * 2654435761u) >> 24];
}

inline void forget()
{
    std::memset(slots(), 0, kSlots * sizeof(Slot));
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
        ++t.skipped[pc::ShaderBitsKept];
        return slot.shader;
    }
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
