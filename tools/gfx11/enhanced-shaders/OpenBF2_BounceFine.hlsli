// OpenBF2: the fine points of the light worked out beforehand (file NAME.bounce2, switch openbf2.gfx.enhanced.bounceFine). Included by OpenBF2_BounceMap.hlsli. Own code.
//
// Points every 2 m are too far apart for alleys, sheds, stairs and window corners. The file has blocks of 4 x 4 x 4 m with points every 0.5 or 1 m where they change the light; everywhere else the points
// every 2 m are right. One small picture says for each 4 m of the level where its block lies. The points on the sides of a block belong to both neighbours, and beside a coarser place they hold the light
// of the coarser points, so there is no edge to see.
//
//   In OBF2BounceAtlas: a block is 3 rows of pictures (0 sky, 1 light that comes back, 2 its direction: the same as the points every 2 m), one picture for each layer.
//   In the third row b and a are the low and the high byte of a number that says where a wall stands beside the point, for walls of dark rooms with much brighter light behind them:
//   (x-) + 6 (x+) + 36 (z-) + 216 (z+) + 1296 (down) + 7776 (up). Each is 0 = no such wall, 1 to 4 = it stands (value - 1) / 8 of the way to the next point, 5 = it is nearer to that point.
//   Files from before 2026-12-26 have 0 everywhere, and look as they did. tools: light-simulation/v2/tools/walls.py
//   Picture of the blocks: b, g = x of the corner of the block in the atlas (low and high byte), r = low byte of y, a = high byte of y + 64 (points every 1 m) or 128 (every 0.5 m), 0 = no block
//   NAME.bounce3 (switch bounceDirections): the same, but a block is 5 rows of pictures. Row 3 rgb and row 4 rg: five numbers more for the direction of the light that comes back (second order spherical harmonics,
//   brightness only), (byte - 128) / 127 * OBF2_REST_MOST. 128 = nothing, also at points beside a place without a block. Points every 2 m have none. tools: light-simulation/v5
//   OBF2BouncePlace[4] z = the file has blocks (1, more with switch bounceSky, 8 more = NAME.bounce3), w = row where the picture of the blocks starts     5: lowest corner of the blocks (world), 1 / metres on a side     6: blocks in x, y (up) and z, layers of blocks side by side in their picture
#define OBF2_FINE_FRONT 0.5                                  // read this far in front of a surface (metres): the distance between two points, so that none of the points read lies behind a thin roof
static float obf2FineSize = 0.0;                             // points on a side of the block, 0 = no block here
static float2 obf2FineCorner = float2(0.0, 0.0);             // its corner in the atlas
#define OBF2_REST_MOST 1.25
static float3 obf2RestSides = float3(0.0, 0.0, 0.0);         // the five numbers here (obf2BounceRest), times what stands before them in the formula: x y, y z, x z
static float2 obf2RestAxes = float2(0.0, 0.0);               // x x - z z, y y

// Light that comes back to a surface that looks to n, as part of the light from all round. from = its direction
float obf2BounceTo(float3 from, float3 n)
{
	return 1.0 + 2.0 * dot(from, n) + dot(obf2RestSides, n.xyx * n.yzz) + obf2RestAxes.x * (n.x * n.x - n.z * n.z) + obf2RestAxes.y * (n.y * n.y - 1.0 / 3.0);
}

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

// The walls beside a point on the side where `off` goes, in the order of `off` (x, z, up)
float3 obf2BounceWallsAt(float3 near, float3 off)
{
	float4 known = tex2Dlod(OBF2BounceSampler, float4((obf2FineCorner + float2(near.z, 2.0) * obf2FineSize + near.xy + 0.501) * OBF2BouncePlace[4].xy, 0, 0));
	float number = floor(known.b * 255.0 + 0.5) + floor(known.a * 255.0 + 0.5) * 256.0;
	float3 both = floor((number + 0.5) / float3(1.0, 36.0, 1296.0));
	both -= floor((both + 0.5) / 36.0) * 36.0;                                               // the two walls of each direction
	float3 upper = floor((both + 0.5) / 6.0);
	return off > 0.0 ? upper : both - upper * 6.0;
}

// Keeps a place on its own side of the walls. In the corner of a room some of the points round it stand outside in the sun, and mixing them in drew a bright strip along the corner and under the ceiling
// (house by the mosque on Mashtuur City, 2026-12-26).
float3 obf2BounceBeside(float3 at)
{
	float3 near = clamp(floor(at + 0.5), 0.0, obf2FineSize - 1.0), off = at - near;
	float3 wall = obf2BounceWallsAt(near, off);
	[branch] if (any(wall > 0.5))
	{
		bool3 over = wall > 0.5 && wall < 4.5 && abs(off) > (wall - 1.0) / 8.0;              // the nearest point is on the other side: take the next one
		[branch] if (any(over))
		{
			near += over ? (off > 0.0 ? 1.0 : -1.0) : 0.0;
			off = at - near;
			wall = obf2BounceWallsAt(near, off);
		}
		at = near + (wall > 0.5 ? 0.0 : off);
	}
	return at;
}
