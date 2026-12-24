// [CHOSEN, not recovered] Own feature, no part of the original game: the wake that a boat leaves on the water (openbf2.gfx.enhanced.waterWake, 2020 and up, off by default).
//
// The original game draws a wake with pictures from the effects of the boat; they stay. Here the renderer remembers where each boat went in the last seconds, and the water shader draws foam and
// two bow waves along that way (OpenBF2_WaterWake.hlsli). Only the look of the water changes: nothing here is read by the physics, the network or the server.
//
// Threads: enhancedWakeNote on every thread that draws objects; enhancedWake on the draw thread.
#pragma once

#include "../Math/Mat4.h"

namespace dice { namespace hfe { namespace geom {

struct MeshBounds;

/// One vehicle that is drawn. `mesh` tells vehicles apart, `body` is the place of the body and `box` its size there (null = unknown, it is left out). Vehicles that do not touch the water are left out.
void enhancedWakeNote(const void* mesh, const Mat4& body, const MeshBounds* box);

constexpr unsigned int kWakeBoats = 4, kWakePoints = 24;
constexpr unsigned int kWakeFloats = 4 * (2 + kWakeBoats * (2 + kWakePoints));
/// OBF2Wake of OpenBF2_WaterWake.hlsli for the boats that are nearest to the camera. All zero = no wake.
void enhancedWake(const float (&camera)[3], float (&out)[kWakeFloats]);

} } }
