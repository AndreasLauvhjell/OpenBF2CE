// OpenBF2: sharp sun shadows of houses, walls, fences and palms on everything (switch openbf2.gfx.pimped.sunMap, "2026 realistic"). Own code from the published method (R. Fernando,
// "Percentage-Closer Soft Shadows", 2005). Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM && OBF2_SM5`.
//
// The picture comes from openbf2_sunmap.fx and Geom/PimpedSunMap.cpp: the still world round the camera, seen from the sun. It covers 192 m and holds no hills, no trees and bushes that the
// overgrowth placed, and nothing that moves. Those stay in the light maps of the level. The light maps also hold the shadows of the houses, but smeared: one texel of them is half a metre on
// the ground. So close to a shadow of this picture the smeared edge is taken out, and everywhere else the darker one of the two counts.
//
//   OBF2SunMapTexture   red = how far the light gets, 0..1 of the whole way
//   OBF2SunMap          [0], [1] = place in the picture (0..1) of a place in the world      [2] = its metres along the light
//                       [3] = 1 / texels on a side, metres per texel, metres of the whole way, 1 when there is a picture
#ifndef OBF2_SUNMAP_HLSLI
#define OBF2_SUNMAP_HLSLI
#ifndef OBF2_CLIPTOWORLD
#define OBF2_CLIPTOWORLD
float4 OBF2ClipToWorld[3];     // see OpenBF2_ManyLightsApply.hlsli
#endif

#define OBF2_SUNMAP_FADE float2(56.0, 68.0)      // metres from the camera, across the light. The second one is kHalf - kStep - 4 of PimpedSunMap.cpp: the picture is this old at most
#define OBF2_SUNMAP_DISC 0.00465                 // half the width of the sun, for each metre between the thing and the place where its shadow falls
#define OBF2_SUNMAP_WIDEST 3.5                   // texels: the softest edge

float4 OBF2SunMap[4];
texture OBF2SunMapTexture;
sampler OBF2SunMapSampler = sampler_state { Texture = (OBF2SunMapTexture); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

bool OBF2_SunMapOn() { return OBF2SunMap[3].w > 0.0; }

float3 OBF2_SunMapWorld(float4 clip)             // the place in the world, from the interpolated clip position
{
	return float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w, dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w);
}

float3 OBF2_SunMapNormal(float4 clip)            // direction of the triangle itself, towards the camera. Not inside a branch
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 n = cross(ddx(fromCam), ddy(fromCam));
	n *= rsqrt(max(dot(n, n), 1e-30));
	return dot(n, fromCam) > 0.0 ? -n : n;
}

// xy = place in texels, z = metres along the light
float3 obf2SunMapPlace(float3 world)
{
	float4 p = float4(world, 1.0);
	return float3(float2(dot(OBF2SunMap[0], p), dot(OBF2SunMap[1], p)) / OBF2SunMap[3].x, dot(OBF2SunMap[2], p));
}

// 1 = the picture counts here, 0 = beside it or too far from the camera
float obf2SunMapKnown(float2 at)
{
	float2 eye = obf2SunMapPlace(float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w)).xy;
	const float2 fade = OBF2_SUNMAP_FADE;
	float2 inside = min(at, 1.0 / OBF2SunMap[3].x - at) * OBF2SunMap[3].y;
	return OBF2SunMap[3].w * saturate((fade.y - length(at - eye) * OBF2SunMap[3].y) / (fade.y - fade.x)) * saturate(min(inside.x, inside.y) * 0.25);
}

// Metres between the surface and the thing in the light before it, seen through one texel. 0 or less: the light gets there. slope = metres along the light per texel, on the surface itself: a
// surface throws no shadow on itself. The texels farther out need a larger gap, or the floor would throw a shadow on the foot of the wall.
float obf2SunMapGap(float2 cell, float3 place, float2 slope, float lift, float cone)
{
	float2 off = cell + 0.5 - place.xy;
	float stored = tex2Dlod(OBF2SunMapSampler, float4((cell + 0.5) * OBF2SunMap[3].x, 0, 0)).r * OBF2SunMap[3].z;
	return place.z + dot(slope, off) - stored - lift - length(off) * OBF2SunMap[3].y * cone;
}

