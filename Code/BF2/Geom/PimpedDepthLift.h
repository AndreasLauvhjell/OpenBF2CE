// [CHOSEN, not recovered] Less flicker where two parts of a house lie on each other (openbf2.gfx.pimped.depthLift). The shader side is OpenBF2_DepthLift.hlsli.
//
// The original houses have thin parts (window frames, signs, dirt on a wall) a few millimetres in front of a wall, or exactly in it. A 24-bit depth buffer cannot tell them apart from some
// distance on, and the picture flickers. A study of all static meshes found 333 materials that lie on another material. The vertex shader draws them a little closer to the eye, in depth only:
// nothing moves on the screen. Two parts inside one material cannot be told apart in this way.
#pragma once
#include <string>

namespace dice { namespace hfe { namespace geom {

// How many layers this material lies above the wall: 0 (nearly always), 1 or 2. geom, lod and material count from 0 as in the file of the mesh, before LODs are left out and equal materials are
// joined. 0 for all when the switch is off, so load the level again after switching it on. Any thread, no Direct3D call.
float pimpedDepthLayers(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material);

// OBF2DepthLift for this frame; zeros = switch off.
void pimpedDepthLift(float (&values)[4]);

} } }
