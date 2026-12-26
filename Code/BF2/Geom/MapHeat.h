// [CHOSEN, not recovered] Own feature, no part of the original game: how hot a level is, and which ground shows a mirage there. For openbf2.gfx.enhanced.groundHeat and heatMirage. Client only, renderer image.
//   openbf2.gfx.enhanced.mapTemperature <level> <degrees Celsius>
//   openbf2.gfx.enhanced.mapMirageMaterials <level> <material/material/...>
// level = name of its folder, or "all" for every level without a line of its own. The materials are those of the material manager of the game, by name or number. Without a line the sun, the clouds and
// the shape of the ground decide alone.
#pragma once
#include <string>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

/// From the console, any thread.
void mapHeatSetTemperature(const std::string& level, float celsius);
void mapHeatSetMaterials(const std::string& level, const std::string& materials);

/// How warm open ground is, 0..1.3. sun = height of the sun (sine), clear = how clear the sky is. A temperature takes the place of `clear`: who gives one knows the weather of the level. Draw thread.
float mapHeatOf(float sun, float clear);
/// Where the ground shows a mirage: x = 1 yes, 0 no, laid out as enhancedGroundShade. 0 = no list for this level, all ground does. Made once per level. Draw thread, with a level.
/// size = texels of the map of enhancedGroundShade.
dx9rend::EngineTexture* mapMirageGround(int size);

} } }
