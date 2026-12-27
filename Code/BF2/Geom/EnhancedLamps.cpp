// [CHOSEN, not recovered] See EnhancedLamps.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedLamps.h"
#include "EnhancedNight.h"
#include "EnhancedShaderRedirect.h"            // enhancedTierYear
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {

struct Lamp { float x, y, z; float toX, toY, toZ; int glass; };

// The map has only the light, without a direction: the pictures of a glow that many of them hang in are often not turned. So this list says where a lamp looks, in the world: the way its glass looks, or
// away from the wall or the ceiling that it hangs on.
const Lamp kLamps[] =
{
#include "EnhancedLamps.inl"
};

// The cone in the air: full light up to 57 degrees from the middle, none from 104 degrees on (cosine 0.55 and -0.25). On surfaces the shader takes the light of a flat glass. It reads from the cosine what kind of lamp it is (OpenBF2_ManyLightsTex.hlsli):
// -0.25 = a lamp with a glass in the mesh, -0.26 = another lamp, under -2 = all round, as the original game has it.
const float kConeGlass = -0.25f, kConeOther = -0.26f, kConeRound = -1001.0f;
const float kConeSecond = -1500.0f;                     // the second copy of a lamp of a night level: as kConeRound, but the air has the light of the first one already (OpenBF2_LampAir.hlsli)
const float kConeNight = -2000.0f;                      // minus the strength in the light maps: a lamp of a night level, all round
const float kSame = 0.1f;                               // metres: the light of the list and the light of the map are the same
const float kSoft = 1.25f;                              // 1 / (0.55 + 0.25)
const float kReachGlass = 4.0f, kReachOther = 2.0f;     // times the reach of the original: 12 and 10 m. The shader knows these numbers too
const float kColour[3] = { 0.70f, 0.65f, 0.55f };       // Lightmanager.singlePointColor of the maps: the colour of the same lamps in the light maps

} // namespace

bool enhancedLampsWanted() { return ::bf2gfx11::enhanced::get().lampDirection.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026 && !enhancedNightOn(); }      // the list has no lamp of a night level

bool enhancedIsLamp(const world::LightSourceTemplate* kind) { return kind && kind->getLightTypeEnum() == 1 && kind->getCastsStaticShadow() && !kind->getAffectLightmappedObjects(); }      // 1 = point

bool enhancedIsNightLamp(const world::LightSourceTemplate* kind)
{
    return kind && enhancedNightOn() && kind->getLightTypeEnum() == 1 && !kind->getIsDynamic() && !kind->getCastsStaticShadow() && !kind->getAffectLightmappedObjects();
}

void enhancedNightLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light)
{
    // The second copies are not in the light maps, so the shaders must not look for shadows in their light: they get the mark of any lamp that is round.
    light.spotCosOuter = kind.getCastsDynamicShadow() ? kConeRound : kConeNight - (std::max)(kind.getIntensity(), 0.0f);
    light.spotScale = 0.001f;
    light.direction[0] = 0.0f; light.direction[1] = -1.0f; light.direction[2] = 0.0f;      // its length says how much of the lamp there is (dim in ManyLightsFeed.cpp). The way it points means nothing
}

void enhancedNightPair(::bf2gfx11::lights::SceneLight& second, const ::bf2gfx11::lights::SceneLight& first)
{
    if (second.spotCosOuter != kConeRound || first.spotCosOuter > kConeNight) return;
    float far2 = 0.0f;
    for (int i = 0; i < 3; ++i) { const float d = second.position[i] - first.position[i]; far2 += d * d; }
    if (far2 < 9.0f) second.spotCosOuter = kConeSecond;      // 3 m: most pairs of the three levels are 0.6 m apart, some up to 3 m
}

bool enhancedNightSecond(const ::bf2gfx11::lights::SceneLight& light) { return light.spotScale > 0.0f && light.spotCosOuter == kConeSecond; }

bool enhancedLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light, float& range)
{
    if (!enhancedIsLamp(&kind)) return false;
    light.direction[0] = light.direction[1] = light.direction[2] = 0.0f;
    light.spotCosOuter = kConeRound;
    light.spotScale = 0.001f;                           // (cosine + 1001) * 0.001: full light on all sides
    if (!enhancedLampsWanted()) return true;

    static const std::vector<Lamp> lamps = []
    {
        std::vector<Lamp> all(std::begin(kLamps), std::end(kLamps));
        std::sort(all.begin(), all.end(), [](const Lamp& a, const Lamp& b) { return a.x < b.x; });
        return all;
    }();
    const float* const at = light.position;
    auto lamp = std::lower_bound(lamps.begin(), lamps.end(), at[0] - kSame, [](const Lamp& a, float x) { return a.x < x; });
    while (lamp != lamps.end() && lamp->x < at[0] + kSame && !(std::fabs(lamp->y - at[1]) < kSame && std::fabs(lamp->z - at[2]) < kSame)) ++lamp;
    if (lamp == lamps.end() || lamp->x >= at[0] + kSame) return true;      // nothing says where it looks
    light.direction[0] = lamp->toX; light.direction[1] = lamp->toY; light.direction[2] = lamp->toZ;
    light.spotCosOuter = lamp->glass ? kConeGlass : kConeOther;
    range *= lamp->glass ? kReachGlass : kReachOther;
    light.spotScale = kSoft;
    light.invRangeSq = 1.0f / (range * range);
    for (int i = 0; i < 3; ++i) light.color[i] *= kColour[i];
    return true;
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
