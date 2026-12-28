// OpenBF2: one mirror for vehicles, weapons, crates and houses (switch openbf2.gfx.enhanced.realGloss, "2026 realistic", needs realLight). Own code, text book formulas (GGX, Smith, Schlick, split sum).
// Vehicles: OBF2_ThingMirrors, in RaShaderBM. Houses: OBF2_WallMirrors, in RaShaderSTM (define OBF2_REALLIGHT_WALL). Include after OpenBF2_SkyShine.hlsli and, in RaShaderBM, after the lines that set _HASENVMAP_ and _HASNORMALMAP_, inside `#if OBF2_REALISM && OBF2_SM5`. Define OBF2_REALGLOSS
// before OpenBF2_RealLight.hlsli: that file puts the result into the light.
//
// Without it two reflections lie on top of each other: the original one (a quarter of the gloss of the picture of the surroundings, the same from all sides, made clearer by the switch mirror) and skyShine (only what
// grows with the angle). Here there is one:
//     mirrored = light in the mirrored direction * (F0 * A + B)        F0 = what the surface mirrors when you look straight at it: 0.04 for paint, plastic and rubber, for metal its own colour
//     colour   = what is left of the light
// A and B are the sum over the GGX lobe (split sum). No texture for them, all samplers are in use. A and B are fitted to our own sum over the lobe: B within 0.02, A + B within 0.07, for r above 0.22.
// The well known short formula of Karis for phones is too low for rough things at a flat angle (B at r 0.8 and n 0.1: 0.007, our sum gives 0.044), and most paint of this game is that rough.
//
// [CHOSEN] Where this is not the text book, and why:
//   1. The textures were painted with light in them. So the colour holds a part of what the surface mirrors already, and that part is taken out of the light from all sides before the mirror comes on top:
//      OBF2_GLOSS_PAINTED (0.6) of the straight look for paint, all of it for metal and in a room. With 1.0 for paint dark vehicles in shade got 10 % darker than now, with 0.35 they got 9 % lighter.
//   2. Bare metal is painted grey, 0.15 to 0.25 of the light, where steel mirrors 0.55. With F0 = colour and nothing else it would be nearly black in the sun, since the highlight of the shader holds only
//      a small part of the light of the sun. So the SUN stays in the colour of metal as before, and only the light from all sides goes from the colour to the mirror. In shade metal is then as bright on
//      average as now, but it shows where the light comes from.
//   3. The mirrored light has the LEVEL of the light that reaches this place (OBF2_RealLight works that out), and from the sky and the ground only the difference between the directions. So a jet in a hangar
//      mirrors the hangar and not the open sky, and a car in an alley does not shine as on a field.
//   4. Gloss says HOW MUCH shines in this game: it scales paint and plastic from OBF2_GLOSS_LEAST to 1, never metal. It says how SMOOTH the place is too (OBF2_GlossRough): scratches and dirt stay visible.
//   5. Where the level has pictures of its own (switch localMirror), they take the place of sky, ground and the old picture. They hold real light, so they need no level from the place.
// Checked by calculation, a ball seen from all sides, 4 maps, in sun, shade and a hangar: the mean brightness changes by -4 to +5 % against mirror 1 and skyShine 1, +0.6 % over all
// cases. It depends on the picture of the surroundings, which counts no more: a very light one gave dark paint up to 8 % more than this mirror does, a very dark one 9 % less.
//
// Not changed: the highlight of the sun, the light of lamps, the alpha, and all variants for point lights. Variants without light per pixel have no normal: they keep the older reflection.
// Glass keeps it too (OBF2_GlossUse).
//
//   OBF2SurfaceParams.w = strength (realGloss), 0 = the older reflections
#ifndef OBF2_REALGLOSS_HLSLI
#define OBF2_REALGLOSS_HLSLI
#if defined(OBF2_REALLIGHT_WALL) && !defined(OBF2_WALLSKY)
#define OBF2_WALLCLOUDS float3(1.0, 1.0, 1.0)       // houses keep the even sky
#else
#include "shaders/OpenBF2_SkyMirror.hlsli"
#define OBF2_WALLCLOUDS (OBF2_SkyIsThere() ? OBF2_SkyPattern(normalize(ray - 2.0 * min(dot(ray, n), 0.0) * n), rough, 0.0) : float3(1.0, 1.0, 1.0))
#endif

