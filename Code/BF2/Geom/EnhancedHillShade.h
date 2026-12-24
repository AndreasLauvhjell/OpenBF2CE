// [CHOSEN, not recovered] The shade of hills and mountains on all that has no light map (openbf2.gfx.enhanced.hillShade, off by default, only with the two zips of 2026).
//
// In the original game a soldier or a vehicle asks the light map of the ground under it, and what flies more than a few metres up, or stands on an object, always has the sun, also behind a mountain. Smoke
// and trees that belong to no plant list do the same. Here the renderer works out once per level, from the height map and the direction of the sun, how high the shade of the hills reaches at each place.
//
//   height of the shade at p = the largest of (ground at q - distance from p to q * tangent of the height of the sun), for all q between p and the sun
//
// The sun is a disc of 0.53 degrees, so there are two heights: below the first one a place sees nothing of the sun, above the second one all of it. No file is needed, so it works on every map.
#pragma once

#include "../Math/Vec3.h"

namespace dice { namespace hfe {

namespace dx9rend { struct EngineTexture; }

namespace geom {

/// Draw thread, once per view. The map (x = height above which a place sees the whole sun, y = below which it sees nothing of it) and OBF2HillShade[2] (OpenBF2_HillShade.hlsli). 0 = off or no level.
const dx9rend::EngineTexture* enhancedHillShade(float (&values)[8]);

/// Any thread. The edge of the shade at a thing, in one number for OBF2_HillThing: the edge is a plane along the light. -1e9 = no hill can shade it.
float enhancedHillAt(const Vec3& place);

} } }
