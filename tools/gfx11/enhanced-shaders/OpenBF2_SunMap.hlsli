// OpenBF2: sharp sun shadows of houses, walls, fences and trees on everything (switch openbf2.gfx.enhanced.sunMap, both versions of 2026). Own code from the published method (R. Fernando,
// "Percentage-Closer Soft Shadows", 2005). Include after OpenBF2_Tier.fxh, inside `#if OBF2_SHARP_SUN`.
//
// The pictures come from openbf2_sunmap.fx and Geom/EnhancedSunMap.cpp: the still world round the camera, seen from the sun. A sharp one of 192 m (5 cm for each texel) lies in the left half of the
// texture, a coarse one of 768 m (19 cm) in the right half. They hold no hills and nothing that moves. Hills stay in the light maps of the level. The light maps also hold the shadows of
// houses and trees, but smeared: one texel of them is half a metre on the ground. So close to a shadow of these pictures the smeared edge is taken out, and everywhere else the darker one of
// the two counts.
//
//   OBF2SunMapTexture   red = how far the light gets, 0..1 of the whole way. Below 0: the same, and a cable, a wire or a thin pole stops it (first two pictures)
//   OBF2SunMap          [0], [1] = place in the picture (0..1) of a place in the world      [2] = its metres along the light
//                       [3] = 1 / texels on a side, metres per texel, metres of the whole way, 1 when there is a picture (-1 = at night: only for OBF2_MoonShare)      [4] to [7] = the same for the coarse picture
//                       [8] to [19] = the same for three pictures with soldiers and vehicles, 0.6 cm, 3 cm and 20 cm for each texel (switch thingShadows). The third has vehicles only
//                       [20] = 1 / width and 1 / height of the texture, texels on a side of the first two pictures and of the others. The others lie below the first two: two side by side, then the third
//                       [21] = the small pictures of obf2SunMapFree: texel where they begin (x, y), texels on a side of the largest one, 1 when they are there (switch sunMapQuick).
//                              w + 2 or + 4: cheaper search far away or everywhere (switch sunShadowDetail 1 or 0)
#ifndef OBF2_SUNMAP_HLSLI
#define OBF2_SUNMAP_HLSLI
#include "shaders/OpenBF2_HillShade.hlsli"
#ifndef OBF2_CLIPTOWORLD
#define OBF2_CLIPTOWORLD
float4 OBF2ClipToWorld[3];     // see OpenBF2_ManyLightsApply.hlsli
#endif
#include "shaders/OpenBF2_FarShade.hlsli"

// Metres from the camera, across the light, where a picture fades out. The second number is half - step - 4 of kRange in EnhancedSunMap.cpp, or less: the picture can be that old.
#define OBF2_SUNMAP_FADE float2(56.0, 68.0)
#define OBF2_SUNMAP_FADE_WIDE float2(230.0, 280.0)
#define OBF2_SUNMAP_WIDE 4                       // first index of the coarse picture in OBF2SunMap, 0 = the sharp one
#define OBF2_SUNMAP_THINGS 8                     // ... of the sharp picture with soldiers and vehicles; + 4 = the coarse one, + 8 = the wide one
#define OBF2_SUNMAP_SIMPLER 0.12                 // metres that the simpler meshes of the distance lie inside the finest ones
#define OBF2_SUNMAP_DISC 0.00465                 // half the width of the sun, for each metre between the thing and the place where its shadow falls
#define OBF2_SUNMAP_WIDEST 3.5                   // texels: the softest edge
#define OBF2_SUNMAP_LONG float2(3.0, 5.0)        // texels: a pixel that covers more than this takes the mean along its longest side. Between the two numbers one way goes over to the other
#define OBF2_SUNMAP_THIN 0.5                     // share of the sun that passes a cable, see obf2SunMapPale
#define OBF2_SUNMAP_COARSE float2(0.4, 0.8)      // metres on the longest side of a pixel, where the coarse picture takes over from the sharp one

