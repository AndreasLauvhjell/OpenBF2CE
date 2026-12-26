// [CHOSEN, not recovered] Engine side of "many dynamic lights" (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
// Switch: openbf2.gfx.enhanced.manyLights (default 0). Notes: docs/bf2ce/dx12-enhanced.md
#pragma once

namespace dice { namespace hfe { namespace dx9rend { class IRenderView; } } }

namespace dice { namespace hfe { namespace geom {

// Publishes this frame's visible lights to the renderer's light list (Platform/Gfx11/d9/D9LightList.h). Does nothing while
// the switch is off or no LightManager exists.
// Hook: RendDX9/BF2Render.cpp, directly after each LightManager::update of renderFrame and renderScene (game thread). That is the first point where the
// visible lights AND the camera of this frame are known, and it always lies before the hand-over of the draw, so BeginView of the same frame finds it.
// (The table entry ObjectDrawer +0x10 is no place for a hook: the renderer calls ObjectDrawer::draw directly and never goes through the table.)
void manyLightsFrame();

// Game or extract thread, cheap (no lock): true when the shaders of the current view light every lamp in the main pass, so that the extra pass which the original game draws
// for each lamp on each thing (and on the ground) gives black. The callers then leave that pass out: same picture, less to draw. False with D3D9, without the switch manyLights,
// with the 2005 zip, with the expansion pack (its shaders do not have the guard) and for a view that manyLightsFrame did not publish. openbf2.perf.cache.oldlamps 0 = always false.
bool manyLightsReplaceOldLamps();

// Picture in picture scope: the lights of the lens, whose shaders look them up by the place on the screen. Game thread, right after manyLightsFrame: the same lights and the same shadow pictures, sorted
// into the tiles of `lens`. Its viewport must have another size than the main view, because the lists are kept by size. 0 = no lens in this frame. Without this call the lens has no lamps.
void manyLightsLens(dx9rend::IRenderView* lens);

} } } // namespace dice::hfe::geom
