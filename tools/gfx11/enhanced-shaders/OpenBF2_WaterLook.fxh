// bf2ce-enhanced: water LOOK layer. D3D9 effect HLSL (vec3/scalar from shaders/dataTypes.fx), ps_2_0 compatible. NEVER COMPILED (building is not allowed on this task).
// Owner: thread "Graphics: DX12 enhanced". The wave/flow side (geometry, TN, foam mask) belongs to thread "Physics: Real water".
// Design: docs/bf2ce/dx12-enhanced.md.
//
// Included by our copy of shaders/RaShaderWaterBase.fx (same file name as stock, mod mounted first) right before the stock pixel shader `Water`.
// Every option is a COMPILE define written into the virtual RaDefines.fx by Geom/EnhancedWaterDefines.cpp from the switches
//   openbf2.gfx.enhanced.waterFresnel -> OBF2_WATER_FRESNEL      openbf2.gfx.enhanced.waterGlitter -> OBF2_WATER_GLITTER
//   openbf2.gfx.enhanced.waterDepthColor -> OBF2_WATER_DEPTHCOLOR (the colour itself: OpenBF2_WaterDepth.hlsli)
// OBF2_WATER_LOOK is defined when at least one is on. With none on, the call in `Water` is compiled out and the stock lines run: identical shader.
// A define that is on costs ALU only for itself (ps_2_0 has 64 arithmetic slots; Fresnel ~6, glitter ~8 + one texture fetch; NOT measured).
//
// The wave data enter only through the arguments below, so the Real-water shader can call the same function with its own TN:
//   TN        final normal (x east, y up, z north) with all wave slope / flow blending applied
//   TN2       small-scale second normal (OBF2_WATER_GLITTER only)
//   lookup    camera-to-pixel vector (world, not normalised)
//   sunDir    Lights[0].dir
//   shadFac   lightmap.g times the dynamic shadow factor
//   clearSky  0..1, how much of the sun gets through the clouds. Behind clouds the wide shine gets weaker and the sharp sparks go away (white pools lay on the river of Songhua)
#ifndef OBF2_WATERLOOK_FXH
#define OBF2_WATERLOOK_FXH

#ifndef OBF2_FRESNEL_F0
#define OBF2_FRESNEL_F0 0.02
#endif
#ifndef OBF2_FRESNEL_POWER
#define OBF2_FRESNEL_POWER 5.0
#endif
#ifndef OBF2_FRESNEL_STRENGTH
#define OBF2_FRESNEL_STRENGTH 1.0
#endif
#ifndef OBF2_GLITTER_POWER
#define OBF2_GLITTER_POWER 128.0
#endif
#ifndef OBF2_GLITTER_STRENGTH
#define OBF2_GLITTER_STRENGTH 1.0
#endif

#if defined(OBF2_SM5) && OBF2_TIER >= 2020
static float2 OBF2WaterWaves = float2(0, 0);          // the part of TN.xz that comes from the sea waves, 0 = flat water
static float2 obf2Ripples = float2(0, 0);                // slope of the short ripples (openbf2_waterbase_enhanced.fx)
// The normal with only a share of the ripples of the normal map, which are too steep. The waves have their true slope and keep all of it, and so do the short ripples.
float3 obf2Calmer(float3 normal, float share)
{
	return float3(lerp(OBF2WaterWaves, normal.xz, share) + obf2Ripples, max(normal.y, 0.2)).xzy;
}
#endif

#if defined(OBF2_SM5) && OBF2_TIER >= 2020 && OBF2_REALISM
#define OBF2_WATER_BODY_IN_SHADE 1
// Water in the shade. Two kinds of light come from water: the mirrored sky, which the shade of a house does not touch, and light that went into the water and came out again (its colour), which loses the sun.
// So the shade shows well where one looks down into murky water, and hardly at a flat angle or on clear water. Sums of light are made in light, not on the scale of the screen.
// Checked with a simulation of the light in the water: half a metre inside the shade less than a tenth of the sun is left.
static float3 obf2BodyLeft = float3(1, 1, 1);            // part of its light that the water still gets
static bool obf2BodyKnown = false;                       // true = obf2BodyLeft is found, in the sun too, where it is 1
float obf2BodyCurve() { return 1.0 / (OBF2RealLight[0].w > 0.0 ? clamp(OBF2RealLight[2].y, 0.4, 1.0) : 0.68); }      // from the screen to light: the film curve of the ground beside the water
// body = colour of the water in the sun, mirrored = what it mirrors, share = how much of that. Returns the colour that gives the right sum when it is mixed with the mirror on the scale of the screen.
float3 obf2BodyInShade(float3 body, float3 mirrored, float share)
{
	[branch] if (min(obf2BodyLeft.r, min(obf2BodyLeft.g, obf2BodyLeft.b)) < 0.999)
	{
		float curve = obf2BodyCurve();
		float own = max(1.0 - share, 0.02);
		float3 colour = max(body, 1e-3), mirror = max(mirrored, 0.0) * share;
		float3 light = pow(max(mirrored, 1e-3), curve) * share, water = pow(colour, curve) * own;
		float3 darker = pow((light + water * obf2BodyLeft) / (light + water), 1.0 / curve);
		body = clamp(((mirror + colour * own) * darker - mirror) / own, 0.0, colour);
	}
	return body;
}
#endif

