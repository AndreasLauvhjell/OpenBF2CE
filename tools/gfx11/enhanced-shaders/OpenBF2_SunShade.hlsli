// OpenBF2: the sun shadow map of a level, ray traced beforehand on its ground, houses and trees ("2026 realistic"). Own code. Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM && OBF2_SM5`.
// Set by the renderer (enhancedSunShade in Geom/EnhancedRealLight.cpp). A level without a file has SunShadeSize.w = 0.
//
//   SunShadeMap    x = share of the sun that reaches the ground, y = height where the shade ends (lowest height + range * y; in the sun it is 1 m under the ground)
//   SunShadePlace  x, y = lowest x and z of the map, z = 1 / metres per texel, w = lowest height
//   SunShadeSize   x = range of the heights, y, z = texels, w = 1 when there is a map
#ifndef OBF2_SUNSHADE_HLSLI
#define OBF2_SUNSHADE_HLSLI

float4 SunShadePlace : SUNSHADEPLACE;
float4 SunShadeSize  : SUNSHADESIZE;
texture SunShadeMap  : TEXLAYER5;
sampler SunShadeSampler = sampler_state { Texture = (SunShadeMap); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

float obf2SunShadeTexel(float2 texel, float height)
{
	float2 v = tex2Dlod(SunShadeSampler, float4((texel + 0.5) / SunShadeSize.yz, 0, 0)).xy;
	return height < SunShadePlace.w + SunShadeSize.x * v.y ? v.x : 1.0;
}

// Share of the sun (0 to 1) at a place in the world. Heights must not be mixed: each texel gives its own answer, and the four answers are mixed.
float OBF2_SunShadeAt(float3 place)
{
	float2 at = (place.xz - SunShadePlace.xy) * SunShadePlace.z - 0.5, low = floor(at), f = at - low;
	float2 a = float2(obf2SunShadeTexel(low, place.y), obf2SunShadeTexel(low + float2(1, 0), place.y));
	float2 b = float2(obf2SunShadeTexel(low + float2(0, 1), place.y), obf2SunShadeTexel(low + float2(1, 1), place.y));
	float2 row = lerp(a, b, f.y);
	return lerp(row.x, row.y, f.x);
}
#endif
