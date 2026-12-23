// OpenBF2: less flicker where two parts of a house, or two pieces of a fence, lie in each other (z-fighting), switch openbf2.gfx.enhanced.depthLift, tier 2020 and up. Own code.
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`, and after OpenBF2_Parallax.hlsli when the shader has both.
//
// A part that lies on a wall, or every second piece of a fence, gets a depth a little closer to the eye. Its place on the screen does not change. In the vertex shader and not as a depth bias of the pipeline: no other pipeline
// states, no work for each draw, and the shift can stop growing with the distance.
//
//   OBF2DepthLift      : per view.     x = shift of one layer in depth (0..1), 0 = off   y = metres from where the shift stays the same length   z = near plane x smallest shift in metres
//   OBF2HeightParams.w : per material. Layers above the wall (Geom/EnhancedDepthLift.cpp), 0 = a part that lies on nothing
//   ObjectSpaceCamPos.w: per object.   1 + step of an object that overlaps with an equal one (StaticMesh::m_depthStep); always 1 in the original game
#ifndef OBF2_DEPTHLIFT_HLSLI
#define OBF2_DEPTHLIFT_HLSLI

float4 OBF2DepthLift;
#ifndef OBF2_PARALLAX_HLSLI
float4 OBF2HeightParams;
#endif

// Take this from the z of a position on the screen (after the projection, before the division). w = its w, the distance in metres. object = ObjectSpaceCamPos.w
// Depth is 1 - near / distance, so a constant part of w is a shift that grows with the square of the distance, and s metres are near * s / w.
float OBF2_DepthLift(float w, float object)
{
	float metres = max(abs(w), 1.0);
	float past = min(OBF2DepthLift.y / metres, 1.0);
	return (OBF2HeightParams.w + max(object - 1.0, 0.0)) * (OBF2DepthLift.x * w * past * past + OBF2DepthLift.z / metres);
}

#endif
