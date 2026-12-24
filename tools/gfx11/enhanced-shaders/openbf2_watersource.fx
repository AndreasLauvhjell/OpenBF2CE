// bf2ce-enhanced: the picture that calm water mirrors (openbf2.gfx.enhanced.waterMirror, off by default). Own code.
// Also the picture that windows and roads mirror one frame later (openbf2.gfx.enhanced.streetMirror, OpenBF2_StreetMirror.hlsli).
// One draw just before the water: the solid world and the sky at half size, colour in rgb, distance along the view in metres in a (A16B16G16R16F).
// And what lies under the water (openbf2.gfx.enhanced.waterDepthColor, OpenBF2_WaterDepth.hlsli).
// OpenBF2_WaterMirror.hlsli reads it. Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0   the scene depth (value in .r, 0..1, not linear)      TEXLAYER1  the scene
//   WATERSIZE   1/width, 1/height of the scene, projection m22, m32 (view z = m32 / (depth - m22))
#include "shaders/RaDefines.fx"
#include "shaders/OpenBF2_Tier.fxh"

float4 WaterSize : WATERSIZE;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT sourceVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 sourcePS(VS_OUT i) : COLOR
{
	// The four full-size pixels under this one: the mean of their colours, and the nearest distance, so that a thin post does not get holes.
	float2 corner = floor(i.Tex / (WaterSize.xy * 2.0)) * 2.0 + 1.0;
	float raw = 1.0;
	for (int k = 0; k < 4; ++k)
		raw = min(raw, tex2Dlod(DepthSampler, float4((corner + float2(k == 1 || k == 3 ? 0.5 : -0.5, k > 1 ? 0.5 : -0.5)) * WaterSize.xy, 0, 0)).r);
	// The target holds 11 bits of the distance: steps of 12 cm at 200 metres, which would draw lines of equal depth into the water. A small pattern hides them.
	float metres = OBF2_IS_SKY(raw) ? 60000.0 : min(WaterSize.w / (raw - WaterSize.z), 60000.0);
	float pattern = frac(52.9829189 * frac(dot(floor(i.Tex / (WaterSize.xy * 2.0)), float2(0.06711056, 0.00583715))));
	metres += (pattern - 0.5) * exp2(floor(log2(max(metres, 0.01))) - 10.0);
	return float4(tex2Dlod(SceneSampler, float4(corner * WaterSize.xy, 0, 0)).rgb, min(metres, 60000.0));
}

technique OpenBF2WaterSource
{
	pass P0
	{
		VertexShader = compile vs_2_0 sourceVS();
		PixelShader  = compile ps_3_0 sourcePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
