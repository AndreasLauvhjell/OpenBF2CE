// Ground without a pattern that repeats (switch openbf2.gfx.enhanced.groundTiling) and rock that is not smooth (switch openbf2.gfx.enhanced.rockRelief). [CHOSEN, not recovered]
// For the ground shader of Direct3D 11 and 12, tier 2020 and up, after its hex grid (obf2HexGrid, obf2HexSharp). Set by Geom/EnhancedTextures.cpp and, for each layer, Geom/EnhancedHeightMaps.cpp.
//
// groundTiling, three things:
//   * The ground is cut in cells with six corners. Each cell shows another part of the texture, so no stone comes back in rows. A texture with a direction (rows of a field, wheel tracks, paving) would be
//     torn, so the list common/groundpattern.csv says which textures may be moved. A texture that is not in the list stays as it is. The far map of the level goes through cells too.
//   * Large, weak light and dark patches near and far, with the mean 0.
//   * Where two layers meet, the edge is ragged as in nature, not one soft fade. The share of all layers together stays the same at every place.
// rockRelief: the far map of a level holds the light and dark of rock in red (from above) and green (from the side). It is read as a height map: where the rock rises towards the sun it gets more light,
// where it falls away it gets less. The mean stays. The shape of the ground does not change, so feet and bullet holes stay where they are.
float4 OBF2GroundLook;                          // x = groundTiling, y = rockRelief, z = 1: the far map of this level may be moved, w = wetGround (OpenBF2_WetGround.hlsli)
float4 OBF2GroundPattern : OBF2GROUNDPATTERN;   // of the layer that is drawn. x = 1: may be moved, y = 1: there is no list, so the near ground goes through the cells as without the switch, z = 1: may be turned too

struct OBF2Cells
{
	float3 w;               // weight of the three cells round this pixel. 0 = not read
	float2 o1, o2, o3;      // shift of each
	float2 t1, t2, t3;      // turn of each: cosine and sine (OpenBF2_CellTurn.hlsli)
};

// uv = texture coordinates that do not start again at a patch (obf2TopTiles). moved = false: one read, as in the original.
OBF2Cells obf2CellsOf(float2 uv, bool moved)
{
	OBF2Cells c;
	c.w = float3(1.0, 0.0, 0.0);
	c.o1 = c.o2 = c.o3 = float2(0.0, 0.0);
	c.t1 = c.t2 = c.t3 = float2(1.0, 0.0);
	[branch] if (moved)
	{
		obf2HexGrid(uv, c.w, c.o1, c.o2, c.o3);
		c.w = obf2HexSharp(c.w);
	}
	return c;
}
float2 obf2AngleOf(float2 shift) { float2 t; sincos(6.2831853 * frac(dot(shift, float2(7.31, 11.93))), t.y, t.x); return t; }
// The same for the view from above of the layer that is drawn. Textures without any direction in their picture or in their light ("full" in the list) are turned too: a stone then never looks the same twice.
// tiles = whole number of textures from the middle of the level to this patch. The turn needs it in the shift, or the ground would be cut at the edge of a patch.
OBF2Cells obf2TopCells(float2 uv, float2 tiles, bool moved)
{
	OBF2Cells c = obf2CellsOf(uv + tiles, moved);
	float2 per = abs(float2(vTexScale.x / vScaleTransXZ.x, vTexScale.z / vScaleTransXZ.y));      // only a texture that is as wide as it is long
	[branch] if (moved && OBF2GroundLook.x > 0.5 && OBF2GroundPattern.z > 0.5 && abs(per.x - per.y) < 0.01 * per.x)
	{
		c.t1 = obf2AngleOf(c.o1); c.t2 = obf2AngleOf(c.o2); c.t3 = obf2AngleOf(c.o3);
		c.o1 = frac(c.o1 + obf2Turned(tiles, c.t1));
		c.o2 = frac(c.o2 + obf2Turned(tiles, c.t2));
		c.o3 = frac(c.o3 + obf2Turned(tiles, c.t3));
	}
	return c;
}
void obf2UseTurn(OBF2Cells c) { obf2Turn1 = c.t1; obf2Turn2 = c.t2; obf2Turn3 = c.t3; }
bool obf2LayerMoved() { return OBF2GroundPattern.x > 0.5; }
bool obf2FarMoved() { return OBF2GroundLook.x > 0.5 && OBF2GroundLook.z > 0.5; }

