// bf2ce-pimped: water LOOK layer. D3D9 effect HLSL (vec3/scalar from shaders/dataTypes.fx), ps_2_0 compatible. NEVER COMPILED (building is not allowed on this task).
// Owner: thread "Graphics: DX12 pimped". The wave/flow side (geometry, TN, foam mask) belongs to thread "Physics: Real water".
// Design: docs/bf2ce/dx12-pimped.md.
//
// Included by our copy of shaders/RaShaderWaterBase.fx (same file name as stock, mod mounted first) right before the stock pixel shader `Water`.
// Every option is a COMPILE define written into the virtual RaDefines.fx by Geom/PimpedWaterDefines.cpp from the switches
//   openbf2.gfx.pimped.waterFresnel -> OBF2_WATER_FRESNEL      openbf2.gfx.pimped.waterGlitter -> OBF2_WATER_GLITTER
//   openbf2.gfx.pimped.waterDepthColor -> OBF2_WATER_DEPTHCOLOR
// OBF2_WATER_LOOK is defined when at least one is on. With none on, the call in `Water` is compiled out and the stock lines run: identical shader.
// A define that is on costs ALU only for itself (ps_2_0 has 64 arithmetic slots; Fresnel ~6, depth colour ~4, glitter ~8 + one texture fetch; NOT measured).
//
// The wave data enter only through the arguments below, so the Real-water shader can call the same function with its own TN:
//   TN        final normal (x east, y up, z north) with all wave slope / flow blending applied
//   TN2       small-scale second normal (OBF2_WATER_GLITTER only)
//   lookup    camera-to-pixel vector (world, not normalised)
//   sunDir    Lights[0].dir
//   shadFac   lightmap.g times the dynamic shadow factor
//   depth01   0 = shallow, 1 = deep. NOT available in the vanilla form (lightmap.r is depth only on water-plane meshes, see openbf2_waterbase_pimped.fx), so
//             OBF2_WATER_DEPTHCOLOR is undefined there. xpack form (future): saturate(waterHeight - POSITION1.y) / OBF2_DEPTH_RANGE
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
#ifndef OBF2_DEPTH_SHALLOW
#define OBF2_DEPTH_SHALLOW vec3(0.10, 0.25, 0.30)
#endif
#ifndef OBF2_DEPTH_DEEP
#define OBF2_DEPTH_DEEP vec3(0.02, 0.07, 0.12)
#endif
#ifndef OBF2_DEPTH_STRENGTH
#define OBF2_DEPTH_STRENGTH 1.0
#endif

#ifdef OBF2_WATER_LOOK
// envcol, waterColor, specColor, specTerm, lerpMod, lightmapR, waterAlpha: the stock values from the stock pixel shader
// (specTerm = pow(...) * SpecularColor.a, 0 when the effect has no specular; specColor 0 then too).
vec4 OBF2_WaterLook(vec3 envcol, vec3 waterColor, vec3 specColor, scalar specTerm, scalar lerpMod,
                    scalar lightmapR, scalar waterAlpha, vec3 TN, vec3 TN2, vec3 lookup, vec3 sunDir,
                    scalar shadFac, scalar depth01)
{
	vec4 finalColor;
	scalar envRatio = COLOR_ENVMAP_RATIO + lerpMod;   // stock
	vec3 base = waterColor;                           // stock
	scalar alpha = lightmapR + waterAlpha;            // stock
	scalar spec = specTerm;                           // stock

#ifdef OBF2_WATER_DEPTHCOLOR
	// water colour from shallow to deep; the original colour is the start so strength 0 is stock
	base = lerp(base, lerp(OBF2_DEPTH_SHALLOW, OBF2_DEPTH_DEEP, saturate(depth01)), OBF2_DEPTH_STRENGTH);
#endif

#ifdef OBF2_WATER_FRESNEL
	// Schlick; head-on mostly water colour, grazing mostly reflection. Stock mixes a fixed 0.4 (its USE_FRESNEL alpha is commented out in the 3D shaders).
	scalar nv = saturate(dot(normalize(-lookup), normalize(TN)));
	scalar omn = 1 - nv;
	scalar o2 = omn * omn;
	scalar fr = OBF2_FRESNEL_F0 + (1 - OBF2_FRESNEL_F0) * (o2 * o2 * omn);   // power 5 as square-square-multiply
	envRatio = lerp(envRatio, saturate(fr + lerpMod), OBF2_FRESNEL_STRENGTH);
#endif

#ifdef OBF2_WATER_GLITTER
	// sun glitter: tight lobe on the sum of the large and a small normal, damped by the shadow; moves with the ripples
	vec3 Ng = normalize(TN + TN2 * 0.6);
	vec3 rg = normalize(reflect(lookup, Ng));
	scalar sg = saturate(dot(-sunDir, rg));
	sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg; sg = sg * sg;   // ^128
	spec = spec + sg * OBF2_GLITTER_STRENGTH;
#endif

	finalColor.rgb = (spec * specColor * shadFac) + lerp(base, envcol, envRatio);   // the stock expression
	finalColor.a = alpha;
	return finalColor;
}
#endif
#endif
