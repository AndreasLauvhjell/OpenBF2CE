// [CHOSEN, not recovered] Less flicker where two parts of a house, or two equal objects, lie in each other (openbf2.gfx.enhanced.depthLift). The shader side is OpenBF2_DepthLift.hlsli.
//
// The original houses have thin parts (window frames, signs, dirt on a wall) a few millimetres in front of a wall, or exactly in it. A 24-bit depth buffer cannot tell them apart from some
// distance on, and the picture flickers. A study of all static meshes found 333 materials that lie on another material. Pieces of a fence, a wall or a rail also overlap with the next piece:
// both have the same depth there. The vertex shader draws the upper part, or every second piece, a little closer to the eye, in depth only: nothing moves on the screen.
// Two surfaces inside one material cannot be told apart in this way, and two different objects that stand in each other are left alone.
#pragma once
#include <string>

namespace dice { namespace hfe { namespace geom {

// How many layers this material lies above the wall: 0 (nearly always), 1 or 2. geom, lod and material count from 0 as in the file of the mesh, before LODs are left out and equal materials are
// joined. 0 for all when the switch is off, so load the level again after switching it on. Any thread, no Direct3D call.
float enhancedDepthLayers(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material);

// Finds the still objects that overlap with an object of the same mesh and gives them different steps (StaticMesh::m_depthStep). Game thread, once per frame, before the objects are drawn.
// The work is spread over the first frames of a level; later it only looks for new objects now and then. Not on night maps and Special Forces maps.
void enhancedDepthStepsFrame();

// OBF2DepthLift for this frame; zeros = switch off.
void enhancedDepthLift(float (&values)[4]);

} } }