float4 obf2CellRead(sampler2D map, float2 uv, float2 dx, float2 dy, OBF2Cells c)
{
	float4 sum = float4(0.0, 0.0, 0.0, 0.0);
	[branch] if (c.w.x > 0.0) sum += tex2Dgrad(map, obf2Turned(uv, c.t1) + c.o1, obf2Turned(dx, c.t1), obf2Turned(dy, c.t1)) * c.w.x;
	[branch] if (c.w.y > 0.0) sum += tex2Dgrad(map, obf2Turned(uv, c.t2) + c.o2, obf2Turned(dx, c.t2), obf2Turned(dy, c.t2)) * c.w.y;
	[branch] if (c.w.z > 0.0) sum += tex2Dgrad(map, obf2Turned(uv, c.t3) + c.o3, obf2Turned(dx, c.t3), obf2Turned(dy, c.t3)) * c.w.z;
	return sum;
}
float4 obf2CellReadLod(sampler2D map, float2 uv, float lod, OBF2Cells c)
{
	float4 sum = float4(0.0, 0.0, 0.0, 0.0);
	[branch] if (c.w.x > 0.0) sum += tex2Dlod(map, float4(obf2Turned(uv, c.t1) + c.o1, 0.0, lod)) * c.w.x;
	[branch] if (c.w.y > 0.0) sum += tex2Dlod(map, float4(obf2Turned(uv, c.t2) + c.o2, 0.0, lod)) * c.w.y;
	[branch] if (c.w.z > 0.0) sum += tex2Dlod(map, float4(obf2Turned(uv, c.t3) + c.o3, 0.0, lod)) * c.w.z;
	return sum;
}
// The blend of three samples is flatter than one: this gives the contrast back.
float obf2CellKeep(OBF2Cells c) { return 1.0 / max(sqrt(dot(c.w, c.w)), 0.4); }
float4 obf2CellReadKept(sampler2D map, float2 uv, float2 dx, float2 dy, OBF2Cells c)
{
	float4 sum = obf2CellRead(map, uv, dx, dy, c);
	[branch] if (c.w.x < 0.999 && c.w.y < 0.999 && c.w.z < 0.999)
	{
		float4 mean = tex2Dlod(map, float4(uv, 0.0, 16.0));
		sum = saturate(mean + (sum - mean) * obf2CellKeep(c));
	}
	return sum;
}

// Texture widths for each metre of the world, with sign: from above (along x and z), and the two sides (along z and up, along x and up). tiling = vNearTexTiling or vFarTexTiling.
float2 obf2TopPer(float4 tiling) { return float2(vTexScale.x / vScaleTransXZ.x, vTexScale.z / vScaleTransXZ.y) * tiling.z; }
float2 obf2SideXPer(float4 tiling) { return float2(vTexScale.z / vScaleTransXZ.y * tiling.x, vTexScale.y * tiling.y); }
float2 obf2SideZPer(float4 tiling) { return float2(vTexScale.x / vScaleTransXZ.x * tiling.x, vTexScale.y * tiling.y); }
// The coordinates of the original start at 0 in each patch of the ground. The texture fits there, because a patch is a whole number of textures wide. The cells would be cut: this is that whole number, from
// the middle of the level. Adding it does not move the texture.
float2 obf2TopTiles(float4 tiling) { return floor(vScaleTransXZ.zw * obf2TopPer(tiling) + 0.5); }
float2 obf2SideXTiles(float4 tiling) { return float2(floor(vScaleTransXZ.w * obf2SideXPer(tiling).x + 0.5), 0.0); }
float2 obf2SideZTiles(float4 tiling) { return float2(floor(vScaleTransXZ.z * obf2SideZPer(tiling).x + 0.5), 0.0); }

#if HIGHTERRAIN
// Large light and dark patches of the far map at 14 times its size. The difference of two places has the mean 0. dx, dy = change of farUv to the next pixel.
float obf2Patches(float2 farUv, float2 dx, float2 dy)
{
	float2 at = farUv * 0.0713;
	return 0.7 * (tex2Dgrad(sampler4Wrap, at, dx * 0.0713, dy * 0.0713).x - tex2Dgrad(sampler4Wrap, at + float2(0.37, 0.53), dx * 0.0713, dy * 0.0713).x);
}

