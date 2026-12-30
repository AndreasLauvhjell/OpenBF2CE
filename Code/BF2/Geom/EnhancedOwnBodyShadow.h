// [CHOSEN, not recovered] dx12-enhanced, openbf2.gfx.enhanced.ownBodyShadow (default 0): in the first-person view the whole body of your own soldier throws a shadow into the pictures with soldiers
// and vehicles (EnhancedSunMap.h, thingShadows 1).
//
// The original game leaves the local soldier out of its sun pass. In the first-person view the soldier is also not a body: its geometry shows geom 0 (the arms) on the first-person skeleton, and the
// third-person skeleton and animation system do not run (BF2.exe 0x61F630). So the picture cannot take "the soldier" as it is. The game offers a stand-in instead (Game/Objects/Game/SoldierShadowProxy.cpp):
// its own geometry instances of body and kit, its own skeleton and its own animation systems. This file asks for it, and only draws what the game gives. Nothing is sent over the network, and nothing of
// the live soldier is written.
//
// Hands and weapon: the arms and the weapon of the first-person view stay out of the picture (openbf2.gfx.enhanced.ownHandShadow 0, XpLightManager.cpp lightManagerMovingCasters). The body does not shade
// them on the screen either: OBF2_ThingPictures (OpenBF2_SunMap.hlsli) reads no picture of things within 0.9 m of the camera and fades it in up to 1.4 m.
// A long barrel reaches farther than that, so while the stand-in is there the weapon reads no such picture at all (OBF2LodFade.w = 0 for its draws, BundledMeshDraw.cpp and RaShaderBM). It keeps the shadow
// map of the game for things, as the hands do.
//
// Threads: draw thread only (the shadow passes). The stand-in is kept up to date by the game thread.
#pragma once

namespace dice { namespace hfe { namespace geom {

/// Switch ownBodyShadow, and thingShadows and sunMap, which the picture needs.
bool enhancedOwnBodyShadowOn();
/// Draw thread. The picture with soldiers and vehicles of the last view is there, so it draws the stand-in: the sun pass of the game must not draw it a second time.
bool enhancedOwnBodyInThings();
/// Draw thread. Writes up to `capacity` geometries (body, kit) that stand in for `soldier` (a world::IObject*, the local soldier in the first-person view), and returns how many. 0 = switch off, no service
/// yet, not the local soldier or the pose is not ready; the stand-in is made ready within a few frames after the first call.
unsigned int enhancedOwnBodyGeometry(const void* soldier, void** out, unsigned int capacity);
/// Draw thread, once for each search for the things that throw a shadow: whether the stand-in was among them.
void enhancedNoteOwnBody(bool drawn);
/// Any thread. True = the body of your own soldier is in the pictures now, so your own weapon must not read them: the body would throw its shadow on a long barrel when the sun stands low behind you.
bool enhancedOwnBodyDrawn();

} } }
