// OpenBF2: smooth edges over time, the step "resolve" of openbf2_taa.fx as a compute shader (cs_5_0, entry main, one group for 8 x 8 pixels). Own code. Direct3D 12, switch `compute`.
//
// The pixel shader reads nine colours and nine depths round each pixel and turns every one of them into brightness and colour differences. Here a group reads its 10 x 10 pixels once and shares them.
// The rest is the same text (OpenBF2_TaaResolve.hlsli), so the picture is the same. Only for a finished picture of the size of the scene.
//
// Input:   t0 to t6 = TEXLAYER0 to 6 of openbf2_taa.fx, t7 = the scene again, b0 = its values in the order below (RendDX9/EnhancedCompute.inl)      Output:  u0 A16B16G16R16F
#include "shaders/OpenBF2_Tier.fxh"

cbuffer Values : register(b0)
{
	float4 TaaX, TaaY, TaaZ, TaaView, TaaSize, TaaUse, TaaTiles, TaaDisc, TaaFog, TaaFogColor;
}
#define TaaOut TaaSize
#define OBF2_TAA_DISC_GIVEN 1
Texture2D<float4> DepthSampler  : register(t0);
Texture2D<float4> SceneSampler  : register(t1);
Texture2D<float4> SoftSampler   : register(t7);                                              // the scene again, read between its pixels
Texture2D<float4> OldSampler    : register(t2);
Texture2D<float4> MotionSampler : register(t3);
Texture2D<float4> WorldSampler  : register(t4);
Texture2D<float4> FirstSampler  : register(t5);
Texture2D<float4> SecondSampler : register(t6);
RWTexture2D<float4> Result : register(u0);
SamplerState AtPoint : register(s0);
SamplerState Between : register(s1);
// The names and their filters are those of openbf2_taa.fx
#define OBF2_FILTER_DepthSampler AtPoint
#define OBF2_FILTER_SceneSampler AtPoint
#define OBF2_FILTER_SoftSampler Between
#define OBF2_FILTER_OldSampler Between
#define OBF2_FILTER_MotionSampler AtPoint
#define OBF2_FILTER_WorldSampler AtPoint
#define OBF2_FILTER_FirstSampler AtPoint
#define OBF2_FILTER_SecondSampler AtPoint
#define tex2Dlod(name, at) name.SampleLevel(OBF2_FILTER_##name, (at).xy, 0.0)
#include "shaders/OpenBF2_Temporal.hlsli"

groupshared float4 Near[10][10];                                                           // toMix of the scene, rawDepth
static float2 obf2First;                                                                   // the pixel of Near[0][0]
#define OBF2_TAA_COLOUR(q) Near[uint((q).y - obf2First.y)][uint((q).x - obf2First.x)].xyz
#define OBF2_TAA_RAW(q) Near[uint((q).y - obf2First.y)][uint((q).x - obf2First.x)].w
#include "shaders/OpenBF2_TaaResolve.hlsli"

[numthreads(8, 8, 1)]
void main(uint3 group : SV_GroupID, uint3 id : SV_DispatchThreadID, uint index : SV_GroupIndex)
{
	const int2 first = int2(group.xy * 8) - 1, end = int2(TaaSize.zw) - 1;
	[loop] for (uint k = index; k < 100; k += 64)
	{
		const uint2 cell = uint2(k % 10, k / 10);
		const int3 at = int3(clamp(first + int2(cell), 0, end), 0);
		const float world = WorldSampler.Load(at).r, last = DepthSampler.Load(at).r;          // rawDepth
		Near[cell.y][cell.x] = float4(toMix(SceneSampler.Load(at).rgb), last < 1.0 && last != world ? -1.0 : world);
	}
	GroupMemoryBarrierWithGroupSync();
	if (any(int2(id.xy) > end)) return;
	obf2First = float2(first);
	Result[id.xy] = resolveAt((float2(id.xy) + 0.5) * TaaSize.xy);
}