float4 OBF2SunMap[22];
texture OBF2SunMapTexture;
sampler OBF2SunMapSampler = sampler_state { Texture = (OBF2SunMapTexture); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

bool OBF2_SunMapOn() { return OBF2SunMap[3].w + OBF2SunMap[7].w > 0.0; }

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

// The longest side of the patch of the surface that one pixel covers, in metres. Ground far away is seen at a flat angle: there a pixel is a strip of a metre or more, and one place in it would
// flicker between the leaves of a shadow when the camera moves. Not inside a branch
float3 OBF2_SunMapSpan(float3 world)
{
	float3 a = ddx(world), b = ddy(world);
	return dot(a, a) > dot(b, b) ? a : b;
}

// In all functions below `m` = which picture: 0 or OBF2_SUNMAP_WIDE.
// xy = place in texels, z = metres along the light
float3 obf2SunMapPlace(float3 world, int m)
{
	float4 p = float4(world, 1.0);
	return float3(float2(dot(OBF2SunMap[m], p), dot(OBF2SunMap[m + 1], p)) / OBF2SunMap[m + 3].x, dot(OBF2SunMap[m + 2], p));
}

static bool obf2SunMapThin = false;              // the last texel that obf2SunMapWay read holds a cable or a thin pole

// Metres that the light gets, in one texel
float obf2SunMapWay(float2 cell, int m)
{
	float2 corner = float2(m == OBF2_SUNMAP_WIDE ? OBF2SunMap[20].z : m == OBF2_SUNMAP_THINGS + 4 ? OBF2SunMap[20].w : 0.0, m >= OBF2_SUNMAP_THINGS ? OBF2SunMap[20].z + (m == OBF2_SUNMAP_THINGS + 8 ? OBF2SunMap[20].w : 0.0) : 0.0);
	float2 uv = (clamp(cell, 0.0, 1.0 / OBF2SunMap[m + 3].x - 1.0) + 0.5 + corner) * OBF2SunMap[20].xy;
	float way = tex2Dlod(OBF2SunMapSampler, float4(uv, 0, 0)).r;
	obf2SunMapThin = way < 0.0;
	return abs(way) * OBF2SunMap[m + 3].z;
}

// 1 = the picture counts here, 0 = beside it or too far from the camera
float obf2SunMapThere(float3 world, int m)
{
	float2 at = obf2SunMapPlace(world, m).xy, eye = obf2SunMapPlace(float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), m).xy;
	const float2 sharp = OBF2_SUNMAP_FADE, wide = OBF2_SUNMAP_FADE_WIDE;
	float2 fade = m > 0 ? wide : sharp;
	float2 inside = min(at, 1.0 / OBF2SunMap[m + 3].x - at) * OBF2SunMap[m + 3].y;
	return saturate((fade.y - length(at - eye) * OBF2SunMap[m + 3].y) / (fade.y - fade.x)) * saturate(min(inside.x, inside.y) * 0.25);
}
float obf2SunMapKnown(float3 world, int m) { return OBF2SunMap[m + 3].w <= 0.0 ? 0.0 : obf2SunMapThere(world, m); }

// True = no texel up to three texels from the place can stop the light, so the search is not needed. Only for speed: the answer of the search would be the same. One small picture for each of the five holds the
// shortest way of the light in each block of 8 x 8 texels and 4 texels round it (nearPS in openbf2_sunmap.fx). reach = the longest way in texels from the place to the middle of a texel that the search reads.
static float obf2SunMapMost = 1.0e6;             // metres: no texel within the reach of the last question has a larger gap
bool obf2SunMapFree(float3 place, float2 slope, float lift, float reach, int m)
{
	float4 corners = OBF2SunMap[21];
	obf2SunMapMost = 1.0e6;
	if (frac(corners.w * 0.5) < 0.25) return false;
	float number = float(m) * 0.25;                  // of the picture, 0 to 4: four side by side, then the fifth
	float2 corner = corners.xy + (number > 3.5 ? float2(0.0, corners.z) : float2(number * corners.z, 0.0));
	float2 block = floor(clamp(floor(place.xy), 0.0, 1.0 / OBF2SunMap[m + 3].x - 1.0) * 0.125);
	float nearest = tex2Dlod(OBF2SunMapSampler, float4((block + 0.5 + corner) * OBF2SunMap[20].xy, 0, 0)).r * OBF2SunMap[m + 3].z;
	obf2SunMapMost = place.z + length(slope) * reach - lift + 0.002 - nearest;      // 2 mm for the rounding of the numbers
	return obf2SunMapMost <= 0.0;
}

// Metres between the surface and the thing in the light before it, seen through one texel. 0 or less: the light gets there. slope = metres along the light per texel, on the surface itself: a
// surface throws no shadow on itself. The texels farther out need a larger gap, or the floor would throw a shadow on the foot of the wall.
float obf2SunMapGap(float2 cell, float3 place, float2 slope, float lift, float cone, int m)
{
	float2 off = cell + 0.5 - place.xy;
	return place.z + dot(slope, off) - obf2SunMapWay(cell, m) - lift - length(off) * OBF2SunMap[m + 3].y * cone;
}

// The levels draw cables two to three times as thick as they are. High over the ground the sun reaches round a real one, and only a pale line is left. Close to it (a fence, a window bar) nothing changes.
float4 obf2SunMapPale(float4 gap) { return OBF2_SUNMAP_THIN * smoothstep(2.0, 6.0, gap); }