// The gloss picture moves the roughness of the material round its value in the table. mean = the smallest mip level of the picture, so the texture as a whole keeps its roughness.
void OBF2_GlossRough(inout OBF2Surface s, float gloss, float mean)
{
	if (OBF2SurfaceParams.w <= 0.0 || s.a2 <= 0.0 || s.mixed > 0.5) return;
	float listed = sqrt(sqrt(max(s.a2 - s.turn, 0.0)));
	float r = listed - OBF2SurfaceParams.w * clamp(OBF2_GLOSS_ROUGH * (gloss - mean), -OBF2_GLOSS_ROUGH_MOST, OBF2_GLOSS_ROUGH_MOST);
#ifdef OBF2_REALLIGHT_WALL
	// Painted walls and stone slabs of houses are weathered. The table gives them the roughness of clean paint (0.45 to 0.55) or polished stone (0.35), and light stains in the gloss picture made them smoother still: a wall seen
	// from the side then had blue and white streaks like polished steel. Glass and glazed tiles (0.3 and less) keep their values, and so does concrete.
	// Sheet steel is weathered too: where the picture has no rust, the roofs of hangars had thin white scratches from the sky outside.
	r = max(r, lerp(OBF2_GLOSS_WALL, OBF2_GLOSS_STEEL, s.metal) * OBF2SurfaceParams.w * smoothstep(0.31, 0.35, listed));
#endif
	r = clamp(r, OBF2_SURFACE_SMOOTHEST, 1.0);
	s.a2 = min(r * r * r * r + s.turn, 1.0);
}

#ifdef OBF2_REALLIGHT_WALL
// Roofs of clay tiles and weathered sheets. A picture that holds several materials (mixed) says 0.27 to 0.33 for the tiles, and OBF2_GlossRough leaves such pictures alone: a roof far away then mirrored the sky as a blue
// patch (Wake Island, 2026-12-24). Only sides that slant: floors, upright walls and window panes stay as they are, and so does everything as smooth as glass. up = height of the flat normal, below 0 = the roof from inside.
void OBF2_RoofRough(inout OBF2Surface s, float up)
{
	if (OBF2SurfaceParams.w <= 0.0 || s.a2 <= 0.0 || s.mixed < 0.5) return;
	float slant = smoothstep(0.2, 0.4, abs(up)) * (1.0 - smoothstep(0.97, 0.995, abs(up))), listed = sqrt(sqrt(max(s.a2 - s.turn, 0.0)));
	float r = max(listed, lerp(OBF2_GLOSS_WALL, OBF2_GLOSS_STEEL, s.metal) * OBF2SurfaceParams.w * slant * smoothstep(0.12, 0.2, listed));
	s.a2 = min(r * r * r * r + s.turn, 1.0);
}
#endif

// Share of this mirror at this pixel. whole = 1, or the alpha of the texture where that means transparency: glass and the marks of a sight stay as they are.
void OBF2_GlossUse(float whole) { obf2GlossOn = saturate(OBF2SurfaceParams.w) * OBF2RealLight[0].w * saturate(10.0 * whole - 9.0); }

// x = A, y = B. r = roughness, n = normal . direction to the eye
float2 obf2GlossSplit(float r, float n)
{
	float edge = exp(0.30 - 3.96 * r - n * (2.27 - 1.04 * r + 6.27 * n));
	float sum = 1.0 - r * (0.30 - 0.82 * n + r * (-0.22 + n * (2.70 - 0.47 * r - 0.81 * n)));
	return float2(max(sum - edge, 0.0), edge);
}

