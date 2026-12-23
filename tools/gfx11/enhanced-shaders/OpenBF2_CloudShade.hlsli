// OpenBF2 cloud shadows: large, soft, slowly moving light and dark areas in the SUN light. Own code. Include after OpenBF2_Tier.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// Every shader multiplies ONLY its sun part with the factor of this file: ground, roads, houses, trees, grass, vehicles, soldiers, decals.
//   - One place and one time give one factor, so a soldier always has the same shade as the ground he stands on.
//   - Where the baked light map or the shadow map says "shadow" (and inside houses) the sun part is 0, so nothing changes there. Sky light and lamps stay.
//   - The factor is 1 on average: as much area gets lighter as gets darker.
// No texture: the pattern is computed (two layers of value noise that repeat after 64 cells).
//
//   OBF2CloudParams (Geom/EnhancedTextures.cpp, set per view): x, y = wind offset in cells (x is 1 or more; 0 = off), z, w = metres the shadow moves per metre of height,
//   so the shade falls along the rays of the sun: a roof and the ground that would be in its line to the sun get the same cloud.
#ifndef OBF2_CLOUDSHADE_HLSLI
#define OBF2_CLOUDSHADE_HLSLI

float4 OBF2CloudParams;
#ifndef OBF2_CLIPTOWORLD
#define OBF2_CLIPTOWORLD
float4 OBF2ClipToWorld[3];     // see OpenBF2_ManyLightsApply.hlsli
#endif

// -1..1 for a grid point. Integer arithmetic, so vertex and pixel shaders and all graphics cards agree.
float obf2CloudPoint(int2 cell, int period)
{
	uint2 c = uint2(cell & (period - 1));
	uint h = c.x * 374761393u + c.y * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h = h ^ (h >> 16);
	return float(h & 0xffffu) * (2.0 / 65535.0) - 1.0;
}

float obf2CloudNoise(float2 p, int period)
{
	float2 base = floor(p), f = p - base;
	int2 c = int2(base);
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(obf2CloudPoint(c, period), obf2CloudPoint(c + int2(1, 0), period), f.x),
	            lerp(obf2CloudPoint(c + int2(0, 1), period), obf2CloudPoint(c + int2(1, 1), period), f.x), f.y);
}

// Factor for the sun light at a world position.
float OBF2_CloudShade(float3 worldPos)
{
	if (OBF2CloudParams.x < 0.5) return 1.0;
	float2 p = (worldPos.xz - OBF2CloudParams.zw * worldPos.y) / OBF2_CLOUD_SIZE + OBF2CloudParams.xy;
	// The second layer is turned by 45 degrees (and 1.4 times finer), so the pattern shows no straight rows. Whole numbers in the turn: it repeats after 64 cells too.
	float cover = 0.5 * obf2CloudNoise(p, 64) + 0.5 * obf2CloudNoise(float2(p.x + p.y, p.y - p.x), 64);
	return 1.0 + OBF2_CLOUD_SHADE * (1.0 - 2.0 * smoothstep(-OBF2_CLOUD_EDGE, OBF2_CLOUD_EDGE, cover));
}

// The same from the clip position (the interpolated one, or in a vertex shader the output position).
float OBF2_CloudShadeClip(float4 clip)
{
	if (OBF2CloudParams.x < 0.5) return 1.0;
	return OBF2_CloudShade(float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w,
	                              dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w));
}
#endif