// Share of the sun that gets through one texel
float obf2SunMapLit(float2 cell, float3 place, float2 slope, float lift, int m)
{
	float gap = obf2SunMapGap(cell, place, slope, lift, 1.0, m);
	return gap <= 0.0 ? 1.0 : obf2SunMapThin ? obf2SunMapPale(gap).x : 0.0;
}

// Share of the sun at one place, from the four texels round it
float obf2SunMapFour(float3 place, float2 slope, float lift, int m)
{
	float2 first = floor(place.xy - 0.5), part = place.xy - 0.5 - first;
	float4 x = first.x + 0.5 - place.x + float4(0, 1, 0, 1), y = first.y + 0.5 - place.y + float4(0, 0, 1, 1);      // obf2SunMapLit, four at once
	float4 way, thin;                            // thin: read right after each read of the picture
	way.x = obf2SunMapWay(first, m); thin.x = obf2SunMapThin ? 1.0 : 0.0;
	way.y = obf2SunMapWay(first + float2(1, 0), m); thin.y = obf2SunMapThin ? 1.0 : 0.0;
	way.z = obf2SunMapWay(first + float2(0, 1), m); thin.z = obf2SunMapThin ? 1.0 : 0.0;
	way.w = obf2SunMapWay(first + float2(1, 1), m); thin.w = obf2SunMapThin ? 1.0 : 0.0;
	float4 gap = place.z + slope.x * x + slope.y * y - way - lift - sqrt(x * x + y * y) * OBF2SunMap[m + 3].y;
	float4 open = gap <= 0.0 ? 1.0 : thin * obf2SunMapPale(gap);
	open.xy = lerp(open.xz, open.yw, part.x);
	return lerp(open.x, open.y, part.y);
}

// The same, with the four reads only where something is near
float obf2SunMapFourQuick(float3 place, float2 slope, float lift, int m)
{
	float open = 1.0;
	[branch] if (!obf2SunMapFree(place, slope, lift, 1.5, m)) open = obf2SunMapFour(place, slope, lift, m);
	return open;
}

static float obf2SunMapWants = 0.0;              // metres: half the width that the edge of the shadow should have at the last place that obf2SunMapShare looked at. It draws at most OBF2_SUNMAP_WIDEST texels

