// OpenBF2: depth in flat walls from a height map (parallax occlusion mapping), switch openbf2.gfx.enhanced.parallax, tier 2020 and up. Own code after the published method
// (Tatarchuk 2006; Policarpo and Oliveira 2006): a ray from the eye goes through the height map in small steps, and the first point under the surface is the one that is seen.
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// What it does not change: the triangles, the depth, the outline and the collision. So nobody is hidden or shown by it. The surface of the triangle is the flat part of the wall, so
// the flat part keeps its place, high parts come out and low parts go in. The flat part is the mean height, read from the smallest level of the height map (measured in the first 12 maps:
// mean and most frequent value are 0.02 apart or less, at 0.46 to 0.68). For the heights of the original game it is 0.5, their own design (bias = -0.5 * scale).
//
//   OBF2ParallaxParams : per view.     x = strength, 0 = off   y = how dark the small shadows of the relief are and how dark its joints are (0..1, "2026 realistic" only), 0 = none
//   OBF2HeightParams   : per material. x, y = full height of the relief in texture coordinates (u, v; not the same on a long strip), z = 1 when OBF2HeightMap belongs to this material (walls: above 1 = made deeper than the map)
//   OBF2HeightMap      : <normal map>_h.dds, height in the alpha channel, white = high, open sky in the green channel (0 = not in the file). Never read without the flag
// The ground (define OBF2_PARALLAX_GROUND before the include) has the same three for its near detail map, set for each layer that is drawn: OBF2GroundHeightMap, OBF2GroundHeightParams.
#ifndef OBF2_PARALLAX_HLSLI
#define OBF2_PARALLAX_HLSLI

float4 OBF2ParallaxParams;
#if OBF2_REALISM
// Open sky over a point of the relief from the green channel of the height map, for the depth that the switch parallaxStrength gives it, with the light that the sides of the hole throw on. The map holds
// it for the true depth, d deep in the middle of a hole: green = 1 / (1 + d * d). 0 in the map = not in the file.
static float obf2Deeper = 1.0;      // walls: how much deeper this material is than its map says (sandbags)
float obf2OpenOf(float green)
{
	float deeper = OBF2ParallaxParams.x * obf2Deeper;
	float open = 1.0 / (1.0 + deeper * deeper * (1.0 / max(green, 0.02) - 1.0));
	return lerp(1.0, open / (0.65 + 0.35 * open), OBF2ParallaxParams.y);
}
#endif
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
	[branch] if (flatPart < 0.0) flatPart = tex2Dlod(heights, float4(0.5, 0.5, 0.0, 15.0)).a;      // below 0: read it here, where the relief shows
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

#if OBF2_REALISM
static float obf2HeightHere = -1.0;     // height that OBF2_ParallaxSky has read last
// How much of the sun reaches a point of the relief, 1 = all: from the point a ray goes towards the sun, up to the top of the relief. Where the relief is higher than the ray, there is shade.
// uv = the coordinates after the move, sun = direction to the sun in tangent space, the rest as above.
// start = height at uv, below 0 = not known.
float OBF2_ParallaxSunFrom(sampler2D heights, float2 uv, float2 dx, float2 dy, float2 full, float3 sun, float start)
{
	if (OBF2ParallaxParams.y <= 0.0 || sun.z <= 0.0) return 1.0;                                            // the wall looks away from the sun: it has no sun light anyway
	float fade = saturate((OBF2ParallaxParams.x / max(min(length(dx / full), length(dy / full)), 1e-6) - 1.0) * 0.5);
	[branch] if (fade <= 0.0) return 1.0;
	float2 way = sun.xy * float2(1.0, -1.0) / max(sun.z, OBF2_PARALLAX_SUN_FLATTEST) * full * OBF2ParallaxParams.x;       // of the ray, from the bottom of the relief to its top
	float shade = 0.0;
	[branch] if (start < 0.0) start = tex2Dgrad(heights, uv, dx, dy).a;
	[loop] for (int i = 1; i <= OBF2_PARALLAX_SUN_STEPS; ++i)
	{
		float up = (1.0 - start) * (float(i) - 0.5) / OBF2_PARALLAX_SUN_STEPS;                               // height over the point
		if (0.98 - start - up <= shade) break;                                    // not even the highest point (1) can give more shade from here on
		float over = tex2Dgrad(heights, uv + way * up, dx, dy).a - start - up;                                // how far the relief stands over the ray
		shade = max(shade, over - 0.02);
		if (shade * OBF2_PARALLAX_SUN_EDGE >= 1.0) break;                         // full shade already
	}
	return 1.0 - saturate(shade * OBF2_PARALLAX_SUN_EDGE) * fade * OBF2ParallaxParams.y;
}

