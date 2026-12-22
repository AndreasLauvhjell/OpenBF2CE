// [CHOSEN, not recovered] OpenBF2 water wave vertex code, shared by the OpenBF2 water base files
// (real-water thread). Pure move out of openbf2_waterbase.fx and openbf2_waterbase_xpack.fx: the HLSL of the
// vertex shaders is unchanged, except that the xpack shore fade expression is now the function openbf2ShoreFade.
//
// Use: the including .fx first includes the shipped base (as openbf2_orig_waterbase.fx), then defines ONE of
//   OPENBF2_WAVES_VANILLA   vanilla base (shaders/RaShaderWaterBase.fx form): forward Gerstner vertex shader with
//                           the faded wave constants OpenBF2WaveA/B, the Wave interpolant (slope x, slope z,
//                           Jacobian) and the struct OPENBF2_VS_OUT
//   OPENBF2_WAVES_XPACK     expansion-pack base: runs the shipped vertex shader, then adds the displacement with
//                           the unfaded constants OpenBF2WaveU, OpenBF2Fade and the per-vertex shore fade
// and includes this file. Technique and pixel shader stay in the including file.
//
// Install: copy this file to <mod>/shaders/ (vanilla file) and to <mod>/mods/xpack/shaders/ (xpack file), next to
// the .fx that includes it. The two copies are identical.
//
// Constants are set by the game by name each frame (Geom/WaterShader.cpp, waterShaderUpdate).

#ifndef OPENBF2_WATERWAVES_FXH
#define OPENBF2_WATERWAVES_FXH

#if defined(OPENBF2_WAVES_VANILLA)

vec4 OpenBF2WaveA[4];    // dirX, dirZ, k (rad/m), phi: phase - omega*t reduced to -pi..pi on the CPU (double)
vec4 OpenBF2WaveB[4];    // amplitude (m), horizontal displacement (m); both already multiplied by the fade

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

#elif defined(OPENBF2_WAVES_XPACK)

vec4 OpenBF2WaveA[4];    // dirX, dirZ, k (rad/m), phi: phase - omega*t reduced to -pi..pi on the CPU (double)
vec4 OpenBF2WaveU[4];    // amplitude (m), horizontal displacement (m), NOT multiplied by any fade
vec4 OpenBF2Fade;        // x camera fade (smoothed), y open-water share at the camera, z 1 / shoreDepth (1/m)

#define OPENBF2_WAVE(I) \
{ \
	vec4 wa = OpenBF2WaveA[I]; \
	vec4 wb = OpenBF2WaveU[I]; \
	scalar th = wa.z * dot(wa.xy, p) + wa.w; \
	scalar s, c; \
	sincos(th, s, c); \
	disp.xz += wa.xy * (wb.y * vf * c); \
	disp.y += wb.x * vf * s; \
}

#ifdef XPACK__WATER_ON
// Per-vertex shore fade: smoothstep of the water depth over 1 / shoreDepth, times the open-water share at the camera.
scalar openbf2ShoreFade(scalar depth)
{
	return smoothstep(0, 1, depth * OpenBF2Fade.z) * OpenBF2Fade.y;
}
#endif

#ifdef XPACK__WATER_ON
VS_OUTPUT_WATER openbf2WaterVertexShader
(
vec4 Pos0 : POSITION0,
vec4 Pos1 : POSITION1
)
#else
VS_OUTPUT_WATER openbf2WaterVertexShader
(
vec4 inPos : POSITION0,
vec2 lmtex : TEXCOORD1
)
#endif
{
#ifdef XPACK__WATER_ON
	VS_OUTPUT_WATER Out = OpenBF2_ShippedWaterVS(Pos0, Pos1);
	// the same depth the shipped shader reads from the vertex (metres of water over the terrain)
	scalar depth = WaterHeight - Pos1.x * NormalUnpack.x;
	scalar vf = openbf2ShoreFade(depth);
#else
	VS_OUTPUT_WATER Out = OpenBF2_ShippedWaterVS(inPos, lmtex);
	scalar vf = OpenBF2Fade.x;
#endif

	// world position from the shipped outputs (the shipped shader forces CameraToWater to 1, so the eye vector
	// is not flipped)
	vec3 wp = WorldSpaceCamPos - Out.ToEyeW.xyz * Out.ToEyeW.w;
	vec2 p = wp.xz;
	vec3 disp = vec3(0, 0, 0);
	OPENBF2_WAVE(0)
	OPENBF2_WAVE(1)
	OPENBF2_WAVE(2)
	OPENBF2_WAVE(3)
	wp += disp;

	vec4 wPos = vec4(wp, 1);
	Out.Pos = mul(wPos, ViewProjection);
	vec3 toEye = WorldSpaceCamPos - wp;
	Out.ToEyeW.xyz = normalize(toEye);
	Out.ToEyeW.w = length(toEye);
	vec3 tex;
	tex.xy = (wp.xz / vec2(29.13, 31.81));
	tex.xy += (WaterScroll.xy * WaterCycleTime);
	tex.z = WaterCycleTime*10 + (tex.x*0.7 + tex.y*1.13);
	Out.Tex = tex;
#ifdef USE_SHADOWS
	Out.TexShadow = calcShadowProjection(wPos);
#endif
	Out.FogValue.w = calcFog(Out.ToEyeW.w);
	return Out;
}

#else
#error openbf2_waterwaves.fxh: define OPENBF2_WAVES_VANILLA or OPENBF2_WAVES_XPACK before including it
#endif

#endif // OPENBF2_WATERWAVES_FXH
