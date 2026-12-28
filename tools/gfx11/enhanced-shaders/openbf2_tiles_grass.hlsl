// OpenBF2: where the short shadow of grass can fall. Compute shader, cs_5_0, entry main, after openbf2_tiles.hlsl. Own code.
//
// Draw 4 of openbf2_bounce.fx goes up to 2 metres towards the sun from every pixel, in 20 steps, and with the pictures of the sun it looks for grass only. On a street hardly any pixel has grass so near.
// This shader takes the body that the surfaces of a square of 16 x 16 pixels lie in, moves it those 2 metres towards the sun, and asks all squares that the way crosses in the picture whether a blade of
// grass stands there. None: the sun is free, without a search. The answer of the draw stays the same.
//
// Input:   t0, t1 = u0, u1 of openbf2_tiles.hlsl, b0 = the first values of the same buffer
// Output:  u0 A32B32G32R32F: t0, and in the signs: x negative = no grass can shade this square, y negative = neither this one nor the eight round it (the last draw mixes 4 x 4 pixels).
//          A negative value stands for -value - 1.
#define OBF2_GRASS_WAY 2.0               // metres, OBF2_BOUNCE_SUN in OpenBF2_Strength.fxh

cbuffer Tiles : register(b0) { float4 Right, Up, Forward, Sun, Size, Count; }
Texture2D<float4> Masks : register(t0);
Texture2D<float4> Distances : register(t1);
RWTexture2D<float4> Result : register(u0);

float3 rayAt(float2 pixel)
{
	float2 uv = pixel * Size.xy;
	return (uv.x * 2.0 - 1.0) * Right.xyz + (1.0 - uv.y * 2.0) * Up.xyz + Forward.xyz;
}

// The part of the picture, in squares, that the ways from one part of a square cross: low xy, high zw. False: it reaches the camera.
bool crossed(float4x3 corner, float2 z, inout float4 box)
{
	if (z.x > z.y || z.x >= Count.z) return true;                                          // empty, or too far away for the draw
	z.y = min(z.y, Count.z);
	const float2 tan2 = float2(dot(Right.xyz, Right.xyz), dot(Up.xyz, Up.xyz));
	const float room = 0.03 + 0.0025 * z.y;                                                // metres: the draw starts a little off the surface
	[unroll] for (uint k = 0; k < 16; ++k)
	{
		const float3 q = corner[k & 3] * ((k & 4) ? z.y : z.x) + ((k & 8) ? Sun.xyz * OBF2_GRASS_WAY : 0.0);
		const float away = dot(q, Forward.xyz);
		if (away < 0.2 + 2.0 * room) return false;
		const float2 ndc = float2(dot(q, Right.xyz), dot(q, Up.xyz)) / (tan2 * away), wide = room * (1.0 + abs(ndc) * sqrt(tan2)) / (sqrt(tan2) * (away - room));
		const float2 at = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * Size.zw, off = wide * 0.5 * Size.zw + 1.5;      // pixels, and one to round
		box = float4(min(box.xy, (at - off) / 16.0), max(box.zw, (at + off) / 16.0));
	}
	return true;
}

bool grassReaches(int2 tile, int2 count)
{
	const float4 z = Distances.Load(int3(tile, 0));
	const float2 from = float2(tile * 16), to = min(from + 16.0, Size.zw);
	const float4x3 corner = float4x3(rayAt(from), rayAt(float2(to.x, from.y)), rayAt(float2(from.x, to.y)), rayAt(to));
	float4 box[2] = { float4(1e6, 1e6, -1e6, -1e6), float4(1e6, 1e6, -1e6, -1e6) };
	if (!crossed(corner, float2(abs(z.x), z.y), box[0]) || !crossed(corner, z.zw, box[1])) return true;
	[loop] for (uint part = 0; part < 2; ++part)
	{
		const int4 b = int4(clamp(floor(box[part]), -1.0, 4096.0));
		const int2 low = max(b.xy, 0), high = min(b.zw, count - 1);
		if (any(high < low)) continue;
		if ((high.x - low.x + 1) * (high.y - low.y + 1) > 256) return true;                // right before the camera: the search is as cheap
		[loop] for (int y = low.y; y <= high.y; ++y)
			[loop] for (int x = low.x; x <= high.x; ++x)
				if (Distances.Load(int3(x, y, 0)).x < 0.0) return true;
	}
	return false;
}

[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
	const int2 count = int2(ceil(Size.zw / 16.0));
	if (any(int2(id.xy) >= count)) return;
	float4 found = Masks.Load(int3(id.xy, 0));
	[branch] if (Count.w > 0.5 && !grassReaches(int2(id.xy), count))
	{
		found.x = -found.x - 1.0;
		bool open = true;
		[loop] for (int k = 0; k < 9 && open; ++k)
		{
			const int2 other = int2(id.xy) + int2(k % 3, k / 3) - 1;
			if (k != 4 && all(other >= 0) && all(other < count)) open = !grassReaches(other, count);
		}
		if (open) found.y = -found.y - 1.0;
	}
	Result[id.xy] = found;
}
