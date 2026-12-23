// bf2ce-enhanced: local heat haze post pass (own effect, own technique). Written from scratch; the BF2142 ParticleHeatShimmer shader was only read
// for the idea (screen-space offset of a scene copy) and is not copied. Design: docs/bf2ce/dx12-enhanced.md
//
// One full-screen quad over a COPY of the scene colour. Up to 8 sources (screen uv, radius in screen heights, strength) are summed into a mask; the copy is sampled at
// uv + noise * mask * maxOffset. The offset is capped at 3 pixels so nothing is smeared across the screen and visibility does not change.
// Constants are set per frame by PostProductionFrameWork.cpp drawHeatHaze, found by the SEMANTICS below (the engine looks parameters up by semantic).
#define OBF2_HAZE_MAX 8
#define OBF2_HAZE_MAX_PIXELS 3.0

float4 HazeSources[OBF2_HAZE_MAX] : HAZESOURCES;   // x, y = screen uv; z = radius (screen heights); w = strength 0..1 (0 = unused)
float4 HazeParams : HAZEPARAMS;                   // x = time (s), y = 1/width, z = 1/height, w = aspect (width/height)
texture SceneCopy : TEXLAYER0;
sampler SceneCopySampler = sampler_state
{
	Texture = (SceneCopy);
	MinFilter = Linear; MagFilter = Linear; MipFilter = None;
	AddressU = Clamp; AddressV = Clamp;
};

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };

VS_OUT hazeVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Pos = float4(pos.xy, 0, 1);
	o.Tex = tex;
	return o;
}

float2 hazeNoise(float2 uv, float t)
{
	// Cheap smooth 2-D wobble from sums of sines (no texture): rising heat, so the pattern scrolls upward.
	float2 p = uv * float2(42.0, 31.0);
	p.y += t * 3.2;
	return float2(sin(p.x * 1.3 + p.y) + 0.5 * sin(p.y * 2.1 - t * 1.7),
	              sin(p.y * 1.1 - p.x * 0.7) + 0.5 * sin(p.x * 2.3 + t * 1.3)) * 0.5;
}

float4 hazePS(VS_OUT i) : COLOR
{
	float mask = 0;
	for (int k = 0; k < OBF2_HAZE_MAX; ++k)
	{
		float2 d = (i.Tex - HazeSources[k].xy) * float2(HazeParams.w, 1.0);   // aspect-correct distance in screen heights
		float r = max(HazeSources[k].z, 0.001);
		float f = saturate(1.0 - dot(d, d) / (r * r));                        // soft disc
		mask += f * f * HazeSources[k].w;
	}
	mask = saturate(mask);
	float2 offset = hazeNoise(i.Tex, HazeParams.x) * mask * OBF2_HAZE_MAX_PIXELS * HazeParams.yz;
	return float4(tex2D(SceneCopySampler, i.Tex + offset).rgb, 1.0);
}

technique OpenBF2HeatHaze
{
	pass P0
	{
		VertexShader = compile vs_2_0 hazeVS();
		PixelShader  = compile ps_3_0 hazePS();   // dynamic loop over the sources: ps_3_0 (D3D9) / SM5 (DX11/12). ps_2_0 would need an unrolled loop.
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
