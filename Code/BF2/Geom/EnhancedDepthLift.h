// [CHOSEN, not recovered] Less flicker where two parts of a house, or two equal objects, lie in each other (openbf2.gfx.enhanced.depthLift). The shader side is OpenBF2_DepthLift.hlsli.
//
// The original houses have thin parts (window frames, signs, dirt on a wall) a few millimetres in front of a wall, or exactly in it. A 24-bit depth buffer cannot tell them apart from some
// distance on, and the picture flickers. A study of all static meshes found the parts. Three repairs, all in the list EnhancedDepthLift.inl:
//   - A material that lies on another one is drawn a little closer to the eye, in depth only: nothing moves on the screen.
//   - The same for single triangles that lie on others of the same material.
//   - Triangles that others cover completely are not drawn.
// The number of layers and a distance limit stand in the vertices, so there are no more draw calls and no other pipeline states. Pieces of a fence, a wall or a rail also overlap with the next
// piece: every second piece is drawn closer. Two other objects that stand in each other are left alone.
#pragma once
#include <string>

namespace dice { namespace hfe { namespace geom {

// Changes one material of a mesh just after it is read, before LODs are left out, equal materials are joined and the vertex buffers are made. geom, lod and material count from 0 as in the file.
// indices: of this material, counted from vertices. vertices: the first vertex of the material as in the file. Marks raised triangles in the byte of the mirrored texture:
// bit 0 = mirrored (retail), bits 1-3 = layers, bits 4-7 = limit in tens of metres. OpenBF2_DepthLift.hlsli reads them. Returns the number of triangles that changed; 0 when the switch is off,
// so load the level again after switching it on. Any thread, no Direct3D call. Do not call it for roads, plants and water: Pos.w means something else there.
unsigned int enhancedDepthLiftTriangles(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material,
                                        unsigned short* indices, unsigned int indexCount, unsigned char* vertices, unsigned int vertexCount, unsigned int stride);

// Finds the still objects that overlap with an object of the same mesh, or of the same family (rails, walls, fences), and gives them different steps (StaticMesh::m_depthStep). Game thread, once per frame, before the objects are drawn.
// The work is spread over the first frames of a level; later it only looks for new objects now and then. Not on night maps and Special Forces maps.
// Road models (runways, helipads, crossings) that lie a little under the ground of the map are found here too: see enhancedRoadRaise.
void enhancedDepthStepsFrame();

// Metres that a road model must be drawn higher. The runway of the MEC airfield on Operation Clean Sweep stands 5 cm lower than the ground was made under it, so the ground came through in spots.
// step = StaticMesh::m_depthStep, which counts half centimetres for a road model. Only the picture is raised: soldiers and wheels stand on the ground. 0 with the switch off and with the 2005 shaders. Any thread.
float enhancedRoadRaise(unsigned char step);

// OBF2DepthLift for this frame; zeros = switch off.
void enhancedDepthLift(float (&values)[4]);

} } }
