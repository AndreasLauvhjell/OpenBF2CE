// OpenBF2: the fine points of the light worked out beforehand (file NAME.bounce2, switch openbf2.gfx.enhanced.bounceFine). Included by OpenBF2_BounceMap.hlsli. Own code.
//
// Points every 2 m are too far apart for alleys, sheds, stairs and window corners. The file has blocks of 4 x 4 x 4 m with points every 0.5 or 1 m where they change the light; everywhere else the points
// every 2 m are right. One small picture says for each 4 m of the level where its block lies. The points on the sides of a block belong to both neighbours, and beside a coarser place they hold the light
// of the coarser points, so there is no edge to see.
//
//   In OBF2BounceAtlas: a block is 3 rows of pictures (0 sky, 1 light that comes back, 2 its direction: the same as the points every 2 m), one picture for each layer.
//   Picture of the blocks: b, g = x of the corner of the block in the atlas (low and high byte), r = low byte of y, a = high byte of y + 64 (points every 1 m) or 128 (every 0.5 m), 0 = no block
//   OBF2BouncePlace[4] z = the file has blocks (1, more with switch bounceSky), w = row where the picture of the blocks starts     5: lowest corner of the blocks (world), 1 / metres on a side     6: blocks in x, y (up) and z, layers of blocks side by side in their picture
#define OBF2_FINE_FRONT 0.5                                  // read this far in front of a surface (metres): the distance between two points, so that none of the points read lies behind a thin roof
static float obf2FineSize = 0.0;                             // points on a side of the block, 0 = no block here
static float2 obf2FineCorner = float2(0.0, 0.0);             // its corner in the atlas

// Looks for the block of a place. Returns the place between its points (x, z, up); nothing useful when obf2FineSize is 0.
float3 obf2BounceFine(float3 place)
{
	obf2FineSize = 0.0;
	obf2FineCorner = float2(0.0, 0.0);
	float3 at = (place - OBF2BouncePlace[5].xyz) * OBF2BouncePlace[5].w, block = floor(at), many = OBF2BouncePlace[6].xyz;
	[branch] if (OBF2BouncePlace[4].z > 0.5 && all(block >= 0.0) && all(block < many))
	{
		float storeys = floor((block.y + 0.5) / OBF2BouncePlace[6].w);
		float2 there = float2((block.y - storeys * OBF2BouncePlace[6].w) * many.x + block.x, OBF2BouncePlace[4].w + storeys * many.z + block.z) + 0.501;      // a hair past the middle: a card that cuts the place off instead of rounding it would mix in the number beside it
		float4 known = floor(tex2Dlod(OBF2BounceSampler, float4(there * OBF2BouncePlace[4].xy, 0, 0)) * 255.0 + 0.5);
		float kind = floor(known.a / 64.0);
		[flatten] if (kind > 0.5)
		{
			obf2FineSize = kind * 4.0 + 1.0;
			obf2FineCorner = float2(known.g * 256.0 + known.b, (known.a - kind * 64.0) * 256.0 + known.r);
		}
	}
	return ((at - block) * (obf2FineSize - 1.0)).xzy;
}
