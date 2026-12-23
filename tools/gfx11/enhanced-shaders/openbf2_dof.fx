// bf2ce-enhanced: very light depth of field in one pass over a scene copy (openbf2.gfx.enhanced.dof, off by default).
// Written from the thin-lens model with a golden-angle disc; own code. Drawn after the last effect of the scene and before the first person weapon and the HUD, so
// the weapon, the sight, the name tags and the HUD stay sharp.
// The focus is what the middle of the screen shows. The blur of a thin lens grows with |1/z - 1/focus|, and the raw depth value is linear in 1/z, so raw
// depths can be compared directly. Numbers: looking at 20 m or farther, nothing beyond about 7 m gets any blur, so the play field stays sharp. Looking at something
// 2 m away softens the background by at most OBF2_DOF_MAX pixels at 1080 lines.
// Known limit: no history, so the focus follows the middle of the screen at once. Smoke and glass write no depth: they take the blur of what is behind them.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp): TEXLAYER0 = the scene depth (INTZ, .r), TEXLAYER1 = scene copy,
//   DOFPARAMS = 1/width, 1/height, projection m22, m32 (view z = m32 / (depth - m22))
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER >= 2026
	#define OBF2_DOF_TAPS 16
#else
	#define OBF2_DOF_TAPS 8
#endif
#define OBF2_DOF_STRENGTH 5.0      // blur radius in pixels at 1080 lines for a difference of 1 in 1/metres
#define OBF2_DOF_MAX 2.0           // largest radius in pixels at 1080 lines
#define OBF2_DOF_DEAD 0.5          // radius that is taken off, so that small differences give no blur at all

float4 DofParams : DOFPARAMS;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT dofVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float rawDepth(float2 uv) { return tex2Dlod(DepthSampler, float4(uv, 0, 0)).r; }

// blur radius in pixels of this screen
float blurRadius(float raw, float focusRaw)
{
	float difference = abs((raw - focusRaw) / DofParams.w);         // |1/z - 1/focus|
	return clamp(OBF2_DOF_STRENGTH * difference - OBF2_DOF_DEAD, 0.0, OBF2_DOF_MAX) / (DofParams.y * 1080.0);
}

float4 dofPS(VS_OUT i) : COLOR
{
	float4 centre = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float focusRaw = 0.0;
	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
			focusRaw += rawDepth(float2(0.5, 0.5) + float2(x, y) * 12.0 * DofParams.xy);
	focusRaw /= 9.0;
	float raw = rawDepth(i.Tex);
	float radius = blurRadius(raw, focusRaw);
	if (radius < 0.25) return centre;
	float3 sum = centre.rgb;
	float weight = 1.0;
	for (int k = 0; k < OBF2_DOF_TAPS; ++k)
	{
		float r = sqrt((float(k) + 0.5) / OBF2_DOF_TAPS) * radius;
		float a = float(k) * 2.39996323;                             // golden angle
		float2 uv = i.Tex + float2(cos(a), sin(a)) * r * DofParams.xy;
		float other = rawDepth(uv);
		// A sample behind this pixel counts. A nearer one counts only as far as its own blur reaches: a sharp edge in front never smears into the background.
		float share = other >= raw - 1e-5 ? 1.0 : saturate(blurRadius(other, focusRaw) / max(r, 0.5));
		sum += tex2Dlod(SceneSampler, float4(uv, 0, 0)).rgb * share;
		weight += share;
	}
	return float4(sum / weight, centre.a);
}

technique OpenBF2Dof
{
	pass P0
	{
		VertexShader = compile vs_2_0 dofVS();
		PixelShader  = compile ps_3_0 dofPS();   // SM5 on DX11/12 (loops, tex2Dlod)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