#ifdef OBF2_WATER_LOOK
#ifdef OBF2_WATER_DEPTHCOLOR
static scalar OBF2WaterShare = 0;                     // out of the last call, for OBF2_WaterDepthColour: how much the water mirrors ...
static vec3 OBF2WaterGlint = vec3(0, 0, 0);           // ... and the light of the sun on it
#endif
// envcol, waterColor, specColor, specTerm, lerpMod, lightmapR, waterAlpha: the stock values from the stock pixel shader
// (specTerm = pow(...) * SpecularColor.a, 0 when the effect has no specular; specColor 0 then too).
vec4 OBF2_WaterLook(vec3 envcol, vec3 waterColor, vec3 specColor, scalar specTerm, scalar lerpMod,
                    scalar lightmapR, scalar waterAlpha, vec3 TN, vec3 TN2, vec3 lookup, vec3 sunDir,
                    scalar shadFac, scalar clearSky)
{
	vec4 finalColor;
	scalar envRatio = COLOR_ENVMAP_RATIO + lerpMod;   // stock
	scalar alpha = lightmapR + waterAlpha;            // stock
	scalar spec = specTerm;                           // stock

#ifdef OBF2_WATER_FRESNEL
	// Schlick; head-on mostly water colour, grazing mostly reflection. Stock mixes a fixed 0.4 (its USE_FRESNEL alpha is commented out in the 3D shaders).
#if defined(OBF2_SM5) && OBF2_TIER >= 2020
	// Water with ripples mirrors less at a flat angle than a pane of glass: one sees the sides of the ripples that face the eye. The mean over ripples with this slope (Bruneton, Neyret and
	// Holzschuch, "Real-time realistic ocean lighting", 2010). The normal map shows the long ripples of near water only, so the slope that is left for the mean grows with the distance.
	scalar slope = lerp(OBF2_WATER_SLOPE_NEAR, OBF2_WATER_SLOPE_FAR, saturate(length(lookup) / 150.0));
	scalar nv = saturate(dot(normalize(-lookup), normalize(obf2Calmer(TN, OBF2_WATER_RIPPLE))));
	scalar fr = OBF2_FRESNEL_F0 + (1 - OBF2_FRESNEL_F0) * pow(1 - nv, 5.0 * exp(-2.69 * slope)) / (1.0 + 22.7 * pow(slope, 1.5));
#else
	scalar nv = saturate(dot(normalize(-lookup), normalize(TN)));
	scalar omn = 1 - nv;
	scalar o2 = omn * omn;
	scalar fr = OBF2_FRESNEL_F0 + (1 - OBF2_FRESNEL_F0) * (o2 * o2 * omn);   // power 5 as square-square-multiply
#endif
	envRatio = lerp(envRatio, saturate(fr + lerpMod), OBF2_FRESNEL_STRENGTH);
#endif

#ifdef OBF2_WATER_GLITTER
	// sun glitter: tight lobe on the sum of the large and a small normal, damped by the shadow; moves with the ripples
	vec3 Ng = normalize(TN + TN2 * 0.6);
	vec3 rg = normalize(reflect(lookup, Ng));
	scalar sg = saturate(dot(-sunDir, rg));
#ifdef OBF2_SPECULARAA_HLSLI
	sg = OBF2_SpecPow(sg, 128.0, OBF2_SpecTurn(rg) * OBF2_SpecAA());                                    // switch specularAA: far away the sparks become an even lane of light
#else
	sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg;   // ^128
#endif
#if defined(OBF2_SM5) && OBF2_TIER >= 2020 && OBF2_REALISM
	// The original shine is so wide that it lies on water far beside the sun, and each hole in the shade of a town was a white patch on the sea. Only its middle keeps its strength.
	spec *= lerp(OBF2_WATER_SHINE_SIDE, 1.0, saturate(spec));
#endif
	spec = spec * (0.4 + 0.6 * clearSky) + sg * OBF2_GLITTER_STRENGTH * clearSky * clearSky;
#endif

#ifdef OBF2_WATER_BODY_IN_SHADE
	waterColor = obf2BodyInShade(waterColor, envcol, saturate(envRatio));
#endif
	finalColor.rgb = (spec * specColor * shadFac) + lerp(waterColor, envcol, envRatio);   // the stock expression
	finalColor.a = alpha;
#ifdef OBF2_WATER_DEPTHCOLOR
	OBF2WaterShare = saturate(envRatio);
	OBF2WaterGlint = spec * specColor * shadFac;
#endif
	return finalColor;
}
#endif
#endif
