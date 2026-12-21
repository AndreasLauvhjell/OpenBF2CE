// [CHOSEN, not recovered] OpenBF2 water shader layer, expansion-pack water files (real-water thread, step 6b).
//
// The expansion-pack RaShaderWater*.fx files include "mods/xpack/shaders/RaShaderWaterBase.fx". When
// openbf2.water.shader is 1 the engine serves THIS file for that include (RendDX9/Ra/EffectManager.cpp,
// raIncludeOpen) and serves the shipped base as "mods/xpack/shaders/openbf2_orig_waterbase.fx", which this file
// includes. Nothing shipped is edited or copied; install this file next to the shipped one in
// mods/xpack/shaders/. Covers the terrain sea (Water3D, HighEnd3D, Distant3D, Surrounding3D) and the water-plane
// static meshes (RaShaderWater.fx and the Distant techniques they use, StaticMesh water arm).
//
// What it does: the shipped vertex shader runs unchanged, then the world position is recovered from its output,
// the Gerstner displacement is added, and the position-dependent outputs (clip position, eye vector, 3D texture
// coordinate, shadow projection, fog) are recomputed. The shipped pixel shader is kept: no wave normal, phases or
// foam in this file (the pixel shader of the xpack base has a different structure; see real-water-plan.md).
//
// Shore fade is PER VERTEX here: the shipped vertex stream carries the terrain height in POSITION1 (the same
// value the shipped shader uses for its depth transparency), so fade = smoothstep(depth / shoreDepth) times the
// open-water share published from the camera point. That is the physics rule (water_waves::fadeAt) except that
// the 8 m open-water corner mask is taken at the camera instead of per point [CHOSEN]. Where the vertex carries no
// height (the _FORCE_1_4_SHADERS_ vertex form, e.g. water-plane meshes) the camera-point fade is used.
//
// Coarse meshes: a vertex shader can only move vertices. A water-plane mesh needs at least 6 vertices per
// wavelength to carry the wave; with fewer the surface aliases. This file skips the displacement when the
// vertex fade input says waves are off, but it cannot see the mesh density: keep waves 'wavesLength' at least six
// times the vertex spacing of the plane meshes you use.

#if defined(USE_3DTEXTURE) && defined(PS_20)
#define OPENBF2_WATER_XPACK 1
#define defaultTechnique OpenBF2_ShippedWaterTechnique
#define waterVertexShader OpenBF2_ShippedWaterVS
#endif

#include "mods/xpack/shaders/openbf2_orig_waterbase.fx"

#ifdef OPENBF2_WATER_XPACK
#undef defaultTechnique
#undef waterVertexShader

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
	scalar vf = smoothstep(0, 1, depth * OpenBF2Fade.z) * OpenBF2Fade.y;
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

technique defaultTechnique
{
	pass P0
	{
		vertexshader	= compile vs_2_0 openbf2WaterVertexShader();
		pixelshader		= compile ps_2_0 Water();

		FogEnable		= false;
#ifdef ENABLE_WIREFRAME
		FillMode		= WireFrame;
#endif
		CullMode		= NONE;
		AlphaTestEnable = false;
		alpharef = 1;
		ZWriteEnable	= false;
		SrcBlend		= One;
		DestBlend		= One;
		AlphaBlendEnable= false;
	}
}
#endif // OPENBF2_WATER_XPACK
