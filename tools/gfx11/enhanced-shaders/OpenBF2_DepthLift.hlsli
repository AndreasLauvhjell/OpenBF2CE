// OpenBF2: less flicker where two parts of a house, or two pieces of a fence, lie in each other (z-fighting), switch openbf2.gfx.enhanced.depthLift, tier 2020 and up. Own code.
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`, and after OpenBF2_Parallax.hlsli when the shader has both.
//
// A part that lies on a wall, or every second piece of a fence, gets a depth a little closer to the eye. Its place on the screen does not change. In the vertex shader and not as a depth bias of the pipeline: no other pipeline
// states, no work for each draw, and the shift can stop growing with the distance.
//
//   OBF2DepthLift      : per view.     x = shift of one layer in depth (0..1), 0 = off   y = metres from where the shift stays the same length   z = near plane x smallest shift in metres
//   Pos.w of a vertex  : 0 or 1 in the original game (1 = the texture is mirrored). Here + 2 * layers above the wall (0..7) + 16 * limit in tens of metres (Geom/EnhancedDepthLift.cpp).
//                        So a shader that reads the mirror flag must take the rest of the division by 2, in all tiers.
//   ObjectSpaceCamPos.w: per object.   1 + step of an object that overlaps with an equal one (StaticMesh::m_depthStep); always 1 in the original game
#ifndef OBF2_DEPTHLIFT_HLSLI
#define OBF2_DEPTHLIFT_HLSLI

float4 OBF2DepthLift;

// Take this from the z of a position on the screen (after the projection, before the division). w = its w, the distance in metres. object = ObjectSpaceCamPos.w. packed = Pos.w of the vertex
// Depth is 1 - near / distance, so a constant part of w is a shift that grows with the square of the distance, and s metres are near * s / w.
float OBF2_DepthLift(float w, float object, float packed)
{
	float metres = max(abs(w), 1.0);
	float code = floor(packed * 0.5 + 0.25);                 // without the mirror flag
	float tens = floor(code / 8.0);
	float layers = code - 8.0 * tens;
	float limit = tens > 0.5 ? min(tens * 10.0, OBF2DepthLift.y) : OBF2DepthLift.y;
	float2 past = min(float2(limit, OBF2DepthLift.y) / metres, 1.0);        // the part on the wall, the object
	return dot(float2(layers, max(object - 1.0, 0.0)), OBF2DepthLift.x * w * past * past + OBF2DepthLift.z / metres);
}

#endif
