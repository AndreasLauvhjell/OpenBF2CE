// OpenBF2 soft sun shadows (openbf2.gfx.enhanced.softShadows, off by default): the edge of a shadow is sharp where the thing stands on the ground and gets wider with the
// distance between the thing and the place where its shadow falls, as the sun is a disc and not a point. Own code from the published method (R. Fernando, "Percentage-Closer
// Soft Shadows", 2005). Include after RaCommon.fx or commonVertexLight.fx and OpenBF2_Tier.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
//   - Only the reading of the shadow map changes. What throws a shadow, the size of the map and its distance belong to the engine.
//   - The same amount of light is taken away as before: an edge gets as much lighter inside as it gets darker outside.
//   - For ground and houses. Vehicles and soldiers keep the original reading: they throw shadows on themselves, and a wide search would give them spots.
//
//   OBF2SoftShadowParams (Geom/EnhancedTextures.cpp, per view): x = strength (0 = off, 1 = normal), y = 1 / size of the shadow map, z, w = size of the view in pixels
#ifndef OBF2_SOFTSHADOW_HLSLI
#define OBF2_SOFTSHADOW_HLSLI

float4 OBF2SoftShadowParams;

// 0..1, different for neighbour pixels (Jimenez 2014, interleaved gradient noise)
float obf2ShadowTurn(float4 clip)
{
	float2 pixel = floor((clip.xy / clip.w * float2(0.5, -0.5) + 0.5) * OBF2SoftShadowParams.zw);
	return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

// Point k of n points that fill a disc of radius 1 evenly.
float2 obf2ShadowDisc(float k, float n, float turn)
{
	float2 d;
	sincos(k * 2.39996323 + turn * 6.28318531, d.y, d.x);
	return d * sqrt((k + 0.5) / n);
}

// Share of the sun that arrives: 1 = no shadow. at = the shadow coordinates that the original reads (xy / w = place in the map, z = depth, already with its margin).
// trap, ortho = the matrices that made them; the row vector is on the left. Only their directions are used, so the space of the object does not matter.
float OBF2_SoftShadow(sampler2D map, float4 at, float4x4 trap, float4x4 ortho, float4 clip)
{
	float2 uv = at.xy / at.w;
	float depth = saturate(at.z);
	float3 light = float3(ortho[0][2], ortho[1][2], ortho[2][2]);
	float perMetre = max(length(light), 1e-6);                      // depth of the map per metre along the light
	light /= perMetre;
	// Two directions across the light, one metre each, and what they are in the map. The map is a trapezoid: near the camera a metre covers more of it than far away.
	float3 a = normalize(cross(light, abs(light.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0))), b = cross(light, a);
	float3 cx = float3(trap[0][0], trap[1][0], trap[2][0]), cy = float3(trap[0][1], trap[1][1], trap[2][1]), cw = float3(trap[0][3], trap[1][3], trap[2][3]);
	float2 mapA = (float2(dot(a, cx), dot(a, cy)) - uv * dot(a, cw)) / at.w;
	float2 mapB = (float2(dot(b, cx), dot(b, cy)) - uv * dot(b, cw)) / at.w;
	float texelA = OBF2SoftShadowParams.y / max(length(mapA), 1e-6), texelB = OBF2SoftShadowParams.y / max(length(mapB), 1e-6);      // metres per texel
	float turn = obf2ShadowTurn(clip);

	// 1. How far away is what stands in the light?
	float widest = OBF2_SHADOW_WIDEST * OBF2SoftShadowParams.x;
	float2 reach = max(float2(widest, widest), float2(texelA, texelB));
	float gap = 0.0, found = 0.0;
	[loop] for (int s = 0; s < OBF2_SHADOW_SEARCH; ++s)
	{
		float2 d = obf2ShadowDisc(float(s), OBF2_SHADOW_SEARCH, turn) * reach;
		float limit = depth - length(d) * OBF2_SHADOW_CONE * perMetre;      // the surface itself can rise towards the light beside this place
		float stored = tex2Dlod(map, float4(uv + mapA * d.x + mapB * d.y, 0, 0)).r;
		if (stored < limit) { gap += depth - stored; found += 1.0; }
	}
	if (found < 0.5) return 1.0;

	// 2. The wider the gap, the softer. At least one texel, so that the steps of the map do not show.
	float soft = min(gap / found / perMetre * OBF2_SHADOW_SUN * OBF2SoftShadowParams.x, widest);
	reach = max(float2(soft, soft), float2(texelA, texelB));
	float lit = 0.0;
	[loop] for (int k = 0; k < OBF2_SHADOW_TAPS; ++k)
	{
		float2 d = obf2ShadowDisc(float(k), OBF2_SHADOW_TAPS, turn) * reach;
		lit += tex2Dlod(map, float4(uv + mapA * d.x + mapB * d.y, 0, 0)).r >= depth - length(d) * OBF2_SHADOW_CONE * perMetre ? 1.0 : 0.0;
	}
	return lit / OBF2_SHADOW_TAPS;
}

// The same for a surface that gets only the share `sun` of the sun: where there is none, nothing is looked for.
float OBF2_SoftShadowOf(float sun, sampler2D map, float4 at, float4x4 trap, float4x4 ortho, float4 clip)
{
	float lit = 1.0;
	[branch] if (sun > 0.004) lit = OBF2_SoftShadow(map, at, trap, ortho, clip);
	return lit;
}
#endif