float OBF2_ParallaxSun(sampler2D heights, float2 uv, float2 dx, float2 dy, float2 full, float3 sun) { return OBF2_ParallaxSunFrom(heights, uv, dx, dy, full, sun, -1.0); }

// How much light of the sky and of the surroundings reaches a point of the relief, 1 = as much as the flat wall: a point that lies lower than the wall round it sees less. This is what
// makes the joints of a wall dark that is seen straight on or that stands in the shade, where the move and the sun show nothing.
// `around` = mean height of an area about two heights of the relief wide, from a smaller level of the map: the same area at every distance. d deep in the middle of it, the open part of the sky
// is about 1 / (1 + d * d) (light by the cosine), with d in widths of the hole. A height map with the open sky in its green channel needs none of this.
float OBF2_ParallaxSky(sampler2D heights, float2 uv, float2 dx, float2 dy, float2 full)
{
	if (OBF2ParallaxParams.y <= 0.0) return 1.0;
	float2 here = tex2Dgrad(heights, uv, dx, dy).ga;
	obf2HeightHere = here.y;
	[branch] if (here.x > 0.02) return obf2OpenOf(here.x);
	float fade = saturate((OBF2ParallaxParams.x / max(min(length(dx / full), length(dy / full)), 1e-6) - 1.0) * 0.5);
	[branch] if (fade <= 0.0) return 1.0;
	float around = tex2Dgrad(heights, uv, max(abs(dx), float2(2.0 * full.x, 0.0)), max(abs(dy), float2(0.0, 2.0 * full.y))).a;
	float deep = max(around - here.y, 0.0) * OBF2ParallaxParams.x * OBF2_PARALLAX_SKY;
	return lerp(1.0, 1.0 / (1.0 + deep * deep), fade * OBF2ParallaxParams.y);
}
#endif

// The same move for another set of texture coordinates on the same wall (base colour, dirt, cracks). The move is written as steps on the screen: shift = a * dx + b * dy.
float2 OBF2_ParallaxFollow(float2 shift, float2 dx, float2 dy, float2 otherDx, float2 otherDy)
{
	float det = dx.x * dy.y - dx.y * dy.x;
	if (abs(det) < 1e-14) return float2(0.0, 0.0);
	float2 ab = float2(shift.x * dy.y - shift.y * dy.x, dx.x * shift.y - dx.y * shift.x) / det;
	return dot(ab, ab) < 4096.0 ? ab.x * otherDx + ab.y * otherDy : float2(0.0, 0.0);      // never more than 64 pixels
}

// Which way v runs on this triangle. 1 = as the vertices say, -1 = the other way. More than half of the static meshes with a normal map do not store it (the side of the binormal is 0 on each vertex), and where
// their texture is mirrored the vertices are wrong: 11 % of all walls and floors with a normal map (airstrips, stone walls, corrugated iron, one of the two rails). There the bumps were lit from the wrong
// side, and parallax looked at them from the wrong end. clip = the interpolated clip position, uv = the coordinates of the normal map, eye and light = in tangent space, length 1, toSun = in the world.
float OBF2_ParallaxSide(float4 clip, float2 uv, float3 eye, float3 light, float3 toSun)
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float2 dx = ddx(uv), dy = ddy(uv);
	float3 up = (dy.x * ddx(fromCam) - dx.x * ddy(fromCam)) * (dx.x * dy.y < dx.y * dy.x ? -1.0 : 1.0);      // against v
	up *= rsqrt(max(dot(up, up), 1e-30));
	float fits = light.y * dot(up, toSun) - eye.y * dot(up, fromCam) * rsqrt(max(dot(fromCam, fromCam), 1e-30));
	return fits < -0.3 * (eye.y * eye.y + light.y * light.y) ? -1.0 : 1.0;      // only where it is clear. No camera rows: 1
}

