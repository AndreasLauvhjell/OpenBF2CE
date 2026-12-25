// [CHOSEN, not recovered] A picture of the still world as the sun sees it (openbf2.gfx.enhanced.sunMap, off by default, only with the two zips of 2026).
//
// For each small square across the light of the sun it holds how far the light gets before it meets a house, a wall, a fence or a tree. A pixel that lies farther away than that is in the
// shade. Walls, floors, ground, soldiers, vehicles and weapons all read this one picture, so a shadow runs on over all of them, and the sun shines through a window onto the floor.
// With "2026 faithful" soldiers, vehicles, weapons and the fog do not read it: they keep the light of the original game.
//
// There are two pictures, side by side in one texture: a sharp one of 192 m round the camera and a coarse one of 768 m. The still world does not move, so they are not drawn anew in each frame:
// only when the camera has moved 24 m (96 m), and every 5 (30) seconds for things that were blown up or repaired. That work is spread: the game thread walks through the objects a few hundred at
// a time, and the draw thread draws those into another texture. When a picture is complete it is copied into the one that the shaders read.
//
// The trees and bushes of the overgrowth are in it too, in the sharp one with all their leaves and in the coarse one as the simple trees that the game draws far away. They do not move in the
// wind there.
//
// Not in the picture: hills and things that move. Hills stay in the light maps of the level, which the shaders still read. Soldiers and vehicles throw their shadow with the moving shadow map of
// the game, whose texels are a decimetre wide. With the switch thingShadows three more pictures take its place, made with the shadow passes of the game: one of 26 m with 0.6 cm for
// each texel and one of 128 m with 3 cm anew in each frame, and one of 819 m with 20 cm, only for vehicles, in each second frame.
//
// Threads: enhancedSunMapFrame on the game thread, all else on the draw thread. The game thread gives away pointers to vertex and index buffers. They are used by the draw of the same frame or
// dropped, as those of a frame packet; what frees a buffer waits for the draw first and then calls enhancedSunMapBuffersGo.
#pragma once

namespace dice { namespace hfe {

namespace dx9rend { struct EngineTexture; }

namespace geom {

/// Game thread, once per frame of the main picture, when its camera is set.
void enhancedSunMapFrame();
/// Draw thread, before the first view of a frame begins. That view decides where the pictures with soldiers and vehicles lie.
void enhancedSunMapBeginFrame();
/// Draw thread, once per frame before the world is drawn. Leaves target, depth buffer and viewport as they were.
void enhancedSunMapDraw();

/// Any thread, before the buffers of a still mesh are freed: work that nobody has drawn yet is thrown away, and the picture starts again.
void enhancedSunMapBuffersGo();

constexpr unsigned int kSunMapFloats = 88;
/// Draw thread. The picture and the values of OBF2SunMap (OpenBF2_SunMap.hlsli); null and all zero while there is none.
const dx9rend::EngineTexture* enhancedSunMap(float (&values)[kSunMapFloats]);
/// Draw thread, changes nothing: true when the shaders of this frame have the sharp picture of the still world and those of soldiers and vehicles.
bool enhancedSunMapWhole();

// Any thread: what the shadow maps of the original game need not draw, because the shaders of "2026 realistic" take the answer from here. As of the last view that the draw thread began, so one or two
// frames old. openbf2.perf.cache.oldshadows 0 = nothing. In "2026 faithful" and in the 2005 zip some shaders read the old maps everywhere: nothing there.
struct SunMapAnswers
{
    bool   houses = false;                         // both pictures of the still world are there: the old map with houses and trees (Dynamic Shadows High) can stay empty
    bool   things = false;                         // the pictures with soldiers and vehicles are there: ask enhancedSunMapAnswersThing for each of them
    double right[3], up[3], down[3], u, v;         // the middle one of those pictures, for the camera of the caller
    float  camera[3];
};
/// Uses the current view of the renderer.
SunMapAnswers enhancedSunMapAnswers();
/// True when no pixel in the shadow of this ball reads the old map: all of the shadow lies in the middle picture, and not within 2 m of the camera (hands, weapon, cockpit).
bool enhancedSunMapAnswersThing(const SunMapAnswers& answers, const float (&middle)[3], float radius);

/// Draw thread: lets the textures go (render path change, lost device).
void enhancedSunMapRelease();

} } }
