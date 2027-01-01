// bf2ce-enhanced: final polish post pass (own effect, own technique). Written from scratch.
// Switch openbf2.gfx.enhanced.postPolish. One full-screen quad over a COPY of the scene colour (PostProductionFrameWork.cpp drawPolish):
//  1. mild contrast-limited sharpening (cross of 4 neighbours; the weight shrinks where a channel is already near 0 or 1 or the neighbourhood is flat-bright,
//     so no halos or clipping; the kernel sums to 1, so average brightness and colour are unchanged);
//  2. a +-0.5/255 dither (mean 0) before the 8-bit write, against banding in smooth gradients.
//  3. tier 2020+: local contrast ("clarity"): the difference of a pixel to the average of its surroundings (12 reads in two rings) grows. The differences of a picture
//     to its own local average sum to about 0, so the average brightness stays; the limit keeps bright edges off dark objects in front of the sky.
//  4. tier 2020+: smooth edges (obf2SmoothEdge); the HUD is drawn later and keeps its sharp text.
//  5. tier 2026: one mild tone for the whole picture (obf2Grade): light parts warmer, dark parts cooler; 2026 realistic also gets a little contrast. NOT RUN YET.
//     2026 faithful keeps the brightness of every pixel. No depth and no float target needed.
// Constants are found by SEMANTIC like the retail post effect's.
// Strengths: OpenBF2_Strength.fxh.
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
float4 PolishParams : POLISHPARAMS;   // x = 1/width, y = 1/height, z = 1: the contact shadow draws the corners, so no local contrast on top (2026 realistic), w = 1: temporalAA made the edges smooth, so only a little is left to do
float4 PolishChoice : POLISHCHOICE;   // the player: x = sharpness 0..1 (openbf2.gfx.enhanced.sharpness), y = colourTone 0..1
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
#if !OBF2_REALISM
	if (change < 0.0) change *= saturate((own - 0.05) * 4.0);             // 2026 faithful: dark corners do not get darker (full from 0.30 on)
#endif
	return clamp(change, -OBF2_CLARITY_LIMIT, OBF2_CLARITY_LIMIT);
}
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
// Smooth edges (leaves, fences, roofs against the sky): the usual edge blur along the direction of the edge, from the brightness of the four diagonal neighbours.
// A pixel without an edge around it keeps its colour. Own code after the published idea (T. Lottes, "FXAA", 2009).
float3 obf2SmoothEdge(float2 uv, float2 px, float3 c)
{
	const float3 lum = float3(0.299, 0.587, 0.114);
	float a = dot(tex2Dlod(SceneSmoothSampler, float4(uv + float2(-0.5, -0.5) * px, 0, 0)).rgb, lum);      // each read is the average of four pixels
	float b = dot(tex2Dlod(SceneSmoothSampler, float4(uv + float2( 0.5, -0.5) * px, 0, 0)).rgb, lum);
	float d = dot(tex2Dlod(SceneSmoothSampler, float4(uv + float2(-0.5,  0.5) * px, 0, 0)).rgb, lum);
	float e = dot(tex2Dlod(SceneSmoothSampler, float4(uv + float2( 0.5,  0.5) * px, 0, 0)).rgb, lum);
	float own = dot(c, lum);
	float low = min(own, min(min(a, b), min(d, e))), high = max(own, max(max(a, b), max(d, e)));
	float edge = saturate(((high - low) - max(0.04, high * 0.10)) * 12.0);        // 0 on a flat surface, 1 on a clear edge
	[branch] if (edge <= 0.0) return c;                                           // most of the picture
	float2 along = float2((d + e) - (a + b), (a + d) - (b + e));                  // at a right angle to the change of brightness
	along /= max(min(abs(along.x), abs(along.y)) + (a + b + d + e) * 0.03, 0.008);
	along = clamp(along, -6.0, 6.0) * px;
	float3 near = 0.5 * (tex2Dlod(SceneSmoothSampler, float4(uv - along / 6.0, 0, 0)).rgb + tex2Dlod(SceneSmoothSampler, float4(uv + along / 6.0, 0, 0)).rgb);
	float3 wide = 0.5 * near + 0.25 * (tex2Dlod(SceneSmoothSampler, float4(uv - along * 0.5, 0, 0)).rgb + tex2Dlod(SceneSmoothSampler, float4(uv + along * 0.5, 0, 0)).rgb);
	float wideLum = dot(wide, lum);
	return lerp(c, (wideLum < low || wideLum > high) ? near : wide, edge * OBF2_EDGE_SMOOTH);      // the wide blur left the local range: it crossed another edge
}
#endif

