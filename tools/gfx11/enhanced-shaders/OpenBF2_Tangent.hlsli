// Parts of a model that have no tangent. Own code. Include after OpenBF2_Tier.fxh, inside `#if OBF2_SM5`.
//
// A normal map needs two axes for each vertex: the tangent and, from it and the normal, the binormal = normalize(cross(tangent, normal)). Where the tangent is 0, or points along the normal, the cross product is 0.
// The old shader models of D3D9 make normalize(0) = 0, and the part is lit as if it had no bumps. Shader model 5 divides by 0: the result is no number, the light of the whole part is no number, and it is drawn black
// (rear drive wheel of the Type 95 on Dragon Valley, picture round of 2026-12-24). With this function such a part gets any tangent that stands on its normal. All other vertices keep theirs, bit for bit.
#ifndef OBF2_TANGENT_HLSLI
#define OBF2_TANGENT_HLSLI
float3 OBF2_TangentOf(float3 tangent, float3 normal)
{
	float3 side = cross(tangent, normal), across = cross(normal, abs(normal.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0));
	return dot(side, side) > 1e-6 ? tangent : across * rsqrt(max(dot(across, across), 1e-8));      // a comparison with something that is no number is false too
}
#endif