#ifndef OBF2_REALLIGHT_WALL
// Normal of the model without its bumps, in the world. way = mirrored direction from the vertices. Where it says nothing (edge of a thing, seen from the side) the side of the triangle counts.
float3 OBF2_GlossEven(float4 clip, float3 way)
{
	float3 side = obf2SideOf(clip), both = normalize(way) - obf2ShineRay(clip);
	return dot(both, side) > 0.1 ? normalize(both) : side;
}
#endif

// The mirror itself. ray = direction from the camera, n = normal in the world, dir = mirrored direction. pattern = see OBF2_ThingMirrors. clouds = pattern of the sky alone (switch skyMirror). The rest as there.
// First how much is mirrored: here, and at a straight look
float3 obf2GlossShares(float facing, float rough, float metal, float gloss, float roof, float3 shown)
{
	float3 colour = pow(clamp(shown, 0.25, 1.0), 2.2), F0 = lerp(float3(OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN), colour, metal);      // the same limits as in OBF2_RealLight
	float much = lerp(lerp(OBF2_GLOSS_LEAST, 1.0, saturate(4.0 * gloss)), 1.0, metal);
	float2 now = obf2GlossSplit(rough, facing), straight = obf2GlossSplit(rough, 1.0);
	float3 part = (F0 * now.x + now.y) * much, usual = (F0 * straight.x + straight.y) * much;
	obf2GlossColour = colour;
	obf2GlossPart = obf2Lum(part);
	obf2GlossLeft = saturate((1.0 - part) / max(1.0 - usual, 0.05));
	obf2GlossPaint = min(usual * lerp(1.0, lerp(OBF2_GLOSS_PAINTED, 1.0, metal), roof), colour);
	return part;
}
float obf2GlossSeen(float3 part) { return saturate((obf2Lum(part) - 0.042) * 80.0); }      // as in obf2SkyShine: where the surface hardly mirrors more than at a straight look, the way of the ray is not worth it
// The same from the surface, for a shader that needs only this before its searches
float obf2GlossSeenOf(float facing, float rough, float metal, float gloss, float3 shown)
{
	float3 colour = pow(clamp(shown, 0.25, 1.0), 2.2), F0 = lerp(float3(OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN), colour, metal);
	float much = lerp(lerp(OBF2_GLOSS_LEAST, 1.0, saturate(4.0 * gloss)), 1.0, metal);
	float2 now = obf2GlossSplit(rough, facing);
	return obf2GlossSeen((F0 * now.x + now.y) * much);
}

// Then its light. street, here = what OBF2_Street and OBF2_LocalMirror found in this direction, a = 0: nothing
void obf2GlossLight(float3 part, float3 n, float3 dir, float3 even, float rough, float lit, float pattern, float3 clouds, float4 street, float4 here)
{
	// Sky and ground in this direction. The sky is brighter low down and round the sun (the curve of obf2SkyThere, but 1 = its mean over all directions).
	float low = 1.0 - saturate(dir.y);
	float there = (20.0 * exp(1.7 * (dot(dir, OBF2RealLight[6].xyz) - 1.0)) + 1.0 + 12.5 * pow(max(low, 1e-4), 1.64)) / (11.55 + 3.9 * OBF2RealLight[6].y);
	float3 sky = OBF2RealLight[1].rgb, back = OBF2_REAL_GROUND * OBF2RealLight[2].z;
	float3 ground = back * (OBF2RealLight[0].rgb * (0.7 * OBF2RealLight[1].w * lit) + sky);
	obf2GlossOpen = max(obf2Lum(lerp(ground, sky, 0.5 + 0.5 * even.y)), 1e-3);                      // what an open place gives to this side of the thing
	sky = lerp(sky, obf2Lum(sky), OBF2_SHINE_PALE * low) * lerp(1.0, there, OBF2RealLight[6].w);
	sky *= clouds;
	float high = lerp(smoothstep(-0.7 * rough, 0.7 * rough, dir.y), 1.0, saturate(2.0 * n.y - 1.0));

	obf2GlossSky = part * lerp(ground, sky, high) * (pattern * (1.0 - street.a) * (1.0 - here.a));
	obf2GlossStreet = part * lerp(here.rgb * here.a, street.rgb, street.a);
}

