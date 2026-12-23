// [CHOSEN, not recovered] Light for the zip "2026 realistic" (OBF2_REALISM 1): own feature, no part of the original game. Off by default.
//   openbf2.gfx.pimped.realLight           sun and shade as on a clear day: more sun light, less light from the sky, so a dark shed is dark
//   openbf2.gfx.pimped.realLightStrength   0..2, 1 = the values in the .cpp
// The light colours of the map are changed in ONE place, through the public functions of LightManager and Terrain. Every shader reads them from there, so ground, roads, houses, trees,
// grass, vehicles and soldiers get the same change: nobody stands out against the ground more than before. The colours of the map come back when the switch goes off.
#pragma once

namespace dice { namespace hfe { namespace dx9rend { struct EngineTexture; } namespace geom {

// Draw thread, at the start of a view.
void pimpedRealLightTick();
// What the sky light of vehicles is multiplied with (their shader reads no colour that belongs to them alone). 1 = off.
float pimpedRealLightSky();

// The light in the fog of the map (openbf2_fogvolume.fx): share of the sun and of the sky, each with its colour. rgb of both together = 1 per channel on average.
void pimpedFogLight(float sun[4], float sky[4]);

// A map of the ground for the fog: x = 1 where the sun reaches the ground, 0 = shade (the baked shadow map of the level), y = height of the ground in metres. Made once per level.
// `extent` = metres from the middle to the edge. 0 when there is no level or no such map. Draw thread.
dx9rend::EngineTexture* pimpedGroundShade(float& extent);

} } }