// Share of the sun, 0..1. The edge is sharp close to the thing and gets softer with the distance from it, as in nature. span = the longest side of the pixel, as `place`.
float obf2SunMapShare(float3 place, float2 slope, float lift, float3 span, int m)
{
	const float2 change = OBF2_SUNMAP_LONG;
	float share = 1.0, size = length(span.xy), along = 1.0;
	obf2SunMapWants = 0.0;
	[branch] if (size > change.x)
	{
		int steps = int(clamp(size * 0.6 + 1.0, 3.0, 8.0));
		float sum = 0.0;
		[loop] for (int i = 0; i < steps; ++i) sum += obf2SunMapFourQuick(place + span * ((float(i) + 0.5) / float(steps) - 0.5), slope, lift, m);
		along = sum / float(steps);
	}
	bool search = size < change.y;
	[branch] if (search) search = !obf2SunMapFree(place, slope, lift, 4.0, m);
	const float cheap = OBF2SunMap[21].w;        // switch sunShadowDetail: 2 and more = the pictures that begin 60 m away, 4 and more = all
	const bool four = cheap > 3.5 || (cheap > 1.5 && (m == OBF2_SUNMAP_WIDE || m == OBF2_SUNMAP_THINGS + 8));
	[branch] if (search && four) share = obf2SunMapFour(place, slope, lift, m);
	else if (search)
	{
		const float2 around[17] = { float2(0, 0), float2(1, 0), float2(0, 1), float2(-1, 0), float2(0, -1), float2(1, 1), float2(-1, 1), float2(-1, -1), float2(1, -1),
			float2(3, 0), float2(2, 2), float2(0, 3), float2(-2, 2), float2(-3, 0), float2(-2, -2), float2(0, -3), float2(2, -2) };
		float2 middle = floor(place.xy);
		float gap = 0.0, found = 0.0;
		uint dark = 0u, thin = 0u;                   // one bit for each of the first 9 texels
		// The ring only tells how far away a thing at the edge is, for a soft edge wider than the 9 texels. Where nothing near is far enough from the surface for that, the first 9 give the same answer. The picture
		// of soldiers and vehicles close by also tells OBF2_ThingPictures from which width on the sharpest one does not count: nothing changes there below 2 cm.
		const float widest = obf2SunMapMost * OBF2_SUNMAP_DISC;
		const bool ring = widest > OBF2SunMap[m + 3].y || (m == OBF2_SUNMAP_THINGS + 4 && widest > 0.02);
		float seen = 0.0;
		[loop] for (int s = 0; s < 17; ++s)          // the 9 texels round the place, then a ring round them
		{
			if (s == 9 && !ring && thin == 0u) break;
			seen += 1.0;
			float g = obf2SunMapGap(middle + around[s], place, slope, lift, 1.0, m);
			if (g > 0.0) { gap += g; found += 1.0; if (s < 9) { dark |= 1u << uint(s); if (obf2SunMapThin) thin |= 1u << uint(s); } }
		}
		if (found > 0.5) obf2SunMapWants = gap / found * OBF2_SUNMAP_DISC;      // in the middle of the shadow too: the soft edge must not end at a line there
		if (found > seen - 0.5) share = 0.0;
		else if (found > 0.5)
		{
			// The mean over a square, by the part of each texel that lies in it. No pattern of dots, and no steps between the texels.
			float soft = clamp(gap / found * OBF2_SUNMAP_DISC / OBF2SunMap[m + 3].y, 1.0, OBF2_SUNMAP_WIDEST);
			float2 low = place.xy - soft, high = place.xy + soft, first = floor(low);
			int count = int(ceil(2.0 * soft)) + 1;
			float lit = 0.0;
			[branch] if (soft <= 1.0)                // the square lies in the 9 texels that are known already
			{
				[loop] for (int k = 0; k < 9; ++k)
				{
					float2 cell = middle + around[k];
					float2 part = saturate(min(high, cell + 1.0) - max(low, cell));
					lit += ((dark >> uint(k)) & 1u ? ((thin >> uint(k)) & 1u ? obf2SunMapPale(gap / found).x : 0.0) : 1.0) * part.x * part.y;
				}
			}
			else
			{
				[loop] for (int y = 0; y < count; ++y)
				{
					[loop] for (int x = 0; x < count; ++x)
					{
						float2 cell = first + float2(x, y);
						float2 part = saturate(min(high, cell + 1.0) - max(low, cell));
						lit += obf2SunMapLit(cell, place, slope, lift, m) * part.x * part.y;
					}
				}
			}
			share = saturate(lit / (4.0 * soft * soft));
		}
	}
	share = lerp(share, along, smoothstep(change.x, change.y, size));
	return share;
}

// 1 = a shadow of the picture lies within about a metre, so a dark light map can be the smear of it
float obf2SunMapClose(float3 place, float2 slope, int m)
{
	const float2 around[8] = { float2(0.5, 0), float2(0, 0.5), float2(-0.5, 0), float2(0, -0.5), float2(0.85, 0.85), float2(-0.85, 0.85), float2(-0.85, -0.85), float2(0.85, -0.85) };
	float found = 0.0;
	[loop] for (int s = 0; s < 8; ++s)
	{
		if (obf2SunMapGap(floor(place.xy + around[s] / OBF2SunMap[m + 3].y), place, slope, 0.05, 0.35, m) > 0.0) { found = 1.0; break; }      // one is enough
	}
	return found;
}

// A light map holds 0.5 where the shadow has its edge. A third is enough here: the picture draws the edge.
float obf2SunMapUnsmear(float baked) { return max(baked, smoothstep(0.04, 0.35, baked)); }

// The pictures hold the finest mesh of every thing. Farther away the game draws a simpler one: a round tank gets ten flat sides, and the middle of each lies up to a decimetre inside the round one of the
// picture. That gave a dark stripe on each side (Mashtuur City, the tank at the service station). tilt = n . direction of the light, below 0. Metres along the light.
float obf2SunMapSimpler(float3 world, float tilt)
{
	float eye = length(world - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w));
	return OBF2_SUNMAP_SIMPLER * smoothstep(12.0, 45.0, eye) / clamp(-tilt, 0.2, 1.0);
}

// Metres between a surface and what throws a shadow on it. A side that the light only just touches is tilted by many metres for each texel, more than `slope` can say: it would throw stripes on itself. So the
// gap goes over to that of a side in the dark, without a step. facing = n . direction of the light, below 0: it looks at the sun. lit, dark = the gaps of the two.
float obf2SunMapLift(float facing, float lit, float dark) { return lerp(max(lit, dark), lit, smoothstep(0.02, 0.15, -facing)); }

// 1 = this surface can be a part of a house or another still thing, so the picture has the thing itself too. The ground sets 0: it is not in the picture and needs no room for simpler meshes.
static float obf2SunMapSelf = 1.0;

