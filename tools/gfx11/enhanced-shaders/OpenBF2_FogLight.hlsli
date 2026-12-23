// OpenBF2: the light of real fog ("2026 realistic", switch volumetricFog). Used by openbf2_fogvolume.fx for the scene and by the water, which is drawn later and has fog of its own: both must
// have the same colour, or a river would stand out from its banks. Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM`.
//
// The numbers were fitted to path traced fog of water droplets with all orders of scattering (note 22-realistic-2026.md): a whole view ray is within about 25 % of the reference, typically 12 %.
// The narrow lobe is the light that was scattered once (Henyey-Greenstein and Draine, after Jendersie and d'Eon 2023), the wide one stands for all light that was scattered more often.
#ifndef OBF2_FOGLIGHT_HLSLI
#define OBF2_FOGLIGHT_HLSLI

static const float OBF2_FOG_F = 0.754;                       // part of the scattering that really turns the light: weights between two distances are T(z0)^F - T(z1)^F

float obf2FogHG(float c, float g) { float g2 = g * g; return (1.0 - g2) * 0.0795775 * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), -1.5); }
float obf2FogDroplet(float c)
{
	const float gh = 0.98818, gd = 0.55567, al = 21.996, w = 0.48196;
	return min((1.0 - w) * obf2FogHG(c, gh) + w * obf2FogHG(c, gd) * (1.0 + al * c * c) / (1.0 + al * (1.0 + 2.0 * gd * gd) / 3.0), 30.0);
}
// Light that one place in the fog sends to the eye, for a sun light of 1 (x) and a sky light of 1 (y), in the units of  sun * N.L + sky  on a white surface.
//   c      cosine between the view and the direction to the sun       up     height of the view direction      sunUp  height of the direction to the sun
//   depth  optical depth from the place straight up to the top of the fog      all  the same for the whole layer      lit  1 = the sun reaches the place, 0 = shade
float2 OBF2_FogSource(float c, float up, float sunUp, float depth, float all, float lit)
{
	float ts = OBF2_FOG_F * depth / max(sunUp, 0.08);
	float fill = 1.0 - exp(-0.377 * OBF2_FOG_F * all / (abs(up) + 0.201));
	float direct = obf2FogDroplet(c) / OBF2_FOG_F * exp(-ts);
	float spread = fill * (1.867 * exp(-0.282 * ts) * obf2FogHG(c, 0.604) + 0.0353 * exp(-0.020 * ts)) + 0.013 * sunUp;
	return 3.14159265 * float2(direct * lit + spread * lerp(0.35, 1.0, lit), 0.185 * exp(-0.078 * depth + 0.734 * up));
}

// Bends light above `knee` softly towards 1 and keeps its hue, so a bright fog gets white slowly and not in one step. For as long as the picture has no float target and no exposure control.
float3 OBF2_FogTop(float3 c)
{
	const float knee = 0.80;
	float top = max(c.r, max(c.g, c.b));
	float bent = top <= knee ? top : 1.0 - (1.0 - knee) * exp(-(top - knee) / (1.0 - knee));
	return c * (bent / max(top, 1e-4));
}

// The fog low over the ground has this light in full; high up in the picture the sky stays as it is. `y` = height of the view direction (sine of the angle).
float OBF2_FogLow(float y) { return 1.0 - smoothstep(0.12, 0.80, y); }

// Colour of the fog from its light. `parts` = OBF2_FogSource, summed over the ray and divided by the sum of the weights. The brightness of the picture has no real unit, so the light is scaled:
// fog in the sun, OBF2_FOGR_USUAL away from the direction of the sun, is as bright as the fog colour of the map (`map`). Of its hue only a part is used.
float3 OBF2_FogColour(float3 map, float2 parts, float sunUp, float all, float3 sun, float3 sky)
{
	const float3 lum = float3(0.299, 0.587, 0.114);
	float2 usual = OBF2_FogSource(OBF2_FOGR_USUAL, 0.02, sunUp, all, all, 1.0);
	float bright = dot(map, lum);
	float scale = bright / max(dot(sun * usual.x + sky * usual.y, lum), 1e-3);
	return OBF2_FogTop((sun * parts.x + sky * parts.y) * scale * lerp(float3(1.0, 1.0, 1.0), map / max(bright, 1e-3), OBF2_FOGR_TINT));
}
#endif
