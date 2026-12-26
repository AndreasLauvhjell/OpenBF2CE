// [CHOSEN, not recovered] Own feature, no part of the original game: how hot a level is, and which ground shows a mirage there. For openbf2.gfx.enhanced.groundHeat and heatMirage. Client only, renderer image.
// Each level brings its own values: objects/heat/<level>.heat.txt, in Levels/<level>/client_dx12.zip as heat/<level>.heat.txt. A text file, for example:
//   # How hot the map is, degrees Celsius
//   temperature 42
//   # Ground that shows a mirage
//   materials sand/asphalt
// The materials are those of the material manager of the game, by name or number. A line that is not there: the sun, the clouds and the shape of the ground decide, as without the file.
#pragma once
#include <string>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

/// From the console, any thread: tries a value on the level that runs now, in place of its file. Gone with the next level, so a line in a settings file does nothing.
void mapHeatTryTemperature(float celsius);
void mapHeatTryMaterials(const std::string& materials);

/// How warm open ground is, 0..1.3. sun = height of the sun (sine), clear = how clear the sky is. A temperature takes the place of `clear`: who gives one knows the weather of the level. Draw thread.
float mapHeatOf(float sun, float clear);
/// Where the ground shows a mirage: x = 1 yes, 0 no, laid out as enhancedGroundShade. 0 = no list for this level, all ground does. Made once per level. Draw thread, with a level.
/// size = texels of the map of enhancedGroundShade.
dx9rend::EngineTexture* mapMirageGround(int size);

} } }