float obf2SunMapSurface(float baked, float3 world, float3 n, float3 span, int m)
{
	float3 place = obf2SunMapPlace(world, m);
	float whole = OBF2SunMap[m + 3].y / OBF2SunMap[m + 3].x;                                                      // metres from one side to the other
	float facing = dot(n, OBF2SunMap[m + 2].xyz);                                                                 // below 0: it looks at the sun
	float tilt = min(facing, -0.1);
	float2 slope = facing < 0.0 ? float2(dot(n, OBF2SunMap[m].xyz), dot(n, OBF2SunMap[m + 1].xyz)) * (whole * OBF2SunMap[m + 3].y / -tilt) : float2(0.0, 0.0);
	float lift = obf2SunMapLift(facing, 0.015 + 0.25 * length(slope), 0.3);                                        // leaves and thin walls that are seen from their dark side
	if (facing < 0.0) lift += obf2SunMapSimpler(world, facing) * obf2SunMapSelf;
	if (m > 0) lift += 0.1;                                                                                       // far away the game draws a simpler house than the picture has
	float share = obf2SunMapShare(place, slope, lift, float3(float2(dot(OBF2SunMap[m].xyz, span), dot(OBF2SunMap[m + 1].xyz, span)) / OBF2SunMap[m + 3].x, dot(OBF2SunMap[m + 2].xyz, span)), m);
	float limit = baked;
	float clean = obf2SunMapUnsmear(baked);
	if (facing < 0.0 && share > 0.0 && baked < 0.95 && clean > baked)
	{
		// The search near by has eight places and misses a thin rail: its shadow stood sharp inside the wide, dark smear of the light map (Gulf of Oman, the train). Where the light map has half of the sun or more, only
		// a smear can be the cause, since everything that throws a shadow here is in the picture. So there is no need to find it.
		float sure = smoothstep(0.25, 0.5, baked);
		[branch] if (sure < 1.0) sure = max(sure, obf2SunMapClose(place, slope, m));
		limit = lerp(baked, clean, sure);
	}
	return limit * share;
}

// A surface of the still world. baked = share of the sun in the light map, n = its flat direction, span = OBF2_SunMapSpan.
float OBF2_SunMapOver(float baked, float3 world, float3 n, float3 span)
{
	// Only a place that is all dark needs no search. With a limit of 0.04 the last light of a soft light map stayed as a thin light line inside a shadow that the picture knows (hangar on Fushe Pass).
	if (!OBF2_SunMapOn() || baked <= 0.002) return baked;
	const float2 coarse = OBF2_SUNMAP_COARSE;
	float sharp = obf2SunMapKnown(world, 0), wide = obf2SunMapKnown(world, OBF2_SUNMAP_WIDE), sun = baked;
	sharp *= 1.0 - wide * smoothstep(coarse.x, coarse.y, length(span));
	if (sharp >= 1.0) wide = 0.0;
	[loop] for (int i = 0; i < 2; ++i)               // the wide one first. A loop, not two calls: the compiler takes long for each copy of the search
	{
		float known = i == 0 ? wide : sharp;
		[branch] if (known > 0.0) sun = lerp(sun, obf2SunMapSurface(baked, world, n, span, i == 0 ? OBF2_SUNMAP_WIDE : 0), known);
	}
	return sun;
}

float obf2SunMapThing(float stock, float3 world, float3 witness, float full, int m)
{
	float share = obf2SunMapShare(obf2SunMapPlace(world, m), float2(0.0, 0.0), 0.03, float3(0.0, 0.0, 0.0), m);
	float limit = stock;
	[branch] if (share > 0.0 && stock < 0.95 * full) limit = lerp(stock, max(stock, full), obf2SunMapClose(obf2SunMapPlace(witness, m), float2(0.0, 0.0), m));
	return limit * share;
}

// A thing that is not in the picture itself: a soldier, a vehicle, a blade of grass. stock = share of the sun without the picture. witness = where a dark `stock` comes from (the ground under it),
// full = the most that the picture may lift it to.
float OBF2_SunMapThing(float stock, float3 world, float3 witness, float full)
{
	if (!OBF2_SunMapOn() || max(stock, full) <= 0.0) return stock;      // the light map has no sun here and the picture may not lift it: no search
	float sharp = obf2SunMapKnown(world, 0), wide = obf2SunMapKnown(world, OBF2_SUNMAP_WIDE), sun = stock;
	if (sharp >= 1.0) wide = 0.0;
	[loop] for (int i = 0; i < 2; ++i)               // the wide one first
	{
		float known = i == 0 ? wide : sharp;
		[branch] if (known > 0.0) sun = lerp(sun, obf2SunMapThing(stock, world, witness, full, i == 0 ? OBF2_SUNMAP_WIDE : 0), known);
	}
	return sun;
}

