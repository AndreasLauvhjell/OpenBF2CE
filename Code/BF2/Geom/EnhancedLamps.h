// [CHOSEN, not recovered] openbf2.gfx.enhanced.lampDirection: the lamps of a map light forward and not back (both zips of 2026, needs manyLights).
//
// All 383 placed lights of the bf2 maps are point lights with a reach of 3 to 5 m, a hand's width in front of the lamp. In the original game they light only things that move; for houses the light is baked
// in the red part of the light map. A point light lights the wall behind the lamp most, because it is nearest, and the plane that the lamp looks at gets nothing.
// Here such a lamp gets the direction in which its glass looks, a wide soft cone and a longer reach. Where it lights a house, the baked light of the same lamp goes away (OpenBF2_ManyLightsTex.hlsli).
#pragma once
#ifdef BF2_IMAGE_RENDDX9
#include "../Platform/Gfx11/d9/D9LightList.h"

namespace dice { namespace hfe {
namespace world { class LightSourceTemplate; }
namespace geom {

/// lampDirection is on and the zip has it.
bool enhancedLampsWanted();
/// A placed lamp whose light is in the light maps already.
bool enhancedIsLamp(const world::LightSourceTemplate* kind);
/// A lamp of a night level that has the shaders of the day (EnhancedNight.h). There all lamps are point lights that stand still. Their light is in the light maps of houses and ground; soldiers and
/// vehicles get it from here. Half of them are second copies ("DY" in their name) with a stronger light for the shadows of soldiers in the original game.
bool enhancedIsNightLamp(const world::LightSourceTemplate* kind);
/// The mark of such a lamp for the shaders: all round, and how strong it is in the light maps.
void enhancedNightLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light);
/// Call for two such lamps after that: when `second` is the second copy of the lamp `first`, it gets a mark, and the lit air takes the light of one of them only.
void enhancedNightPair(::bf2gfx11::lights::SceneLight& second, const ::bf2gfx11::lights::SceneLight& first);
/// True for a light with that mark. No shader asks for its shadow: it lights soldiers and vehicles only, and there no wall stops the lamps of a night level.
bool enhancedNightSecond(const ::bf2gfx11::lights::SceneLight& light);

/// True for a placed lamp whose light is in the light maps already. Fills colour, reach, direction and cone of `light`, and changes `range` (metres).
/// Without the switch only a mark is set: houses with a light map then leave the lamp out, as in the original game.
bool enhancedLamp(const world::LightSourceTemplate& kind, ::bf2gfx11::lights::SceneLight& light, float& range);

} } }
#endif // BF2_IMAGE_RENDDX9
