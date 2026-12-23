// [CHOSEN, not recovered] Own feature, no part of the original game: the ground under and beside a vehicle gets less light of the sky (openbf2.gfx.enhanced.vehicleShade, 2026 realistic, off by default).
//
// Under a grey sky there is no hard shadow, but a tank hides most of the sky from the ground beneath it and a good part of it from the ground beside it. The light maps know this for houses and walls. A
// vehicle moves, so nobody knew it there, and vehicles looked as if they floated (Daqing Oilfields, 2026-12-23). openbf2_bounce.fx works it out from the box round the body of the vehicle.
//
// Threads: enhancedVehicleShadeFrame on the game thread; enhancedVehicleShadeNote on every thread that draws objects; enhancedVehicleShades on the draw thread. The draw thread gets the list of the last
// frame that is complete.
#pragma once

#include "../Math/Mat4.h"

namespace dice { namespace hfe { namespace geom {

struct MeshBounds;

/// Once per frame of the main picture, before its objects are drawn: a new list begins.
void enhancedVehicleShadeFrame();

/// One vehicle that is drawn. `mesh` tells vehicles apart, because one can be drawn more than once in a frame; `body` is the place of the body and `box` its size there (null = unknown, it is left out).
void enhancedVehicleShadeNote(const void* mesh, const Mat4& body, const MeshBounds* box, float heightOverGround);

constexpr unsigned int kVehicleShades = 8;
constexpr unsigned int kVehicleShadeFloats = kVehicleShades * 12;
/// The vehicles that are nearest to the camera, twelve numbers each: middle of the box relative to the camera, half width / direction to its side, half height / direction to its front, half length.
/// Returns how many there are.
unsigned int enhancedVehicleShades(const float (&camera)[3], float (&out)[kVehicleShadeFloats]);

} } }