// 1 = this picture with soldiers and vehicles counts here
float obf2ThingKnown(float3 place, int m)
{
	float2 inside = min(place.xy, 1.0 / OBF2SunMap[m + 3].x - place.xy) * OBF2SunMap[m + 3].y;
	return saturate(min(inside.x, inside.y) * (m > OBF2_SUNMAP_THINGS + 4 ? 0.02 : m > OBF2_SUNMAP_THINGS ? 0.125 : 0.33));
}

// Metres, more room between a vehicle and its own shadow close to the eye. The player inside sees another mesh, made for the view from the seat, and the picture has the one that all others see: they lie
// centimetres apart, and the seat, the hood or the wings would get stripes. RaShaderBM sets it.
static float obf2ThingSeat = 0.0;
// 1 = this surface is a soldier or a vehicle, so the picture has the thing itself too, as its finest mesh. RaShaderBM and RaShaderSM set it. 0 = ground, houses, roads.
static float obf2ThingSelf = 0.0;
// A shader that draws the weapon in your own hands defines OBF2_THING_ASKS before it includes this file: 0 = the pictures hold your own body now (switch ownBodyShadow), so they do not count. Only RaShaderBM.
#ifdef OBF2_THING_ASKS
#define OBF2_THING_NEAR(eye) (saturate((eye - 0.9) * 2.0) * (OBF2_THING_ASKS))
#else
#define OBF2_THING_NEAR(eye) saturate((eye - 0.9) * 2.0)
#endif

// False = OBF2_ThingPictures answers at this place without `moving`, so the moving shadow map of the game need not be read with care. Only for speed: the test is the one of its middle picture
bool OBF2_ThingStock(float4 clip)
{
	if (OBF2SunMap[OBF2_SUNMAP_THINGS + 3].w <= 0.0) return true;
	float3 world = OBF2_SunMapWorld(clip);
	float eye = length(world - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w));
	return obf2ThingKnown(obf2SunMapPlace(world, OBF2_SUNMAP_THINGS + 4), OBF2_SUNMAP_THINGS + 4) * OBF2_THING_NEAR(eye) < 1.0;
}

// The shadow of soldiers and vehicles, on themselves and on everything else. moving = share of the sun from the moving shadow map of the game, whose texels are a decimetre wide; it stays where the two
// pictures end, and within a metre of the camera, where your own hands and weapon are: the picture has the soldier as the others see him. n = OBF2_SunMapNormal, span = OBF2_SunMapSpan.
float OBF2_ThingPictures(float moving, float3 world, float3 n, float3 span)
{
	if (OBF2SunMap[OBF2_SUNMAP_THINGS + 3].w <= 0.0) return moving;
	float eye = length(world - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w)), sun = moving, middle = 1.0, middleKnown = 0.0, wants = 0.0;
	[loop] for (int i = 0; i < 3; ++i)               // the coarse one, then the wide one where the coarse one ends, then the sharp one over them
	{
		int m = i == 0 ? OBF2_SUNMAP_THINGS + 4 : i == 1 ? OBF2_SUNMAP_THINGS + 8 : OBF2_SUNMAP_THINGS;
		float3 place = obf2SunMapPlace(world, m);
		float known = obf2ThingKnown(place, m) * OBF2_THING_NEAR(eye), texel = OBF2SunMap[m + 3].y;
		if (i == 1 && middleKnown >= 1.0) known = 0.0;
		if (i == 2)
		{
			known *= saturate(3.0 - length(span) / texel * 0.3);                                // far away on flat ground one pixel covers many of its texels
			known *= saturate(2.0 - wants / (OBF2_SUNMAP_WIDEST * texel));                      // the shadow of a helicopter in the air has a soft edge that is wider than this picture can draw
		}
		[branch] if (known > 0.0)
		{
			float whole = texel / OBF2SunMap[m + 3].x;                                         // metres from one side to the other
			float facing = dot(n, OBF2SunMap[m + 2].xyz), tilt = min(facing, i == 1 ? -0.25 : -0.1);      // below 0: it looks at the sun
			float2 slope = facing < 0.0 ? float2(dot(n, OBF2SunMap[m].xyz), dot(n, OBF2SunMap[m + 1].xyz)) * (whole * texel / -tilt) : float2(0.0, 0.0);
			// A round thing has flat sides, but its light goes round it smoothly. A side that just looks away from the sun still has light, and the thing is thin there: no shadow on itself.
			// Ground and houses are not in these pictures. They need no room, and with it the shadow would start beside the wheel or the boot.
			float own = i == 1 ? 0.24 : facing < 0.0 ? obf2SunMapSimpler(world, facing) : 0.0;
			float lift = obf2SunMapLift(facing, 0.004 + 0.6 * texel + 0.25 * length(slope) + own * obf2ThingSelf, i == 1 ? 0.8 : 0.6);
			lift += obf2ThingSeat * (1.0 - smoothstep(3.0, 6.0, eye));
			float share = obf2SunMapShare(place, slope, lift, float3(float2(dot(OBF2SunMap[m].xyz, span), dot(OBF2SunMap[m + 1].xyz, span)) / OBF2SunMap[m + 3].x, dot(OBF2SunMap[m + 2].xyz, span)), m);
			if (i == 0) { middle = share; middleKnown = known; wants = obf2SunMapWants; }
			else if (i == 1) sun = lerp(moving, min(moving, share), known);                    // soldiers are not in the wide picture
			else sun = lerp(sun, share, known);
		}
		if (i == 1) sun = lerp(sun, middle, middleKnown);
	}
	return saturate(sun);
}

