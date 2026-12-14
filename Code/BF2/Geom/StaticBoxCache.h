// [CHOSEN, not recovered] 004H "boxcorners": the eight world-space corners of a static mesh material box,
// kept between frames. Retail (RendDX9 0x100FC7D0, material loop) builds them again for every material in
// every frame, also for objects that never move.
// A slot is used only when the world matrix and the box are bit-identical to the ones the corners were built
// from, so the corners are always the retail ones and nothing has to invalidate the cache.
// Switch: openbf2.perf.cache.boxcorners 0|1 (Core/PerfCache.h); verify mode builds both and counts differences.
// Render thread only.

#ifndef GEOM_STATICBOXCACHE_H
#define GEOM_STATICBOXCACHE_H

#include <cstddef>
#include <cstring>
#include "BoxCorners.h"
#include "../Core/PerfCache.h"

namespace dice {
namespace hfe {
namespace geom {
namespace staticboxcache {

const unsigned int kSlots = 4096;            // power of two; a clash only means the corners are built again

struct Slot
{
    float      world[16];
    float      box[6];                       // minimum, maximum
    BoxCorners corners;
    bool       used;
};

// `owner` and `index` only choose the slot. `scratch` receives the corners when the switch is off.
inline const BoxCorners& corners(const void* owner, unsigned int index,
                                 const LocalBoundingBox& bounds, const Mat4& world, BoxCorners& scratch)
{
    namespace pc = ::dice::hfe::perfcache;
    static pc::Table& t = pc::table();
    if (!t.on[pc::BoxCornersKept])
    {
        scratch = BoxCorners(bounds, world);
        return scratch;
    }

    static Slot slots[kSlots];
    const unsigned int hash =
        static_cast<unsigned int>(reinterpret_cast<size_t>(owner) >> 4) * 31u + index;
    Slot& slot = slots[hash & (kSlots - 1u)];

    if (slot.used
        && std::memcmp(slot.world, world.m, sizeof(slot.world)) == 0
        && std::memcmp(slot.box, &bounds.m_min.x, 3 * sizeof(float)) == 0
        && std::memcmp(slot.box + 3, &bounds.m_max.x, 3 * sizeof(float)) == 0)
    {
        ++t.skipped[pc::BoxCornersKept];
        if (t.verify)
        {
            scratch = BoxCorners(bounds, world);
            if (std::memcmp(&scratch, &slot.corners, sizeof(BoxCorners)) != 0)
                ++t.mismatches[pc::BoxCornersKept];
            return scratch;
        }
        return slot.corners;
    }

    ++t.done[pc::BoxCornersKept];
    std::memcpy(slot.world, world.m, sizeof(slot.world));
    std::memcpy(slot.box, &bounds.m_min.x, 3 * sizeof(float));
    std::memcpy(slot.box + 3, &bounds.m_max.x, 3 * sizeof(float));
    slot.corners = BoxCorners(bounds, world);
    slot.used = true;
    return slot.corners;
}

} // namespace staticboxcache
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_STATICBOXCACHE_H
