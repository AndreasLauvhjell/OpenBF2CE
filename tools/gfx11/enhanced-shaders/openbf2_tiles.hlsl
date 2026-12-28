// OpenBF2: which vehicles, soldiers and clouds of smoke can change something in each square of 16 x 16 pixels. Compute shader, cs_5_0 or cs_6_0, entry main, one group for each square. Own code.
//
// The last draw of openbf2_bounce.fx asks every vehicle and soldier near the camera (up to 32) and every cloud (up to 64) in every pixel, and nearly all of them are too far away to matter there. This
// shader asks them once for each square, and the draw then goes only through those that are left. The answers of the draw stay the same to the last bit: what is left out here gives exactly nothing there.
// Without this shader (Direct3D 11, a card that cannot do it, switch `compute` 0) the draw goes through all of them, as before.
//
// Input:   t0 depth of the scene with grass, t1 the same without grass (both not linear), b0 see below (RendDX9/EnhancedCompute.inl fills it)
// Output:  u0 A32B32G32R32F, one texel for each square: four whole numbers below 2^24 with 24 bits each, a bit for each thing.
//          x = vehicles 0 to 23     y = vehicles 24 to 31, then clouds 0 to 15     z = clouds 16 to 39     w = clouds 40 to 63
//          u1 A32B32G32R32F, distances in the square: nearest and farthest of its near part, nearest and farthest of its far part. The first one is negative when a blade of grass stands in the square.
//          openbf2_tiles_grass.hlsl comes next and reads both.
// The limits below are those of vehicleHides and throughSmoke. Change them together.
#define TILE 16
#define OBF2_SMOKE_REACH 5.3             // as in OpenBF2_SmokeShade.hlsli

cbuffer Tiles : register(b0)
{
	float4 Right;                         // HAZERIGHT, HAZEUP, HAZEFORWARD and HAZESUN of the draw
	float4 Up;
	float4 Forward;
	float4 Sun;
	float4 Size;                          // 1 / width, 1 / height, width, height of the scene
	float4 Count;                         // vehicles and soldiers, clouds, distance from which on vehicles do not count, 1 = openbf2_tiles_grass.hlsl looks for grass
	float4 Vehicle[96];                   // VEHICLESHADE of the draw
}
cbuffer Clouds : register(b1) { float4 Ball[64]; }      // SMOKEBALLS

Texture2D<float> DepthFront : register(t0);
Texture2D<float> DepthGround : register(t1);
RWTexture2D<float4> Masks : register(u0);
RWTexture2D<float4> Distances : register(u1);

// The distances in a square fall into two parts, near and far, so that a wall before open ground does not count as one body from here to the horizon.
groupshared uint least, most, nearMost, farLeast;      // of all, of the near part, of the far part. The bits of a positive float have the order of the float
groupshared uint maskX, maskY, maskZ, maskW, grass;

// What all 64 threads of a group found together. Shader model 6: the threads that run side by side (32 or 64) join their numbers first, and only one of them writes. The result is the same.
#ifdef OBF2_SM6
#define JOIN_MIN(all, mine) { const uint side = WaveActiveMin(mine); if (WaveIsFirstLane()) InterlockedMin(all, side); }
#define JOIN_MAX(all, mine) { const uint side = WaveActiveMax(mine); if (WaveIsFirstLane()) InterlockedMax(all, side); }
#define JOIN_OR(all, mine)  { const uint side = WaveActiveBitOr(mine); if (WaveIsFirstLane() && side) InterlockedOr(all, side); }
#else
#define JOIN_MIN(all, mine) InterlockedMin(all, mine);
#define JOIN_MAX(all, mine) InterlockedMax(all, mine);
#define JOIN_OR(all, mine)  if (mine) InterlockedOr(all, mine);
#endif

float distanceOf(float depth) { return clamp(Up.w / (depth - Right.w), 0.0, 1.0e6); }
float3 rayAt(float2 pixel)
{
	float2 uv = pixel * Size.xy;
	return (uv.x * 2.0 - 1.0) * Right.xyz + (1.0 - uv.y * 2.0) * Up.xyz + Forward.xyz;
}

// The least and the most of dot(place, axis) - from, over the four rays of the corners between two distances
float2 along(float4x3 corner, float2 z, float3 axis, float from)
{
	float4 each = mul(corner, axis);
	float4 a = each * z.x - from, b = each * z.y - from;
	float4 low = min(a, b), high = max(a, b);
	return float2(min(min(low.x, low.y), min(low.z, low.w)), max(max(high.x, high.y), max(high.z, high.w)));
}
float outside(float2 range, float size) { return max(max(range.x - size, -size - range.y), 0.0); }      // metres from the range to the box

