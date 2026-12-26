// [CHOSEN, not recovered] Night levels with the shaders of the day (openbf2.gfx.enhanced.nightShaders, both zips of 2026).
//
// The original game has a second set of shaders for a night level (Devils Perch, Leviathan and Night Flight; <isnightmap> in the description of the level). The renderer then runs in its "expansion" mode,
// and that mode has none of the paths of openbf2.mt and no enhanced shader. With this switch such a level gets the shaders of the day, which know the light of a night (OpenBF2_Night.hlsli), and the
// renderer stays in its normal mode. What belongs to the level and not to the shaders (night vision, the light inside and outside, the light maps) asks rendererIsNightMap() in place of isExpansionPack().
//
// Read when a level loads. Terrain quality Low keeps the original shaders of the night: its ground shader is a small one without our light.
#pragma once

namespace dice { namespace hfe { namespace geom {

/// Game thread, when the archive of the shaders of a level is chosen. True = a night level that gets the shaders of the day.
bool enhancedNightLoad(bool nightLevel);

/// Any thread: the level that is loaded is such a level.
bool enhancedNightOn();

/// Game thread, once per frame, after the light inside and outside was blended. The ground, the roads and the grass read the lamps of the light map where a day has its sun, so the ground gets their
/// colour as the colour of its sun.
void enhancedNightFrame();

/// Draw thread. OBF2Night[3] (OpenBF2_Night.hlsli). False by day.
bool enhancedNightValues(float (&out)[12]);

} } }
