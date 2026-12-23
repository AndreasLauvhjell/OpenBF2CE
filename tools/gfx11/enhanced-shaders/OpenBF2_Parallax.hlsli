// OpenBF2: depth in flat walls from a height map (parallax occlusion mapping), switch openbf2.gfx.pimped.parallax, tier 2020 and up. Own code after the published method
// (Tatarchuk 2006; Policarpo and Oliveira 2006): a ray from the eye goes through the height map in small steps, and the first point under the surface is the one that is seen.
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// What it does not change: the triangles, the depth, the outline and the collision. So nobody is hidden or shown by it. The surface of the triangle is the flat part of the wall, so
// the flat part keeps its place, high parts come out and low parts go in. The flat part is the mean height, read from the smallest level of the height map (measured in the first 12 maps:
// mean and most frequent value are 0.02 apart or less, at 0.46 to 0.68). For the heights of the original game it is 0.5, their own design (bias = -0.5 * scale).
//
//   OBF2ParallaxParams : per view.     x = strength, 0 = off
//   OBF2HeightParams   : per material. x, y = full height of the relief in texture coordinates (u, v; not the same on a long strip), z = 1 when OBF2HeightMap belongs to this material
//   OBF2HeightMap      : <normal map>_h.dds, height in the alpha channel, white = high. Never read without the flag
// The ground (define OBF2_PARALLAX_GROUND before the include) has the same three for its near detail map, set for each layer that is drawn: OBF2GroundHeightMap, OBF2GroundHeightParams.
#ifndef OBF2_PARALLAX_HLSLI
#define OBF2_PARALLAX_HLSLI

