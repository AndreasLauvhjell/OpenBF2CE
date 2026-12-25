// OpenBF2: the metal of a barrel that is too hot glows dull red (openbf2.gfx.enhanced.barrelGlow, both zips of 2026, off by default). Own code. The original game has no such glow.
//
// A pixel glows when its place in the world lies on the barrel: the depth gives the place, Geom/BarrelSmoke.cpp the line of the barrel. Steel at 550 degrees is hardly brighter than a dark room, so
// the glow is added only where the picture is dark. It gives no light to anything else.
// One draw for the weapons of others with the depth of the world, one for the weapon in the hands with its own depth.
// Constants by SEMANTIC (enhancedDrawBarrelGlow in RendDX9/EnhancedDepthEffects.cpp): TEXLAYER0 = depth (INTZ), TEXLAYER1 = the picture
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_Strength.fxh"
#define OBF2_GLOW_COUNT 4

float4 GlowView : GLOWVIEW;                        // projection m22, m32 (view z = m32 / (depth - m22)), tangents of half the field of view across and up
float4 GlowParams : GLOWPARAMS;                    // x = strength
float4 GlowMuzzle[OBF2_GLOW_COUNT] : GLOWMUZZLE;   // seen from the camera: right, up, forward in metres; w = heat 0..1
float4 GlowBack[OBF2_GLOW_COUNT] : GLOWBACK;       // where the glow ends
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT glowVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 glowPS(VS_OUT i) : COLOR
{
	float4 scene = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float z = GlowView.y / (tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r - GlowView.x);
	float3 place = float3((i.Tex.x * 2.0 - 1.0) * GlowView.z, (1.0 - i.Tex.y * 2.0) * GlowView.w, 1.0) * z;
	float hot = 0.0;
	for (int k = 0; k < OBF2_GLOW_COUNT; ++k)
	{
		float3 along = GlowBack[k].xyz - GlowMuzzle[k].xyz, here = place - GlowMuzzle[k].xyz;
		float part = dot(here, along) / max(dot(along, along), 1e-6);
		float3 off = here - along * part;
		float on = 1.0 - smoothstep(0.6, 1.0, length(off) / OBF2_BARREL_GLOW_THICK);
		hot = max(hot, GlowMuzzle[k].w * on * smoothstep(-0.25, 0.0, part) * (1.0 - smoothstep(0.3, 1.0, part)));
	}
	float dark = 1.0 - saturate(2.5 * dot(scene.rgb, float3(0.30, 0.59, 0.11)));
	return float4(scene.rgb + OBF2_BARREL_GLOW * (hot * hot * dark * dark * GlowParams.x), scene.a);
}

technique OpenBF2BarrelGlow
{
	pass P0
	{
		VertexShader = compile vs_2_0 glowVS();
		PixelShader  = compile ps_3_0 glowPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
