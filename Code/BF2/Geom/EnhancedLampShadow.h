// [CHOSEN, not recovered] Shadows of the lamps of a level (openbf2.gfx.enhanced.lampShadow, off by default, only with the two zips of 2026). Without them a lamp lights the next room through the wall.
//
// The still world does not move and a lamp does not move, so each lamp gets its picture once and keeps it: for six sides, how far its light gets before it meets a house, a wall or a fence. The
// shaders compare that with the way to the pixel (OpenBF2_LampShadow.hlsli). All pictures lie in one texture, one block of 3 x 2 sides for each lamp.
//
// Lamps, fires and every other light that has stood at one place for a second get a picture, the nearest first, one at a time and spread over some frames. A light without a picture lights as
// before, but for the lamps of the map: see enhancedLampShadowOn. Explosions, shots, rockets and lights that move are too short or too fast to wait: see lampShadowQuick below. The pictures are made again one after the other, so a wall that was blown up lets the light through soon after.
// The ground is in the picture too, a little lower than it is (EnhancedLampGround.h). Trees and bushes of the overgrowth are in it, their leaves with holes.
//
// Soldiers and vehicles (openbf2.gfx.enhanced.lampShadowMoving): in each frame, the sides of a lamp that have one are drawn again with the shadow passes of the game and put together with the still
// picture, into blocks behind those of the lamps. The light list says for each side which picture counts, so a pixel reads no more than before, but for one texel of the list.
// Four lamps round a soldier give four shadows. As with the sun, the player's own soldier or vehicle has none while the view is that from inside.
//
// Explosions, shots, rockets, fires that begin (openbf2.gfx.enhanced.lampShadowQuick): such a light gets its whole picture in the very frame in which it is first seen, and a new one when it has moved
// 0.5 m. The list goes to the draw thread before the picture is made, so it says only which block will hold it; enhancedLampShadowLive looks whether it does. The objects near a light come from an
// index of the level by place, which is made anew every two seconds, some objects in each frame. A light that nobody can see gets none.
//
// Threads: as EnhancedSunMap.h. The first two on the game thread, the others on the draw thread, enhancedLampShadowBuffersGo on any.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { struct EngineTexture; class Effect; }
namespace world { class IObject; }
struct Mat4;

namespace geom {

/// What kind of light it is. quick = short, moving or just begun, and in the picture. fire = it burns in things that must not stop it. sway = metres that it may move to and fro and still be at one place.
/// lamp = a lamp of the map that looks along `axis`: its own shade, glass and bracket stop no light before it, the wall or the ceiling behind it does.
/// blast = an explosion: the vehicle, the wreck or the tank that it happens in does not stop it, but a hut round it does.
/// carried = it sits on a soldier or a vehicle, which does not stop it. axis, cosOuter = its cone; cosOuter -1 = it lights to all sides.
struct LampShadowWish { bool quick; bool fire; float sway; bool carried; float axis[3]; float cosOuter; bool lamp; bool blast; };
/// Game thread, for each light of the list of this frame. `key` is the same for the same light in all frames. `out` gets the place from which the picture was taken and the number of its block; the
/// number is -1 while there is none, -1.25 for a quick one that gets none (then it lights only what is near), -2 - block when only the draw thread can say it. distance2 = to the camera, squared; the nearest lights come first. Of the quick
/// ones, those asked for first come first.
void enhancedLampShadowOf(std::uintptr_t key, const float* position, float range, float distance2, float (&out)[4], const LampShadowWish& wish);
/// Game thread. 0 = no light gets a picture, else a number that is new when all pictures were thrown away (a new level, another size). While it is not 0, a lamp of the map whose number is still -1 leaves
/// its light to the light maps, or it would shine through the floor until its picture is there.
unsigned int enhancedLampShadowOn();
/// Game thread, once per frame after the list was made: finds the next lamp and the walls round it.
void enhancedLampShadowFrame();

/// Draw thread, once per frame before the world is drawn. Leaves target, depth buffer and viewport as they were.
void enhancedLampShadowDraw();
/// Any thread, before the buffers of a still mesh are freed: work that nobody has drawn yet is thrown away.
void enhancedLampShadowBuffersGo();

/// Draw thread. The pictures and OBF2LampShadowParams (OpenBF2_LampShadow.hlsli); null and all zero while there is none.
const dx9rend::EngineTexture* enhancedLampShadow(float (&values)[4]);
/// Draw thread, for each light that is sent to the shaders, also those without a picture. `shadow` = what enhancedLampShadowOf gave. True when things that move stand in the light: then `shadow` gets the mark for the shaders and
/// `live` the numbers of its sides. The serial is new when one of these answers can be new.
bool enhancedLampShadowLive(float (&shadow)[4], float (&live)[4]);
unsigned int enhancedLampShadowLiveSerial();
/// Draw thread: lets the textures go (render path change, lost device).
void enhancedLampShadowRelease();

/// A part of a soldier or a vehicle near the camera, and the shadow effect of the game for it. Only good until the draw of this frame has let the poses go.
/// root = the soldier or the vehicle that it is a part of.
struct MovingCaster { void* geometry; dx9rend::Effect* effect; float middle[3]; float radius; world::IObject* root; };
/// XpLightManager.cpp, draw thread, while the shadow maps are drawn: all of them within the shadow distance of the camera, or within `atLeast` metres when that is more.
/// own = also the player's own vehicle in the first-person view, and the arms and the weapon with openbf2.gfx.enhanced.ownHandShadow 1. Lamps leave all of it out, or it would darken the hands.
void lightManagerMovingCasters(std::vector<MovingCaster>& out, float atLeast = 0.0f, bool own = false);
/// ... true when the place lies in the box of the soldier or the vehicle, or within `round` metres of it. Without a box: within 0.6 of the radius of the part.
bool lightManagerInCaster(const MovingCaster& caster, const float (&place)[3], float round);
/// ... place and axes of the seat, turret or vehicle that the player sits in with the first-person view (rows: right, up, forward, place). False on foot and in the view from outside. Draw thread.
bool lightManagerOwnSeat(float (&place)[16], const void*& seat);
/// ManyLightsFeed.cpp: a soldier, not a vehicle. (XpLightManager.cpp has other names for some of the ids and cannot include Core/Ids.h.)
bool enhancedIsSoldier(const world::IObject& object);
/// ... draws their depth into the target, viewport and scissor rectangle that are set.
void lightManagerDrawCasters(const MovingCaster* const* casters, std::size_t count, const Mat4& view, const Mat4& projection);

} } }
