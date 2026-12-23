// OpenBF2: the light of real fog ("2026 realistic", switch volumetricFog). Used by openbf2_fogvolume.fx for the scene and by the water, which is drawn later and has fog of its own: both must
// have the same colour, or a river would stand out from its banks. Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM`.
//
// Fog of water droplets throws most light forward: a bright narrow glow round the sun and a wide one, grey fog with the sun in the back. The shape of both lobes: Jendersie and d'Eon 2023
// (Henyey-Greenstein and Draine), once for light that was scattered once, once wider for light that was scattered more often. Weather, sun, sky and the light of the rest of the sky for each map:
// realistic-maps.csv, note 22-realistic-2026.md. [CHOSEN]: the weather, the contrast of film (1.75 / 2.2) and the brightness of the fog; it is set so that the horizon has the mean brightness of the
// painted sky of the map.
//
// fog[0] rgb = light of the sun, w = optical depth on the way to the sun     fog[1] rgb = rest light level, w = size of the droplets (5 or 10 micrometres)
// fog[2] rgb = rest light 5 degrees up, w = 1 when the level has values        fog[3] rgb = rest light 20 degrees up
#ifndef OBF2_FOGLIGHT_HLSLI
#define OBF2_FOGLIGHT_HLSLI

float obf2FogHG(float c, float g) { float g2 = g * g; return (1.0 - g2) * 0.0795775 * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), -1.5); }
// c = cosine between the view and the direction to the sun, k = 1 for light that was scattered once, smaller = wider lobes
float obf2FogDroplets(float c, float k, float size)
{
	float4 s = size < 7.5 ? float4(0.970678, 0.508342, 17.0681, 0.447829) : float4(0.988177, 0.555671, 21.9955, 0.481955);
	float gh = s.x * k, gd = s.y * k;
	return (1.0 - s.w) * obf2FogHG(c, gh) + s.w * obf2FogHG(c, gd) * (1.0 + s.z * c * c) / (1.0 + s.z * (1.0 + 2.0 * gd * gd) / 3.0);
}

// Colour of complete fog in the picture. up = height of the view direction (sine), lit = part of the fog on the way that the sun reaches.
float3 OBF2_FogOnScreen(float4 fog[4], float c, float up, float lit)
{
	float size = fog[1].w, t = exp(-fog[0].w);
	float direct = min(obf2FogDroplets(c, 1.0, size), 30.0) * t;
	float more = (1.0 - t) * exp(-0.357 * fog[0].w) * (0.748 * min(obf2FogDroplets(c, 0.989, size), 30.0) + 1.057 * obf2FogDroplets(c, 0.595, size));
	float3 rest = up < 0.0872 ? lerp(fog[1].rgb, fog[2].rgb, saturate(up / 0.0872)) : lerp(fog[2].rgb, fog[3].rgb, saturate((up - 0.0872) / (0.342 - 0.0872)));
	float3 light = fog[0].rgb * (direct * lit + more) + rest;
	float3 v = pow(0.18 * pow(max(light, 1e-5) / 0.18, 1.75), 1.0 / 2.2);
	return v < 0.75 ? v : 0.75 + 0.25 * (1.0 - exp(-(v - 0.75) / 0.25));                       // soft shoulder, for as long as the picture has no float target and no exposure control
}

// The fog low over the ground has this light in full; high up in the picture the sky stays as it is. `y` = height of the view direction (sine of the angle).
float OBF2_FogLow(float y) { return 1.0 - smoothstep(0.12, 0.80, y); }
#endif
