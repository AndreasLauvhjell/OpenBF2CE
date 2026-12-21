// [CHOSEN, not recovered] OpenBF2 water shader layer (real-water thread, step 6).
//
// Loaded INSTEAD OF the shipped shaders/RaShaderWaterBase.fx when openbf2.water.shader is 1: the engine
// maps that include to this file (RendDX9/Ra/EffectManager.cpp, raIncludeOpen) and maps the name
// "shaders/openbf2_orig_waterbase.fx" to the shipped file, which this file includes. Nothing shipped is
// edited or copied. The shipped technique is renamed away; this file adds a replacement technique named
// defaultTechnique (the name RaShader::build looks up first) for the 3D water with the PS_20 pixel shader
// (Water3D, WaterHighEnd3D, WaterDistant3D, WaterSurrounding3D). Every other variant (2D water, the 1.x
// pixel shaders) keeps the shipped technique untouched.
//
// Vertex shader (vs_2_0): forward Gerstner displacement with the constants the game publishes from the same
// wave set the physics uses (Physics/WaterWaves.cpp, water_waves::shaderData). With no wave data the
// amplitudes are 0 and the surface is flat.
// Pixel shader: the shipped look, plus
//   OPENBF2_WATER_PHASES  two-phase flow-style normal scroll (half-period offset, triangle weights, UV jump,
//                         position noise on the phase)
//   OPENBF2_WATER_FOAM    white caps from the compression of the Gerstner surface (Jacobian)
// These two are compile-time switches taken from the virtual RaDefines.fx (openbf2.water.shaderPhases,
// openbf2.water.shaderFoam); reload the effects after changing them.

#if defined(USE_3DTEXTURE) && defined(PS_20) && !_FORCE_1_3_SHADERS_
#define OPENBF2_WATER 1
#define defaultShader OpenBF2_ShippedWaterTechnique
#endif

// The two-phase scroll needs more than the 64 arithmetic slots of ps_2_0 (PSVERSION 20); that profile keeps
// the single sample, so the effect always compiles. ps_2_a/2_b/3_0 (PSVERSION 21, 22, 30) get the phases.
#if defined(OPENBF2_WATER_PHASES) && defined(PSVERSION)
#if PSVERSION < 21
#undef OPENBF2_WATER_PHASES
#endif
#endif

#include "shaders/openbf2_orig_waterbase.fx"

#ifdef OPENBF2_WATER
#undef defaultShader

// ---- constants set by the game by name (not listed in the parameter blocks) ------------------------------
vec4 OpenBF2WaveA[4];    // dirX, dirZ, k (rad/m), phi: phase - omega*t reduced to -pi..pi on the CPU (double)
vec4 OpenBF2WaveB[4];    // amplitude (m), horizontal displacement (m); both already multiplied by the fade
vec4 OpenBF2PsCtl;       // x normal strength of the wave slope, y foam threshold (Jacobian), z foam gain, w 0
vec4 OpenBF2Phase;       // x phase 0..1 of the flow cycle, y cycle counter, zw uv displacement over one cycle
vec4 OpenBF2FoamColor;   // rgb foam colour

struct OPENBF2_VS_OUT
{
	vec4 Pos		: POSITION;
	scalar Fog		: FOG;
	vec3 Tex		: TEXCOORD0;
#ifndef NO_LIGHTMAP
	vec2 lmtex		: TEXCOORD1;
#endif
	vec3 Position	: TEXCOORD2;
#ifdef USE_SHADOWS
	vec4 TexShadow	: TEXCOORD3;
#endif
	vec3 Wave		: TEXCOORD4;	// slope x, slope z, Jacobian of the horizontal displacement
};

// One wave: displacement, slope and compression sums. th is reduced by the compiler's sincos expansion.
#define OPENBF2_WAVE(I) \
{ \
	vec4 wa = OpenBF2WaveA[I]; \
	vec4 wb = OpenBF2WaveB[I]; \
	scalar th = wa.z * dot(wa.xy, p) + wa.w; \
	scalar s, c; \
	sincos(th, s, c); \
	disp.xz += wa.xy * (wb.y * c); \
	disp.y += wb.x * s; \
	slope -= wa.xy * (wa.z * wb.x * c); \
	scalar hk = wb.y * wa.z * s; \
	jxx += hk * wa.x * wa.x; \
	jzz += hk * wa.y * wa.y; \
	jxz += hk * wa.x * wa.y; \
}

