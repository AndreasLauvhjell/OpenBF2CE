// OpenBF2: the light of real fog ("2026 realistic", switch volumetricFog). Used by openbf2_fogvolume.fx for the scene and by the water, which is drawn later and has fog of its own: both must
// have the same colour, or a river would stand out from its banks. Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM`.
//
// Fog of water droplets throws most light forward: a bright narrow glow round the sun and a wide one, grey fog with the sun in the back. The shape of both lobes: Jendersie and d'Eon 2023
// (Henyey-Greenstein and Draine), once for light that was scattered once, once wider for light that was scattered more often. Weather, sun, sky and the light of the rest of the sky for each map:
// realistic-maps.csv, note 22-realistic-2026.md. [CHOSEN]: the weather, the contrast of film (1.75 / 2.2) and the brightness of the fog: at right angles to the sun complete fog has the
// fog colour of the map, which is the colour of its painted sky at the horizon (enhancedRealFog in Geom/EnhancedRealLight.cpp).
//
// fog[0] rgb = light of the sun, w = optical depth on the way to the sun     fog[1] rgb = rest light level, w = size of the droplets (5 or 10 micrometres)
// fog[2] rgb = rest light 5 degrees up, w = 0 without values for the level, else 2 - obf2OpenAir        fog[3] rgb = rest light 20 degrees up, w = dust in the air, optical depth per metre (0 = none)
#ifndef OBF2_FOGLIGHT_HLSLI
#define OBF2_FOGLIGHT_HLSLI

// Part of the dust that the air in the open keeps: 1 = all of it. Less with the switch clearAir. A dark room keeps all, see shaftsAt in openbf2_fogvolume.fx.
float obf2OpenAir(float w) { return saturate(2.0 - w); }

float obf2FogHG(float c, float g) { float g2 = g * g; return (1.0 - g2) * 0.0795775 * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), -1.5); }
// c = cosine between the view and the direction to the sun, k = 1 for light that was scattered once, smaller = wider lobes
float obf2FogDroplets(float c, float k, float size)
{
	float4 s = size < 7.5 ? float4(0.970678, 0.508342, 17.0681, 0.447829) : float4(0.988177, 0.555671, 21.9955, 0.481955);
	float gh = s.x * k, gd = s.y * k;
	return (1.0 - s.w) * obf2FogHG(c, gh) + s.w * obf2FogHG(c, gd) * (1.0 + s.z * c * c) / (1.0 + s.z * (1.0 + 2.0 * gd * gd) / 3.0);
}

// Light to picture and back. The curve is one of film, with a soft shoulder for as long as the picture has no float target and no exposure control: (0.18 * (light / 0.18) ^ 1.75) ^ (1 / 2.2), written
// with one power, because a pixel asks for it several times.
float3 obf2FogCurve(float3 light)
{
	float3 v = 1.7942559 * pow(max(light, 1e-5), 1.75 / 2.2);
	return v < 0.75 ? v : 0.75 + 0.25 * (1.0 - exp(-(v - 0.75) / 0.25));
}
float3 obf2FogCurveBack(float3 v)
{
	v = clamp(v, 1e-3, 0.99);
	v = v < 0.75 ? v : 0.75 - 0.25 * log(1.0 - (v - 0.75) / 0.25);
	return 0.4795469 * pow(v, 2.2 / 1.75);
}

// Colour of complete fog in the picture. up = height of the view direction (sine), lit = part of the fog on the way that the sun reaches.
float3 OBF2_FogOnScreen(float4 fog[4], float c, float up, float lit)
{
	float size = fog[1].w, t = exp(-fog[0].w);
	float direct = min(obf2FogDroplets(c, 1.0, size), 30.0) * t;
	float more = (1.0 - t) * exp(-0.357 * fog[0].w) * (0.748 * min(obf2FogDroplets(c, 0.989, size), 30.0) + 1.057 * obf2FogDroplets(c, 0.595, size));
	float3 rest = up < 0.0872 ? lerp(fog[1].rgb, fog[2].rgb, saturate(up / 0.0872)) : lerp(fog[2].rgb, fog[3].rgb, saturate((up - 0.0872) / (0.342 - 0.0872)));
	float3 light = fog[0].rgb * (direct * lit + more) + rest;
	return obf2FogCurve(light);
}

