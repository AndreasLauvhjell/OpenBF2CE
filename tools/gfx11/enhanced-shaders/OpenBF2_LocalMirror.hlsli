// OpenBF2: what shiny things see round them, from pictures of about a hundred places of the level ("2026 realistic", switch openbf2.gfx.enhanced.localMirror). Own code, the usual method of reflection
// probes. Include inside `#if OBF2_REALISM && OBF2_SM5`. Pixel shader only.
//
// The original game has one reflection map for everything on a level, so a jet in a hangar mirrors the open sky. Here each cell of the ground (8 m) knows up to four places near it whose pictures were
// worked out beforehand. A picture holds light and distance for all directions. With the distance the shader finds the point of the wall that is really mirrored here and not the one that the
// middle of the picture sees. It also tells whether a wall stands between: a room does not get the picture of the street.
//
//   OBF2MirrorAtlas      first rows: 4 texels for each cell: x and z from the middle of the cell, height over [3].w, number of the picture (below 0 = none)
//                        then the pictures: rgb = light, 1 = a white surface on open level ground in the sun, without the disc of the sun; a = distance in metres.
//                        A block holds one place: the sharp picture (SIZE), and right of it four more, each half as wide and blurred by the GGX lobe of roughness 0.1 + 0.225 * level
//   OBF2LocalMirror[4]   0: lowest x, lowest z, 1 / metres of a cell, 1 = the level has pictures          1: cells in x and z, 1 / texels of the texture in x and y
//                        2: SIZE, blocks side by side, texels of a block in x and y                         3: white balance (rgb), height that counts as 0
#ifndef OBF2_LOCALMIRROR_HLSLI
#define OBF2_LOCALMIRROR_HLSLI

