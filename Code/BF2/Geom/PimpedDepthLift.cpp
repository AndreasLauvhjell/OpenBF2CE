// [CHOSEN, not recovered] See PimpedDepthLift.h.
#ifdef BF2_IMAGE_RENDDX9
#include "PimpedDepthLift.h"
#include "PimpedHeightMaps.h"               // pimpedBaseName
#include "PimpedShaderRedirect.h"           // pimpedRaOverridesMounted
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/PimpedSwitches.h"
#include <algorithm>
#include <cstring>

namespace dice { namespace hfe { namespace geom {

namespace {

struct Part { const char* mesh; unsigned char geom, lod, material, layers; };
const Part kParts[] = {
#include "PimpedDepthLift.inl"
};
const Part* const kPartsEnd = kParts + sizeof(kParts) / sizeof(kParts[0]);

bool switchOn() { return ::bf2gfx11::active() && ::bf2gfx11::pimped::get().depthLift.load(std::memory_order_relaxed) != 0; }

} // namespace

float pimpedDepthLayers(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material)
{
    if (!switchOn() || !pimpedRaOverridesMounted()) return 0.0f;
    const std::string name = pimpedBaseName(mesh);
    const Part* part = std::lower_bound(kParts, kPartsEnd, name.c_str(), [](const Part& a, const char* const b) { return std::strcmp(a.mesh, b) < 0; });
    for (; part != kPartsEnd && name == part->mesh; ++part)
        if (part->geom == geom && part->lod == lod && part->material == material) return static_cast<float>(part->layers);
    return 0.0f;
}

void pimpedDepthLift(float (&values)[4])
{
    std::fill(values, values + 4, 0.0f);
    if (!switchOn()) return;
    values[0] = 4.0f / 16777216.0f;         // one layer = 4 steps of a 24-bit depth buffer: the fewest without a wrong pixel in the study (1 cm at 50 m, 6 cm at 100 m)
    values[1] = 150.0f;                     // metres. 4 steps grow with the square of the distance; from here on one layer stays at 13 cm, so nothing shows through a wall
    values[2] = 0.041f * 0.0005f;           // near plane of the game (BF2Render.cpp) x half a millimetre: close to the eye 4 steps are less than the rounding of a long wall
}

} } }
#endif
