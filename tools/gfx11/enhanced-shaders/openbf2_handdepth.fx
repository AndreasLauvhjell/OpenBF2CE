// bf2ce-enhanced: the distances of the weapon in your hands, or of the cockpit (openbf2.gfx.enhanced.handShade, off by default). Own code.
// One draw just after the solid parts of the weapon: metres from the camera, 0 where there is no weapon (R32F, on a large screen half the size).
// OpenBF2_HandShade.hlsli reads it in the next frame. Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0   the depth buffer (value in .r, 0..1, not linear). It was cleared before the weapon, so nothing else is in it
//   HANDSIZE    projection m22, m32 of the weapon (view z = m32 / (depth - m22)), then 1/width, 1/height of the depth buffer when the new picture has half the size, else 0
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"

float4 HandSize : HANDSIZE;
texture DepthTex : TEXLAYER0;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT handVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 handPS(VS_OUT i) : COLOR
{
	float raw = 1.0;
	if (HandSize.z > 0.0)                      // the nearest of the four pixels under this one: a thin sight must not get holes
	{
		float2 corner = floor(i.Tex / (HandSize.zw * 2.0)) * 2.0 + 1.0;
		for (int k = 0; k < 4; ++k)
			raw = min(raw, tex2Dlod(DepthSampler, float4((corner + float2(k == 1 || k == 3 ? 0.5 : -0.5, k > 1 ? 0.5 : -0.5)) * HandSize.zw, 0, 0)).r);
	}
	else
		raw = tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r;
	return raw < 1.0 ? HandSize.y / (raw - HandSize.x) : 0.0;
}

technique OpenBF2HandDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 handVS();
		PixelShader  = compile ps_3_0 handPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