#if OBF2_TIER >= 2026 && OBF2_SM5
// One tone for the whole picture, own formula. The tint has the brightness 0 (0.299 * 1 - 0.587 * 0.3152 - 0.114 * 1 = 0), so light and dark do not change through it.
float3 obf2Grade(float3 c)
{
	c = saturate(c);
	float own = dot(c, float3(0.299, 0.587, 0.114));
	float from = (own - OBF2_GRADE_MIDDLE) * 4.0 * own * (1.0 - own);     // 0 in black, in the middle and in white
	c *= 1.0 + from * (from > 0.0 ? OBF2_GRADE_CONTRAST : 0.5 * OBF2_GRADE_CONTRAST) / max(own, 0.02);
	float tint = from > 0.0 ? from * saturate(1.0 - 12.0 * (c.b - c.r)) : from;       // a bright thing that is blue is the sky or fog: it keeps its blue
	return c + float3(1.0, -0.3152, -1.0) * (2.0 * OBF2_GRADE_TINT * tint);
}
#endif

#define OBF2_SHARPEN_MOST 0.17      // sharpness 1 of the player. Must stay well below 0.25, where the sum of the weights is 0

// Sharpening from the four neighbours. amount = from OBF2_SHARPEN to OBF2_SHARPEN_MOST.
float3 obf2Sharpen(float2 uv, float2 px, float3 c, float amount)
{
#if OBF2_SM5
	#define OBF2_POLISH_READ(at) tex2Dlod(SceneCopySampler, float4(at, 0, 0)).rgb
#else
	#define OBF2_POLISH_READ(at) tex2D(SceneCopySampler, at).rgb
#endif
	float3 n0 = OBF2_POLISH_READ(uv + float2(0, -px.y));
	float3 n1 = OBF2_POLISH_READ(uv + float2(-px.x, 0));
	float3 n2 = OBF2_POLISH_READ(uv + float2( px.x, 0));
	float3 n3 = OBF2_POLISH_READ(uv + float2(0,  px.y));
	float3 mn = min(c, min(min(n0, n1), min(n2, n3)));
	float3 mx = max(c, max(max(n0, n1), max(n2, n3)));
	float3 w = -sqrt(saturate(min(mn, 1.0 - mx) / max(mx, 0.0001))) * amount;   // per channel
	return (c + w * (n0 + n1 + n2 + n3)) / (1.0 + 4.0 * w);
}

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
	float amount = lerp(OBF2_SHARPEN, OBF2_SHARPEN_MOST, PolishChoice.x);
#if OBF2_SM5
	float3 col = c;
	[branch] if (amount > 0.0) col = obf2Sharpen(i.Tex, px, c, amount);          // 2026 realistic sharpens nothing by itself
#else
	float3 col = obf2Sharpen(i.Tex, px, c, amount);
#endif
#if OBF2_TIER >= 2020 && OBF2_SM5
	col = max(lerp(c, obf2SmoothEdge(i.Tex, px, c), PolishParams.w > 0.5 ? OBF2_TAA_EDGE : 1.0) + (col - c), 0.0);                 // the sharpening is added to the smooth picture
	{
		float own = max(dot(c, float3(0.299, 0.587, 0.114)), 0.02);
		[branch] if (PolishParams.z < 0.5)
		col *= 1.0 + obf2Clarity(i.Tex, px, c) / own;                     // scales the colour, so hue and saturation stay
	}
#endif
#if OBF2_TIER >= 2026 && OBF2_SM5
	col = lerp(saturate(col), obf2Grade(col), PolishChoice.y);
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
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
