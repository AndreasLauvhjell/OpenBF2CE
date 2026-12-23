// OpenBF2 many dynamic lights: which lights reach which tile of the picture, on the GPU. Own code. Compute shader, profile cs_5_0, entry csLightTiles.
//
// It writes the same masks as packTextureData (Platform/Gfx11/d9/D9LightList.cpp), into a buffer that is then copied to the texture OBF2MasksTexture (3840 x 1, RGBA32F, 61440 bytes).
// So the readers (OpenBF2_ManyLightsTex.hlsli) do not change: texel 4 t + j of tile t holds the chunks 4 j .. 4 j + 3; chunk c = 16 bits for the lights 16 c .. 16 c + 15, stored as a
// whole number in a float.
// It tests the ball of each light against the four sides of the tile. A light gives nothing outside its ball.
// The processor does the same test in Geom/EnhancedLightTiles.h, and that is what runs today. Change both together.
//
// One group per 8 x 8 tiles: Dispatch((tilesX + 7) / 8, (tilesY + 7) / 8, 1).
// NOT RUN YET: it waits for compute dispatch in the renderer.

ByteAddressBuffer   OBF2LightsIn : register(t0);   // per light 16 bytes: position, range in metres
RWByteAddressBuffer OBF2MasksOut : register(u0);   // per tile 64 bytes: 16 floats

cbuffer OBF2LightTiles : register(b0)              // 16 values, the most a dispatch takes
{
	float4 OBF2TileRowX;     // rows of the view projection for column vectors: clip.x = dot(row, float4(world, 1))
	float4 OBF2TileRowY;
	float4 OBF2TileRowW;
	float4 OBF2TileView;     // width and height in pixels, pixels per tile, number of lights
};

// One side of a tile in the world: a point is inside where dot(xyz, p) + w >= 0, and the value is the distance in metres.
float4 obf2Side(float4 plane) { return plane / max(length(plane.xyz), 1e-12); }

[numthreads(8, 8, 1)]
void csLightTiles(uint3 id : SV_DispatchThreadID)
{
	uint2 tiles = (uint2)ceil(OBF2TileView.xy / OBF2TileView.z);
	if (id.x >= tiles.x || id.y >= tiles.y) return;

	// The tile with one pixel more on each side, so that rounding never drops a light. y runs down on the screen and up in clip space.
	float2 from = (float2(id.xy) * OBF2TileView.z - 1.0) / OBF2TileView.xy * 2.0 - 1.0;
	float2 to = (float2(id.xy + 1) * OBF2TileView.z + 1.0) / OBF2TileView.xy * 2.0 - 1.0;
	float4 left = obf2Side(OBF2TileRowX - from.x * OBF2TileRowW);
	float4 right = obf2Side(to.x * OBF2TileRowW - OBF2TileRowX);
	float4 top = obf2Side(-from.y * OBF2TileRowW - OBF2TileRowY);
	float4 bottom = obf2Side(OBF2TileRowY + to.y * OBF2TileRowW);
	float4 front = obf2Side(OBF2TileRowW);

	uint count = min((uint)OBF2TileView.w, 256u), first = (id.y * tiles.x + id.x) * 64;
	for (uint texel = 0; texel < 4; ++texel)
	{
		float4 chunks = 0;
		for (uint c = 0; c < 4; ++c)
		{
			uint base = (texel * 4 + c) * 16, bits = 0;
			for (uint bit = 0; bit < 16 && base + bit < count; ++bit)
			{
				float4 light = asfloat(OBF2LightsIn.Load4(16 * (base + bit)));
				float4 p = float4(light.xyz, 1.0);
				float nearest = min(min(min(dot(left, p), dot(right, p)), min(dot(top, p), dot(bottom, p))), dot(front, p));
				if (nearest >= -1.001 * light.w) bits |= 1u << bit;
			}
			chunks[c] = (float)bits;
		}
		OBF2MasksOut.Store4(first + 16 * texel, asuint(chunks));
	}
}
