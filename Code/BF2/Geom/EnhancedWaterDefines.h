// [CHOSEN, not recovered] Water look defines for the virtual RaDefines.fx (branch ce/feature/dx12-enhanced). Built 2026-12-22; the water look itself is not tested.
// Returns "" while all water switches are off, so the effect text and the compiled shaders are exactly the stock ones.
// Otherwise "#define OBF2_WATER_LOOK 1" plus one define per switch that is on. The defines are read when an effect is compiled:
// after changing a switch run `shadermanager.reloadAllEffects` (or set it before the level loads).
#pragma once
#include <string>

namespace dice { namespace hfe { namespace geom {
std::string enhancedWaterDefines();
} } }