// Coordinates of the far map (x side, from above, z side) with their change to the next pixel. To be made outside of every "if": the shader compiler wants that.
struct OBF2FarUv { float2 x, xDx, xDy, top, topDx, topDy, z, zDx, zDy; };
OBF2FarUv obf2FarUv(float2 sideX, float2 top, float2 sideZ)
{
	OBF2FarUv u;
	u.x = sideX; u.xDx = ddx(sideX); u.xDy = ddy(sideX);
	u.top = top; u.topDx = ddx(top); u.topDy = ddy(top);
	u.z = sideZ; u.zDx = ddx(sideZ); u.zDy = ddy(sideZ);
	return u;
}
// How fast the rock of the far map rises for each metre in the world. share = weight of the side x, from above, side z. uv and cells as for the colour.
float3 obf2RockRise(float3 share, OBF2FarUv uv, OBF2Cells topCells, OBF2Cells xCells, OBF2Cells zCells)
{
	float2 topPer = obf2TopPer(vFarTexTiling), xPer = obf2SideXPer(vFarTexTiling), zPer = obf2SideZPer(vFarTexTiling);
	float topPixel = max(length(uv.topDx), length(uv.topDy)), xPixel = max(length(uv.xDx), length(uv.xDy)), zPixel = max(length(uv.zDx), length(uv.zDy));
	float3 rise = float3(0.0, 0.0, 0.0);
	// 4 texels of a map of 512 is about half a metre. Its colours have few steps (16 bits, packed), so it is read a little soft. Never finer than the pixel.
	[branch] if (share.y > 0.05)
	{
		float stride = max(4.0 / 512.0, topPixel), lod = max(1.5, log2(topPixel * 512.0));
		float here = obf2CellReadLod(sampler4Wrap, uv.top, lod, topCells).x;
		float keep = share.y * obf2CellKeep(topCells);
		rise.x += keep * topPer.x * (obf2CellReadLod(sampler4Wrap, uv.top + float2(stride, 0.0), lod, topCells).x - here) / stride;
		rise.z += keep * topPer.y * (obf2CellReadLod(sampler4Wrap, uv.top + float2(0.0, stride), lod, topCells).x - here) / stride;
	}
	[branch] if (share.x > 0.05)
	{
		float stride = max(4.0 / 512.0, xPixel), lod = max(1.5, log2(xPixel * 512.0));
		float here = obf2CellReadLod(sampler4Wrap, uv.x, lod, xCells).y;
		rise.z += share.x * xPer.x * (obf2CellReadLod(sampler4Wrap, uv.x + float2(stride, 0.0), lod, xCells).y - here) / stride;
		rise.y += share.x * xPer.y * (obf2CellReadLod(sampler4Wrap, uv.x + float2(0.0, stride), lod, xCells).y - here) / stride;
	}
	[branch] if (share.z > 0.05)
	{
		float stride = max(4.0 / 512.0, zPixel), lod = max(1.5, log2(zPixel * 512.0));
		float here = obf2CellReadLod(sampler4Wrap, uv.z, lod, zCells).y;
		rise.x += share.z * zPer.x * (obf2CellReadLod(sampler4Wrap, uv.z + float2(stride, 0.0), lod, zCells).y - here) / stride;
		rise.y += share.z * zPer.y * (obf2CellReadLod(sampler4Wrap, uv.z + float2(0.0, stride), lod, zCells).y - here) / stride;
	}
	return rise;
}
#endif

// Light on a slope that the shape of the ground does not have. rise = metres of height for each metre along the ground. more.x = for the sun, more.y = for the sky, 1 = as before.
float2 obf2SlopeLight(float3 normal, float3 rise)
{
	rise -= normal * dot(rise, normal);
	rise /= 1.0 + 0.5 * length(rise);                                       // no needles: at most 63 degrees
	float3 toSun = -normalize(OBF2SunDirection.xyz);
	float flatSun = max(dot(normal, toSun), 0.25);                          // a sun that only touches the ground: no strong light on single stones
	float sun = clamp(1.0 - dot(rise, toSun) / flatSun, 0.0, 2.2);          // up and down slopes cancel: the mean light stays
	return float2(lerp(1.0, sun, saturate(dot(normal, toSun) * 12.0)), clamp(1.0 - rise.y / (1.15 + normal.y), 0.5, 1.6));
}

// Four numbers from 0 to 1 that change smoothly over the ground, one for each layer of a map of layers.
float4 obf2LayerHash(float2 p) { p -= 289.0 * floor(p / 289.0); return frac(sin(float4(dot(p, float2(127.1, 311.7)), dot(p, float2(269.5, 183.3)), dot(p, float2(419.2, 371.9)), dot(p, float2(97.3, 157.1)))) * 43758.5453); }
float4 obf2LayerNoise(float2 p)
{
	float2 whole = floor(p), f = p - whole;
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(obf2LayerHash(whole), obf2LayerHash(whole + float2(1.0, 0.0)), f.x), lerp(obf2LayerHash(whole + float2(0.0, 1.0)), obf2LayerHash(whole + float2(1.0, 1.0)), f.x), f.y);
}
// Share of the layer that is drawn. component = shares of the three layers in this map of layers (red, green, blue; the original reads no more). All layers of the map see the same numbers here, so what one layer wins the others lose.
float obf2LayerShare(float3 component, float3 chosen, float3 world)
{
	float whole = dot(component, float3(1.0, 1.0, 1.0)), share = dot(component, chosen);
	float pixel = max(length(ddx(world)), length(ddy(world)));
	float much = saturate(2.0 - pixel / OBF2_LAYER_GRAIN);                  // from the distance where a pixel is as large as the grains: the soft fade of the original
	[branch] if (OBF2GroundLook.x > 0.5 && much > 0.0 && share > 0.004 && share < whole - 0.004)
	{
		float3 part = component / whole;
		float3 noise = 0.6 * obf2LayerNoise(world.xz / (3.0 * OBF2_LAYER_GRAIN)).xyz + 0.4 * obf2LayerNoise(world.xz / OBF2_LAYER_GRAIN + 17.0).xyz;
		float3 now = max(part + (noise - 0.5) * (4.0 * OBF2_LAYER_EDGE) * part * (1.0 - part), 0.0);
		now *= now;
		now /= max(dot(now, float3(1.0, 1.0, 1.0)), 1e-4);
		share = lerp(share, whole * dot(now, chosen), much);
	}
	return share;
}
