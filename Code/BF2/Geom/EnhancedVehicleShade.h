// [CHOSEN, not recovered] Own feature, no part of the original game: the ground under and beside a vehicle gets less light of the sky (openbf2.gfx.enhanced.vehicleShade, 2026 realistic, off by default).
//
// Under a grey sky there is no hard shadow, but a tank hides most of the sky from the ground beneath it and a good part of it from the ground beside it. The light maps know this for houses and walls. A
// vehicle moves, so nobody knew it there, and vehicles looked as if they floated (Daqing Oilfields, 2026-12-23). openbf2_bounce.fx works it out from the box round the body of the vehicle.
//
// Soldiers are in the same list, as an upright box, or as one that lies when they lie. The light of the sky only: the shadow of the sun comes from the shadow maps.
//
// One box is a poor picture of a jet, a trailer or a jeep: what counts is how high the bottom is over the ground, and how wide the body is there. So the body is cut across into four slabs when its mesh
// is loaded, each with its own width, bottom, top and the share of it that is filled (wings).
//
// Threads: enhancedVehicleShadeRead on any thread that loads; enhancedVehicleShadeFrame on the game thread; enhancedVehicleShadeNote on every thread that draws objects; enhancedVehicleShades on the draw thread. The draw thread gets the list of the last
// frame that is complete.
#pragma once

#include "../Math/Mat4.h"

#include <vector>

namespace dice { namespace hfe { namespace geom {

struct MeshBounds;

/// Once per frame of the main picture, before its objects are drawn: a new list begins.
void enhancedVehicleShadeFrame();

/// The body of a mesh that was loaded: `corners` = the triangles of its first part, three places each. `kind` tells meshes apart, it is never read.
void enhancedVehicleShadeRead(const void* kind, const std::vector<Vec3>& corners);

/// One vehicle that is drawn. `heightOverGround` in radii of the vehicle, as BundledMesh keeps it. `mesh` tells vehicles apart, because one can be drawn more than once in a frame, `kind` is the mesh that enhancedVehicleShadeRead got; `body` is the place of the
/// body and `box` its size there (null = unknown, it is left out). `underRoof`: the light comes from the side there, and a good part of it finds its way under the vehicle.
void enhancedVehicleShadeNote(const void* mesh, const void* kind, const Mat4& body, const MeshBounds* box, float heightOverGround, bool underRoof);

/// One soldier that is drawn: the places of the `count` bones that its picture uses, in the world, three numbers each.
void enhancedSoldierShadeNote(const void* mesh, const float* bones, unsigned int count);
/// True when soldiers are wanted: the caller need not collect the bones otherwise.
bool enhancedVehicleShadeOn();

constexpr unsigned int kNearVehicles = 12, kNearSoldiers = 20;
constexpr unsigned int kVehicleShades = kNearVehicles + kNearSoldiers;      // as VehicleShade in openbf2_bounce.fx
constexpr unsigned int kVehicleShadeFloats = kVehicleShades * 12;
constexpr unsigned int kVehicleSlabs = 4;
constexpr unsigned int kVehiclePartFloats = kNearVehicles * 4 * (kVehicleSlabs + 2);      // as VehicleParts in openbf2_bounce.fx
/// The vehicles and soldiers that are nearest to the camera, twelve numbers each: middle of the box relative to the camera, half width / direction to its side, half height / direction to its front, half length (below zero = a soldier).
/// `parts`: 24 numbers for each vehicle (they come first in the list), metres from the middle of its box: left, right, bottom and top of the four slabs from its back to its front / the three cuts between them, 1 = under a roof / the filled share of each.
/// Returns how many there are.
unsigned int enhancedVehicleShades(const float (&camera)[3], float (&out)[kVehicleShadeFloats], float (&parts)[kVehiclePartFloats]);

} } }