#ifndef OBF2_REALLIGHT_WALL
#define OBF2_GLASS_ROUGH(way) OBF2_SpecRough(0.1, 0.25 * OBF2_SpecTurn(way) * OBF2_SpecAA())      // switch specularAA: a round pane far away. The mirrored direction turns twice as far as the pane
#if _HASPERPIXELLIGHTING_
#if _HASENVMAP_
	#define OBF2_LOOKS 3
#else
	#define OBF2_LOOKS 2
#endif

// Four numbers in 16 bits each: what waits beside a long search takes room for other pixels away
uint2 obf2HalfPack(float4 v) { uint4 h = f32tof16(v); return h.xz | (h.yw << 16); }
float4 obf2HalfOpen(uint2 h) { return f16tof32(uint4(h.x, h.x >> 16, h.y, h.y >> 16)); }

// Glass: what OBF2_ThingMirrors found for it, a = 0: nothing. For OBF2_GlassSees
static float4 obf2GlassStreet = float4(0.0, 0.0, 0.0, 0.0), obf2GlassHere = float4(0.0, 0.0, 0.0, 0.0);

// Vehicles, weapons, crates. Not soldiers: nobody gets easier or harder to see. Call after OBF2_UseBounceMap and before OBF2_RealLight. toSun and toHalf = direction to the sun and halfway to the eye, length 1, in the same
// space as the normal. ny = height of the normal in the world. even = normal without the bumps, in the world. roof = OBF2_RoofOpen, relief = the part of the sky that the bumps leave. lit = 1 where the sun reaches the ground here.
// shown = colour of the texture, open = light of the original game on open ground, as OBF2_RealLight takes it. way = mirrored direction from the vertices, for glass.
void OBF2_ThingMirrors(float4 clip, float3 normal, float3 toSun, float3 toHalf, float ny, float3 even, OBF2Surface surf, float gloss, float roof, float relief, float lit, float3 shown, float open, float3 way)
{
	float3 side = obf2SideOf(clip), ray = obf2ShineRay(clip), toEye = 2.0 * dot(toSun, toHalf) * toHalf - toSun;
	float least = clamp(OBF2_SkyLeast(even) + 1.0, 0.0, 4.0);      // the mirrored direction turns twice as far as the normal
#ifdef OBF2_GLOSSCUBE
	float3 dx = ddx(even), dy = ddy(even);                    // not in the branch
	float pixel = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12)) + 7.0;      // level of the cube with a texel as large as this pixel: 64 texels for a turn of 1, and the mirrored direction turns twice as far as the normal
#endif
	float facing = dot(normal, toEye);
	float rough = surf.a2 > 0.0 ? sqrt(sqrt(surf.a2)) : OBF2_SpecRough(lerp(0.9, OBF2_SHINE_PAINT, saturate(2.0 * gloss)), surf.turn * OBF2_SpecAA());      // tyres and canvas have hardly any gloss
	bool older = OBF2RealLight[4].w > 0.0 && OBF2RealLight[0].w > 0.0 && obf2GlossOn < 1.0;      // the older shine (switch skyShine). The mirror of realGloss holds this light already
	float3 place = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w, dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w);
	float2 noise = obf2StreetNoise(clip);
#if _HASENVMAP_
	way = normalize(way);
	float glassRough = OBF2_GLASS_ROUGH(way);
