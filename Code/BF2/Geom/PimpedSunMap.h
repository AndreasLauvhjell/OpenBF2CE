// [CHOSEN, not recovered] A picture of the still world as the sun sees it (openbf2.gfx.pimped.sunMap, off by default, only with the zip "2026 realistic").
//
// For each small square across the light of the sun it holds how far the light gets before it meets a house, a wall, a fence or a palm. A pixel that lies farther away than that is in the
// shade. Walls, floors, ground, soldiers, vehicles and weapons all read this one picture, so a shadow runs on over all of them, and the sun shines through a window onto the floor.
//
// The still world does not move, so the picture is not drawn anew in each frame. It covers 192 m round the camera and is made again when the camera has moved 24 m, and every 5 seconds for
// things that were blown up or repaired. That work is spread: the game thread walks through the objects a few hundred at a time, and the draw thread draws those into a second picture that
// takes the place of the first one when it is complete.
//
// Not in the picture: hills, trees and bushes that the overgrowth places, things that move. Hills and overgrowth stay in the light maps of the level, which the shaders still read. Soldiers and
// vehicles throw their shadow with the moving shadow map of the game.
//
// Threads: pimpedSunMapFrame on the game thread, all else on the draw thread. The game thread gives away pointers to vertex and index buffers. They are used by the draw of the same frame or
// dropped, as those of a frame packet; what frees a buffer waits for the draw first.
#pragma once

namespace dice { namespace hfe {

namespace dx9rend { struct EngineTexture; }

namespace geom {

/// Game thread, once per frame of the main picture, when its camera is set.
void pimpedSunMapFrame();
/// Draw thread, once per frame before the world is drawn. Leaves target, depth buffer and viewport as they were.
void pimpedSunMapDraw();

constexpr unsigned int kSunMapFloats = 16;
/// Draw thread. The picture and the values of OBF2SunMap (OpenBF2_SunMap.hlsli); null and all zero while there is none.
const dx9rend::EngineTexture* pimpedSunMap(float (&values)[kSunMapFloats]);
/// Draw thread: lets the textures go (render path change, lost device).
void pimpedSunMapRelease();

} } }
