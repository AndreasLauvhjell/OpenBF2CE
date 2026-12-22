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

// Wave vertex code (constants OpenBF2WaveA/U/Fade, OPENBF2_WAVE, the per-vertex shore fade, openbf2WaterVertexShader)
// lives in the shared include; the DX12 water look uses the same file. Install it next to this file.
#define OPENBF2_WAVES_XPACK 1
#include "mods/xpack/shaders/openbf2_waterwaves.fxh"

// ---- Public interface (read by the DX12 water look, keep names and meaning) ----------------------------------
//   depthHint  the scalar `depth` in openbf2WaterVertexShader (XPACK__WATER_ON form): metres of water over the
//              terrain, WaterHeight - Pos1.x * NormalUnpack.x, from the POSITION1 vertex input
// This file has no pixel shader of its own; the shipped Water() pixel shader (its TN, lookup, lightmap, shadFac,
// envcol, specular) is unchanged. Our foam term and phases do not exist in this form.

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
