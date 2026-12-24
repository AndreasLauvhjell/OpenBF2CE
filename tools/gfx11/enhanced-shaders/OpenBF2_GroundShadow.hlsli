// OpenBF2: sharp sun shadows of houses and trees on the ground, ray traced beforehand (switch openbf2.gfx.enhanced.groundShadows, both versions of 2026). Own code. Include after OpenBF2_Tier.fxh,
// inside `#if OBF2_SHARP_SUN`. Set by the renderer (enhancedGroundShadow in Geom/EnhancedRealLight.cpp). A level without a file has OBF2GroundShadow[1].z = 0.
//
//   OBF2GroundShadowMap   alpha = share of the sun that reaches the ground, mean over the texel (0.5 m or less), with smaller versions for the distance
//   OBF2GroundShadow      [0] = lowest x, lowest z, 1 / width and 1 / depth of the map in metres    [1] = texels in x and in z, 1 when there is a map
#ifndef OBF2_GROUNDSHADOW_HLSLI
#define OBF2_GROUNDSHADOW_HLSLI
#include "shaders/OpenBF2_SunMap.hlsli"

float4 OBF2GroundShadow[2];
texture OBF2GroundShadowMap;
sampler OBF2GroundShadowSampler = sampler_state { Texture = (OBF2GroundShadowMap); MinFilter = ANISOTROPIC; MagFilter = LINEAR; MipFilter = LINEAR; MaxAnisotropy = 8; AddressU = CLAMP; AddressV = CLAMP; };

float obf2GroundShadowTap(float2 texel) { return tex2Dlod(OBF2GroundShadowSampler, float4(texel / OBF2GroundShadow[1].xy, 0, 0)).a; }

// Catmull-Rom filter with 5 reads: sharper than the filter of the graphics card where one texel covers many pixels, and no steps along a slanting edge.
float obf2GroundShadowNear(float2 texel)
{
	float2 middle = floor(texel - 0.5) + 0.5, f = texel - middle;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2, p0 = middle - 1.0, p12 = middle + w2 / w12, p3 = middle + 2.0;
	float4 w = float4(w12.x * w0.y, w0.x * w12.y, w3.x * w12.y, w12.x * w3.y);
	float centre = w12.x * w12.y;
	float sum = obf2GroundShadowTap(p12) * centre + obf2GroundShadowTap(float2(p12.x, p0.y)) * w.x + obf2GroundShadowTap(float2(p0.x, p12.y)) * w.y
		+ obf2GroundShadowTap(float2(p3.x, p12.y)) * w.z + obf2GroundShadowTap(float2(p12.x, p3.y)) * w.w;
	return saturate(sum / (centre + w.x + w.y + w.z + w.w));
}

// Share of the sun at a place on the ground (x and z in the world). `there` = 0 without a map or beside it.
float OBF2_GroundShadowAt(float2 place, out float there)
{
	float2 uv = (place - OBF2GroundShadow[0].xy) * OBF2GroundShadow[0].zw;
	float2 dx = ddx(uv), dy = ddy(uv);
	float share = 1.0;
	there = OBF2GroundShadow[1].z * (all(abs(uv - 0.5) < 0.5) ? 1.0 : 0.0);
	[branch] if (there > 0.0)
	{
		float2 size = OBF2GroundShadow[1].xy;
		float fine = saturate(2.0 - 2.0 * max(length(dx * size), length(dy * size)));       // 1 = a pixel is smaller than half a texel, 0 = larger than one
		share = tex2Dgrad(OBF2GroundShadowSampler, uv, dx, dy).a;
		[branch] if (fine > 0.0) share = lerp(share, obf2GroundShadowNear(uv * size), fine);
	}
	return share;
}

// The ground. `baked` = green of the light map of the game: sun x slope of the ground, with the shadows in it. The slope is kept, only the shadows are made anew. Where the light map is dark, the
// slope comes from the normal of the ground. toSun = direction to the sun, clip = the interpolated clip position. The sun map (switch sunMap) comes on top.
float OBF2_GroundSun(float2 place, float3 normal, float3 toSun, float baked, float4 clip)
{
	float there;
	float share = OBF2_GroundShadowAt(place, there);
	float3 world = OBF2_SunMapWorld(clip), span = OBF2_SunMapSpan(world);
	normal = normalize(normal);
	float slope = saturate(dot(normal, toSun));
	float open = lerp(slope, baked, smoothstep(0.55, 0.85, baked / max(slope, 0.05)));
	float sun = there > 0.0 ? saturate(open * share) : baked;
	if (!OBF2_SunMapOn()) return sun;
	float full = max(max(slope, sun), 0.05);
	obf2SunMapSelf = 0.0;
	return full * OBF2_SunMapOver(sun / full, world, normal, span);
}

// Grass has no slope of its own: it only gets darker where the ground does. world = the place on the blade, so its top can stand in the sun while its foot is in the shade.
// lift = 1: `baked` comes from the light map, 0: from the moving shadows.
float OBF2_GrassSun(float3 world, float3 toSun, float baked, float lift)
{
	float there;
	float share = OBF2_GroundShadowAt(world.xz, there);
	return OBF2_SunMapThing(min(baked, share), world, world, lift * saturate(toSun.y) * smoothstep(0.04, 0.35, baked));
}
#endif