// The same for leaves, grass, water: they are thin or lie flat, so four reads of one picture are enough. Works without ddx, so in any branch.
float OBF2_ThingPlant(float moving, float3 world)
{
	if (OBF2SunMap[OBF2_SUNMAP_THINGS + 3].w <= 0.0) return moving;
	float eye = length(world - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w));
	float3 place = obf2SunMapPlace(world, OBF2_SUNMAP_THINGS), wide = obf2SunMapPlace(world, OBF2_SUNMAP_THINGS + 4);
	float sharp = eye < 25.0 ? obf2ThingKnown(place, OBF2_SUNMAP_THINGS) : 0.0;
	int m = sharp > 0.5 ? OBF2_SUNMAP_THINGS : OBF2_SUNMAP_THINGS + 4;
	float known = sharp > 0.5 ? 1.0 : obf2ThingKnown(wide, OBF2_SUNMAP_THINGS + 4), share = 1.0;
	[branch] if (known > 0.0) share = obf2SunMapFourQuick(sharp > 0.5 ? place : wide, float2(0.0, 0.0), 0.05, m);
	float rest = moving;
	[branch] if (known < 1.0)
	{
		wide = obf2SunMapPlace(world, OBF2_SUNMAP_THINGS + 8);
		float there = obf2ThingKnown(wide, OBF2_SUNMAP_THINGS + 8);
		[branch] if (there > 0.0) rest = lerp(moving, min(moving, obf2SunMapFourQuick(wide, float2(0.0, 0.0), 0.3, OBF2_SUNMAP_THINGS + 8)), there);
	}
	return lerp(rest, share, known);
}

// The same for a leaf or a blade of grass whose share of the sun without soldiers and vehicles is known already, `sun`. The caller multiplies the two, so where that is nothing no search is needed.
float OBF2_ThingPlantIn(float sun, float moving, float3 world)
{
	[branch] if (sun > 0.0) moving = OBF2_ThingPlant(moving, world);
	return moving;
}

// ... for a pixel whose interpolated clip position is known. Not inside a branch
float OBF2_ThingPictures(float moving, float4 clip)
{
	float3 world = OBF2_SunMapWorld(clip), n = OBF2_SunMapNormal(clip), span = OBF2_SunMapSpan(world);
	return OBF2_ThingPictures(moving, world, n, span);
}
// ... for a surface whose share of the sun without soldiers and vehicles is known already, `sun`. Where that is nothing (a house, a hill, the night) nobody can see their shadow: no search. The caller multiplies
// the answer with `sun` or takes the smaller of the two. Not inside a branch
float OBF2_ThingPicturesIn(float sun, float moving, float4 clip)
{
	float3 world = OBF2_SunMapWorld(clip), n = OBF2_SunMapNormal(clip), span = OBF2_SunMapSpan(world);
	[branch] if (sun > 0.002) moving = OBF2_ThingPictures(moving, world, n, span);         // half a step of the 255 of the screen
	return moving;
}
// ... only where `needed` is true. Not inside a branch
float OBF2_ThingPicturesIf(bool needed, float moving, float4 clip)
{
	float3 world = OBF2_SunMapWorld(clip), n = OBF2_SunMapNormal(clip), span = OBF2_SunMapSpan(world);
	[branch] if (needed) moving = OBF2_ThingPictures(moving, world, n, span);
	return moving;
}