OPENBF2_VS_OUT openbf2WaterVertexShader
(
vec4 inPos	: POSITION0,
vec2 lmtex	: TEXCOORD1
)
{
	OPENBF2_VS_OUT Out;

	vec4 wPos = mul(inPos, World);

	vec2 p = wPos.xz;
	vec3 disp = vec3(0, 0, 0);
	vec2 slope = vec2(0, 0);
	scalar jxx = 0, jzz = 0, jxz = 0;
	OPENBF2_WAVE(0)
	OPENBF2_WAVE(1)
	OPENBF2_WAVE(2)
	OPENBF2_WAVE(3)
	wPos.xyz += disp;

	scalar ny = max(1 - jxx - jzz, 0.2);
	Out.Wave.xy = slope / ny;
	Out.Wave.z = (1 - jxx) * (1 - jzz) - jxz * jxz;

	Out.Pos = mul(wPos, ViewProjection);
	Out.Position = wPos;

	vec3 tex;
	tex.xy = (wPos.xz / vec2(29.13, 31.81));
	tex.xy += (WaterScroll.xy * WaterCycleTime);
	tex.z = WaterCycleTime*10 + (tex.x*0.7 + tex.y*1.13);
	Out.Tex = tex;

#ifndef NO_LIGHTMAP
	Out.lmtex.xy = lmtex.xy * LightMapOffset.xy + LightMapOffset.zw;
#endif
	Out.Fog = calcFog(Out.Pos.w);
#ifdef USE_SHADOWS
	Out.TexShadow = calcShadowProjection(wPos);
#endif
	return Out;
}

vec4 openbf2Water
(
in OPENBF2_VS_OUT VsData
) : COLOR
{
	vec4 finalColor;

#ifdef NO_LIGHTMAP
	vec4 lightmap = PointColor;
#else
	vec4 lightmap = tex2D(LightMapSampler, VsData.lmtex);
#endif

#ifdef OPENBF2_WATER_PHASES
	// Two layers of the same texture, half a cycle apart. Each layer slides along the flow for one cycle and
	// fades in and out with a triangle weight, so the sliding never shows its reset. A jump per cycle breaks the
	// repetition; a slow position noise shifts the phase so neighbouring areas do not reset together.
	scalar noise = (abs(frac(dot(VsData.Position.xz, vec2(0.0049, 0.0075))) - 0.5)
	              + abs(frac(dot(VsData.Position.xz, vec2(-0.0084, 0.0030))) - 0.5) - 0.5) * 0.5;
	scalar t0 = OpenBF2Phase.x + noise;
	scalar p0 = frac(t0);
	scalar p1 = frac(t0 + 0.5);
	scalar f0 = t0 - p0;
	scalar f1 = t0 + 0.5 - p1;
	scalar w0 = 1 - abs(1 - 2 * p0);
	scalar w1 = 1 - w0;
	vec3 tex0 = VsData.Tex;
	vec3 tex1 = VsData.Tex;
	tex0.xy += -OpenBF2Phase.zw * (p0 - 0.5) + vec2(0.248, 0.208) * (OpenBF2Phase.y + f0);
	tex1.xy += -OpenBF2Phase.zw * (p1 - 0.5) + vec2(0.248, 0.208) * (OpenBF2Phase.y + f1);
	vec3 TN = (tex3D(WaterMapSampler, tex0) * 2 - 1) * w0 + (tex3D(WaterMapSampler, tex1) * 2 - 1) * w1;
	TN = normalize(TN);
#else
	vec3 TN = tex3D(WaterMapSampler, VsData.Tex);
	TN = (TN * 2) - 1;
#endif

	// Slope of the displaced surface tilts the normal (x and z of the normal map are world x and z, y is up).
	TN.xz += VsData.Wave.xy * OpenBF2PsCtl.x;

	vec3 lookup = -(WorldSpaceCamPos - VsData.Position);
	vec3 reflection = reflect(lookup, TN);
	vec3 envcol = texCUBE(CubeMapSampler, reflection);

#ifdef USE_SPECULAR
	scalar specular = saturate(dot(-Lights[0].dir, normalize(reflection)));
	specular = pow(specular, SpecularPower) * SpecularColor.a;
#endif

	scalar shadFac = lightmap.g;
#ifdef USE_SHADOWS
	shadFac *= getShadowFactor(ShadowMapSampler, VsData.TexShadow);
#endif
	scalar lerpMod = -(1 - saturate(shadFac+SHADOW_FACTOR));

#ifdef USE_SPECULAR
	finalColor.rgb = (specular * SpecularColor * shadFac) + lerp(_WaterColor, envcol, COLOR_ENVMAP_RATIO + lerpMod);
#else
	finalColor.rgb = lerp(_WaterColor, envcol, COLOR_ENVMAP_RATIO + lerpMod);
#endif
	finalColor.a = lightmap.r + _WaterColor.w;

#ifdef OPENBF2_WATER_FOAM
	// White caps where the surface is compressed (Jacobian below the threshold), lit like the water.
	scalar foam = saturate((OpenBF2PsCtl.y - VsData.Wave.z) * OpenBF2PsCtl.z);
	finalColor.rgb = lerp(finalColor.rgb, OpenBF2FoamColor.rgb * (0.4 + 0.6 * shadFac), foam);
	finalColor.a = max(finalColor.a, foam * lightmap.r);
#endif

	return finalColor;
}

technique defaultTechnique
{
	pass P0
	{
		vertexshader	= compile vs_2_0 openbf2WaterVertexShader();
		pixelshader		= compile PSMODEL openbf2Water();

		fogenable		= true;
#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif
		CullMode		= NONE;
		AlphaBlendEnable= true;
		AlphaTestEnable = true;
		alpharef = 1;

		SrcBlend		= SRCALPHA;
		DestBlend		= INVSRCALPHA;
	}
}

#endif // OPENBF2_WATER