// 1 = the fog of the map is as bright as on a day, 0.36 on Operation Clean Sweep.
float obf2FogBright(float3 map) { return pow(clamp(dot(map, float3(0.299, 0.587, 0.114)) / 0.6, 0.1, 1.0), 1.8); }
// The glow towards the sun, softly limited: the painted sky has a glow of its own already, and nobody may vanish in a white area. `map` = the fog colour of the map, up = height of the view direction (sine).
// Over the horizon it falls to a third within 14 degrees: with the full glow the clouds on the side of the sun were one white area (Sharqi Peninsula, 2026-12-24). A hill in the fog gets the same as the sky
// beside it. Fog of large droplets (Songhua Stalemate) keeps all of it.
float3 OBF2_FogGlow(float4 fog[4], float3 light, float3 map, float up)
{
	// Under a dark sky (Operation Clean Sweep, a dark blue morning) the full glow was brighter than the fog itself: a bright white-blue wall towards the sun. So a dark fog gets less.
	float top = OBF2_FOGR_GLOW * obf2FogBright(map);
	float3 more = max(light - map, 0.0);
	float share = fog[1].w < 7.5 ? 1.0 - OBF2_FOGR_SKY_LESS * smoothstep(0.0, 0.25, up) : 1.0;
	return max(min(light, map), OBF2_FOGR_SHADE * map) + top * share * (1.0 - exp(-more / top));
}

// What the dust adds to the picture, `more`, with a soft limit that keeps its colour: thin rays between houses stay as they are, and a hill or a house towards a low sun keeps its shape. Without the limit a dark hill 100 m
// away had 210 of 255 on Sharqi Peninsula, as bright as the sky. The painted sky holds the light of the air already, so it gets a third. hazy = how much of the pixel is fog, 1 = sky: complete fog
// gets what the sky beside it gets, so nothing stands out in it.
float3 obf2DustLimit(float3 more, float hazy)
{
	float most = max(more.r, max(more.g, more.b)) / OBF2_DUST_MOST;
	return more * (rsqrt(1.0 + most * most) * lerp(1.0, OBF2_DUST_SKY, smoothstep(0.5, 1.0, hazy)));
}
// Thin dust that the sun shines on. `picture` = the finished colour behind it, c = cosine between the view and the direction to the sun, dust = 0..1, part of the reach of the dust that is in the sun.
// Dust throws less light straight on than droplets do, so one wide lobe is enough. Only light is added, on the scale of light: a dark doorway shows the rays well, a white wall hardly at all.
// bright = OBF2_DustBright, the same number for the whole picture.
float OBF2_DustBright(float4 fog[4]) { return obf2FogBright(OBF2_FogOnScreen(fog, 0.0, 0.0, 1.0)); }      // at right angles to the sun this is the fog colour of the map: a dark one gets less dust, as with the glow
float3 OBF2_DustOnScreen(float4 fog[4], float3 picture, float c, float dust, float hazy, float bright)
{
	float depth = fog[3].w * OBF2_DUST_REACH * dust;
	if (depth <= 0.0) return picture;
	depth *= bright;
	float3 light = fog[0].rgb * (exp(-fog[0].w) * obf2FogHG(c, OBF2_DUST_FORWARD) * depth);
	float3 before = obf2FogCurveBack(picture);
	return picture + obf2DustLimit(obf2FogCurve(before + light) - clamp(picture, 1e-3, 0.99), hazy);      // the second one is obf2FogCurve(before)
}
// The same for a pixel that knows only its own distance (water): everything in the sun, over flat ground. metres = distance to the camera, clear = calcFog.
float OBF2_DustAlong(float metres, float clear) { return (1.0 - exp(-metres / OBF2_DUST_REACH)) * (0.5 + 0.5 * clear); }

// The fog low over the ground has this light in full; high up in the picture the sky stays as it is. `y` = height of the view direction (sine of the angle).
float OBF2_FogLow(float y) { return 1.0 - smoothstep(0.12, 0.80, y); }
#endif
