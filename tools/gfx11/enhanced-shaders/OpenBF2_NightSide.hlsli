// OpenBF2: soldiers, vehicles and flags in the light of the lamps of a night level (openbf2.gfx.enhanced.nightShaders, both zips of 2026). Own code.
// Include after OpenBF2_ManyLightsApply.hlsli and OpenBF2_ThingShade.hlsli, inside `#if OBF2_SHARP_SUN && OBF2_SM5`. By day none of this does anything.
//
// By day the light list has short flashes, and the flat side of each triangle was good enough for them. At night the lamps are the main light, so round things need their round normal, as in the original game.
#ifndef OBF2_NIGHTSIDE_HLSLI
#define OBF2_NIGHTSIDE_HLSLI
#include "shaders/OpenBF2_ThingNormal.hlsli"

float3 obf2NightRay(float4 clip) { return float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw)); }
float3 obf2NightFlat(float3 ray)
{
	float3 n = cross(ddx(ray), ddy(ray));
	n *= rsqrt(max(dot(n, n), 1e-30));
	return dot(n, ray) > 0.0 ? -n : n;
}

// A normal of a normal map. toSun, toHalf = length 1, in the space of the texture; plain as in OpenBF2_ThingNormal.hlsli.
void OBF2_NightBumps(float4 clip, float3 normal, float3 plain, float3 toSun, float3 toHalf)
{
	float3 ray = obf2NightRay(clip), side = obf2NightFlat(ray);
	[branch] if (OBF2_IsNight())
	{
		float4 fine = obf2CarryNormal(normal, plain, toSun, 2.0 * dot(toSun, toHalf) * toHalf - toSun, -OBF2SunDirection.xyz, ray * rsqrt(max(dot(ray, ray), 1e-6)), side);
		obf2ThingRound = normalize(lerp(side, fine.xyz, fine.w));
	}
}

// The normal of the vertices, in the world. cloth: seen from both sides, and light comes through.
void OBF2_NightRound(float4 clip, float3 normal, bool cloth)
{
	float3 side = obf2NightFlat(obf2NightRay(clip));
	[branch] if (OBF2_IsNight())
	{
#ifdef OBF2_LAMP_CLOTH
		obf2LampOnlyStill = cloth;
#endif
		normal *= rsqrt(max(dot(normal, normal), 1e-6));
		float facing = dot(normal, side);
		if (cloth) { obf2ThingRound = facing < 0.0 ? -normal : normal; obf2LampThrough = OBF2_CLOTH_THROUGH; }
		else if (facing > 0.2) obf2ThingRound = normal;
	}
}
#endif