#endif

	// The normals of the two mirrors of the paint
	float3 nShine = even, nGloss = even;
	[branch] if (older) nShine = obf2ThingNormal(normal, toSun, toEye, ray, side);
	[branch] if (obf2GlossOn > 0.0)
	{
#if !_HASNORMALMAP_
		nGloss = normalize(normal);                           // it is in the world already
#elif !_HASCOCKPIT_                                          // the sun of a cockpit turns with the cockpit, so it cannot carry the normal over into the world
		float turn = dot(OBF2SunDirection.xyz, ray);          // looking along the sun the two directions are one, and obf2ThingNormal knows nothing
		nGloss = normalize(lerp(even, obf2ThingNormal(normal, toSun, toEye, ray, even), smoothstep(0.03, 0.15, 1.0 - turn * turn)));
#endif
	}

	// A part of a vehicle has up to three mirrors: 0 = the older shine, 1 = the one of realGloss, 2 = glass (OBF2_GlassSees). A pixel uses one of them, at the edge of a pane two. ONE loop looks for all of them: with three
	// calls the compiler took the two searches three times, more than a third of its time for these shaders. Only what the searches need stands before the loop and in it: all else would wait beside them, and take room for
	// other pixels away. (`look` and `what` change with i: else the compiler works the shine out before the loop.)
	float glossSeen = 0.0;
	[branch] if (obf2GlossOn > 0.0) glossSeen = obf2GlossSeenOf(clamp(facing, 0.03, 1.0), rough, surf.metal, gloss, shown * open);
	// Which pictures of the level count here (switch localMirror) is the same for all three. It comes before the loop: this search holds many values, and nothing that a mirror found waits beside it yet.
	float4 near1 = float4(0.0, 0.0, 0.0, 0.0), near2 = near1;
	float3 shares = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2LocalMirror[0].w > 0.5 && (obf2GlossOn > 0.0 || (older && obf2ShineSeen(obf2ShinePart(saturate(facing), rough)) > 0.0)
#if _HASENVMAP_
		|| OBF2RealLight[0].w > 0.0
#endif
		)) obf2MirrorPick(place + even * 0.4, near1, near2, shares);
	// First the pictures of the level for all three, then the things on the screen, and what is made of them last: no search waits beside values of the other. Each one leaves four numbers of 16 bits.
	// 0.4 m along the normal without the bumps starts the search in the pictures of the level.
	uint2 here0 = uint2(0, 0), here1 = here0, here2 = here0, street0 = here0, street1 = here0, street2 = here0;
	[branch] if (shares.z > 0.0)
	{
		[loop] for (int k = 0; k < OBF2_LOOKS; ++k)
		{
			if (k == 0 ? !older : k == 1 ? obf2GlossOn <= 0.0 : OBF2RealLight[0].w <= 0.0 || obf2GlossOn >= 0.99) continue;
			float3 dir = k == 0 ? reflect(ray, nShine) : normalize(ray - 2.0 * min(dot(ray, nGloss), 0.0) * nGloss);
			float wide = rough;
#if _HASENVMAP_
			if (k == 2) { dir = way; wide = glassRough; }
#endif
			uint2 one = obf2HalfPack(obf2MirrorLook(near1, near2, shares, place + even * 0.4, dir, wide));
			if (k == 0) here0 = one; else if (k == 1) here1 = one; else here2 = one;
		}
	}
	float shine = obf2ShinePart(saturate(facing), rough), shineSeen = obf2ShineSeen(shine);
	// realGloss: the way through the picture takes one direction for each pixel, and on a rough surface that is grain like in a dark photo. The pictures of the level are blurred for the roughness already, so there they count alone.
	glossSeen *= 1.0 - f16tof32(here1.y >> 16) * smoothstep(OBF2_STREET_CLEAN, OBF2_STREET_CLEAN + 0.15, rough);
	[branch] if (OBF2StreetMirror[3].x > 0.0)
	{
		[loop] for (int i = 0; i < OBF2_LOOKS; ++i)
		{
			if (i == 0 ? !older : i == 1 ? obf2GlossOn <= 0.0 : OBF2RealLight[0].w <= 0.0 || obf2GlossOn >= 0.99) continue;
			float seen = i == 0 ? shineSeen : i == 1 ? glossSeen : OBF2_SkyIsThere() ? 1.0 : 0.0, wide = rough;      // weight of the things on the screen, 0 = do not look
			if (seen <= 0.0) continue;
			float3 n = i == 0 ? nShine : nGloss;
#if _HASENVMAP_
			if (i == 2) { n = normalize(way - ray); wide = glassRough; }
#endif
			float4 street = OBF2_Street(place, ray, n, wide, noise, 1.0);
			street.a *= seen;
			uint2 one = obf2HalfPack(street);
			if (i == 0) street0 = one; else if (i == 1) street1 = one; else street2 = one;
		}
	}
	float4 glossStreet = obf2StreetMean(clip, obf2HalfOpen(street1), rough), glossHere = obf2HalfOpen(here1);
	float4 shineStreet = obf2StreetMean(clip, obf2HalfOpen(street0), rough);      // not in the branch
	[branch] if (older)
	{
		obf2StreetSeen = shineStreet.a;
		obf2Shine = obf2SkyShineOf(ray.y + 2.0 * saturate(facing) * ny, ny, shine, rough, roof * relief, shineStreet, shineSeen > 0.0 ? obf2HalfOpen(here0) : float4(0.0, 0.0, 0.0, 0.0)) * ((1.0 - 0.6 * surf.metal) * (1.0 - obf2GlossOn));
	}