texture OBF2MirrorAtlas;
sampler OBF2MirrorAtlasSampler = sampler_state { Texture = (OBF2MirrorAtlas); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2LocalMirror[4];
static float obf2LocalThing = 0.0;        // after OBF2_LocalMirror: 1 = the ray meets a wall or the ground, 0 = the sky

// A direction to -1..1: an octahedron laid flat, up in the middle, down in the corners
float2 obf2MirrorOct(float3 d)
{
	d /= max(abs(d.x) + abs(d.y) + abs(d.z), 1e-6);
	float2 way = float2(d.x >= 0.0 ? 1.0 : -1.0, d.z >= 0.0 ? 1.0 : -1.0);
	return d.y >= 0.0 ? d.xz : (1.0 - abs(d.zx)) * way;
}

// Light and distance that picture `number` has in this direction. level = whole number 0..4
float4 obf2MirrorRead(float number, float3 d, float level)
{
	float size = OBF2LocalMirror[2].x, here = size * exp2(-level);
	float2 block = float2(number - OBF2LocalMirror[2].y * floor(number / OBF2LocalMirror[2].y), floor(number / OBF2LocalMirror[2].y));
	float2 corner = level < 0.5 ? float2(0.0, 0.0) : float2(size + 2.0, size - 2.0 * here + 2.0 * level - 2.0);
	float2 at = float2(0.0, OBF2LocalMirror[1].y) + block * OBF2LocalMirror[2].zw + corner + 1.0 + (obf2MirrorOct(d) * 0.5 + 0.5) * here;       // one texel of rim: no value comes from the picture beside it
	return tex2Dlod(OBF2MirrorAtlasSampler, float4(at * OBF2LocalMirror[1].zw, 0, 0));
}

// Light in the direction dir from one picture. thing = 1 at a wall, 0 at the sky (its distance is 1000). from = the place, seen from the middle of the picture. a = 1 where the picture really sees the wall that is mirrored, near 0 where something hides it
float4 obf2MirrorFrom(float number, float3 from, float3 dir, float level, out float thing)
{
	// Where does the ray meet the wall? The picture knows the distance of the wall from its middle, for each direction. Start with the far one and correct twice.
	float metres = obf2MirrorRead(number, dir, 1.0).a;
	float3 to = from + dir * metres;
	[unroll] for (int i = 0; i < 2; ++i)
	{
		float3 seen = to * rsqrt(max(dot(to, to), 1e-6));
		metres = max(metres + (obf2MirrorRead(number, seen, 1.0).a - length(to)) / max(dot(seen, dir), 0.35), 0.05);
		to = from + dir * metres;
	}
	float low = min(floor(level), 3.0), reach = length(to), wall = obf2MirrorRead(number, to, 1.0).a, miss = (wall - reach) / (0.3 + 0.1 * reach);
	thing = saturate(3.0 - wall / 300.0);
	return float4(lerp(obf2MirrorRead(number, to, low).rgb, obf2MirrorRead(number, to, low + 1.0).rgb, level - low), 1.0 / (1.0 + miss * miss));
}

// place = 0.4 m before the surface (surface + normal * 0.4: only that tells the two sides of a thin wall apart), dir = mirrored direction, length 1, both in the world. rough = roughness.
// rgb = light that comes from there, in the numbers of OBF2RealLight. a = how well the pictures know this place, 0 = not at all.
float4 OBF2_LocalMirror(float3 place, float3 dir, float rough)
{
	float2 cell = floor((place.xz - OBF2LocalMirror[0].xy) * OBF2LocalMirror[0].z);
	if (OBF2LocalMirror[0].w < 0.5 || any(cell < 0.0) || any(cell >= OBF2LocalMirror[1].xy)) return float4(0.0, 0.0, 0.0, 0.0);
	float3 middle = float3(OBF2LocalMirror[0].x + (cell.x + 0.5) / OBF2LocalMirror[0].z, OBF2LocalMirror[3].w, OBF2LocalMirror[0].y + (cell.y + 0.5) / OBF2LocalMirror[0].z);

	// The best two of the four. The third one is taken off, so a picture comes and goes at zero and leaves no edge.
	float4 first = float4(0.0, 0.0, 0.0, 0.0), second = first;                // xyz = place from the middle of the picture, w = number
	float best = 0.0, next = 0.0, third = 0.0, known = 0.0;
	[loop] for (int i = 0; i < 4; ++i)
	{
		float4 entry = tex2Dlod(OBF2MirrorAtlasSampler, float4((float2(4.0 * cell.x + i, cell.y) + 0.5) * OBF2LocalMirror[1].zw, 0, 0));
		if (entry.w < -0.5) break;                                            // the best ones come first
		entry.w = floor(entry.w + 0.5);
		float3 from = place - middle - entry.xyz;
		float metres = length(from), worth = 1.0 / (1.0 + metres * metres / 144.0);
		float wall = obf2MirrorRead(entry.w, from, 1.0).a;
		worth *= saturate(0.5 + (wall - metres) / (0.25 + 0.03 * metres));     // a wall stands between them
		known = max(known, saturate(60.0 * worth));                           // full up to 90 m
		float4 now = float4(from, entry.w);
		if (worth > best) { third = next; next = best; second = first; best = worth; first = now; }
		else if (worth > next) { third = next; next = worth; second = now; }
		else third = max(third, worth);
	}
	if (known <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
	float level = clamp((rough - 0.1) / 0.225, 0.0, 4.0);
	float thing, other;
	float4 one = obf2MirrorFrom(first.w, first.xyz, dir, level, thing), two = one;
	other = thing;
	[branch] if (next > third) two = obf2MirrorFrom(second.w, second.xyz, dir, level, other);
	float a = (best - third + 1e-6) * one.a, b = (next - third) * two.a;
	obf2LocalThing = (thing * a + other * b) / (a + b);
	return float4((one.rgb * a + two.rgb * b) / (a + b) * OBF2LocalMirror[3].rgb, known * saturate(3.0 * max(one.a, two.a)));
}
#endif
