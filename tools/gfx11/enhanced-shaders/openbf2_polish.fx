// bf2ce-pimped: final polish post pass (own effect, own technique). UNCOMPILED. Written from scratch.
// Switch openbf2.gfx.pimped.postPolish. One full-screen quad over a COPY of the scene colour (PostProductionFrameWork.cpp drawPolish):
//  1. mild contrast-limited sharpening (cross of 4 neighbours; the weight shrinks where a channel is already near 0 or 1 or the neighbourhood is flat-bright,
//     so no halos or clipping; the kernel sums to 1, so average brightness and colour are unchanged);
//  2. a +-0.5/255 dither (mean 0) before the 8-bit write, against banding in smooth gradients.
//  3. tier 2020+: local contrast ("clarity"): the difference of a pixel to the average of its surroundings (12 reads in two rings) grows. The differences of a picture
//     to its own local average sum to about 0, so the average brightness stays; the limit keeps bright edges off dark objects in front of the sky.
// No tone curve: the retail brightness is the anchor, an identity curve is not written. No depth and no float target needed.
// Constants are found by SEMANTIC like the retail post effect's.
// Strengths: OpenBF2_Strength.fxh.
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
float4 PolishParams : POLISHPARAMS;   // x = 1/width, y = 1/height
texture SceneCopy : TEXLAYER0;
sampler SceneCopySampler = sampler_state
{
	Texture = (SceneCopy);
	MinFilter = Point; MagFilter = Point; MipFilter = None;
	AddressU = Clamp; AddressV = Clamp;
};

#if OBF2_TIER >= 2020 && OBF2_SM5
sampler SceneSmoothSampler = sampler_state
{
	Texture = (SceneCopy);
	MinFilter = Linear; MagFilter = Linear; MipFilter = None;
	AddressU = Clamp; AddressV = Clamp;
};

// What local contrast adds to the brightness of a pixel. Works on brightness only, so colours do not shift.
float obf2Clarity(float2 uv, float2 px, float3 c)
{
	const float3 lum = float3(0.299, 0.587, 0.114);
	float2 radius = float2(px.x / px.y, 1.0) * OBF2_CLARITY_RADIUS;       // px.x / px.y = height / width: a round area on a wide picture
	float sum = dot(c, lum);
	[unroll] for (int k = 0; k < 12; ++k)
	{
		float angle = k * 2.6179939;                                      // 150 degrees: 12 directions, 30 degrees apart, inner and outer ring in turn
		float ring = (k % 2 == 0) ? 0.45 : 1.0;
		sum += dot(tex2Dlod(SceneSmoothSampler, float4(uv + float2(cos(angle), sin(angle)) * ring * radius, 0, 0)).rgb, lum);
	}
	float own = dot(c, lum);
	float change = (own - sum / 13.0) * OBF2_CLARITY;
	change *= saturate(own * 4.0) * saturate((1.0 - own) * 4.0);          // none in black and white, where it could only clip
	return clamp(change, -OBF2_CLARITY_LIMIT, OBF2_CLARITY_LIMIT);
}
#endif

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };

VS_OUT polishVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Pos = float4(pos.xy, 0, 1);
	o.Tex = tex;
	return o;
}

float4 polishPS(VS_OUT i) : COLOR
{
	float2 px = PolishParams.xy;
	float3 c  = tex2D(SceneCopySampler, i.Tex).rgb;
	float3 n0 = tex2D(SceneCopySampler, i.Tex + float2(0, -px.y)).rgb;
	float3 n1 = tex2D(SceneCopySampler, i.Tex + float2(-px.x, 0)).rgb;
	float3 n2 = tex2D(SceneCopySampler, i.Tex + float2( px.x, 0)).rgb;
	float3 n3 = tex2D(SceneCopySampler, i.Tex + float2(0,  px.y)).rgb;
	float3 mn = min(c, min(min(n0, n1), min(n2, n3)));
	float3 mx = max(c, max(max(n0, n1), max(n2, n3)));
	float3 w = -sqrt(saturate(min(mn, 1.0 - mx) / max(mx, 0.0001))) * OBF2_SHARPEN;   // per channel
	float3 col = (c + w * (n0 + n1 + n2 + n3)) / (1.0 + 4.0 * w);
#if OBF2_TIER >= 2020 && OBF2_SM5
	{
		float own = max(dot(c, float3(0.299, 0.587, 0.114)), 0.02);
		col *= 1.0 + obf2Clarity(i.Tex, px, c) / own;                     // scales the colour, so hue and saturation stay
	}
#endif
	float h = frac(sin(dot(floor(i.Tex / px), float2(12.9898, 78.233))) * 43758.5453);
	col += (h - 0.5) * (1.0 / 255.0);
	return float4(saturate(col), 1.0);
}

technique OpenBF2Polish
{
	pass P0
	{
		VertexShader = compile vs_2_0 polishVS();
		PixelShader  = compile ps_2_0 polishPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
	}
}