bool vehicleCounts(uint k, float4x3 corner, float2 z)
{
	float4 a = Vehicle[k * 3], b = Vehicle[k * 3 + 1], c = Vehicle[k * 3 + 2];
	float3 up = cross(c.xyz, b.xyz), size = float3(a.w, b.w, abs(c.w));
	const float room = 0.02 + 0.0001 * z.y;                                               // for rounding
	float2 x = along(corner, z, b.xyz, dot(a.xyz, b.xyz)), y = along(corner, z, up, dot(a.xyz, up)), front = along(corner, z, c.xyz, dot(a.xyz, c.xyz));
	float2 away = max(float2(outside(x, size.x), outside(front, size.z)) - room, 0.0);
	float top = size.y - y.x + room;
	if (top > 0.05 && dot(away, away) < 16.0 * top * top) return true;
	return c.w < 0.0 && max(max(away.x, away.y), outside(y, size.y) - room) <= 0.18;       // a soldier: also what lies on the box itself
}

// A cloud throws its shade along the ray of the sun, away from it
bool cloudCounts(uint k, float4x3 corner, float2 z)
{
	float4 ball = Ball[k];
	const float room = 0.02 + 0.0001 * z.y;
	float3 side = normalize(abs(Sun.y) < 0.9 ? cross(Sun.xyz, float3(0.0, 1.0, 0.0)) : cross(Sun.xyz, float3(1.0, 0.0, 0.0))), other = cross(Sun.xyz, side);
	float2 before = along(corner, z, Sun.xyz, dot(ball.xyz, Sun.xyz));                     // minus the metres to the middle of the cloud along the ray
	if ((-before.x + room) * sqrt(ball.w) < -1.6) return false;
	float2 off = max(float2(outside(along(corner, z, side, dot(ball.xyz, side)), 0.0), outside(along(corner, z, other, dot(ball.xyz, other)), 0.0)) - room, 0.0);
	return dot(off, off) * ball.w <= OBF2_SMOKE_REACH;
}

[numthreads(8, 8, 1)]
void main(uint3 group : SV_GroupID, uint3 id : SV_GroupThreadID, uint index : SV_GroupIndex)
{
	if (index == 0) { least = 0x7f7fffff; most = 0; nearMost = 0; farLeast = 0x7f7fffff; maskX = maskY = maskZ = maskW = 0; grass = 0; }
	GroupMemoryBarrierWithGroupSync();
	const uint2 last = uint2(Size.zw) - 1, first = group.xy * TILE;
	uint far[8], k, blade = 0;
	for (k = 0; k < 4; ++k)
	{
		const int3 at = int3(min(first + id.xy * 2 + uint2(k & 1, k >> 1), last), 0);
		const float2 z = float2(distanceOf(DepthFront.Load(at)), distanceOf(DepthGround.Load(at)));
		if (z.y > z.x * 1.0005 + 0.002) blade = 1;                                     // as sunNear in openbf2_bounce.fx
		far[k * 2] = asuint(z.x);
		far[k * 2 + 1] = asuint(z.y);
	}
	uint low = far[0], high = far[0];
	for (k = 1; k < 8; ++k) { low = min(low, far[k]); high = max(high, far[k]); }
	JOIN_MIN(least, low)
	JOIN_MAX(most, high)
	JOIN_OR(grass, blade)
	GroupMemoryBarrierWithGroupSync();
	const uint middle = asuint(sqrt(max(asfloat(least), 0.01) * max(asfloat(most), 0.01)));
	low = 0x7f7fffff;
	high = 0;
	for (k = 0; k < 8; ++k) { if (far[k] <= middle) high = max(high, far[k]); else low = min(low, far[k]); }
	JOIN_MAX(nearMost, high)
	JOIN_MIN(farLeast, low)
	GroupMemoryBarrierWithGroupSync();

	const float2 from = float2(first), to = min(from + TILE, Size.zw);
	const float4x3 corner = float4x3(rayAt(from), rayAt(float2(to.x, from.y)), rayAt(float2(from.x, to.y)), rayAt(to));
	const float2 near = float2(asfloat(least), asfloat(nearMost)), away = float2(asfloat(farLeast), asfloat(most));
	const bool hasNear = nearMost >= least, hasAway = farLeast <= most;                    // one of them can be empty
	uint4 mine = 0;
	if (index < uint(Count.x))
	{
		// Vehicles: nothing from Count.z on
		bool counts = hasNear && near.x < Count.z && vehicleCounts(index, corner, float2(near.x, min(near.y, Count.z)));
		if (!counts) counts = hasAway && away.x < Count.z && vehicleCounts(index, corner, float2(away.x, min(away.y, Count.z)));
		if (counts) { if (index < 24) mine.x = 1u << index; else mine.y = 1u << (index - 24); }
	}
	if (index < uint(Count.y) && ((hasNear && cloudCounts(index, corner, near)) || (hasAway && cloudCounts(index, corner, away))))
	{
		if (index < 16) mine.y |= 256u << index;
		else if (index < 40) mine.z = 1u << (index - 16);
		else mine.w = 1u << (index - 40);
	}
	JOIN_OR(maskX, mine.x)
	JOIN_OR(maskY, mine.y)
	JOIN_OR(maskZ, mine.z)
	JOIN_OR(maskW, mine.w)
	GroupMemoryBarrierWithGroupSync();
	if (index != 0) return;
	Masks[group.xy] = float4(maskX, maskY, maskZ, maskW);
	Distances[group.xy] = float4(grass ? -max(near.x, 1e-6) : near.x, near.y, away);
}
