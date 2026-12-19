// Shared geometry-instance data prefix; this does not define the complete interface.
// [CHOSEN, not recovered] The name is the toolset's std::string on every target (issue #7), so
// the prefix uses native string and pointer sizes; geometry owners must use this prefix.
// The retail x86 prefix was 0x30 bytes, with the two opacity factors at +0x28 and +0x2C.
#ifndef BF2_GEOM_GEOMETRYINSTANCEDATA_H
#define BF2_GEOM_GEOMETRYINSTANCEDATA_H

#include "../Core/Mt/MtSwitches.h"
#include "../Math/Vec3.h"
#include <cstddef>
#if defined(_MSC_VER) && !defined(_WIN64)
#include <string>
#else
#include <string>
#endif

namespace dice { namespace hfe { namespace geom {

/// openbf2.mt.heightClock [CHOSEN, not recovered]: when the three height rays of a skinned or bundled mesh are due again. Retail asks
/// in every frame (skinned) or every second frame (bundled). The rays take the lock of the object trees, so they hold up the
/// other threads of the object pass.
struct HeightProbeClock
{
    long long last;         // nowNs() of the last rays, 0 = never
    Vec3      position;

    HeightProbeClock() : last(0) { position.x = position.y = position.z = 0.0f; }
    /// True: send the rays now. The interval differs a little per mesh, so they spread over the frames.
    bool due(const void* mesh, const Vec3& now)
    {
        const long long time = ::dice::hfe::mt::nowNs();
        if (last && ::dice::hfe::mt::value(::dice::hfe::mt::HeightClock))
        {
            const long long interval = 13000000ll + static_cast<long long>((reinterpret_cast<std::size_t>(mesh) >> 5) & 7u) * 1000000ll;
            const float dx = now.x - position.x, dy = now.y - position.y, dz = now.z - position.z;
            if (time - last < interval && dx * dx + dy * dy + dz * dz < 0.25f)
                return false;
        }
        last = time;
        position = now;
        return true;
    }
};

struct GeometryInstanceData
{
    explicit GeometryInstanceData(void* const* table)
        : m_vptr(table), m_dword20(0), m_dword24(0), m_float28(1.0f), m_float2C(1.0f) {}

    void* const* m_vptr;
#if defined(_MSC_VER) && !defined(_WIN64)
    std::string m_name;
#else
    std::string m_name;
#endif
    union { unsigned int m_dword20; unsigned int m_drawFrame; };
    union { unsigned int m_dword24; unsigned int m_visibleFrame; };
    float m_float28; // base opacity (Armor's destruction fade)
    float m_float2C; // distance/cull opacity

#if defined(BF2_STATIC_PLUGINS) && !defined(_MSC_VER)
    // [CHOSEN, not recovered] Native geometry owners still publish explicit PE
    // function tables, not compiler-emitted ELF tables. Their opacity entry is
    // ordinal 61. The audit checks every provider and this constant together.
    static constexpr unsigned nativeOpacitySlot = 61;
#endif
    // Sends the combined opacity to the geometry owner's transparency parameter.
    void setOpacity(float value)
    {
#ifdef _MSC_VER
        typedef void (__thiscall* Function)(void*, float);
        reinterpret_cast<Function>(m_vptr[61])(this, value);
#else
        typedef void (*Function)(void*, float);
#if defined(BF2_STATIC_PLUGINS)
        reinterpret_cast<Function>(m_vptr[nativeOpacitySlot])(this, value);
#else
        reinterpret_cast<Function>(m_vptr[62])(this, value);
#endif
#endif
    }
};

static_assert(offsetof(GeometryInstanceData, m_float28) ==
    sizeof(void*) + sizeof(std::string) + 2 * sizeof(unsigned int), "native geometry data prefix");

} } }
#endif
