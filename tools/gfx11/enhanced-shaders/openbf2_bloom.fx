// bf2ce-enhanced: soft bloom in ONE full-screen pass over a COPY of the scene colour (no float target, no depth, no extra render targets).
// Written from scratch (the usual "bright pass + wide disc gather" idea; no code copied). Design notes: docs/bf2ce/dx12-enhanced.md
//
// Per pixel: 2 rings of golden-angle taps (inner radius R0, outer radius R1, both in screen heights, so the look is resolution independent), each tap is
// thresholded with a soft knee and weighted by a Gaussian of its distance; the ring pattern is rotated per pixel with interleaved gradient noise, which turns the
// undersampling into fine grain that the dither of the polish pass hides. What the bright surroundings have more than the pixel is added. Nothing outside bright areas changes
// (a pixel with no bright neighbour gets +0), so the overall brightness and colour of the vanilla look stay. No haze over the whole picture: the threshold is high
// and the knee soft. Tap count: 2 x 6 = 12 reads (tier 2015), 2 x 10 = 20 (2020), 2 x 16 = 32 (2026; 2 x 9 = 18 with OBF2_BLOOM_FULL 0, same grain in the offline check). With a float scene target (HDR switch, later) the threshold works
// on real HDR values and the effect gets better; the shader needs no change for that.
// Two small draws before it (OpenBF2BloomCells, OpenBF2BloomNear) tell where nothing bright is near; there the rings are not read.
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
float4 BloomShape : BLOOMSHAPE;     // xy = place of the sun in the picture (0..1, can lie outside), z = 0..1 how much of its rays to draw (0 = sun behind the camera or none), w = 1: TEXLAYER1 is the result of OpenBF2BloomNear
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

#if !OBF2_BLOOM_FULL
// Light version: the reads lie where the Gaussian needs them and all count the same. In the full version the outer half of the reads counts almost nothing.
#undef OBF2_BLOOM_TAPS
#define OBF2_BLOOM_TAPS 9      // 2 x 9 = 18 reads with the grain of 32
#endif

float3 brightPart(float3 c)
{
	float l = dot(c, float3(0.299, 0.587, 0.114));
	float knee = OBF2_BLOOM_KNEE;
	float soft = saturate((l - OBF2_BLOOM_THRESHOLD + knee) / (2.0 * knee));
	soft = soft * soft * (3.0 - 2.0 * soft);                       // smooth ramp over [threshold - knee, threshold + knee]
	float over = max(l - OBF2_BLOOM_THRESHOLD, 0.0) + knee * soft * 0.5;   // part above the threshold, continuous at the knee
	return lerp(float3(1, 1, 1), c / max(l, 1e-3), OBF2_BLOOM_TINT) * over * soft;
}

