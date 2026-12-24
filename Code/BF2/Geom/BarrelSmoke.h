// [CHOSEN, not recovered] Own feature, no part of the original game: a thin line of smoke from the barrel of an overheated weapon (openbf2.gfx.enhanced.barrelSmoke, "2026 realistic", off by default).
// Written 2026-12-24, not built and not seen in the game. Client only.
//
// The original only stops the sound of the fire and plays the overheat sound (GenericFireArm::postFire). The game image notes the place of the muzzle and the heat of each hot weapon
// (Core/EnhancedFxEvents.h, noteBarrel; the heat haze may read the same places). Smoke starts when a weapon has overheated and gets thinner while it cools, for kLongest seconds at most.
#pragma once

namespace dice { namespace hfe { namespace geom {

const int kBarrelSmokes = 4;                 // the nearest ones to the camera
const int kBarrelPoints = 12;                // of one line of smoke
struct BarrelSmokeGpu
{
    float points[kBarrelSmokes * kBarrelPoints][4];      // place in the picture (0..1), radius in heights of the picture, distance along the view (-1 = always in front)
    float strength[kBarrelSmokes * kBarrelPoints][4];    // x: 0..1
    float bounds[kBarrelSmokes][4];                      // left, top, right, bottom in the picture; right < left = not used
};

/// Reads the notes of the game image and tells it if they are wanted. Hands the hot barrels to the heat haze (openbf2.gfx.enhanced.heatHazeBarrel). Once per frame, draw thread, before the haze.
void barrelSmokePump();
/// The lines that the current view sees. False when there is none: then no pass is drawn. worldView, handView: the view-projection matrices (row vectors) of the world and of the weapon
/// in the hands (0 = it has none of its own). tangent: of half the field of view up, of both. Draw thread.
bool barrelSmokeConstants(const float* worldView, const float* handView, float worldTangent, float handTangent, BarrelSmokeGpu& out);

const int kBarrelGlows = 4;
struct BarrelGlowGpu
{
    float muzzle[kBarrelGlows][4];           // seen from the camera: right, up, forward in metres; w = heat 0..1, 0 = not used
    float back[kBarrelGlows][4];             // the same for the place where the glow ends
};
/// Metal that glows (openbf2.gfx.enhanced.barrelGlow). own = true: only the weapon in the hands, else only the others. viewProjection (row vectors) and projection of that view. False when there is none. Draw thread.
bool barrelGlowConstants(bool own, const float* viewProjection, const float* projection, BarrelGlowGpu& out);

} } }
