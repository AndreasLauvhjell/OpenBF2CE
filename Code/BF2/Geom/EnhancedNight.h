// [CHOSEN, not recovered] Night levels with the shaders of the day (openbf2.gfx.enhanced.nightShaders, both zips of 2026).
//
// The original game has a second set of shaders for a night level (Devils Perch, Leviathan and Night Flight; <isnightmap> in the description of the level). The renderer then runs in its "expansion" mode,
// and that mode has none of the paths of openbf2.mt and no enhanced shader. With this switch such a level gets the shaders of the day, which know the light of a night (OpenBF2_Night.hlsli), and the
// renderer stays in its normal mode. What belongs to the level and not to the shaders (night vision, the light inside and outside, the light maps) asks rendererIsNightMap() in place of isExpansionPack().
//
// Read when a level loads. Terrain quality Low keeps the original shaders of the night: its ground shader is a small one without our light.
#pragma once
#include "../Math/Vec3.h"

namespace dice { namespace hfe { namespace geom {

/// Game thread, when the archive of the shaders of a level is chosen. True = a night level that gets the shaders of the day.
bool enhancedNightLoad(bool nightLevel);

/// Any thread: the level that is loaded is such a level.
bool enhancedNightOn();

/// Game thread, once after enhancedNightLoad. True = the level before was of the other kind, so every shader has to be loaded again: the shaders of a day are compiled without the code of the night
/// (OBF2_DAY_LEVEL, EnhancedWaterDefines.cpp and OpenBF2_Night.hlsli). Before the first level the shaders are those of a day.
bool enhancedNightTakeChange();

/// Game thread, once per frame, after the light inside and outside was blended. The ground, the roads and the grass read the lamps of the light map where a day has its sun, so the ground gets their
/// colour as the colour of its sun.
void enhancedNightFrame();

/// Any thread. sun = the colour that a road is about to get as that of its sun (Terrain::getSunColorRaw). At night the lamps light a road twice as much as the ground, as in the original.
void enhancedNightRoad(Vec3& sun);

/// Draw thread. OBF2Night[6] (OpenBF2_Night.hlsli). False by day. [11] is openbf2.gfx.enhanced.nightBounce and [20] 1 - backgroundLight, both 0 in 2026 faithful: the caller sets them to 0 when the level has no file of its light.
const int kNightFloats = 24;
bool enhancedNightValues(float (&out)[kNightFloats]);

/// Any thread. Changes those numbers for everything but the terrain: walls, vehicles, soldiers and plants keep sky light twice as far away. The original game gives AmbientIlluminationColor only to the
/// terrain. The lists of its other shaders (.mfx) name the range alone, so they keep the 1 that stands in the file: 1 - (w / far)^3 in place of 1 - w / far - (w / far)^3.
void enhancedNightThings(float (&night)[kNightFloats]);

/// Draw thread. light = effectSunColor or effectShadowColor, the light of smoke, dust and debris. With openbf2.gfx.enhanced.nightSky they get darker with everything else, else smoke would shine in the dark.
Vec3 enhancedNightEffects(const Vec3& light);

/// Any thread. Part of the brightness of the sky that is left (openbf2.gfx.enhanced.nightSky), for the picture of the sky and for the fog, which has the colour of the sky. 1 by day, with night vision and in
/// 2026 faithful. Without it the ground got darker and the air did not: everything far away was a grey dusk, brighter than the ground at your feet.
float enhancedNightAir();

/// Any thread: the level gets the weak light of the moon (openbf2.gfx.enhanced.moonLight, 2026 realistic). It needs the sharp picture of the sun map (EnhancedSunMap.cpp), which is not made at night without it.
bool enhancedNightMoonOn();

} } }
