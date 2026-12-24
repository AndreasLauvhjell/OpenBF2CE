// bf2ce-enhanced: the still world as a lamp sees it, one side of six (openbf2.gfx.enhanced.lampShadow, both versions of 2026). Own code. OpenBF2_LampShadow.hlsli reads the picture.
//
// Writes the way from the lamp to the wall as a share of 256 m. 1 = the light meets nothing.
// Inputs by SEMANTIC (Geom/EnhancedLampShadow.cpp):
//   LAMPPLACE   xyz = the lamp, w = metres that the picture is deep
//   LAMPSIDE    [0] right, w = part of the picture that shows the 90 degrees   [1] up, w = 1 / texels on a side   [2] ahead
//   LAMPWORLD, LAMPUNPACK, TEXLAYER0   as in openbf2_sunmap.fx
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 LampPlace : LAMPPLACE;
float4 LampSide[3] : LAMPSIDE;
float4x4 LampWorld : LAMPWORLD;
float4 LampUnpack : LAMPUNPACK;
texture HoleTex : TEXLAYER0;
sampler HoleSampler = sampler_state { Texture = (HoleTex); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };

#define LAMP_NEAR 0.05      // metres, first plane of the depth buffer
#define LAMP_OWN  0.35      // metres: the glass and the shade of the lamp itself lie nearer and do not stop its light

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; float3 Way : TEXCOORD1; };

VS_OUT lampVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Way = mul(float4(pos.xyz * LampUnpack.xyz, 1.0), LampWorld).xyz - LampPlace.xyz;
	float ahead = dot(LampSide[2].xyz, o.Way);
	// Half a texel to the left and up: D3D9 has the middle of a pixel at its corner.
	o.Pos = float4(dot(LampSide[0].xyz, o.Way) * LampSide[0].w - ahead * LampSide[1].w, dot(LampSide[1].xyz, o.Way) * LampSide[0].w + ahead * LampSide[1].w,
		(ahead - LAMP_NEAR) * (LampPlace.w / (LampPlace.w - LAMP_NEAR)), ahead);
	o.Tex = tex * LampUnpack.w;
	return o;
}

float4 wayOf(float3 way)
{
	float l = length(way);
	clip(l - LAMP_OWN);
	return l * (1.0 / 256.0);
}

float4 closedPS(VS_OUT i) : COLOR { return wayOf(i.Way); }

float4 holesPS(VS_OUT i) : COLOR
{
	clip(tex2D(HoleSampler, i.Tex).a - 96.0 / 255.0);
	return wayOf(i.Way);
}

technique OpenBF2LampShadow
{
	pass Closed
	{
		VertexShader = compile vs_3_0 lampVS();
		PixelShader  = compile ps_3_0 closedPS();
		ZEnable = TRUE; ZWriteEnable = TRUE; ZFunc = LESSEQUAL; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
	pass Holes
	{
		VertexShader = compile vs_3_0 lampVS();
		PixelShader  = compile ps_3_0 holesPS();
		ZEnable = TRUE; ZWriteEnable = TRUE; ZFunc = LESSEQUAL; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
