// OpenBF2: slopes, hills and mountains far away keep a shape that the eye can read (switch openbf2.gfx.enhanced.farRelief). Own code. [CHOSEN, not recovered]
// Tier 2020 and up, Direct3D 11 and 12. Include after OpenBF2_Tier.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`. Used by the passes of the ground and by the hills round the level.
//
// What was missing: the light map of a level holds the slope of its height map, one place every 2 m, and that stays as it is. But in the distance the stones of the textures are smaller than a pixel, so a
// slope of soil or grass is one smooth colour. The hills round the level have no light at all, only the one that is painted into their colours.
//
// Here water has cut gullies into every steep slope. They run downhill, in three sizes (46, 21 and 10 metres), and each size turns with the one before it, so large gullies get branches. Each corner of a grid
// has a wave across the slope with its own start, and the waves of four corners are blended (the idea of Gabor noise, Lagae and others, SIGGRAPH 2009). No texture, so nothing comes back in rows.
//   * Only light: the ground keeps its shape, so feet, vehicles and shots stay right.
//   * The light changes with obf2SlopeLight: a gully has a bright and a dark side, and the mean stays. Checked on the height maps of five levels: 0.5 % at most.
//   * A size ends before it gets as small as three pixels, so nothing shimmers. Flat ground has none, and near the camera there is none: there the textures show the real stones.
#ifndef OBF2_FARRELIEF_HLSLI
#define OBF2_FARRELIEF_HLSLI

float4 OBF2SunDirection;                        // from the sun to the scene, world space (Geom/EnhancedTextures.cpp)
float4 OBF2GroundLook;                          // x = groundTiling, y = rockRelief, w = wetGround (OpenBF2_WetGround.hlsli)
                                                // z = 1: the far map of this level may be moved, and on top of it 2 * the whole number of 1/64 of farRelief
#if OBF2_TIER >= 2026
#include "shaders/OpenBF2_Night.hlsli"
#define OBF2_GROUND_WAY OBF2_NightWay(OBF2SunDirection.xyz)      // of the light, from its source to the ground
#else
#define OBF2_GROUND_WAY OBF2SunDirection.xyz
#endif
bool obf2FarMapMoves() { return frac(OBF2GroundLook.z * 0.5) > 0.25; }
float obf2FarStrength() { return floor(OBF2GroundLook.z * 0.5) / 64.0; }

// Light on a slope that the shape of the ground does not have. rise = metres of height for each metre along the ground. more.x = for the sun, more.y = for the sky, 1 = as before.
// most = the largest change of the sunlight, 0.5 = between half and one and a half. The light comes near it slowly. A hard limit (0 to 2.2 before 2026-12-24) made two colours out of a rough slope in a low sun, black
// and yellow like the skin of a zebra (Strike at Karkand, all steep ground).
float2 obf2SlopeLight(float3 normal, float3 rise, float most)
{
	rise -= normal * dot(rise, normal);
	rise /= 1.0 + 0.5 * length(rise);                                       // no needles: at most 63 degrees
	float3 toSun = -normalize(OBF2_GROUND_WAY);
	float more = -dot(rise, toSun) / max(dot(normal, toSun), 0.35);         // up and down slopes cancel: the mean light stays
	more /= 1.0 + abs(more) / most;
	// 4: a slope that the sun only touches (Mashtuur City, the gravel behind the fuel tanks) gets no hard black and white stripes, half of the light and shade at 7 degrees
	return float2(1.0 + more * saturate(dot(normal, toSun) * 4.0), clamp(1.0 - rise.y / (1.15 + normal.y), 0.5, 1.6));
}

// Start of the wave of a corner of the grid. Integer arithmetic, so all graphics cards agree.
float obf2GullyStart(int2 cell)
{
	uint2 c = uint2(cell & 255);
	uint h = c.x * 374761393u + c.y * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h = h ^ (h >> 16);
	return float(h & 0xffffu) * (6.2831853 / 65536.0);
}

