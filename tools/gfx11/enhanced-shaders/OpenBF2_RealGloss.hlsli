// OpenBF2: one mirror for vehicles, weapons and crates (switch openbf2.gfx.enhanced.realGloss, "2026 realistic", needs realLight). Own code, text book formulas (GGX, Smith, Schlick, split sum).
// Only for RaShaderBM. Include after RaShaderBMCommon.fx, OpenBF2_SkyShine.hlsli and the lines that set _HASENVMAP_ and _HASNORMALMAP_, inside `#if OBF2_REALISM && OBF2_SM5`. Define OBF2_REALGLOSS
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
//   4. Gloss says HOW MUCH shines in this game: it scales paint and plastic from OBF2_GLOSS_LEAST to 1, never metal.
// Checked by calculation, a ball seen from all sides, 4 maps, in sun, shade and a hangar: the mean brightness changes by -4 to +5 % against mirror 1 and skyShine 1, +0.6 % over all
// cases. It depends on the picture of the surroundings, which counts no more: a very light one gave dark paint up to 8 % more than this mirror does, a very dark one 9 % less.
//
// Not changed: the highlight of the sun, the light of lamps, the alpha, and all variants for point lights. Variants without light per pixel have no normal: they keep the older reflection.
// Glass keeps it too (OBF2_GlossUse).
//
//   OBF2SurfaceParams.w = strength (realGloss), 0 = the older reflections
#ifndef OBF2_REALGLOSS_HLSLI
#define OBF2_REALGLOSS_HLSLI

// Share of this mirror at this pixel. whole = 1, or the alpha of the texture where that means transparency: glass and the marks of a sight stay as they are.
void OBF2_GlossUse(float whole) { obf2GlossOn = saturate(OBF2SurfaceParams.w) * OBF2RealLight[0].w * saturate(10.0 * whole - 9.0); }

// x = A, y = B. r = roughness, n = normal . direction to the eye
float2 obf2GlossSplit(float r, float n)
{
	float edge = exp(0.30 - 3.96 * r - n * (2.27 - 1.04 * r + 6.27 * n));
	float sum = 1.0 - r * (0.30 - 0.82 * n + r * (-0.22 + n * (2.70 - 0.47 * r - 0.81 * n)));
	return float2(max(sum - edge, 0.0), edge);
}

// Normal of the model without its bumps, in the world. way = mirrored direction from the vertices. Where it says nothing (edge of a thing, seen from the side) the side of the triangle counts.
float3 OBF2_GlossEven(float4 clip, float3 way)
{
	float3 side = obf2SideOf(clip), both = normalize(way) - obf2ShineRay(clip);
	return dot(both, side) > 0.1 ? normalize(both) : side;
}

// Call after OBF2_UseBounceMap and before OBF2_RealLight. normal, toSun and toHalf as in OBF2_ThingShine. even = normal without the bumps, in the world. roof = OBF2_RoofOpen.
// lit = 1 where the sun reaches the ground here. shown = colour of the texture times the light of the original game on open ground, as OBF2_RealLight takes it.
void OBF2_ThingGloss(float4 clip, float3 normal, float3 toSun, float3 toHalf, float3 even, OBF2Surface surf, float gloss, float roof, float lit, float3 shown)
{
#ifdef OBF2_GLOSSCUBE
	float3 dx = ddx(even), dy = ddy(even);                    // not in the branch
	float pixel = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12)) + 7.0;      // level of the cube with a texel as large as this pixel: 64 texels for a turn of 1, and the mirrored direction turns twice as far as the normal
