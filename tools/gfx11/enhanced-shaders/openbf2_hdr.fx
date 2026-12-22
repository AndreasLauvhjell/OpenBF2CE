// bf2ce-pimped: HDR resolve (tone map) pass, PREPARED for the day the DX thread delivers float scene targets. UNCOMPILED, UNTESTED, NOT HOOKED UP.
// Reads the float scene copy (TEXLAYER0) and writes the 8-bit back buffer through OBF2_ToneMap (OpenBF2_PostFx.hlsli). With HDRPARAMS.y = 0 (mode 0) and exposure 1 the
// result is the identity clamp, i.e. the vanilla look: values above 1 are the only difference. Mode 1 = shoulder from HDRPARAMS.z, mode 2 = ACES-style fit.
//   HDRPARAMS x = exposure (1 = neutral), y = mode (0,1,2), z = shoulder start (mode 1), w = dither strength in 1/255 (0 = off, 1 = +-0.5/255)
#include "shaders/OpenBF2_PostFx.hlsli"
float4 HdrParams : HDRPARAMS;
float4 HdrParams2 : HDRPARAMS2;   // x = 1/width, y = 1/height
texture SceneTex : TEXLAYER0;
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT hdrVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }
float4 hdrPS(VS_OUT i) : COLOR
{
	float3 c = tex2D(SceneSampler, i.Tex).rgb;
	c = OBF2_ToneMap(c, HdrParams.x, (int)HdrParams.y, HdrParams.z);
	float h = frac(sin(dot(floor(i.Tex / HdrParams2.xy), float2(12.9898, 78.233))) * 43758.5453);
	c += (h - 0.5) * (HdrParams.w / 255.0);
	return float4(saturate(c), 1.0);
}
technique OpenBF2Hdr
{
	pass P0
	{
		VertexShader = compile vs_2_0 hdrVS();
		PixelShader  = compile ps_3_0 hdrPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
	}
}