// How much the pictures count at this place, 0..1. No read, so it works in a vertex shader too.
float OBF2_SunMapCovers(float3 world) { return max(obf2SunMapKnown(world, 0), obf2SunMapKnown(world, OBF2_SUNMAP_WIDE)); }

// Leaves and trunks: they lie over each other many times, so four reads and one picture only. lift = metres of the tree itself before this place: what is closer than that throws no shadow here.
// The crown does that part (OpenBF2_Crown.hlsli), and the leaves move in the wind while the picture stands still.
// foot.x = share of the sun at the foot of the tree in the light map of the terrain, 1 = not used. The original game gives it to the whole tree: a palm in a dark yard was dark up to its top, while the shadow
// of the top lay in the sun beside the yard (Mashtuur, 2026-12-26). It counts only where the picture does not know, and for a leaf with something before it that is nearer than `lift` but farther than
// foot.y metres, where its own crown ends: that is a wall beside the tree.
float OBF2_SunMapPlantFoot(float3 world, float lift, float2 foot)
{
	float hill = OBF2_HillSun(world);                // a tree has no light map: behind a mountain it would stand in the sun
	[branch] if (hill > 0.0) hill = min(hill, OBF2_FarSun(world, max(lift, 6.0)));     // beyond the sun map: hills and houses from the file of the level (switch farShade)
	if (hill <= 0.0 || !OBF2_SunMapOn()) return min(hill, foot.x);
	float sharp = obf2SunMapKnown(world, 0);
	int m = sharp > 0.5 ? 0 : OBF2_SUNMAP_WIDE;
	float known = sharp > 0.5 ? 1.0 : obf2SunMapKnown(world, OBF2_SUNMAP_WIDE), lit = 1.0;
	[branch] if (known > 0.0)
	{
		float3 place = obf2SunMapPlace(world, m);
		float2 first = floor(place.xy - 0.5), part = place.xy - 0.5 - first;
		float need = place.z - lift;
		float4 way = float4(obf2SunMapWay(first, m), obf2SunMapWay(first + float2(1, 0), m), obf2SunMapWay(first + float2(0, 1), m), obf2SunMapWay(first + float2(1, 1), m));
		float4 sun = way >= need ? (way >= place.z - foot.y ? 1.0 : foot.x) : 0.0;
		lit = lerp(lerp(sun.x, sun.y, part.x), lerp(sun.z, sun.w, part.x), part.y);
	}
	return min(lerp(foot.x, lit, known), hill);
}
float OBF2_SunMapPlant(float3 world, float lift) { return OBF2_SunMapPlantFoot(world, lift, float2(1.0, 0.0)); }

// A place in the air (fog, dust), one read. x = 1: the sun gets there. y = how much x counts. toGround = metres along the light from the place down to the terrain. The light maps know only the
// terrain, and under a house that is dark, so they would close every window. Where the light meets a thing of the picture on its way to the terrain, the picture counts, else the light map:
// then a dark terrain comes from a hill or a tree.
float2 OBF2_SunMapAir(float3 world, float toGround)
{
	if (!OBF2_SunMapOn()) return float2(1.0, 0.0);
	float sharp = obf2SunMapKnown(world, 0);
	int m = sharp > 0.5 ? 0 : OBF2_SUNMAP_WIDE;
	float known = sharp > 0.5 ? 1.0 : obf2SunMapKnown(world, OBF2_SUNMAP_WIDE);
	float3 place = obf2SunMapPlace(world, m);
	float way = obf2SunMapWay(floor(place.xy), m);
	return float2(way > place.z ? 1.0 : 0.0, way < place.z + toGround - 0.3 ? known : 0.0);
}

// The same for soldiers and vehicles (switch godRays): 0 = this place in the air lies in the shadow of a moving thing. Only a thing wider than about 1.3 m counts, a vehicle or an aircraft: all five places
// must be dark. So a soldier throws no dark beam that would show where they stand.
float OBF2_ThingAir(float3 world)
{
	const int m = OBF2_SUNMAP_THINGS + 4;
	if (OBF2SunMap[m + 3].w <= 0.0) return 1.0;
	float3 place = obf2SunMapPlace(world, m);
	float known = obf2ThingKnown(place, m);
	if (known <= 0.0 || obf2SunMapWay(floor(place.xy), m) > place.z) return 1.0;
	const float2 around[4] = { float2(0.65, 0.0), float2(-0.65, 0.0), float2(0.0, 0.65), float2(0.0, -0.65) };
	[loop] for (int i = 0; i < 4; ++i)
		if (obf2SunMapWay(floor(place.xy + around[i] / OBF2SunMap[m + 3].y), m) > place.z) return 1.0;
	return 1.0 - known;
}
#endif