#if _HASENVMAP_
	obf2GlassStreet = obf2StreetMean(clip, obf2HalfOpen(street2), glassRough);
	obf2GlassHere = obf2GlassStreet.a < 0.99 ? obf2HalfOpen(here2) : float4(0.0, 0.0, 0.0, 0.0);
#endif
	if (older) obf2ShineOn = shown;

	[branch] if (obf2GlossOn > 0.0)
	{
		float3 part = obf2GlossShares(clamp(facing, 0.03, 1.0), rough, surf.metal, gloss, roof, shown * open);
		// The picture of the surroundings is old and holds no real light: 128 texels, one for a level. So only its PATTERN counts, its brightness against its own very blurred self. A square of it
		// would be light (power 2.2), but that makes the mean larger than 1: 1 + 2.2 * difference keeps it. Under a roof it fades: it shows the open place.
		float pattern = 1.0;
		float3 dir = normalize(ray - 2.0 * min(dot(ray, nGloss), 0.0) * nGloss);
		float3 clouds = OBF2_SkyIsThere() ? lerp(float3(1.0, 1.0, 1.0), OBF2_SkyPattern(dir, rough, least), roof * roof) : float3(1.0, 1.0, 1.0);      // switch skyMirror: the clouds that stand there now
	#ifdef OBF2_GLOSSCUBE
		float a2 = surf.a2 > 0.0 ? surf.a2 : rough * rough * rough * rough + surf.turn;
		float level = max(0.5 * log2(a2) + 8.29, pixel);                                              // a texel as large as the lobe: 4 pi a2 of the 4 pi / (6 * 128 * 128) that a texel has
		[branch] if (level < OBF2_GLOSS_BLUR && !OBF2_SkyIsThere())
		{
			float blurred = obf2Lum(texCUBElod(OBF2_GLOSSCUBE, float4(dir, OBF2_GLOSS_BLUR)).rgb), sharp = obf2Lum(texCUBElod(OBF2_GLOSSCUBE, float4(dir, max(level, 0.0))).rgb);
			pattern = lerp(1.0, max(1.0 + 2.2 * (sharp - blurred) / max(blurred, 0.04), 0.15), roof * roof);
		}
	#endif
		if (glossSeen > 0.0) obf2StreetSeen = glossStreet.a;
		obf2GlossLight(part, nGloss, dir, even, rough, lit, pattern, clouds, glossStreet, glossHere);
	}
}
#endif