// How much the gullies count here. rock = 1 on rock; soil and grass have softer ones.
float obf2FarShare(float3 world, float3 normal, float rock)
{
	float steep = length(normal.xz) / max(normal.y, 0.05);
	return obf2FarStrength() * smoothstep(OBF2_FAR_NEAR, OBF2_FAR_FULL, length(vCamerapos.xyz - world)) * smoothstep(OBF2_FAR_FLAT, OBF2_FAR_STEEP, steep) * lerp(OBF2_FAR_SOIL, 1.0, saturate(rock));
}

// xyz = metres that the gullies rise for each metre along the ground, w = light of the sky, 1 = as before: the bottom of a gully sees less of it. pixel = metres of a pixel along x and z.
float4 obf2FarRise(float3 world, float3 normal, float pixel, float share)
{
	float2 uphill = -normal.xz / max(normal.y, 0.05);
	float size = OBF2_FAR_SIZE, steep = OBF2_FAR_HEIGHT;
	float3 sum = float3(0.0, 0.0, 0.0);
	[unroll] for (int i = 0; i < 3; i++)
	{
		float2 across = float2(-uphill.y, uphill.x) * rsqrt(max(dot(uphill, uphill), 1e-8));
		float2 at = world.xz / (size * 1.3) + float2(17.3, 5.1) * float(i), corner = floor(at), f = at - corner, s = f * f * (3.0 - 2.0 * f);
		float4 share4 = float4((1.0 - s.x) * (1.0 - s.y), s.x * (1.0 - s.y), (1.0 - s.x) * s.y, s.x * s.y);
		int2 cell = int2(corner) + int2(31 * i, 0);
		float4 start = float4(obf2GullyStart(cell), obf2GullyStart(cell + int2(1, 0)), obf2GullyStart(cell + int2(0, 1)), obf2GullyStart(cell + int2(1, 1)));
		float turn = 6.2831853 * 1.3, here = dot(f, across);
		float4 waveSin, waveCos;
		sincos(turn * (here - float4(0.0, across.x, across.y, across.x + across.y)) + start, waveSin, waveCos);
		float2 wave = float2(dot(waveCos, share4), dot(waveSin, share4));
		wave /= max(length(wave), 0.35);                                    // waves that nearly cancel each other come back
		float keep = steep * saturate(2.0 - 6.0 * pixel / size);
		sum += float3(-across * wave.y, wave.x) * keep;
		uphill -= across * (wave.y * steep * OBF2_FAR_BRANCH);
		size *= 0.46;
		steep *= 0.8;
	}
	sum *= share;
	return float4(sum.x, 0.0, sum.y, 1.0 + OBF2_FAR_BOTTOM * sum.z);
}

// Light on the gullies: x for the sun, y for the sky, 1 = as before.
float2 OBF2_FarSlope(float3 world, float3 normal, float pixel, float rock)
{
	float2 slope = float2(1.0, 1.0);
	[branch] if (obf2FarStrength() > 0.0)
	{
		float share = obf2FarShare(world, normal, rock);
		[branch] if (share > 0.004)
		{
			float4 far4 = obf2FarRise(world, normal, pixel, share);
			slope = obf2SlopeLight(normal, far4.xyz, OBF2_FAR_MOST) * float2(1.0, far4.w);
		}
	}
	return slope;
}

// The hills round the level. Their light is painted into their colours, and nobody knows how much of it is sun: OBF2_FAR_RING_SUN of it where a slope looks at the sun, less where it looks away.
float OBF2_FarRing(float3 world, float3 normal, float pixel, float rock)
{
	float2 slope = OBF2_FarSlope(world, normal, pixel, rock);
	return lerp(slope.y, slope.x, OBF2_FAR_RING_SUN * saturate(2.0 * dot(normal, -normalize(OBF2_GROUND_WAY))));
}
#endif
