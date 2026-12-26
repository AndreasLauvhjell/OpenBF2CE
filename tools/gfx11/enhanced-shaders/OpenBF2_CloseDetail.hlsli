// OpenBF2: fine structure on walls, ground, roads, vehicles and weapons close to the eye (switch openbf2.gfx.enhanced.closeDetail, both versions of 2026). Own code: value noise in six sizes.
// Include inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The textures of the game have 512 texels for some metres. On a 4K screen one texel of a wall beside you covers ten to forty pixels, and the wall is a blur. The colours between the texels are not
// known, but what a rough surface looks like is: smaller and smaller grains, each size a little weaker than the one before. So, only where a texel covers more than two pixels:
//   - the place where the textures are read moves by a part of a texel, another way for each grain. A soft border between two texels gets a rough one. A plain surface stays plain
//   - the step from one texel to the next is steeper than a straight line
//   - the grains tilt the surface a little in the light and change its tone a little
// The grains lie still on the surface. A size that is smaller than two pixels is not drawn. The mean of the grains is 0, so the brightness stays.
//
//   OBF2CloseDetail : per view. x = strength 0..1, 0 = off, y = the same for the sky (switch skyDetail, obf2_bf2_SkyDome.fx)
//                     z = switch groundRelief: how much of all made-up shape the ground and the roads get (grains, relief, stronger contrast), 0 = the plain picture of the game .. 1
//   sizes           : size of the texture, a quarter of the width + 4096 * a quarter of the height (OBF2SurfaceRow.w, OBF2GroundHeightParams.w, OBF2RoadSize0/1, enhancedSizeCode in Geom/EnhancedHeightMaps.cpp).
//                     0 = not known, the surface stays as it is
#ifndef OBF2_CLOSEDETAIL_HLSLI
#define OBF2_CLOSEDETAIL_HLSLI

float4 OBF2CloseDetail;
float OBF2_GroundRelief() { return saturate(OBF2CloseDetail.z); }

static float3 obf2Grain = float3(0.0, 0.0, 0.0);       // of this pixel: height, slope along u and v. About -2..2, mean 0
// Where the picture is pulled wider on the surface in one direction than in the other: texels of the grains for one texel of the picture (1 = no pull), above 1 in the pulled direction, below 1 in the
// other one. So the grains are as long as wide on the surface, and not longer than two of the short texels. Set by OBF2_CloseStretch.
static float2 obf2Stretch = float2(1.0, 1.0);
static float obf2CloseShare = 1.0;                     // roads and ground set it to OBF2_GroundRelief()
static float obf2CloseFits = 1.0;                      // 0 = one texel is half a metre or more on the surface, see OBF2_CloseStretch

// Four numbers -1..1 for the corners of a cell: (0,0) (1,0) (0,1) (1,1)
float4 obf2GrainCorners(float2 cell)
{
	uint2 c = uint2(int2(cell));
	uint4 n = (uint4(c.x, c.x + 1u, c.x, c.x + 1u) * 0x9E3779B1u) ^ (uint4(c.y, c.y, c.y + 1u, c.y + 1u) * 0x85EBCA77u);
	n = (n ^ (n >> 15u)) * 0x2C1B3C6Du;
	n = (n ^ (n >> 12u)) * 0x297A2D39u;
	return float4(n >> 8u) * (2.0 / 16777215.0) - 1.0;
}

// pixel = cells of the largest grain that one pixel covers, fall = strength of each size against the one before
float3 obf2Grains(float2 place, float pixel, float fall)
{
	float3 sum = float3(0.0, 0.0, 0.0);
	float size = 1.0, high = 1.0;
	float2 turn = float2(1.0, 0.0);                    // each size is turned by 37 degrees, so the cells do not show
	float finest = 4.0e5 / max(max(abs(place.x), abs(place.y)), 1.0);      // far from the zero point of the texture a float is too coarse for the smallest grains
	[loop] for (int i = 0; i < 6; ++i)
	{
		float part = saturate(0.5 / (pixel * size) - 1.0) * saturate(2.0 - size / finest);         // grains of 4 pixels count in full, those of 2 not at all
		if (part <= 0.0) break;
		float2 at = float2(turn.x * place.x - turn.y * place.y, turn.y * place.x + turn.x * place.y) * size + float2(17.3, 9.1) * float(i);
		float2 cell = floor(at), f = at - cell;
		float4 h = obf2GrainCorners(cell);
		float2 s = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), d = 30.0 * f * f * (f - 1.0) * (f - 1.0);
		float2 row = lerp(h.xz, h.yw, s.x), across = h.yw - h.xz;
		float2 slope = float2(d.x * lerp(across.x, across.y, s.y), d.y * (row.y - row.x));
		sum += float3(lerp(row.x, row.y, s.y), turn.x * slope.x + turn.y * slope.y, turn.x * slope.y - turn.y * slope.x) * (high * part);
		size *= 2.0;
		high *= fall;
		turn = float2(turn.x * 0.7986 - turn.y * 0.6018, turn.x * 0.6018 + turn.y * 0.7986);
	}
	return sum;
}

