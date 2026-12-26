// bf2ce-enhanced: the still world as the sun sees it (openbf2.gfx.enhanced.sunMap, both versions of 2026). Own code. OpenBF2_SunMap.hlsli reads the picture.
//
// For each small square across the light of the sun this writes how far the light gets, as a share of the whole way of 2000 m. 1 = it meets nothing.
// The finest version of each mesh is drawn, all sides of it: walls of BF2 houses often have one side only.
// Inputs by SEMANTIC (Geom/EnhancedSunMap.cpp):
//   SUNMAPPLACE   as OBF2SunMap [0] to [3] in OpenBF2_SunMap.hlsli     SUNMAPWORLD  the object in the world (the row vector is on the left)
//   SUNMAPUNPACK  xyz = size of the packed positions, w = size of the packed texture coordinates
//   TEXLAYER0     texture whose alpha has the holes (second pass only)
//   SUNMAPSHIFT   xy = this draw lies so many texels to the right and down, z = the most that `way` may change for it (share of the whole way). A bar that is thinner than a texel is drawn four times, a quarter of
//                 a texel to each corner. Drawn once, it was missing where it passed between the middles of the texels: the shadows of the rungs of a ladder were broken and did not meet.
//                 w = for thinPS: texels round the middle of the picture where things are drawn four times, 0 = nowhere
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 SunPlace[4] : SUNMAPPLACE;
float4x4 SunWorld : SUNMAPWORLD;
float4 SunUnpack : SUNMAPUNPACK;
float4 SunShift : SUNMAPSHIFT;
texture HoleTex : TEXLAYER0;
sampler HoleSampler = sampler_state { Texture = (HoleTex); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };

struct VS_OUT { float4 Pos : POSITION; float3 TexAndWay : TEXCOORD0; };

VS_OUT sunMapVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	float4 world = float4(mul(float4(pos.xyz * SunUnpack.xyz, 1.0), SunWorld).xyz, 1.0);
	float2 uv = float2(dot(SunPlace[0], world), dot(SunPlace[1], world)) + SunShift.xy * SunPlace[3].x;
	float way = dot(SunPlace[2], world) / SunPlace[3].z;
	// Half a texel to the left and up: D3D9 has the middle of a pixel at its corner, and the texel must hold the way at its own middle.
	o.Pos = float4(uv.x * 2.0 - 1.0 - SunPlace[3].x, 1.0 - uv.y * 2.0 + SunPlace[3].x, max(way, 0.0), 1.0);      // what lies before the start still stops the light
	o.TexAndWay = float3(tex * SunUnpack.w, way);
	return o;
}

// Out of the four draws each texel gets the way at its own middle, as from one draw: the slope of the triangle tells the difference. So a wall throws no more shadow on itself than before.
float4 closedPS(VS_OUT i) : COLOR
{
	float2 slope = float2(ddx(i.TexAndWay.z), ddy(i.TexAndWay.z));
	return max(i.TexAndWay.z + clamp(dot(slope, SunShift.xy), -SunShift.z, SunShift.z), 0.0);
}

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

// How near the light is stopped at all, in blocks of texels, for obf2SunMapFree in OpenBF2_SunMap.hlsli. Two steps: first the shortest way in each 4 x 4 texels, then in 4 x 4 of those numbers that begin one
// before the block. So a number of the second picture stands for its 8 x 8 texels and for 4 more on each side.
//   THINGSIZE   x = texels on a side of the picture that is read, y = texels from one block to the next, z = where the block begins, w = 1 / texels on a side of the texture      TEXLAYER1   that picture
float4 nearPS(float4 pixel : VPOS) : COLOR
{
	float2 first = floor(pixel.xy) * ThingSize.y + ThingSize.z;
	float nearest = 1.0;
	[loop] for (int k = 0; k < 16; ++k)
	{
		float2 cell = clamp(first + float2(k % 4, k / 4), 0.0, ThingSize.x - 1.0);
		nearest = min(nearest, abs(tex2Dlod(ThingSampler, float4((cell + 0.5) * ThingSize.w, 0, 0)).r));      // below 0: a cable
	}
	return nearest;
}

