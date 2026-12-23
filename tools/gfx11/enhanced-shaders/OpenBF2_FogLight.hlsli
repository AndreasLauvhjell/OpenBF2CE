// OpenBF2: the light of real fog ("2026 realistic", switch volumetricFog). Own code from published formulas. Used by openbf2_fogvolume.fx for the scene and by the water, which is drawn later and
// has fog of its own: both must have the same colour, or a river would stand out from its banks. Include after OpenBF2_Tier.fxh, inside `#if OBF2_REALISM`.
#ifndef OBF2_FOGLIGHT_HLSLI
#define OBF2_FOGLIGHT_HLSLI

// How much light a cloud of droplets throws into a direction, `c` = cosine of the angle to the ray of light. 1 = the same to all sides; the average over all directions is 1.
// Henyey-Greenstein and Draine with the values of Jendersie and d'Eon, "An Approximate Mie Scattering Function for Fog and Cloud Rendering" (2023), for the light that was scattered once.
// Light that was scattered more often has lost its direction step by step: two wider lobes stand for it.
float obf2Lobe(float g, float c) { float d = 1.0 + g * g - 2.0 * g * c; return (1.0 - g * g) / (d * sqrt(d)); }
float obf2FogGlow(float c, float lit)
{
	const float d = OBF2_FOGR_DROP;
	const float gHG = exp(-0.0990567 / (d - 1.67154)), gD = exp(-2.20679 / (d + 3.91029) - 0.428934);
	const float a = exp(3.62489 - 8.29288 / (d + 5.52825)), wD = exp(-0.599085 / (d - 0.641583) - 0.665888);
	float draine = obf2Lobe(gD, c) * (1.0 + a * c * c) / (1.0 + a * (1.0 + 2.0 * gD * gD) / 3.0);
	float once = min((1.0 - wD) * obf2Lobe(gHG, c) + wD * draine, 40.0);                       // the peak within a degree of the sun is the sun itself: the sky picture has it
	// Light that was scattered often comes from the bright fog all round, so it also gets into the shade.
	return OBF2_FOGR_ONCE * once * lit + OBF2_FOGR_TWICE * obf2Lobe(0.45, c) * lerp(OBF2_FOGR_TWICE_SHADE, 1.0, lit) + OBF2_FOGR_OFTEN * obf2Lobe(0.15, c) * lerp(OBF2_FOGR_OFTEN_SHADE, 1.0, lit);
}

// Colour of the fog as a multiple of the fog colour of the map. `lit` = part of the fog that the sun reaches.
float3 OBF2_FogLight(float3 direction, float3 toSun, float3 sun, float3 sky, float lit)
{
	float3 usual = sun * OBF2_FOGR_USUAL + sky;
	return (sun * obf2FogGlow(dot(direction, toSun), lit) + sky * (1.0 - OBF2_FOGR_SKY_SHADE * (1.0 - lit))) / usual;
}
// Bends light above `knee` softly towards 1 and keeps its hue, so a bright fog gets white slowly and not in one step. For as long as the picture has no exposure control.
float3 OBF2_FogTop(float3 c)
{
	const float knee = 0.80;
	float top = max(c.r, max(c.g, c.b));
	float bent = top <= knee ? top : 1.0 - (1.0 - knee) * exp(-(top - knee) / (1.0 - knee));
	return c * (bent / max(top, 1e-4));
}

// The fog low over the ground has this light in full; high up in the picture the sky stays as it is. `y` = height of the view direction (sine of the angle).
float OBF2_FogLow(float y) { return 1.0 - smoothstep(0.12, 0.80, y); }
// Colour of the fog in one direction. `map` = fog colour of the map.
float3 OBF2_FogColour(float3 map, float3 direction, float3 toSun, float3 sun, float3 sky, float lit)
{
	return lerp(map, OBF2_FogTop(map * OBF2_FogLight(direction, toSun, sun, sky, lit)), OBF2_FogLow(direction.y));
}
#endif