#endif
	[branch] if (obf2GlossOn > 0.0)
	{
		float3 ray = obf2ShineRay(clip), toEye = 2.0 * dot(toSun, toHalf) * toHalf - toSun;
		float facing = clamp(dot(normal, toEye), 0.03, 1.0);
		float rough = surf.a2 > 0.0 ? sqrt(sqrt(surf.a2)) : lerp(0.9, OBF2_SHINE_PAINT, saturate(2.0 * gloss));      // as OBF2_ThingShine
		float metal = surf.metal;

	#if !_HASNORMALMAP_
		float3 n = normalize(normal);                         // it is in the world already
	#elif _HASCOCKPIT_
		float3 n = even;                                      // the sun of a cockpit turns with the cockpit, so it cannot carry the normal over into the world
	#else
		float turn = dot(OBF2SunDirection.xyz, ray);           // looking along the sun the two directions are one, and obf2ThingNormal knows nothing
		float3 n = normalize(lerp(even, obf2ThingNormal(normal, toSun, toEye, ray, even), smoothstep(0.03, 0.15, 1.0 - turn * turn)));
	#endif
		float3 dir = normalize(ray - 2.0 * min(dot(ray, n), 0.0) * n);

		// How much is mirrored: here, and at a straight look
		float3 colour = pow(clamp(shown, 0.25, 1.0), 2.2), F0 = lerp(float3(OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN, OBF2_GLOSS_PLAIN), colour, metal);      // the same limits as in OBF2_RealLight
		float much = lerp(lerp(OBF2_GLOSS_LEAST, 1.0, saturate(4.0 * gloss)), 1.0, metal);
		float2 now = obf2GlossSplit(rough, facing), straight = obf2GlossSplit(rough, 1.0);
		float3 part = (F0 * now.x + now.y) * much, usual = (F0 * straight.x + straight.y) * much;
		obf2GlossColour = colour;
		obf2GlossLeft = saturate((1.0 - part) / max(1.0 - usual, 0.05));
		obf2GlossPaint = min(usual * lerp(1.0, lerp(OBF2_GLOSS_PAINTED, 1.0, metal), roof), colour);

		// Sky and ground in this direction. The sky is brighter low down and round the sun (the curve of obf2SkyThere, but 1 = its mean over all directions).
		float low = 1.0 - saturate(dir.y);
		float there = (20.0 * exp(1.7 * (dot(dir, OBF2RealLight[6].xyz) - 1.0)) + 1.0 + 12.5 * pow(max(low, 1e-4), 1.64)) / (11.55 + 3.9 * OBF2RealLight[6].y);
		float3 sky = OBF2RealLight[1].rgb, back = OBF2_REAL_GROUND * OBF2RealLight[2].z;
		float3 ground = back * (OBF2RealLight[0].rgb * (0.7 * OBF2RealLight[1].w * lit) + sky);
		obf2GlossOpen = max(obf2Lum(lerp(ground, sky, 0.5 + 0.5 * even.y)), 1e-3);                      // what an open place gives to this side of the thing
		sky = lerp(sky, obf2Lum(sky), OBF2_SHINE_PALE * low) * lerp(1.0, there, OBF2RealLight[6].w);
		float high = lerp(smoothstep(-0.7 * rough, 0.7 * rough, dir.y), 1.0, saturate(2.0 * n.y - 1.0));

		// The picture of the surroundings is old and holds no real light: 128 texels, one for a level. So only its PATTERN counts, its brightness against its own very blurred self. A square of it
		// would be light (power 2.2), but that makes the mean larger than 1: 1 + 2.2 * difference keeps it. Under a roof it fades: it shows the open place.
		float pattern = 1.0;
	#ifdef OBF2_GLOSSCUBE
		float a2 = surf.a2 > 0.0 ? surf.a2 : rough * rough * rough * rough + surf.turn;
		float level = max(0.5 * log2(a2) + 8.29, pixel);                                              // a texel as large as the lobe: 4 pi a2 of the 4 pi / (6 * 128 * 128) that a texel has
		[branch] if (level < OBF2_GLOSS_BLUR)
		{
			float blurred = obf2Lum(texCUBElod(OBF2_GLOSSCUBE, float4(dir, OBF2_GLOSS_BLUR)).rgb), sharp = obf2Lum(texCUBElod(OBF2_GLOSSCUBE, float4(dir, max(level, 0.0))).rgb);
			pattern = lerp(1.0, max(1.0 + 2.2 * (sharp - blurred) / max(blurred, 0.04), 0.15), roof * roof);
		}
	#endif

		// Things of the street take the place of sky and ground (switch streetMirror). As in obf2SkyShine: where the surface hardly mirrors more than at a straight look, the way of the ray is not worth it.
		float4 street = float4(0.0, 0.0, 0.0, 0.0);
		float seen = saturate((obf2Lum(part) - 0.042) * 80.0);
		[branch] if (OBF2StreetMirror[3].x > 0.0 && seen > 0.0)
		{
			float3 view = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
			street = OBF2_Street(view + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), ray, n, rough, obf2StreetNoise(clip), 1.0);
			street.a *= seen;
			obf2StreetSeen = street.a;
		}
		obf2GlossSky = part * lerp(ground, sky, high) * (pattern * (1.0 - street.a));
		obf2GlossStreet = part * street.rgb * street.a;
	}
}
#endif
