// [CHOSEN, not recovered] OpenBF2 water shader layer (client renderer only). See Shaders/openbf2_waterbase.fx.
//
// With openbf2.water.shader 1 the effect loader replaces the include "shaders/RaShaderWaterBase.fx" by
// "shaders/openbf2_waterbase.fx" for the 3D water effects (RaShaderWater3D, WaterHighEnd3D, WaterDistant3D,
// WaterSurrounding3D). That file includes the shipped base under another name, so nothing shipped is edited.
// This module keeps the switches, receives the wave constants the game publishes from the physics wave set
// (openbf2.water.shaderWaveData) and writes the shader constants by name once per frame.
//
// Switch changes take effect when the effects are compiled: set them before the level loads (client settings
// file), or run "shadermanager.reloadAllEffects" after changing them.

#ifndef GEOM_WATERSHADER_H
#define GEOM_WATERSHADER_H

#include <string>

namespace dice { namespace hfe { namespace dx9rend { namespace Ra { class RaShader; } } } }

namespace dice {
namespace hfe {
namespace geom {

// Include redirect for the effect loader (Ra/EffectManager.cpp, raIncludeOpen). Returns the replacement path
// (without mod prefix) or null for "open as asked". "shaders/openbf2_orig_waterbase.fx" always maps to the
// shipped base; the shipped base maps to openbf2_waterbase.fx only while openbf2.water.shader is 1.
const char* waterShaderInclude(const char* fileName);

// Called when a redirect target cannot be found: logs once and the loader keeps the shipped file.
void waterShaderMissing(const char* replacement);

// Extra #define lines for the virtual RaDefines.fx (OPENBF2_WATER_PHASES, OPENBF2_WATER_FOAM). Empty while the
// shader switch is off.
std::string waterShaderDefines();

// Names which water files the include redirect would use now; empty = the shipped files. Part of the folder name of the
// compiled effects (EnhancedShaderRedirect.cpp, enhancedEffectCacheTag), so water of another setting is never loaded from the store.
std::string waterShaderCacheKey();

// Cells per side of the sea water grid: 64 (retail, 65 x 65 vertices) or 128 (openbf2.water.shaderGridCells).
// Read once, when TerrainDraw builds the grid; set it in the client settings file before the first level.
int waterShaderGridCells();

// Writes the per-frame constants into the water effects. `shaders` are the terrain's water techniques (null or
// not yet built entries are skipped). clock is GlobalTime as a double. One flag test while the switch is off.
void waterShaderUpdate(dx9rend::Ra::RaShader* const* shaders, int count, double clock);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WATERSHADER_H