// Width and height of a texture from the number that the renderer hands over
float2 obf2SizeOf(float sizes)
{
	float high = floor(sizes / 4096.0);
	return 4.0 * float2(sizes - 4096.0 * high, high);
}

// px, py = way in the world from this pixel to the next one, dx, dy and sizes as in OBF2_CloseMove. Pulls under 1.5 times are left alone.
// The meshes of far houses often have the coordinates of the detail picture squeezed to a point: one texel is some metres long there. That is no surface close to the eye. Its grains moved the base picture by up to
// ten metres, and the white and blue parts that lie beside the roof in the same picture came onto it (the farm house on Wake Island and Fushe Pass). So such a surface gets no grains.
void OBF2_CloseStretch(float3 px, float3 py, float2 dx, float2 dy, float sizes)
{
	float2 size = obf2SizeOf(sizes);
	float det = dx.x * dy.y - dx.y * dy.x;
	obf2Stretch = float2(1.0, 1.0);
	obf2CloseFits = 1.0;
	if (sizes <= 0.5 || abs(det) < 1e-14) return;
	float2 texel = float2(length(px * dy.y - py * dx.y), length(py * dx.x - px * dy.x)) / (abs(det) * size);      // world length of one texel along u and v
	float longest = max(texel.x, texel.y);
	obf2CloseFits = 1.0 - smoothstep(0.25, 0.50, longest);
	if (longest <= 0.0 || longest > 1e6 || min(texel.x, texel.y) >= longest / 1.5) return;
	obf2Stretch = exp2(round(log2(texel / min(longest, 2.0 * min(texel.x, texel.y)))));      // in steps of two: the place of a grain is far from the zero point, a tiny change of this factor moves it a lot
}

// How far the texture coordinates move here. uv, dx, dy = coordinates and size of the pixel in them, amount = 0 smooth .. 1 rough: straight lines on a smooth thing stay straight. Fills obf2Grain.
float2 OBF2_CloseMove(float2 uv, float2 dx, float2 dy, float sizes, float amount)
{
	float2 move = float2(0.0, 0.0);
	float2 size = obf2SizeOf(sizes);
	float2 virtualSize = size * obf2Stretch;
	float texels = max(length(dx * virtualSize), length(dy * virtualSize));            // that one pixel covers
	float close = sizes > 0.5 ? saturate(0.5 / max(texels, 1e-5) - 1.0) * OBF2CloseDetail.x * obf2CloseFits * obf2CloseShare : 0.0;
	[branch] if (close > 0.0)
	{
		float2 at = uv * size - 0.5;
		float2 f = frac(at);
		obf2Grain = obf2Grains(uv * virtualSize * 0.5, 0.5 * texels, 0.8) * close;
		float2 steep = f * f * f * (f * (f * 6.0 - 15.0) + 10.0) - f;
		move = obf2Grain.yz * (OBF2_CLOSE_WARP * amount) / virtualSize + steep * (OBF2_CLOSE_STEEP * close * min(obf2Stretch.x, obf2Stretch.y)) / size;
	}
	return move;
}

// Factor for the colour of the surface. amount = 0 smooth .. 1 rough
float OBF2_CloseTone(float amount) { return 1.0 + obf2Grain.x * OBF2_CLOSE_TONE * amount; }

// For roads: how far the coordinates of one picture move. The grains of all pictures of the pixel are in `grain` then, each with the weight of its picture. px, py = way in the world to the next pixel:
// the pictures of roads, runways and landing pads are often pulled along the road, and without it the grains were long stripes there.
float2 OBF2_CloseRoad(float2 uv, float2 dx, float2 dy, float3 px, float3 py, float sizes, float weight, inout float3 grain)
{
	obf2CloseShare = OBF2_GroundRelief();
	[branch] if (OBF2CloseDetail.x > 0.0) OBF2_CloseStretch(px, py, dx, dy, sizes);
	float2 move = OBF2_CloseMove(uv, dx, dy, sizes, 1.0);
	grain += obf2Grain * weight;
	obf2Grain = float3(0.0, 0.0, 0.0);
	return move;
}

// ... and the factor for the colour. sun = share of the sun 0..1. The side the light comes from is a fixed one: on grains this small nobody can tell.
float OBF2_CloseRoadTone(float3 grain, float sun)
{
	return (1.0 + grain.x * OBF2_CLOSE_TONE) * (1.0 - clamp(dot(grain.yz, float2(0.77, -0.64)) * OBF2_CLOSE_GROUND, -0.3, 0.3) * (0.3 + 0.7 * saturate(sun)));
}

// How rough the material is for the eye, from its roughness (0 = not known) and its gloss (1 = no gloss picture)
float OBF2_CloseAmount(float roughness, float gloss, float unknown)
{
	return (roughness > 0.0 ? saturate(roughness * 2.0 - 0.6) : unknown) * (gloss > 0.99 ? 1.0 : saturate(1.0 - 0.8 * gloss));
}
#endif
