// [CHOSEN, not recovered] Light for the zip "2026 realistic" (OBF2_REALISM 1): own feature, no part of the original game. Off by default.
//   openbf2.gfx.enhanced.realLight           sun and sky light of the real weather of each map: a dark shed is dark, shade is blue on a clear day
//   openbf2.gfx.enhanced.realLightStrength   0..1, 0.5 = half of the way from the light of the original game
//   openbf2.gfx.enhanced.skyDirection        0/1, the sky is brighter round the sun and whiter low down: walls and shade get other colours than open ground
//   openbf2.gfx.enhanced.realLightContrast   1..2.5, from light to picture; higher = darker shade
//   openbf2.gfx.enhanced.volumetricFog       the fog gets its light from the same table
// The numbers of the maps: EnhancedRealMaps.inl (made by tools/gfx11/enhanced-shaders/gen-realmaps.py). The colours of the map in LightManager and Terrain are not touched: the shaders do the change
// (OpenBF2_RealLight.hlsli, OpenBF2_FogLight.hlsli), all of them with the same formula, so nobody stands out against the ground more than before.
#pragma once

#include "../Math/Vec3.h"
#include <string>

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

// Draw thread. The constants of the shaders, layout: OBF2RealLight in OpenBF2_RealLight.hlsli. False = leave them at zero (off, night, no level, expansion).
constexpr int kRealSurfaceFloats = 28;      // OBF2RealLight in OpenBF2_RealLight.hlsli
bool enhancedRealSurfaces(float (&out)[kRealSurfaceFloats]);
// How bright open ground of the level is meant to be, as light: 1 = an ordinary day, less in a dim morning or evening with a low sun (0.29 on Operation Clean Sweep). For the eye (exposure). Draw thread.
float enhancedLevelDim();
// How much the sun warms open ground, 0..1.3: its height times how clear the sky is, or the temperature of the level (MapHeat.h). 0 at night and without a level. toSun = direction to the sun, clear = 0 with clouds. Works with all zips. Draw thread.
float enhancedGroundWarmth(float toSun[3], float& clear);
// Name of the folder of the level that is loaded, in small letters. Any thread that may read settings.
std::string enhancedLevelName();
// Counts on when a level starts to load and when it is loaded. Any thread.
unsigned int enhancedLevelNumber();
// The light of the sky on open ground in the original game (Terrain, GIColor): the engine gives the shaders of road objects only the sun. Draw thread, with a level.
void enhancedGroundSky(float out[4]);
// Switch glare: the disc of the sun in the sky, OBF2SunDisc in obf2_bf2_SkyDome.fx. toGround = way of the light that the flare of the level uses. False = no disc: switch off, night, grey weather.
bool enhancedSunDisc(const Vec3& toGround, float out[8]);
// ... OpenBF2_FogLight.hlsli, fog[0] to fog[3]. All zero and false at night, without a level and with the other zips.
bool enhancedRealFog(float out[16]);

// From ResourceManager: false when a new level starts to load, true when its baked shadow map is in memory. In between the map is missing, or it is that of the old level with another size.
void enhancedGroundShadeReady(bool ready);
// A map of the ground for the fog: x = 1 where the sun reaches the ground, 0 = shade (the baked shadow map of the level), y = height of the ground in metres. Made once per level.
// `extent` = metres from the middle to the edge. 0 when there is no level or no such map. Draw thread.
dx9rend::EngineTexture* enhancedGroundShade(float& extent);

// Switch waterFoam: waves that break on the shore. The map of enhancedGroundShade, whose heights give the depth of the water. values = OBF2WaterFoam in OpenBF2_WaterFoam.hlsli and OpenBF2_ShoreWet.hlsli. 0 = off or no level.
// Draw thread.
dx9rend::EngineTexture* enhancedWaterFoam(float values[16]);
// The light on foam, rgb each: what the sun adds to a white thing in the picture, and the same thing in the shade. Unchanged without a terrain. Draw thread only.
void enhancedFoamLight(float* sunlit, float* shade);
// Height of the water of the level in metres, -10000 = no water or no level. Draw thread only.
float enhancedSeaLevel();

// The sun shadow map of the level, ray traced beforehand: objects/sunshade/<level>.sunshade or common/sunshade/<level>.sunshade in a mounted archive (format: docs/bf2ce/dx12-enhanced.md).
// G16R16: x = share of the sun on the ground, y = height where the shade ends. Read once per level, "2026 realistic" only. 0 when the level has no such file. Draw thread.
// values: lowest x, lowest z, 1 / metres per texel, lowest height | range of the heights, texels in x, texels in z, 1
dx9rend::EngineTexture* enhancedSunShade(float values[8]);
// The same map for plants and things without a light map far away (switch farShade). values = the 8 of enhancedSunShade, then the direction to the sun. 0 while the switch is off.
dx9rend::EngineTexture* enhancedFarShade(float values[12]);

// The sun shadows of houses and trees on the ground, finer than the light map of the game: objects/sunshade/<level>.sunground or common/sunshade/<level>.sunground (format: docs/bf2ce/dx12-enhanced.md).
// A8 with mip levels. Read once per level, a zip of 2026 with openbf2.gfx.enhanced.groundShadows only. 0 without a file. values = OBF2GroundShadow in OpenBF2_GroundShadow.hlsli. Draw thread.
dx9rend::EngineTexture* enhancedGroundShadow(float values[8]);
// Another number each time that map was read from its file. Draw thread.
unsigned int enhancedGroundShadowSerial();
// Mip levels that openbf2.gfx.enhanced.lightMapDetail left out of it. Draw thread.
int enhancedGroundShadowSkip();

// The light of sky, ground and walls of the level, worked out beforehand: objects/bounce/<level>.bounce or common/bounce/<level>.bounce (format: docs/bf2ce/dx12-enhanced.md). Read once per level and
// packed into one A8R8G8B8 picture as OpenBF2_BounceMap.hlsli wants it. place = OBF2BouncePlace there, all zero without a file. Used together with enhancedRealSurfaces. Draw thread.
// With bounceFine 1 and a file NAME.bounce2 the picture has the finer points of OpenBF2_BounceFine.hlsli too, with bounceDirections 1 and NAME.bounce3 more numbers for the direction as well.
const int kBouncePlaceFloats = 28;
dx9rend::EngineTexture* enhancedBounceMap(float place[kBouncePlaceFloats]);

} } }
