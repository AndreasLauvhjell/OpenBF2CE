// bf2ce-enhanced: the still world as the sun sees it (openbf2.gfx.enhanced.sunMap, both versions of 2026). Own code. OpenBF2_SunMap.hlsli reads the picture.
//
// For each small square across the light of the sun this writes how far the light gets, as a share of the whole way of 2000 m. 1 = it meets nothing.
// The finest version of each mesh is drawn, all sides of it: walls of BF2 houses often have one side only.
// Inputs by SEMANTIC (Geom/EnhancedSunMap.cpp):
//   SUNMAPPLACE   as OBF2SunMap [0] to [3] in OpenBF2_SunMap.hlsli     SUNMAPWORLD  the object in the world (the row vector is on the left)
//   SUNMAPUNPACK  xyz = size of the packed positions, w = size of the packed texture coordinates
//   TEXLAYER0     texture whose alpha has the holes (second pass only)
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 SunPlace[4] : SUNMAPPLACE;
float4x4 SunWorld : SUNMAPWORLD;
float4 SunUnpack : SUNMAPUNPACK;
texture HoleTex : TEXLAYER0;
sampler HoleSampler = sampler_state { Texture = (HoleTex); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };

struct VS_OUT { float4 Pos : POSITION; float3 TexAndWay : TEXCOORD0; };

VS_OUT sunMapVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	float4 world = float4(mul(float4(pos.xyz * SunUnpack.xyz, 1.0), SunWorld).xyz, 1.0);
	float2 uv = float2(dot(SunPlace[0], world), dot(SunPlace[1], world));
	float way = dot(SunPlace[2], world) / SunPlace[3].z;
	// Half a texel to the left and up: D3D9 has the middle of a pixel at its corner, and the texel must hold the way at its own middle.
	o.Pos = float4(uv.x * 2.0 - 1.0 - SunPlace[3].x, 1.0 - uv.y * 2.0 + SunPlace[3].x, max(way, 0.0), 1.0);      // what lies before the start still stops the light
	o.TexAndWay = float3(tex * SunUnpack.w, way);
	return o;
}

float4 closedPS(VS_OUT i) : COLOR { return max(i.TexAndWay.z, 0.0); }

float4 holesPS(VS_OUT i) : COLOR
{
	clip(tex2D(HoleSampler, i.TexAndWay.xy).a - 96.0 / 255.0);
	return max(i.TexAndWay.z, 0.0);
}

// Soldiers and vehicles (openbf2.gfx.enhanced.thingShadows). The game has drawn their depth, and that is already the share of the whole way. Here it only goes into a texture that can be copied.
//   THINGSIZE   x = texels on a side      TEXLAYER1   the depth
float4 ThingSize : THINGSIZE;
texture ThingTex : TEXLAYER1;
sampler ThingSampler = sampler_state { Texture = (ThingTex); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

float4 thingVS(float4 pos : POSITION) : POSITION { return float4(pos.xy, 0, 1); }
float4 thingPS(float4 pixel : VPOS) : COLOR { return tex2Dlod(ThingSampler, float4((floor(pixel.xy) + 0.5) / ThingSize.x, 0, 0)).r; }

technique OpenBF2SunThings
{
	pass Copy
	{
		VertexShader = compile vs_3_0 thingVS();
		PixelShader  = compile ps_3_0 thingPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2SunMap
{
	pass Closed
	{
		VertexShader = compile vs_3_0 sunMapVS();
		PixelShader  = compile ps_3_0 closedPS();
		ZEnable = TRUE; ZWriteEnable = TRUE; ZFunc = LESSEQUAL; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
	pass Holes
	{
		VertexShader = compile vs_3_0 sunMapVS();
		PixelShader  = compile ps_3_0 holesPS();
		ZEnable = TRUE; ZWriteEnable = TRUE; ZFunc = LESSEQUAL; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