// The finished picture of the still world: cables, wires and thin poles get a minus sign, so OBF2SunMap knows them. The levels draw them two to three times as thick as they are, and the picture cannot
// be finer than a texel. A place is thin when the light passes on both sides of it and goes on for two metres or more, and when it is a part of a straight line. Leaves are no lines.
//   THINGSIZE   x = texels on a side, y = metres of the whole way, z = the widest line in texels, w = metres per texel      TEXLAYER1   the picture
float thinWay(float2 p) { return tex2Dlod(ThingSampler, float4((clamp(p, 0.0, ThingSize.x - 1.0) + 0.5) / ThingSize.x, 0, 0)).r * ThingSize.y; }

float4 thinPS(float4 pixel : VPOS) : COLOR
{
	float2 p = floor(pixel.xy);
	float way = thinWay(p), mark = 1.0;
	[branch] if (way < 0.999 * ThingSize.y)
	{
		const float2 across[4] = { float2(1, 0), float2(0, 1), float2(1, 1), float2(1, -1) };
		float open = way + 2.0, narrow = 0.0;
		float2 middle = abs(p + 0.5 - 0.5 * ThingSize.x);
		const bool wider = max(middle.x, middle.y) < SunShift.w;      // four draws make a line half a texel wider
		[loop] for (int i = 0; i < 4; ++i)
		{
			float2 d = across[i];
			float a = thinWay(p - d) > open ? 1.0 : thinWay(p - 2.0 * d) > open ? 2.0 : wider && thinWay(p - 3.0 * d) > open ? 3.0 : 9.0;
			float b = thinWay(p + d) > open ? 1.0 : thinWay(p + 2.0 * d) > open ? 2.0 : wider && thinWay(p + 3.0 * d) > open ? 3.0 : 9.0;
			if (a + b < ThingSize.z + (wider ? 2.5 : 1.5)) narrow = 1.0;
		}
		[branch] if (narrow > 0.5)
		{
			// The 32 texels of the square ring 4 texels away: a line meets it at two opposite places, at depths that lie on one straight line with this one
			float ring[32], hit = 0.0, straight = 0.0;
			[loop] for (int k = 0; k < 16; ++k)
			{
				float2 d = k < 8 ? float2(4.0, float(k) - 4.0) : float2(12.0 - float(k), 4.0);
				ring[k] = thinWay(p + d) - way;
				ring[k + 16] = thinWay(p - d) - way;
				hit += (abs(ring[k]) < 2.0 ? 1.0 : 0.0) + (abs(ring[k + 16]) < 2.0 ? 1.0 : 0.0);
			}
			[branch] if (hit < 8.5)
			{
				[loop] for (int j = 0; j < 48; ++j)
				{
					float a = ring[j % 16], b = ring[(j % 16 + 15 + j / 16) % 32];
					if (abs(a) < 2.0 && abs(b) < 2.0 && abs(a + b) < 0.15 + 2.0 * ThingSize.w) straight = 1.0;
				}
				if (straight > 0.5) mark = -1.0;
			}
		}
	}
	return mark * way / ThingSize.y;
}

technique OpenBF2SunThin
{
	pass Mark
	{
		VertexShader = compile vs_3_0 thingVS();
		PixelShader  = compile ps_3_0 thinPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2SunNear
{
	pass Nearest
	{
		VertexShader = compile vs_3_0 thingVS();
		PixelShader  = compile ps_3_0 nearPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = TRUE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2SunThings
{
	pass Copy
	{
		VertexShader = compile vs_3_0 thingVS();
		PixelShader  = compile ps_3_0 thingPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = TRUE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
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