float4 OBF2ParallaxParams;
#ifndef OBF2_PARALLAX_GROUND
float4 OBF2HeightParams;
texture OBF2HeightMap;
sampler OBF2HeightMapSampler = sampler_state { Texture = (OBF2HeightMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };

// How far the texture coordinates move. full = full height in texture coordinates, flatPart = height of the flat part of the wall (0..1), eye = direction to the eye in tangent space
// (length 1, z out of the wall), dx and dy = ddx and ddy of uv.
float2 OBF2_ParallaxShift(sampler2D heights, float2 uv, float2 dx, float2 dy, float2 full, float flatPart, float3 eye)
{
	// The relief in pixels when it is seen from the side. Under one pixel there is nothing to see, so it fades out with the distance by itself, at every resolution.
	// Measured in heights of the relief, not in texture coordinates: most wall textures are strips of 256 x 2048, where one step in v is eight times longer than one in u.
	float across = length(dx / full), down = length(dy / full);              // size of the pixel on the wall, in heights of the relief
	float pixels = OBF2ParallaxParams.x / max(max(across, down), 1e-6);      // along the long side of the pixel, for the steps
	float fade = saturate((OBF2ParallaxParams.x / max(min(across, down), 1e-6) - 1.0) * 0.5);      // the short side: a flat view alone does not make the relief smaller
	if (fade <= 0.0) return float2(0.0, 0.0);
	// From the bottom of the relief to its top the ray moves this far towards the eye. The limit on z keeps flat angles calm.
	float2 slant = eye.xy * float2(1.0, -1.0) / max(eye.z, OBF2_PARALLAX_FLATTEST) * fade;
	float2 way = slant * full * OBF2ParallaxParams.x;
	// One step is about 0.7 pixel: more steps than that cannot be seen. (1.4 pixels moved the edges of bricks by up to one pixel, offline test.)
	float steps = clamp(ceil(length(slant) * pixels * 1.4), 4.0, OBF2_PARALLAX_STEPS);
	float size = 1.0 / steps, h = 1.0, gapBefore = 0.0;
	[loop] for (int i = 0; i <= OBF2_PARALLAX_STEPS; ++i)
	{
		float gap = tex2Dgrad(heights, uv + way * (h - flatPart), dx, dy).a - h;      // above 0 = the ray is inside the wall
		if (gap >= 0.0 || h <= 0.0)
		{
			if (i > 0 && gap > 0.0) h += size * gap / (gap - gapBefore);              // straight line between the last two points
			break;
		}
		gapBefore = gap;
		h = max(h - size, 0.0);
	}
	return way * (saturate(h) - flatPart);
}

// The same move for another set of texture coordinates on the same wall (base colour, dirt, cracks). The move is written as steps on the screen: shift = a * dx + b * dy.
float2 OBF2_ParallaxFollow(float2 shift, float2 dx, float2 dy, float2 otherDx, float2 otherDy)
{
	float det = dx.x * dy.y - dx.y * dy.x;
	if (abs(det) < 1e-14) return float2(0.0, 0.0);
	float2 ab = float2(shift.x * dy.y - shift.y * dy.x, dx.x * shift.y - dx.y * shift.x) / det;
	return dot(ab, ab) < 4096.0 ? ab.x * otherDx + ab.y * otherDy : float2(0.0, 0.0);      // never more than 64 pixels
}
#else
float4 OBF2GroundHeightParams : OBF2GROUNDHEIGHTPARAMS;
texture OBF2GroundHeightMap : OBF2GROUNDHEIGHTMAP;
sampler OBF2GroundHeightSampler = sampler_state { Texture = (OBF2GroundHeightMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };

// The height through the same three samples as the colour of the ground (obf2HexGrid), so each stone has its own height.
float obf2GroundHeight(float2 uv, float2 dx, float2 dy, float3 w, float2 o1, float2 o2, float2 o3)
{
	float h = 0.0;
	[branch] if (w.x > 0.02) h += tex2Dgrad(OBF2GroundHeightSampler, uv + o1, dx, dy).a * w.x;
	[branch] if (w.y > 0.02) h += tex2Dgrad(OBF2GroundHeightSampler, uv + o2, dx, dy).a * w.y;
	[branch] if (w.z > 0.02) h += tex2Dgrad(OBF2GroundHeightSampler, uv + o3, dx, dy).a * w.z;
	return h;
}

// As OBF2_ParallaxShift. eye = direction to the eye in the world, axis = sign of the texture axes against the world x and z axes, normal = of the ground. The map lies on the world from
// above, so the height goes straight up, and on a slope the ray meets the ground after a longer or shorter way.
float2 OBF2_ParallaxShiftGround(float2 uv, float2 dx, float2 dy, float3 w, float2 o1, float2 o2, float2 o3, float3 eye, float2 axis, float3 normal)
{
	float2 full = OBF2GroundHeightParams.xy;
	float across = length(dx / full), down = length(dy / full);              // size of the pixel on the wall, in heights of the relief
	float pixels = OBF2ParallaxParams.x / max(max(across, down), 1e-6);      // along the long side of the pixel, for the steps
	// Between the short and the long side: ground is seen flat, and a pixel that is longer than a stone would flicker when the camera moves. For 8 cm of height and standing eyes: full
	// depth up to about 13 m, none from about 28 m.
	float fade = saturate((OBF2ParallaxParams.x / max(sqrt(across * down), 1e-6) - 1.0) * 0.5);
	if (fade <= 0.0) return float2(0.0, 0.0);
	float flatPart = tex2Dlod(OBF2GroundHeightSampler, float4(0.5, 0.5, 0.0, 15.0)).a;
	float up = dot(eye, normal) / max(normal.y, 0.25);
	float2 slant = eye.xz * axis / max(up, OBF2_PARALLAX_FLATTEST) * fade;
	float2 way = slant * full * OBF2ParallaxParams.x;
	float steps = clamp(ceil(length(slant) * pixels * 1.4), 4.0, OBF2_PARALLAX_GROUND_STEPS);
	float size = 1.0 / steps, h = 1.0, gapBefore = 0.0;
	[loop] for (int i = 0; i <= OBF2_PARALLAX_GROUND_STEPS; ++i)
	{
		float gap = obf2GroundHeight(uv + way * (h - flatPart), dx, dy, w, o1, o2, o3) - h;
		if (gap >= 0.0 || h <= 0.0)
		{
			if (i > 0 && gap > 0.0) h += size * gap / (gap - gapBefore);
			break;
		}
		gapBefore = gap;
		h = max(h - size, 0.0);
	}
	return way * (saturate(h) - flatPart);
}
#endif
#endif
