// [CHOSEN, not recovered] Local heat haze sources (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md. Client only.
// Switch: openbf2.gfx.enhanced.heatHaze (default 0). Design: docs/bf2ce/dx12-enhanced.md
//
// CPU half of the haze: a list of places with hot air in the world. Each one is a piece of a cone from `from` to `to`. There are two kinds:
//   heatHazeAddSource: lives for some seconds and rises (vehicles and fuel that explode, EffectFlashLights.cpp);
//   heatHazeSetSource: has a key and is set again in every frame (fires, hot barrels, exhaust). A new value replaces the old one. It fades out softly when nobody sets it any more.
// `heatHazeConstants` projects them and gives the shader (openbf2_heathaze.fx) the 8 that are the largest in the picture. No source = no pass.
//
// From tier 2020 on, without MSAA, the pass is drawn before the first person weapon and reads the depth of the scene, so walls in front hide the hot air
// (RendDX9/EnhancedDepthEffects.cpp). Else it is drawn after everything without depth (RendDX9/PostProductionFrameWork.cpp).
#pragma once

namespace dice { namespace hfe { namespace geom {

// World position, radius in metres, strength 0..1, lifetime in seconds (<= 0: lives one frame, re-add every frame).
void heatHazeAddSource(float x, float y, float z, float radius, float strength, float lifetime);

/// What makes the hot air: together with the key it names a source.
enum HazeKind { HazeFire = 1, HazeBarrel = 2, HazeExhaust = 3 };
/// from, to: places in the world; radius in metres at both ends; strength 0..1. ownView: the weapon in the hands of the player, drawn with its own field of view. Draw thread, in every frame.
void heatHazeSetSource(HazeKind kind, unsigned long long key, const float from[3], const float to[3], float radiusFrom, float radiusTo, float strength, bool ownView);

bool heatHazeActive();    // switch on and at least one live source

const int kHazeSources = 8;
struct HazeGpu
{
    float from[kHazeSources][4];      // place in the picture (0..1), radius in heights of the picture, distance along the view (-1 = always in front)
    float to[kHazeSources][4];
    float power[kHazeSources][4];     // x: strength 0..1, 0 = not used; y: 0..6.28, so that two sources do not move alike
};
/// The sources that the current main view sees; returns the count. handView: view-projection (row vectors) of the weapon in the hands, handScale = m[5] of its projection; 0 = it has none of its own.
int heatHazeConstants(HazeGpu& out, const float* handView, float handScale);


// ---- Shock waves of explosions (openbf2.gfx.enhanced.shockwave, tier 2020 and up). Same file as the haze: one list, one lock. ----
// A ball of dense air that grows as fast as that of a real charge: far above the speed of sound close to it, 340 m/s farther out. kilograms = explosive (TNT).
// Used only where the game gives no radius and damage for the explosion (shockwaveAddBlast). vehicle: the effect of a vehicle that explodes.
void shockwaveAddSource(float x, float y, float z, float kilograms, bool vehicle);
// The same from the radius (metres) and the damage of the explosion in the game: more of either makes the wave larger, stronger, clearer and longer. armour: a vehicle or other thing that explodes, not a weapon.
void shockwaveAddBlast(float x, float y, float z, float radius, float damage, bool armour);
bool shockwaveActive();   // switch on, DX layer active, at least one wave or its dust still to be seen
const int kShockBalls = 4;
struct ShockGpu
{
    float ball[kShockBalls][4];    // centre as the camera sees it (right, up, forward, metres), radius
    float wave[kShockBalls][4];    // strength (radians, 0 = not used), thickness of the wave, width of its front, cube root of the charge (below 0: without dust)
    float right[4], up[4];         // the axes x and y of the world as the camera sees them
};
// Fills `out` with the waves that the main view can see, the strongest first. Returns the count.
int shockwaveConstants(ShockGpu& out);

} } }
