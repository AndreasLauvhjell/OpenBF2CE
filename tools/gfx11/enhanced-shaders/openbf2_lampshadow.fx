// bf2ce-enhanced: the still world as a lamp sees it, one side of six (openbf2.gfx.enhanced.lampShadow, both versions of 2026). Own code. OpenBF2_LampShadow.hlsli reads the picture.
//
// Writes the way from the lamp to the wall as a share of 256 m. 1 = the light meets nothing.
// Inputs by SEMANTIC (Geom/EnhancedLampShadow.cpp):
//   LAMPPLACE   xyz = the lamp, w = metres that the picture is deep
//   LAMPAIM     xyz = where a lamp of the map looks, zero = not known, w = metres: its own shade and bracket
//   LAMPSIDE    [0] right, w = part of the picture that shows the 90 degrees   [1] up, w = 1 / texels on a side   [2] ahead
//   LAMPWORLD   the object in the world; the last number of its first row = metres: what of it lies nearer does not stop the light. Below 0: a fire sits in it or on it
//   LAMPWORLD, LAMPUNPACK, TEXLAYER0   as in openbf2_sunmap.fx
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"

float4 LampPlace : LAMPPLACE;
float4 LampAim : LAMPAIM;
float4 LampSide[3] : LAMPSIDE;
float4x4 LampWorld : LAMPWORLD;
float4 LampUnpack : LAMPUNPACK;
texture HoleTex : TEXLAYER0;
sampler HoleSampler = sampler_state { Texture = (HoleTex); MinFilter = Linear; MagFilter = Linear; MipFilter = Linear; AddressU = Wrap; AddressV = Wrap; };

#define LAMP_NEAR 0.05      // metres, first plane of the depth buffer

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; float4 Way : TEXCOORD1; };

VS_OUT lampVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Way = float4(mul(float4(pos.xyz * LampUnpack.xyz, 1.0), LampWorld).xyz - LampPlace.xyz, LampWorld[0][3]);
	float ahead = dot(LampSide[2].xyz, o.Way.xyz);
	// Half a texel to the left and up: D3D9 has the middle of a pixel at its corner.
	o.Pos = float4(dot(LampSide[0].xyz, o.Way.xyz) * LampSide[0].w - ahead * LampSide[1].w, dot(LampSide[1].xyz, o.Way.xyz) * LampSide[0].w + ahead * LampSide[1].w,
		(ahead - LAMP_NEAR) * (LampPlace.w / (LampPlace.w - LAMP_NEAR)), ahead);
	o.Tex = tex * LampUnpack.w;
	return o;
}

float4 wayOf(float4 way)
{
	float l = length(way.xyz);
	float3 n = cross(ddx(way.xyz), ddy(way.xyz));
	// What is so near and not behind the lamp is a part of the lamp, also when lamp and house are one mesh. The wall or the ceiling that it hangs on is behind it.
	if (l < LampAim.w && dot(LampAim.xyz, LampAim.xyz) > 0.5) clip(-0.01 - dot(way.xyz, LampAim.xyz));
	if (way.w >= 0.0) clip(l - way.w);      // 0.35 for a lamp: its glass and its shade. 0.06 for walls and roofs, and for all with an explosion
	else
	{
		// A fire in a car or on a lorry. Flames come out of all windows, so what stands close round them stops nothing. What lies flat under them does: the floor, the bed of the lorry.
		bool under = way.y < -0.1 && n.y * n.y > 0.36 * dot(n, n);
		clip(under ? l - 0.06 : l + way.w);
	}
	return l * (1.0 / 256.0);
}

float4 closedPS(VS_OUT i) : COLOR { return wayOf(i.Way); }

float4 holesPS(VS_OUT i) : COLOR
{
	clip(tex2D(HoleSampler, i.Tex).a - 96.0 / 255.0);
	return wayOf(i.Way);
}

// Things that move (openbf2.gfx.enhanced.lampShadowMoving): six sides of any lamps at once. The game has drawn their depth, the still picture is there; the nearer one counts.
//   LIVEPARTS   for each side: xy = its corner in the texture with all pictures, z = metres that the depth ends at
//   LIVESIZE    x = texels on a side, zw = size of one texel in the texture with all pictures
//   TEXLAYER1   all pictures      TEXLAYER2   the depth
float4 LiveParts[6] : LIVEPARTS;
float4 LiveSize : LIVESIZE;
texture StillTex : TEXLAYER1;
texture DepthTex : TEXLAYER2;
sampler StillSampler = sampler_state { Texture = (StillTex); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

#define LIVE_NEAR 0.1       // kLiveNear in EnhancedLampShadow.cpp

float4 liveVS(float4 pos : POSITION) : POSITION { return float4(pos.xy, 0, 1); }

float4 livePS(float4 pixel : VPOS) : COLOR
{
	float size = LiveSize.x;
	float2 at = floor(pixel.xy), side = floor(at / size), inside = at - side * size;
	float4 part = LiveParts[(int)(side.y * 3.0 + side.x + 0.5)];
	float still = tex2Dlod(StillSampler, float4(part.xy + (inside + 0.5) * LiveSize.zw, 0, 0)).r;
	float depth = tex2Dlod(DepthSampler, float4((at + 0.5) / float2(size * 3.0, size * 2.0), 0, 0)).r;
	if (depth >= 1.0 || part.z < 1.0) return still;
	float ahead = LIVE_NEAR * part.z / (part.z - depth * (part.z - LIVE_NEAR));
	float2 slope = (inside - (0.5 * size - 0.5)) / (0.5 * (size - 4.0));             // as OBF2_LampShadow
	return min(still, ahead * sqrt(1.0 + dot(slope, slope)) * (1.0 / 256.0));
}

technique OpenBF2LampLive
{
	pass Both
	{
		VertexShader = compile vs_3_0 liveVS();
		PixelShader  = compile ps_3_0 livePS();
		ZEnable = FALSE; ZWriteEnable = FALSE; CullMode = NONE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; FogEnable = FALSE; StencilEnable = FALSE;
		ScissorTestEnable = FALSE; ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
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