#else
// Houses: the mirror of realGloss and the older shine (switch skyShine). Call before the light of the wall is worked out. bumped = normal of the pixel . direction to the eye. n = OBF2_FlatNormal. blue = the light map as it is.
// lit = part of the sun that reaches the wall. shown = colour of the texture (the shader multiplies it with 2 later, and so does this function), open = light of the original game on open ground. Both mirrors are flat and look the same way, so one
// search on the screen and in the pictures of the level is enough: two of them stood in each shader of a house.
// slope = length of the xy of the normal of the pixel in the frame of the wall: 0 = flat.
// The mirrored direction is that of the flat wall, because the normal of the pixel is not known in the world. So corrugated steel mirrored the street like a pane of glass. The part that the bumps would turn away goes into the
// roughness of realGloss: the mirror gets wider and weaker on the sides of the folds, and flat places stay as they are.
void OBF2_WallMirrors(float4 clip, float bumped, float slope, float3 n, OBF2Surface surf, float gloss, float blue, float lit, float3 shown, float open)
{
	float3 ray = obf2ShineRay(clip), dir = normalize(ray - 2.0 * min(dot(ray, n), 0.0) * n), part = float3(0.0, 0.0, 0.0);
	float rough = surf.a2 > 0.0 ? sqrt(sqrt(surf.a2)) : OBF2_SpecRough(OBF2_SHINE_ROUGH, surf.turn * OBF2_SpecAA()), sky = obf2BakedOpenWall(blue);
	float wide = obf2GlossOn > 0.0 ? OBF2_SpecRough(rough, min(slope * slope, OBF2_GLOSS_BUMPS)) : rough;
	bool older = OBF2RealLight[4].w > 0.0 && OBF2RealLight[0].w > 0.0 && obf2GlossOn < 1.0;
	float shine = obf2ShinePart(bumped, rough), shineSeen = older ? obf2ShineSeen(shine) : 0.0, glossSeen = 0.0;
	// What stands there: the pictures of the level (switch localMirror), and things of the street before them (switch streetMirror). The pictures come first of all here: their search holds the most values, and what is worked
	// out before it has to wait beside them.
	float4 street = float4(0.0, 0.0, 0.0, 0.0), here = float4(0.0, 0.0, 0.0, 0.0);
	float3 place = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w, dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w);
	[branch] if (OBF2LocalMirror[0].w > 0.5 && (shineSeen > 0.0 || obf2GlossOn > 0.0)) here = OBF2_LocalMirror(place + n * 0.4, dir, wide);
	shown *= 2.0;
	[branch] if (obf2GlossOn > 0.0)
	{
		part = obf2GlossShares(clamp(bumped, 0.03, 1.0), wide, surf.metal * OBF2_GLOSS_SHEET, gloss > 0.99 ? 0.2 : gloss, sky, shown * open);      // 1 = the texture has no gloss picture at all (about every tenth house texture)
		glossSeen = obf2GlossSeen(part);
		// A rough surface mirrors a wide part of its surroundings, and the light that reaches it is the sum of these surroundings. So in a room its mirror cannot be much lighter than its own light. The pictures of the street
		// and of the level do not know that: the roof of a dark hangar shone green and violet from the ground outside. The smaller the lobe (roughness to the power of 4), the lighter a spot in it may be. Not where the roughness is not known: that can be glass.
		float small = max(OBF2_GLOSS_LIMIT / wide, 1.0);
		if (surf.a2 > 0.0) obf2GlossMost = obf2GlossPart * small * small * small * small * lerp(1.0, OBF2_GLOSS_OUTSIDE, saturate(sky));
	}
	// The way through the picture takes one direction for each pixel, and on a rough surface that is grain like in a dark photo. The pictures of the level are blurred for the roughness already, so there they count alone.
	glossSeen *= 1.0 - here.a * smoothstep(OBF2_STREET_CLEAN, OBF2_STREET_CLEAN + 0.15, wide);
	float2 noise = obf2StreetNoise(clip);                      // not in the branch
	[branch] if (OBF2StreetMirror[3].x > 0.0 && max(shineSeen, glossSeen) > 0.0) street = OBF2_Street(place, ray, n, wide, noise, 1.0);
	street = obf2StreetMean(clip, street, wide);

	[branch] if (older)
	{
		obf2ShineOn = shown;
		obf2Shine = obf2SkyShineOf(dir.y, n.y, shine, rough, sky, float4(street.rgb, street.a * shineSeen), shineSeen > 0.0 ? here : float4(0.0, 0.0, 0.0, 0.0)) * ((1.0 - 0.6 * surf.metal) * (1.0 - obf2GlossOn));      // metal is strong from the front already, and that is in its texture
	}
	[branch] if (obf2GlossOn > 0.0)
		obf2GlossLight(part, n, dir, n, wide, max(lit, sky), 1.0, OBF2_WALLCLOUDS, float4(street.rgb, street.a * glossSeen), here);
}
#endif