// Does the relief fit this triangle? 1 = yes, 0 = no. The maths above takes the axes of the vertices. Where a mesh is shaded round over a sharp corner (the short end of a wall of sandbags), these axes lean up to
// 45 degrees away from the flat triangle: the relief was pulled into long smears there, and its small shadows covered half of the end. A flat wall has the same numbers from both ways, so nothing changes on it.
// clip = the interpolated clip position, eye and light = in tangent space, length 1, toSun = in the world, zero = not known.
float OBF2_ParallaxFits(float4 clip, float3 eye, float3 light, float3 toSun)
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 n = cross(ddx(fromCam), ddy(fromCam));
	float size = dot(n, n);
	if (size < 1e-30) return 1.0;                                           // no camera rows
	n *= rsqrt(size) * (dot(n, fromCam) > 0.0 ? -1.0 : 1.0);
	float off = abs(eye.z + dot(n, fromCam) * rsqrt(max(dot(fromCam, fromCam), 1e-30)));
	if (dot(toSun, toSun) > 0.5) off = max(off, abs(light.z - dot(n, toSun)));
	return 1.0 - smoothstep(0.25, 0.50, off);                               // 0.25: a turn of about 15 degrees, seen from the side
}

// 1 = the relief is as high as something on a wall can be, 0 = its coordinates are squeezed so much on this triangle that it would be metres high (the detail picture on the meshes of far houses). The moves
// of such a relief carried the base picture along, see OBF2_CloseStretch. px, py = way in the world to the next pixel, dx, dy = ddx and ddy of uv, full = height of the relief in texture coordinates.
float OBF2_ParallaxSane(float3 px, float3 py, float2 dx, float2 dy, float2 full)
{
	float det = abs(dx.x * dy.y - dx.y * dy.x);
	if (det < 1e-14) return 0.0;
	float2 perUnit = float2(length(px * dy.y - py * dx.y), length(py * dx.x - px * dy.x)) / det;      // metres on the wall
	return 1.0 - smoothstep(0.6, 1.2, max(perUnit.x * abs(full.x), perUnit.y * abs(full.y)) * OBF2ParallaxParams.x);
}

// For a surface without tangents in its vertices (roads): the axes come from the picture itself. place = place relative to the camera, right and below = its ddx and ddy, dx and dy = ddx and ddy of uv, ratio = height of the relief / width
// of the tile. alongU, alongV, up = the axes of the tangent space of the functions above in the world (v goes down in it). full = height of the relief in texture coordinates, 0 = no axes here.
void OBF2_ParallaxAxes(float3 place, float3 right, float3 below, float2 dx, float2 dy, float ratio, out float3 alongU, out float3 alongV, out float3 up, out float2 full)
{
	float3 n = cross(right, below);
	float area = max(dot(n, n), 1e-24);
	float3 a = cross(below, n) / area, b = cross(n, right) / area;
	float3 gradU = a * dx.x + b * dy.x, gradV = a * dx.y + b * dy.y;         // texture coordinates per metre
	float perU = length(gradU), perV = length(gradV);
	up = n * (dot(n, place) > 0.0 ? -1.0 : 1.0) / sqrt(area);                 // to the side of the eye
	alongU = gradU / max(perU, 1e-6);
	alongV = -gradV / max(perV, 1e-6);
	float high = min(ratio / max(perU, 1e-6), OBF2_PARALLAX_ROAD_HIGHEST);     // metres. A road that is pulled wide does not get deeper holes
	full = perU > 1e-6 && perV > 1e-6 ? high * float2(perU, perV) : float2(0.0, 0.0);
}
#else
float4 OBF2GroundHeightParams : OBF2GROUNDHEIGHTPARAMS;
texture OBF2GroundHeightMap : OBF2GROUNDHEIGHTMAP;
sampler OBF2GroundHeightSampler = sampler_state { Texture = (OBF2GroundHeightMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = WRAP; AddressV = WRAP; };

#include "shaders/OpenBF2_CellTurn.hlsli"
// The height through the same three samples as the colour of the ground (obf2HexGrid), so each stone has its own height.
float obf2GroundHeight(float2 uv, float2 dx, float2 dy, float3 w, float2 o1, float2 o2, float2 o3)
{
	float h = 0.0;
	[branch] if (w.x > 0.0) h += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn1) + o1, obf2Turned(dx, obf2Turn1), obf2Turned(dy, obf2Turn1)).a * w.x;
	[branch] if (w.y > 0.0) h += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn2) + o2, obf2Turned(dx, obf2Turn2), obf2Turned(dy, obf2Turn2)).a * w.y;
	[branch] if (w.z > 0.0) h += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn3) + o3, obf2Turned(dx, obf2Turn3), obf2Turned(dy, obf2Turn3)).a * w.z;
	return h;
}

