// OpenBF2: a thin line of smoke from the barrel of an overheated weapon (openbf2.gfx.enhanced.barrelSmoke, both zips of 2026, off by default). Own code. The original game has no such smoke.
//
// One draw after the last effect of the scene and before the first person weapon, so the weapon in the hands lies over its own smoke. The lines come from Geom/BarrelSmoke.cpp as points in the
// picture; the smoke is never thicker than OBF2_BARREL_ALPHA, so nobody can hide in it.
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp): TEXLAYER0 = the scene depth (INTZ), TEXLAYER1 = scene copy,
//   BARRELVIEW = projection m22, m32 (view z = m32 / (depth - m22)), width / height, strength    BARRELSUN, BARRELSHADE = light on white smoke
//   BARRELPOINTS, BARRELSTRENGTH, BARRELBOUNDS = BarrelSmokeGpu in Geom/BarrelSmoke.h
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#include "shaders/OpenBF2_Strength.fxh"
#define OBF2_BARREL_COUNT 4
#define OBF2_BARREL_POINTS 12

float4 BarrelView : BARRELVIEW;
float4 BarrelSun : BARRELSUN;
float4 BarrelShade : BARRELSHADE;
float4 BarrelPoints[OBF2_BARREL_COUNT * OBF2_BARREL_POINTS] : BARRELPOINTS;
float4 BarrelStrength[OBF2_BARREL_COUNT * OBF2_BARREL_POINTS] : BARRELSTRENGTH;
float4 BarrelBounds[OBF2_BARREL_COUNT] : BARRELBOUNDS;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT barrelVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float4 barrelPS(VS_OUT i) : COLOR
{
	float4 scene = tex2Dlod(SceneSampler, float4(i.Tex, 0, 0));
	float behind = BarrelView.y / (tex2Dlod(DepthSampler, float4(i.Tex, 0, 0)).r - BarrelView.x);
	float clear = 1.0;
	for (int n = 0; n < OBF2_BARREL_COUNT; ++n)
	{
		float4 bound = BarrelBounds[n];
		if (i.Tex.x < bound.x || i.Tex.y < bound.y || i.Tex.x > bound.z || i.Tex.y > bound.w) continue;
		float thick = 0.0;
		for (int k = 0; k < OBF2_BARREL_POINTS - 1; ++k)
		{
			int at = n * OBF2_BARREL_POINTS + k;
			float4 a = BarrelPoints[at], b = BarrelPoints[at + 1];
			float2 along = (b.xy - a.xy) * float2(BarrelView.z, 1.0), here = (i.Tex - a.xy) * float2(BarrelView.z, 1.0);
			float part = saturate(dot(here, along) / max(dot(along, along), 1e-9));
			float2 off = here - along * part;
			float radius = max(lerp(a.z, b.z, part), 1e-4), far = lerp(a.w, b.w, part);
			float line2 = exp(-dot(off, off) / (radius * radius) * 1.4) * lerp(BarrelStrength[at].x, BarrelStrength[at + 1].x, part);
			line2 *= far < 0.0 ? 1.0 : saturate((behind - far) * 10.0);        // behind a wall it is not seen; it ends softly over 10 cm
			thick = max(thick, line2);                                         // the parts are one line, they do not add up
		}
		clear *= 1.0 - saturate(thick * BarrelView.w) * OBF2_BARREL_ALPHA;
	}
	float3 light = BarrelShade.rgb + 0.5 * BarrelSun.rgb;                              // thin smoke is lit through and through
	return float4(lerp(light * OBF2_BARREL_WHITE, scene.rgb, clear), scene.a);
}

technique OpenBF2BarrelSmoke
{
	pass P0
	{
		VertexShader = compile vs_2_0 barrelVS();
		PixelShader  = compile ps_3_0 barrelPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