#ifndef OBF2_REALLIGHT_WALL
// Glass of vehicles and lenses of scopes: what stands in the place of the old picture of the surroundings. old = that picture, light = what the shader will multiply it with, open = as for OBF2_RealLight.
// way = mirrored direction, even = normal without the bumps. First the things in the picture on the screen (switch streetMirror), then the pictures of the level (localMirror), then the sky and the ground (skyMirror).
float3 OBF2_GlassSees(float4 clip, float3 way, float3 even, float3 old, float3 light, float3 open)
{
	way = normalize(way);
	float least = OBF2_SkyLeast(way);                          // not in the branch
#if !(_HASPERPIXELLIGHTING_ && _HASENVMAP_)
	float2 noise = obf2StreetNoise(clip);                      // a pane is so clean that it needs no mean of the block
#endif
	float rough = OBF2_GLASS_ROUGH(way);
	[branch] if (OBF2RealLight[0].w > 0.0 && obf2GlossOn < 0.99)      // 1 = this mirror is not used here
	{
		float3 white = max(light, 0.05);
		float level = obf2Lum(open);
		float3 seen = old;
		[branch] if (OBF2_SkyIsThere())
		{
			float3 ground = OBF2_REAL_GROUND * OBF2RealLight[2].z * (OBF2RealLight[0].rgb * (0.7 * OBF2RealLight[1].w) + OBF2RealLight[1].rgb);
			seen = lerp(level * obf2Film(ground), pow(OBF2_SkySeen(way, rough, least), 1.0 / 2.2), smoothstep(-0.04, 0.04, way.y));      // the sky as it stands on the screen
			seen = lerp(old, min(seen / white, 4.0), OBF2RealLight[0].w);
		}
	#if _HASPERPIXELLIGHTING_ && _HASENVMAP_
		float4 street = obf2GlassStreet, here = obf2GlassHere;      // OBF2_ThingMirrors has looked already
	#else
		float3 view = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
		float3 place = view + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w);
		float4 street = float4(0.0, 0.0, 0.0, 0.0), here = street;
		[branch] if (OBF2StreetMirror[3].x > 0.0 && OBF2_SkyIsThere())
			street = OBF2_Street(place, normalize(view), normalize(way - normalize(view)), rough, noise, 1.0);
		[branch] if (OBF2LocalMirror[0].w > 0.5 && street.a < 0.99)
			here = OBF2_LocalMirror(place + even * 0.4, way, rough);
	#endif
		seen = lerp(seen, min(level * obf2Film(here.rgb) / white, 4.0), here.a * OBF2RealLight[0].w);
		old = lerp(seen, min(level * obf2Film(street.rgb) / white, 4.0), street.a * OBF2RealLight[0].w);
	}
	return old;
}
#endif
#endif
