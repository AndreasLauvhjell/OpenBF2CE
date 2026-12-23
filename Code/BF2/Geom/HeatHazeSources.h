// [CHOSEN, not recovered] Local heat haze sources (branch ce/feature/dx12-enhanced). Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md. Client only.
// Switch: openbf2.gfx.enhanced.heatHaze (default 0). Design: docs/bf2ce/dx12-enhanced.md
//
// CPU half of the haze: a short list of world-space haze sources (exhaust, fire, explosion, barrel) with a radius, a strength and a lifetime. Each frame
// `heatHazeConstants` projects them with the main view into up to 8 screen-space sources the post pass shader reads (openbf2_heathaze.fx). No source = no
// pass: the caller skips the pass and the scene copy when `heatHazeActive()` is false, so with the switch off the old path runs untouched.
//
// NOT HOOKED YET (needs the Ghidra check of the retail post-production step order, PostProductionFrameWork.cpp drawGasMask / renderFrame, and a source feed
// at the effect spawn point): the two call sites are written out in the design note.
#pragma once

namespace dice { namespace hfe { namespace geom {

// World position, radius in metres, strength 0..1, lifetime in seconds (<= 0: lives one frame, re-add every frame).
void heatHazeAddSource(float x, float y, float z, float radius, float strength, float lifetime);

bool heatHazeActive();    // switch on and at least one live source

struct HazeSourceGpu { float x, y, radius, strength; };   // screen uv 0..1, radius in screen heights, strength
// Fills `out` (up to `maxCount`) from the live sources seen by the current main view; returns the count. Sources behind the camera or off screen are dropped.
int heatHazeConstants(HazeSourceGpu* out, int maxCount);


// ---- Shock wave rings (openbf2.gfx.enhanced.shockwave, tier 2020 and up, big explosions only). Same file as the haze: one list, one lock, no new source file. ----
// World position, largest radius in metres, speed in m/s (the ring lives maxRadius / speed seconds), strength 0..1 at the start (fades out with the age).
void shockwaveAddSource(float x, float y, float z, float maxRadius, float speed, float strength);
bool shockwaveActive();   // switch on, DX layer active, at least one live ring
struct ShockRingGpu { float x, y, radius, strength, halfThickness; };   // screen uv 0..1, screen heights, 0..1, screen heights
// Fills `out` (up to `maxCount`) from the live rings seen by the current main view; returns the count.
int shockwaveConstants(ShockRingGpu* out, int maxCount);

} } }