#if OBF2_REALISM
// The same with the green channel in x (see obf2OpenOf, 0 = not in the file) and the height in y
float2 obf2GroundOpenHeight(float2 uv, float2 dx, float2 dy, float3 w, float2 o1, float2 o2, float2 o3)
{
	float2 v = float2(0.0, 0.0);
	[branch] if (w.x > 0.0) v += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn1) + o1, obf2Turned(dx, obf2Turn1), obf2Turned(dy, obf2Turn1)).ga * w.x;
	[branch] if (w.y > 0.0) v += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn2) + o2, obf2Turned(dx, obf2Turn2), obf2Turned(dy, obf2Turn2)).ga * w.y;
	[branch] if (w.z > 0.0) v += tex2Dgrad(OBF2GroundHeightSampler, obf2Turned(uv, obf2Turn3) + o3, obf2Turned(dx, obf2Turn3), obf2Turned(dy, obf2Turn3)).ga * w.z;
	return v;
}
#endif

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

#if OBF2_REALISM
// As OBF2_ParallaxSun (x) and OBF2_ParallaxSky (y), for the ground. sun = direction to the sun in the world, sunHere = share of the sun that arrives (0 = no look for shadows).
float2 OBF2_ParallaxLightGround(float2 uv, float2 dx, float2 dy, float3 w, float2 o1, float2 o2, float2 o3, float3 sun, float2 axis, float3 normal, float sunHere)
{
	float2 full = OBF2GroundHeightParams.xy;
	float up = dot(sun, normal) / max(normal.y, 0.25);
	if (OBF2ParallaxParams.y <= 0.0) return float2(1.0, 1.0);
	float fade = saturate((OBF2ParallaxParams.x / max(sqrt(length(dx / full) * length(dy / full)), 1e-6) - 1.0) * 0.5);
	float2 here = obf2GroundOpenHeight(uv, dx, dy, w, o1, o2, o3);
	float green = here.x, sky = green > 0.02 ? obf2OpenOf(green) : 1.0;
	[branch] if (fade <= 0.0) return float2(1.0, sky);
	float2 way = sun.xz * axis / max(up, OBF2_PARALLAX_SUN_FLATTEST) * full * OBF2ParallaxParams.x;
	float start = here.y, shade = 0.0;
	[branch] if (green <= 0.02)
	{
		float around = obf2GroundHeight(uv, max(abs(dx), float2(2.0 * full.x, 0.0)), max(abs(dy), float2(0.0, 2.0 * full.y)), w, o1, o2, o3);
		float deep = max(around - start, 0.0) * OBF2ParallaxParams.x * OBF2_PARALLAX_SKY;
		sky = lerp(1.0, 1.0 / (1.0 + deep * deep), fade * OBF2ParallaxParams.y);
	}
	[branch] if (up <= 0.0 || sunHere <= 0.004) return float2(1.0, sky);
	[loop] for (int i = 1; i <= OBF2_PARALLAX_SUN_STEPS; ++i)
	{
		float rise = (1.0 - start) * (float(i) - 0.5) / OBF2_PARALLAX_SUN_STEPS;
		if (0.98 - start - rise <= shade) break;                                  // not even the highest point (1) can give more shade from here on
		shade = max(shade, obf2GroundHeight(uv + way * rise, dx, dy, w, o1, o2, o3) - start - rise - 0.02);
		if (shade * OBF2_PARALLAX_SOIL_EDGE >= 1.0) break;                        // full shade already
	}
	return float2(1.0 - saturate(shade * OBF2_PARALLAX_SOIL_EDGE) * fade * OBF2ParallaxParams.y * OBF2_PARALLAX_SOIL, sky);
}
#endif
#endif
#endif
