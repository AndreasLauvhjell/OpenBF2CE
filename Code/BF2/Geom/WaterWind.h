// [CHOSEN, not recovered] OpenBF2 wind-driven water scroll (client renderer only).
//
// Retail water moves by a fixed WaterScroll vector (the level's waterScroll setting) times
// WaterCycleTime. This hook adds a drift from the WindManager global wind to that scroll, so the
// wave pattern slides downwind. It changes only the two WaterScroll constants that
// Terrain::updateWaterConstants writes. No shader file is edited. With the switch off (default)
// the constants are the retail ones.
//
// Covered: the 3D water arms (Water3D, HighEnd3D), because only their vertex shader offsets the
// texture by WaterScroll * WaterCycleTime. Ra water, grid water and the water-plane StaticMesh arm
// share the same constants, so all three draw paths follow. Not covered: the 2D water arm. Its
// vertex shader ignores WaterScroll and WaterCycleTime is a frame blend there.
//
// The wind offset is integrated over time and written as offset / WaterCycleTime, so the pattern
// moves smoothly when the wind changes. The shader multiplies the constant by WaterCycleTime again.

#ifndef GEOM_WATERWIND_H
#define GEOM_WATERWIND_H

namespace dice {
namespace hfe {
namespace geom {

// The global wind in the xz plane (m/s) as the water scroll sees it: gust factor applied, limited by
// openbf2.water.windScrollMax. 0, 0 when no WindManager exists. Used by the water shader layer.
void waterWindVector(float& windX, float& windZ);

// Adjusts the scroll that updateWaterConstants is about to write.
// scrollX/scrollY: in = the level's scroll, out = scroll including the wind drift.
// cycleTime: the WaterCycleTime value written this frame (3D arm).
// clock: GlobalTime as a double (dx9rend::g_waterClock).
// No effect and no cost beyond one flag test while openbf2.water.windScroll is 0.
void waterWindScroll(float& scrollX, float& scrollY, float cycleTime, double clock);

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_WATERWIND_H
