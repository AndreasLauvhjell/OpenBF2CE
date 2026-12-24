// [CHOSEN, not recovered] Shadows of the lamps of a level (openbf2.gfx.enhanced.lampShadow, off by default, only with the two zips of 2026). Without them a lamp lights the next room through the wall.
//
// The still world does not move and a lamp does not move, so each lamp gets its picture once and keeps it: for six sides, how far its light gets before it meets a house, a wall or a fence. The
// shaders compare that with the way to the pixel (OpenBF2_LampShadow.hlsli). All pictures lie in one texture, one block of 3 x 2 sides for each lamp.
//
// Lamps, fires and every other light that has stood at one place for a second get a picture, the nearest first, one at a time and spread over some frames. A light without a picture lights as
// before. Explosions, shots and lights that move are too short or too fast for one. The pictures are made again one after the other, so a wall that was blown up lets the light through soon after.
// Not in the picture: soldiers, vehicles, trees of the overgrowth, the ground.
//
// Threads: as EnhancedSunMap.h. The first two on the game thread, the others on the draw thread, enhancedLampShadowBuffersGo on any.
#pragma once
#include <cstdint>

namespace dice { namespace hfe {

namespace dx9rend { struct EngineTexture; }

namespace geom {

/// Game thread, for each light of the list of this frame. `key` is the same for the same light in all frames. `out` gets the place from which the picture was taken and the number of its block; the
/// number is -1 while there is none. distance2 = to the camera, squared; the nearest lights come first.
void enhancedLampShadowOf(std::uintptr_t key, const float* position, float range, float distance2, float (&out)[4]);
/// Game thread, once per frame after the list was made: finds the next lamp and the walls round it.
void enhancedLampShadowFrame();

/// Draw thread, once per frame before the world is drawn. Leaves target, depth buffer and viewport as they were.
void enhancedLampShadowDraw();
/// Any thread, before the buffers of a still mesh are freed: work that nobody has drawn yet is thrown away.
void enhancedLampShadowBuffersGo();

/// Draw thread. The pictures and OBF2LampShadowParams (OpenBF2_LampShadow.hlsli); null and all zero while there is none.
const dx9rend::EngineTexture* enhancedLampShadow(float (&values)[4]);
/// Draw thread: lets the textures go (render path change, lost device).
void enhancedLampShadowRelease();

} } }
