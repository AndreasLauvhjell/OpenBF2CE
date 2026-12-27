// [CHOSEN, not recovered] See EnhancedLamps.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedLamps.h"
#include "EnhancedNight.h"
#include "EnhancedShaderRedirect.h"            // enhancedTierYear
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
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

// The same for the lamps of the night levels. There the shape of the lamp stops the light: a street lamp gives none upwards, a flood light none behind its glass (full, none = half angles in degrees).
struct NightLamp { float x, y, z; float toX, toY, toZ; int full, none, glass; };
const NightLamp kNightLamps[] =
{
#include "EnhancedNightLamps.inl"
};

// The cone in the air: full light up to 57 degrees from the middle, none from 104 degrees on (cosine 0.55 and -0.25). On surfaces the shader takes the light of a flat glass. It reads from the cosine what kind of lamp it is (OpenBF2_ManyLightsTex.hlsli):
// -0.25 = a lamp with a glass in the mesh, -0.26 = another lamp, under -2 = all round, as the original game has it.
const float kConeGlass = -0.25f, kConeOther = -0.26f, kConeRound = -1001.0f;
const float kConeSecond = -1500.0f;                     // the second copy of a lamp of a night level: as kConeRound, but it does not light the air (OpenBF2_LampAir.hlsli)
const float kConeNight = -2000.0f;                      // minus the strength in the light maps: a lamp of a night level
const float kSame = 0.1f;                               // metres: the light of the list and the light of the map are the same
const float kSoft = 1.25f;                              // 1 / (0.55 + 0.25)
const float kReachGlass = 4.0f, kReachOther = 2.0f;     // times the reach of the original: 12 and 10 m. The shader knows these numbers too
const float kRadians = 0.0174532925f;
const float kColour[3] = { 0.70f, 0.65f, 0.55f };       // Lightmanager.singlePointColor of the maps: the colour of the same lamps in the light maps

// The lamp of a list that stands here, 0 = none. all = sorted by x.
template <class T> const T* lampAt(const std::vector<T>& all, const float* at)
{
    auto lamp = std::lower_bound(all.begin(), all.end(), at[0] - kSame, [](const T& a, float x) { return a.x < x; });
    while (lamp != all.end() && lamp->x < at[0] + kSame && !(std::fabs(lamp->y - at[1]) < kSame && std::fabs(lamp->z - at[2]) < kSame)) ++lamp;
    return lamp == all.end() || lamp->x >= at[0] + kSame ? 0 : &*lamp;
}

// The second copy of a lamp of a night level has "ObjectTemplate.castsDynamicShadow 1" in its file. The console has two lines of that name, and the one that sets the flag of every template comes first
// (Scene/Object/ObjectManagerConsole.cpp), so the answer stands there. getCastsDynamicShadow() of a light is always false.
const unsigned int kCastsDynamicShadow = 0x800u;
bool isSecondCopy(const world::LightSourceTemplate& kind) { return (kind.getFlags() & kCastsDynamicShadow) != 0 || kind.getCastsDynamicShadow(); }

template <class T, std::size_t N> std::vector<T> sorted(const T (&list)[N])
{
    std::vector<T> all(std::begin(list), std::end(list));
    std::sort(all.begin(), all.end(), [](const T& a, const T& b) { return a.x < b.x; });
    return all;
}

} // namespace

bool enhancedLampsWanted() { return ::bf2gfx11::enhanced::get().lampDirection.load(std::memory_order_relaxed) != 0 && enhancedTierYear() >= 2026 && !enhancedNightOn(); }      // the lamps of a night level: enhancedNightLamp

bool enhancedIsLamp(const world::LightSourceTemplate* kind) { return kind && kind->getLightTypeEnum() == 1 && kind->getCastsStaticShadow() && !kind->getAffectLightmappedObjects(); }      // 1 = point

bool enhancedIsNightLamp(const world::LightSourceTemplate* kind)
{
    // Not getAffectLightmappedObjects(), as for the lamps of a day: the night levels leave it on (Leviathan never sets it, and on is the default), and their light is in the light maps all the same.
    return kind && enhancedNightOn() && kind->getLightTypeEnum() == 1 && !kind->getIsDynamic() && !kind->getCastsStaticShadow();
}

void enhancedNightLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light)
{
    // The second copies are not in the light maps, so the shaders must not look for shadows in their light. The original has no lit air, so there is nothing that they should give it.
    light.spotCosOuter = isSecondCopy(kind) ? kConeSecond : kConeNight - (std::max)(kind.getIntensity(), 0.0f);
    light.spotScale = 0.001f;
    light.direction[0] = 0.0f; light.direction[1] = -1.0f; light.direction[2] = 0.0f;      // its length says how much of the lamp there is (dim in ManyLightsFeed.cpp)
    if (!::bf2gfx11::enhanced::get().lampDirection.load(std::memory_order_relaxed)) return;
    static const std::vector<NightLamp> lamps = sorted(kNightLamps);
    const NightLamp* const lamp = lampAt(lamps, light.position);
    if (!lamp) return;                                                                     // nothing stops its light: all round
    light.direction[0] = lamp->toX; light.direction[1] = lamp->toY; light.direction[2] = lamp->toZ;
    // Two numbers in one, for OBF2_NightCone in OpenBF2_ManyLightsTex.hlsli: 1 + the cosine where the light ends (steps of 1 / 200 above -1), and behind the point half the way from there to full light.
    // 1000 more for a lamp that stands in the glass of its mesh: it shows as a point of light (switch lampSeen, OpenBF2_LampAir.hlsli). Others would be a point in empty air.
    const float none = std::cos(static_cast<float>(lamp->none) * kRadians), full = std::cos(static_cast<float>(lamp->full) * kRadians);
    light.spotScale = (lamp->glass ? 1001.0f : 1.0f) + std::floor((none + 1.0f) * 200.0f + 0.5f) + (std::min)((std::max)(0.5f * (full - none), 0.01f), 0.99f);
}

bool enhancedNightSecond(const ::bf2gfx11::lights::SceneLight& light) { return light.spotScale > 0.0f && light.spotCosOuter == kConeSecond; }

bool enhancedLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light, float& range)
{
    if (!enhancedIsLamp(&kind)) return false;
    light.direction[0] = light.direction[1] = light.direction[2] = 0.0f;
    light.spotCosOuter = kConeRound;
    light.spotScale = 0.001f;                           // (cosine + 1001) * 0.001: full light on all sides
    if (!enhancedLampsWanted()) return true;

    static const std::vector<Lamp> lamps = sorted(kLamps);
    const Lamp* const lamp = lampAt(lamps, light.position);
    if (!lamp) return true;                             // nothing says where it looks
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
