// OpenBF2 particles on the graphics card, first step: the four corners of each sprite. Own code. Compute shader, profile cs_5_0, entry csSprites.
//
// The processor still moves and sorts the sprites. In place of six vertices of 64 bytes it writes one record of 64 bytes per sprite, in the order of drawing, and this shader writes the four
// vertices. They have the same layout as today (psmWriteParticleVertices in Geom/ParticleSystem/ParticleRendererGpu.inl), so Particles.fx does not change. Change both together.
// Index buffer for sprite s: 4 s + (0, 1, 2, 2, 1, 3), the same two triangles as today.
//
// One group per 64 sprites: Dispatch((count + 63) / 64, 1, 1). NOT RUN YET: no code calls it. It needs a buffer that compute writes and the vertex stage reads as a vertex buffer.

ByteAddressBuffer   OBF2SpritesIn   : register(t0);
//   0 position, part of the life   16 number of the template in this draw   20 three random values   32 pivot   40 size of the top corners   44 size of the bottom corners
//  48 packed intensity (as it is)  52 rotation and places of the pictures, 12 bytes as they are
RWByteAddressBuffer OBF2VerticesOut : register(u0);

cbuffer OBF2Sprites : register(b0)
{
	uint OBF2SpriteCount;
	uint OBF2SpriteFirst;        // first record
	uint OBF2VertexFirst;        // first vertex, a multiple of 4
	uint OBF2SpriteUnused;
};

[numthreads(64, 1, 1)]
void csSprites(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= OBF2SpriteCount) return;
	uint from = (OBF2SpriteFirst + id.x) * 64;
	uint4 a = OBF2SpritesIn.Load4(from), b = OBF2SpritesIn.Load4(from + 16), c = OBF2SpritesIn.Load4(from + 32), d = OBF2SpritesIn.Load4(from + 48);
	float2 pivot = asfloat(c.xy);
	[unroll] for (uint k = 0; k < 4; ++k)
	{
		bool right = (k & 1) != 0, top = k < 2;                                   // (-1, 1) (1, 1) (-1, -1) (1, -1)
		uint to = (OBF2VertexFirst + id.x * 4 + k) * 64;
		float2 corner = float2(right ? 1.0 : -1.0, top ? 1.0 : -1.0) - pivot;
		OBF2VerticesOut.Store4(to, a);
		OBF2VerticesOut.Store4(to + 16, b);
		OBF2VerticesOut.Store4(to + 32, uint4(asuint(corner), top ? c.z : c.w, d.x));
		OBF2VerticesOut.Store4(to + 48, uint4(d.yzw, (right ? 0x7FFFu : 0x8000u) | (top ? 0x7FFF0000u : 0x80000000u)));
	}
}
