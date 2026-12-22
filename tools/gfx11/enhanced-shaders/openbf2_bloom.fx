// bf2ce-pimped: soft bloom in ONE full-screen pass over a COPY of the scene colour (no float target, no depth, no extra render targets). UNCOMPILED, UNTESTED.
// Written from scratch (the usual "bright pass + wide disc gather" idea; no code copied). Design notes: docs/bf2ce/dx12-pimped.md
//
// Per pixel: 2 rings of golden-angle taps (inner radius R0, outer radius R1, both in screen heights, so the look is resolution independent), each tap is
// thresholded with a soft knee and weighted by a Gaussian of its distance; the ring pattern is rotated per pixel with interleaved gradient noise, which turns the
// undersampling into fine grain that the dither of the polish pass hides. What the bright surroundings have more than the pixel is added. Nothing outside bright areas changes
// (a pixel with no bright neighbour gets +0), so the overall brightness and colour of the vanilla look stay. No haze over the whole picture: the threshold is high
// and the knee soft. Tap count: 2 x 6 = 12 reads (tier 2015), 2 x 10 = 20 (2020), 2 x 16 = 32 (2026). With a float scene target (HDR switch, later) the threshold works
// on real HDR values and the effect gets better; the shader needs no change for that.
// Strengths: OpenBF2_Strength.fxh. Constants are found by SEMANTIC like the other post effects: TEXLAYER0 = scene copy, BLOOMPARAMS = (1/width, 1/height, -, -).
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER >= 2026
#define OBF2_BLOOM_TAPS 16     // 2 x 16 = 32 reads
#elif OBF2_TIER >= 2020
#define OBF2_BLOOM_TAPS 10     // 20 reads
#else
#define OBF2_BLOOM_TAPS 6      // 2015: 12 reads (the per-pixel ring rotation hides the lower count as fine grain)
#endif

float4 BloomParams : BLOOMPARAMS;   // x = 1/width, y = 1/height; z and w are not used: threshold and strength come from OpenBF2_Strength.fxh
float4 BloomShape : BLOOMSHAPE;     // not used any more (the renderer still sets it): radii, knee and tint come from OpenBF2_Strength.fxh
texture SceneCopy : TEXLAYER0;
sampler SceneCopySampler = sampler_state
{
	Texture = (SceneCopy);
	MinFilter = Linear; MagFilter = Linear; MipFilter = None;
	AddressU = Clamp; AddressV = Clamp;
};

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };

VS_OUT bloomVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	VS_OUT o;
	o.Pos = float4(pos.xy, 0, 1);
	o.Tex = tex;
	return o;
}

float3 brightPart(float3 c)
{
	float l = dot(c, float3(0.299, 0.587, 0.114));
	float knee = OBF2_BLOOM_KNEE;
	float soft = saturate((l - OBF2_BLOOM_THRESHOLD + knee) / (2.0 * knee));
	soft = soft * soft * (3.0 - 2.0 * soft);                       // smooth ramp over [threshold - knee, threshold + knee]
	float over = max(l - OBF2_BLOOM_THRESHOLD, 0.0) + knee * soft * 0.5;   // part above the threshold, continuous at the knee
	return lerp(float3(1, 1, 1), c / max(l, 1e-3), OBF2_BLOOM_TINT) * over * soft;
}

float4 bloomPS(VS_OUT i) : COLOR
{
	float3 scene = tex2D(SceneCopySampler, i.Tex).rgb;
	float noise = frac(52.9829189 * frac(dot(i.Tex / BloomParams.xy, float2(0.06711056, 0.00583715))));   // interleaved gradient noise (pixel coordinates)
	float3 sum = 0;
	float wsum = 0;
	[unroll] for (int ring = 0; ring < 2; ++ring)
	{
		float radius = (ring == 0) ? OBF2_BLOOM_INNER : OBF2_BLOOM_OUTER;
		[unroll] for (int k = 0; k < OBF2_BLOOM_TAPS; ++k)
		{
			float fk = (k + 0.5) / OBF2_BLOOM_TAPS;
			float angle = (k * 2.39996323 + noise * 6.2831853);      // golden angle, rotated per pixel
			float dist = sqrt(fk) * radius;                          // uniform over the disc
			float2 off = float2(cos(angle), sin(angle)) * dist;
			off.x *= BloomParams.x / BloomParams.y;                   // radius is in screen heights: x shrinks by height / width = (1/width) / (1/height)
			float w = exp(-4.0 * fk);                                // Gaussian-like falloff towards the rim
			sum += brightPart(tex2D(SceneCopySampler, i.Tex + off).rgb) * w;
			wsum += w;
		}
	}
	// Only what the surroundings have MORE than the pixel itself is added: an evenly bright sky stays as it is (it would only clip to white), a glint keeps its
	// brightness, and the light goes to the darker pixels around bright ones.
	float3 bloom = max(sum / max(wsum, 1e-3) - brightPart(scene), 0.0);
	return float4(scene + bloom * OBF2_BLOOM_STRENGTH, 1.0);
}

technique OpenBF2Bloom
{
	pass P0
	{
		VertexShader = compile vs_2_0 bloomVS();
		PixelShader  = compile ps_3_0 bloomPS();   // loops are unrolled; ps_3_0 (D3D9) / SM5 (DX11/12)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
	}
}