#if OBF2_SM5
// Most of a picture has nothing bright near it, and there the reads for the soft light find only zeros. Two small draws find these places first, so the full-size draw leaves the reads out.
// The picture is the same to the last bit: a place counts as dark only when no pixel that a read can touch is bright enough to give light.
//   OpenBF2BloomCells   one texel for each cell of 32 x 32 pixels: the brightest pixel in it
//   OpenBF2BloomNear    the same size: the brightest cell that the outer ring can reach from here
#define OBF2_BLOOM_CELL 32
texture NearTex : TEXLAYER1;
sampler NearSampler = sampler_state { Texture = (NearTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler PixelSampler = sampler_state { Texture = (SceneCopy); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

float2 bloomCells() { return ceil(1.0 / BloomParams.xy / OBF2_BLOOM_CELL - 0.01); }      // 0.01: 1 / (1 / 1440) may be a little more than 1440

float4 cellsPS(float4 pixel : VPOS) : COLOR
{
	float2 corner = floor(pixel.xy) * OBF2_BLOOM_CELL;
	float most = 0.0;
	[loop] for (int y = 0; y < OBF2_BLOOM_CELL; ++y)
		[unroll] for (int x = 0; x < OBF2_BLOOM_CELL; ++x)                      // past the edge the last pixel is read again
			most = max(most, dot(tex2Dlod(PixelSampler, float4((corner + float2(x, y) + 0.5) * BloomParams.xy, 0, 0)).rgb, float3(0.299, 0.587, 0.114)));
	return float4(most, 0.0, 0.0, 1.0);
}

float4 nearPS(float4 pixel : VPOS) : COLOR
{
	float2 cell = floor(pixel.xy), last = bloomCells() - 1.0;
	int reach = (int)ceil((max(OBF2_BLOOM_INNER, OBF2_BLOOM_OUTER) / BloomParams.y + 2.0) / OBF2_BLOOM_CELL);      // the ring in pixels, and the neighbours that a soft read mixes in
	float most = 0.0;
	[loop] for (int y = -reach; y <= reach; ++y)
		[loop] for (int x = -reach; x <= reach; ++x)
			most = max(most, tex2Dlod(NearSampler, float4((clamp(cell + float2(x, y), 0.0, last) + 0.5) / (last + 1.0), 0, 0)).r);
	return float4(most, 0.0, 0.0, 1.0);
}

bool brightNear(float2 uv)
{
	if (BloomShape.w < 0.5) return true;                                          // a program without the two small draws
	float2 cells = bloomCells();
	return tex2Dlod(NearSampler, float4((floor(uv / BloomParams.xy / OBF2_BLOOM_CELL) + 0.5) / cells, 0, 0)).r > OBF2_BLOOM_THRESHOLD - OBF2_BLOOM_KNEE - 0.002;
}
#else
bool brightNear(float2 uv) { return true; }
#endif

#if OBF2_TIER >= 2020 && OBF2_SM5
#if OBF2_TIER >= 2026
#define OBF2_SHAFT_STEPS 28
#else
#define OBF2_SHAFT_STEPS 16
#endif
// Sun rays: on the way from the pixel to the sun, how much bright sky is there? Leaves and houses in between cut dark rays into the light.
float3 obf2Shafts(float2 uv, float noise)
{
	if (BloomShape.z <= 0.0) return float3(0, 0, 0);
	float2 way = BloomShape.xy - uv;
	float metric = length(way * float2(BloomParams.y / BloomParams.x, 1.0));      // distance to the sun in picture heights (y / x = width / height)
	float near = saturate(1.0 - metric / 1.1);
	if (near <= 0.0) return float3(0, 0, 0);
#if OBF2_BLOOM_FULL
	const int steps = OBF2_SHAFT_STEPS;
#else
	// Near the sun the way is short, far from it the rays are weak: both need fewer reads. Half of them on average.
	int steps = (int)clamp(ceil(OBF2_SHAFT_STEPS * min(1.6 * near, metric / 0.55)), 6.0, OBF2_SHAFT_STEPS);
#endif
	float2 stride = way * (OBF2_SHAFT_LENGTH / steps);
	float3 sum = 0;
	float wsum = 0;
	[loop] for (int k = 0; k < steps; ++k)
	{
		float2 at = uv + stride * (k + noise);
		float inside = all(at == saturate(at)) ? 1.0 : 0.0;                    // outside the picture nothing is known
		float w = 1.0 - 0.7 * k / steps;
		float3 c = tex2Dlod(SceneCopySampler, float4(at, 0, 0)).rgb;
		sum += c * smoothstep(0.55, 0.90, dot(c, float3(0.299, 0.587, 0.114))) * inside * w;
		wsum += w;
	}
	return sum / wsum * float3(1.0, 0.90, 0.72) * (near * near * BloomShape.z * OBF2_SHAFTS);
}
#endif

float4 bloomPS(VS_OUT i) : COLOR
{
	float3 scene = tex2D(SceneCopySampler, i.Tex).rgb;
	float noise = frac(52.9829189 * frac(dot(i.Tex / BloomParams.xy, float2(0.06711056, 0.00583715))));   // interleaved gradient noise (pixel coordinates)
	float3 bloom = 0;
#if OBF2_SM5
	[branch]
#endif
	if (brightNear(i.Tex))
	{
		float3 sum = 0;
		float wsum = 0;
		// The grain turns all places of a pixel by the same angle: one sine and cosine for each pixel, the rest are fixed numbers.
		float turnSin, turnCos;
		sincos(noise * 6.2831853, turnSin, turnCos);
		[unroll] for (int ring = 0; ring < 2; ++ring)
		{
			float radius = (ring == 0) ? OBF2_BLOOM_INNER : OBF2_BLOOM_OUTER;
			[unroll] for (int k = 0; k < OBF2_BLOOM_TAPS; ++k)
			{
				float fk = (k + 0.5) / OBF2_BLOOM_TAPS;
				float angle = k * 2.39996323;                            // golden angle
#if OBF2_BLOOM_FULL
				float w = exp(-4.0 * fk);                                // Gaussian-like falloff towards the rim
#else
				angle += ring * 1.2;                                     // the two rings do not lie on the same lines
				fk = -0.25 * log(1.0 - fk * (1.0 - exp(-4.0)));          // more reads near the middle in place of a weight
				float w = 1.0;
#endif
				float dist = sqrt(fk) * radius;                          // uniform over the disc
				float2 way = float2(cos(angle), sin(angle)) * dist;
				float2 off = float2(way.x * turnCos - way.y * turnSin, way.y * turnCos + way.x * turnSin);
				off.x *= BloomParams.x / BloomParams.y;                   // radius is in screen heights: x shrinks by height / width = (1/width) / (1/height)
				sum += brightPart(tex2Dlod(SceneCopySampler, float4(i.Tex + off, 0, 0)).rgb) * w;
				wsum += w;
			}
		}
		// Only what the surroundings have MORE than the pixel itself is added: an evenly bright sky stays as it is (it would only clip to white), a glint keeps its
		// brightness, and the light goes to the darker pixels around bright ones.
		bloom = max(sum / max(wsum, 1e-3) - brightPart(scene), 0.0);
	}
	float3 result = scene + bloom * OBF2_BLOOM_STRENGTH;
#if OBF2_TIER >= 2020 && OBF2_SM5
	[branch] if (BloomShape.z > 0.0)                                          // no sun in front of the camera: no reads
		result += obf2Shafts(i.Tex, noise) * (1.0 - saturate(scene));         // mostly on the darker parts; white stays white
#endif
	return float4(result, 1.0);
}

#if OBF2_SM5
technique OpenBF2BloomCells
{
	pass P0
	{
		VertexShader = compile vs_2_0 bloomVS();
		PixelShader  = compile ps_3_0 cellsPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2BloomNear
{
	pass P0
	{
		VertexShader = compile vs_2_0 bloomVS();
		PixelShader  = compile ps_3_0 nearPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
#endif

technique OpenBF2Bloom
{
	pass P0
	{
		VertexShader = compile vs_2_0 bloomVS();
		PixelShader  = compile ps_3_0 bloomPS();   // loops are unrolled; ps_3_0 (D3D9) / SM5 (DX11/12)
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