// Share of the sun, 0..1. The edge is sharp close to the thing and gets softer with the distance from it, as in nature.
float obf2SunMapShare(float3 place, float2 slope, float lift)
{
	const float2 ring[8] = { float2(3, 0), float2(2, 2), float2(0, 3), float2(-2, 2), float2(-3, 0), float2(-2, -2), float2(0, -3), float2(2, -2) };
	float2 middle = floor(place.xy);
	float gap = 0.0, found = 0.0;
	[loop] for (int s = 0; s < 17; ++s)          // the 9 texels round the place, then a ring round them
	{
		float2 off = s < 9 ? float2(s % 3 - 1, s / 3 - 1) : ring[max(s - 9, 0)];
		float g = obf2SunMapGap(middle + off, place, slope, lift, 1.0);
		if (g > 0.0) { gap += g; found += 1.0; }
	}
	if (found < 0.5) return 1.0;
	if (found > 16.5) return 0.0;
	// The mean over a square, by the part of each texel that lies in it. No pattern of dots, and no steps between the texels.
	float soft = clamp(gap / found * OBF2_SUNMAP_DISC / OBF2SunMap[3].y, 1.0, OBF2_SUNMAP_WIDEST);
	float2 low = place.xy - soft, high = place.xy + soft, first = floor(low);
	int count = int(ceil(2.0 * soft)) + 1;
	float lit = 0.0;
	[loop] for (int y = 0; y < count; ++y)
	{
		[loop] for (int x = 0; x < count; ++x)
		{
			float2 cell = first + float2(x, y);
			float2 part = saturate(min(high, cell + 1.0) - max(low, cell));
			lit += obf2SunMapGap(cell, place, slope, lift, 1.0) > 0.0 ? 0.0 : part.x * part.y;
		}
	}
	return saturate(lit / (4.0 * soft * soft));
}

// 1 = a shadow of the picture lies within about a metre, so a dark light map can be the smear of it
float obf2SunMapClose(float3 place, float2 slope)
{
	const float2 around[8] = { float2(0.5, 0), float2(0, 0.5), float2(-0.5, 0), float2(0, -0.5), float2(0.85, 0.85), float2(-0.85, 0.85), float2(-0.85, -0.85), float2(0.85, -0.85) };
	float found = 0.0;
	[loop] for (int s = 0; s < 8; ++s) found += obf2SunMapGap(floor(place.xy + around[s] / OBF2SunMap[3].y), place, slope, 0.05, 0.35) > 0.0 ? 1.0 : 0.0;
	return saturate(found);
}

// A light map holds 0.5 where the shadow has its edge. A third is enough here: the picture draws the edge.
float obf2SunMapUnsmear(float baked) { return max(baked, smoothstep(0.04, 0.35, baked)); }

// A surface of the still world. baked = share of the sun in the light map, n = its flat direction.
float OBF2_SunMapOver(float baked, float3 world, float3 n)
{
	if (OBF2SunMap[3].w <= 0.0) return baked;
	float3 place = obf2SunMapPlace(world);
	float known = obf2SunMapKnown(place.xy);
	[branch] if (known > 0.0 && baked > 0.04)
	{
		float whole = OBF2SunMap[3].y / OBF2SunMap[3].x;                                                         // metres from one side to the other
		float facing = dot(n, OBF2SunMap[2].xyz);                                                                 // below 0: it looks at the sun
		float tilt = min(facing, -0.1);
		float2 slope = facing < 0.0 ? float2(dot(n, OBF2SunMap[0].xyz), dot(n, OBF2SunMap[1].xyz)) * (whole * OBF2SunMap[3].y / -tilt) : float2(0.0, 0.0);
		float lift = facing < 0.0 ? 0.015 + 0.25 * length(slope) : 0.3;                                           // leaves and thin walls that are seen from their dark side
		float share = obf2SunMapShare(place, slope, lift);
		float limit = baked;
		[branch] if (facing < 0.0 && share > 0.0 && baked < 0.95) limit = lerp(baked, obf2SunMapUnsmear(baked), obf2SunMapClose(place, slope));
		baked = lerp(baked, limit * share, known);
	}
	return baked;
}

// A thing that is not in the picture itself: a soldier, a vehicle, a blade of grass. stock = share of the sun without the picture. witness = where a dark `stock` comes from (the ground under it),
// full = the most that the picture may lift it to.
float OBF2_SunMapThing(float stock, float3 world, float3 witness, float full)
{
	if (OBF2SunMap[3].w <= 0.0) return stock;
	float3 place = obf2SunMapPlace(world);
	float known = obf2SunMapKnown(place.xy);
	[branch] if (known > 0.0)
	{
		float share = obf2SunMapShare(place, float2(0.0, 0.0), 0.03);
		float limit = stock;
		[branch] if (share > 0.0 && stock < 0.95 * full) limit = lerp(stock, max(stock, full), obf2SunMapClose(obf2SunMapPlace(witness), float2(0.0, 0.0)));
		stock = lerp(stock, limit * share, known);
	}
	return stock;
}

// A place in the air (fog, dust), one read. x = 1: the sun gets there. y = how much x counts. toGround = metres along the light from the place down to the terrain. The light maps know only the
// terrain, and under a house that is dark, so they would close every window. Where the light meets a thing of the picture on its way to the terrain, the picture counts, else the light map:
// then a dark terrain comes from a hill or a tree.
float2 OBF2_SunMapAir(float3 world, float toGround)
{
	if (OBF2SunMap[3].w <= 0.0) return float2(1.0, 0.0);
	float3 place = obf2SunMapPlace(world);
	float stored = tex2Dlod(OBF2SunMapSampler, float4(place.xy * OBF2SunMap[3].x, 0, 0)).r * OBF2SunMap[3].z;
	return float2(stored > place.z ? 1.0 : 0.0, stored < place.z + toGround - 0.3 ? obf2SunMapKnown(place.xy) : 0.0);
}
#endif
