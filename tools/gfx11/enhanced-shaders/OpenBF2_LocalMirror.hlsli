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
//                        then one texel for each cell: which of the eight cells round it, and itself, have the same picture in their lists, one bit each, one value for each of the four pictures
//                        (the program writes these when it loads the file, Geom/EnhancedMirrors.cpp)
//   OBF2LocalMirror[5]   0: lowest x, lowest z, 1 / metres of a cell, first row of the last part, 0 = the level has no pictures          1: cells in x and z, 1 / texels of the texture in x and y
//                        4: x = 1, 2: fewer corrections (switch mirrorDetail)
//                        2: SIZE, blocks side by side, texels of a block in x and y                         3: white balance (rgb), height that counts as 0
#ifndef OBF2_LOCALMIRROR_HLSLI
#define OBF2_LOCALMIRROR_HLSLI

texture OBF2MirrorAtlas;
sampler OBF2MirrorAtlasSampler = sampler_state { Texture = (OBF2MirrorAtlas); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2LocalMirror[5];
static float obf2LocalThing = 0.0;        // after OBF2_LocalMirror: 1 = the ray meets a wall or the ground, 0 = the sky, and what is far away and lies on the horizon
static float obf2LocalTrust = 0.0;        // after OBF2_LocalMirror: 1 = the thing that the ray meets is really there, 0 = it is only drawn long by a picture that stands far away
static float obf2LocalKnown = 0.0;        // after OBF2_LocalMirror: how well the pictures know this place, also where no picture is sure of the point that the ray meets

// The pictures hold no fog. Without it a hill on the far side of a misty river stood dark and clear in glass and water. metres = from the surface to the wall. 1 = no fog. The fog gives the light of the sky.
#ifndef OBF2_LOCAL_CLEAR
#define OBF2_LOCAL_CLEAR(metres) saturate(calcFog(metres) / max(calcFog(0.0), 0.05))
#define OBF2_LOCAL_FOG OBF2RealLight[1].rgb
#endif

// Can the thing that a picture gives be at this place of the world? 0 = no, 1 = yes or not known. Water asks the picture on the screen (OpenBF2_WaterMirror.hlsli). metres = from the surface to the place, apart = from the middle of the picture to the surface
#ifndef OBF2_LOCAL_THERE
#define OBF2_LOCAL_THERE(world, metres, apart) 1.0
#endif

// A direction to -1..1: an octahedron laid flat, up in the middle, down in the corners
float2 obf2MirrorOct(float3 d)
{
	d /= max(abs(d.x) + abs(d.y) + abs(d.z), 1e-6);
	float2 way = float2(d.x >= 0.0 ? 1.0 : -1.0, d.z >= 0.0 ? 1.0 : -1.0);
	return d.y >= 0.0 ? d.xz : (1.0 - abs(d.zx)) * way;
}

// Corner of the block of picture `number`, in texels
float2 obf2MirrorBlock(float number)
{
	float row = floor(number / OBF2LocalMirror[2].y);
	return float2(0.0, OBF2LocalMirror[1].y) + float2(number - OBF2LocalMirror[2].y * row, row) * OBF2LocalMirror[2].zw;
}
// One blurred version of a picture: x, y = its corner in texels, z = its size. level = whole number 0..4. A search works this out once and not for each read.
float3 obf2MirrorPart(float2 block, float level)
{
	float size = OBF2LocalMirror[2].x, here = size * exp2(-level);
	return float3(block + 1.0 + (level < 0.5 ? float2(0.0, 0.0) : float2(size + 2.0, size - 2.0 * here + 2.0 * level - 2.0)), here);       // one texel of rim: no value comes from the picture beside it
}
// Light and distance in this direction
float4 obf2MirrorRead(float3 part, float3 d) { return tex2Dlod(OBF2MirrorAtlasSampler, float4((part.xy + (obf2MirrorOct(d) * 0.5 + 0.5) * part.z) * OBF2LocalMirror[1].zw, 0, 0)); }

// One entry of the list of a cell: i = 0..3
float4 obf2MirrorEntry(float2 at, float i) { return tex2Dlod(OBF2MirrorAtlasSampler, float4((float2(4.0 * at.x + i, at.y) + 0.5) * OBF2LocalMirror[1].zw, 0, 0)); }
// Who else knows the four pictures of a cell: bit 4 + x + 3 z for the cell x, z beside it, x and z = -1..1. 0 = no picture
float4 obf2MirrorKnown(float2 at) { return tex2Dlod(OBF2MirrorAtlasSampler, float4((float2(at.x, OBF2LocalMirror[0].w + at.y) + 0.5) * OBF2LocalMirror[1].zw, 0, 0)); }

// Light in the direction dir from one picture. thing = 1 at a wall, 0 at the sky (its distance is 1000). from = the place, seen from the middle of the picture. a = 1 where the picture really sees the wall that is mirrored, near 0 where something hides it
float4 obf2MirrorFrom(float number, float3 from, float3 dir, float level, out float thing, out float metres)
{
	// Where does the ray meet the wall? The picture knows the distance of the wall from its middle, for each direction. Start with the far one and correct it.
	// The rougher the surface, the more blurred is the picture that the distances come from. Glass takes the sharp ones. With them the place that is found jumps at the edge of each leaf and post, and roads, floors and sheet steel got torn, feathered edges: so from a roughness of 0.33 on they are as blurred as they get.
	// The last read is the wall at the end. One read in a loop, not four of them: this file is in every shader, and the compiler takes long for each copy.
	float coarse = clamp(floor(1.0 + 3.0 * level), 1.0, 4.0);
	// Such a dull surface corrects only once. Beside a thing that stands close to the picture the corrections jump to and fro between this thing and what lies behind it, and end at another place from one pixel to
	// the next: a patch with straight edges stood on the red container beside the pipes (Daqing Oilfields). Against traced light one correction is as good for them as three.
	int last = coarse > 3.5 || OBF2LocalMirror[4].x > 0.5 ? 1 : 3;
	float2 block = obf2MirrorBlock(number);
	float3 to = dir, dull = obf2MirrorPart(block, coarse);
	float4 end = float4(0.0, 0.0, 0.0, 0.0);
	metres = 0.0;
	[loop] for (int i = 0; i < 4; ++i)
	{
		end = obf2MirrorRead(dull, to);
		if (i == last) break;
		metres = i == 0 ? end.a : max(metres + (end.a - length(to)) / max(dot(to, dir) * rsqrt(max(dot(to, to), 1e-6)), 0.35), 0.05);
		to = from + dir * metres;
	}
	float low = min(floor(level), 3.0), reach = length(to), miss = (end.a - reach) / (0.3 + 0.1 * reach);
	thing = saturate(3.0 - end.a / 300.0);
	float3 seen = obf2MirrorRead(obf2MirrorPart(block, low), to).rgb;
	[branch] if (level > low)                                          // glass and water: the sharp picture alone
	{
		[branch] if (low < 2.5) end = obf2MirrorRead(obf2MirrorPart(block, low + 1.0), to);      // else this picture was read last already
		seen = lerp(seen, end.rgb, level - low);
	}
	return float4(seen, 1.0 / (1.0 + miss * miss));
}

// place = 0.4 m before the surface (surface + normal * 0.4: only that tells the two sides of a thin wall apart), dir = mirrored direction, length 1, both in the world. rough = roughness.
// rgb = light that comes from there, in the numbers of OBF2RealLight. a = how well the pictures know this place, 0 = not at all.
// Two steps, because a vehicle asks for up to three directions at one place: first which pictures count here, then the light of a direction from them.
// near1, near2 = the best two pictures: place seen from the middle of the picture, number. shares: x, y = how much each counts, z = how well the pictures know this place
void obf2MirrorPick(float3 place, out float4 near1, out float4 near2, out float3 shares)
{
	near1 = near2 = float4(0.0, 0.0, 0.0, 0.0);
	shares = float3(0.0, 0.0, 0.0);
	float2 spot = (place.xz - OBF2LocalMirror[0].xy) * OBF2LocalMirror[0].z, cell = floor(spot);
	if (OBF2LocalMirror[0].w < 0.5 || any(cell < 0.0) || any(cell >= OBF2LocalMirror[1].xy)) return;

	// Each cell has its own list, so at its border a picture came or went at once. Near the border the list of the cell beside it counts too, half and half on the line.
	float2 inCell = spot - cell, side = float2(inCell.x < 0.5 ? -1.0 : 1.0, inCell.y < 0.5 ? -1.0 : 1.0);
	float2 other2 = saturate(0.5 - (0.5 - abs(inCell - 0.5)) / OBF2_LOCAL_BORDER);
	// Near a border the same picture can stand in several lists: it is looked at once, with the sum of its shares. Each cell tells which cells beside it have its pictures too. (Before, the shader read the numbers in all
	// lists and compared them: 16 reads, and 16 values that waited through the whole search.)
	bool2 here = cell + side >= 0.0 && cell + side < OBF2LocalMirror[1].xy;       // the cells beside it can lie outside of the level
	float2 own = 1.0 - other2;
	float4 parts = float4(own.x * own.y, here.x ? other2.x * own.y : 0.0, here.y ? own.x * other2.y : 0.0, here.x && here.y ? other2.x * other2.y : 0.0);
	// The best two of them. The third one is taken off, so a picture comes and goes at zero and leaves no edge.
	float4 first = float4(0.0, 0.0, 0.0, 0.0), second = first;
	float best = 0.0, next = 0.0, third = 0.0, known = 0.0;
	[loop] for (int c = 0; c < 4; ++c)
	{
		float2 step2 = float2(c == 1 || c == 3 ? 1.0 : 0.0, c > 1 ? 1.0 : 0.0), at = cell + side * step2;
		float part = dot(parts, float4(c == 0 ? 1.0 : 0.0, c == 1 ? 1.0 : 0.0, c == 2 ? 1.0 : 0.0, c == 3 ? 1.0 : 0.0));
		if (part <= 0.0) continue;
		float3 middle = float3(OBF2LocalMirror[0].x + (at.x + 0.5) / OBF2LocalMirror[0].z, OBF2LocalMirror[3].w, OBF2LocalMirror[0].y + (at.y + 0.5) / OBF2LocalMirror[0].z);
		float4 lists = float4(16.0, 16.0, 16.0, 16.0);                        // away from a border: this cell alone
		[branch] if (parts.x < 1.0) lists = obf2MirrorKnown(at);
		float4 bits = 4.0 + side.x * (float4(0.0, 1.0, 0.0, 1.0) - step2.x) + 3.0 * side.y * (float4(0.0, 0.0, 1.0, 1.0) - step2.y);      // of the four cells
		[loop] for (int i = 0; i < 4; ++i)
		{
			uint known4 = (uint)((i == 0 ? lists.x : i == 1 ? lists.y : i == 2 ? lists.z : lists.w) + 0.5);
			if (known4 == 0) break;                                           // the best ones come first
			float4 there = parts > 0.0 ? float4((known4 >> (uint4)bits) & 1) : 0.0;     // lists that know it
			if (dot(there, float4(c > 0 ? 1.0 : 0.0, c > 1 ? 1.0 : 0.0, c > 2 ? 1.0 : 0.0, 0.0)) > 0.5) continue;       // it was looked at in the list of a cell before
			float4 entry = obf2MirrorEntry(at, i);
			if (entry.w < -0.5) break;
			float4 now = float4(place - middle - entry.xyz, floor(entry.w + 0.5));
			float metres = length(now.xyz), worth = dot(parts, there) / (1.0 + metres * metres / 144.0);
			if (worth <= third && saturate(60.0 * worth) <= known) continue;      // it can only get less below, and changes nothing then
			float wall = obf2MirrorRead(obf2MirrorPart(obf2MirrorBlock(now.w), 1.0), now.xyz).a;
			worth *= saturate(0.5 + (wall - metres) / (0.25 + 0.03 * metres));     // a wall stands between them
			known = max(known, saturate(60.0 * worth));                           // full up to 90 m
			if (worth > best) { third = next; next = best; second = first; best = worth; first = now; }
			else if (worth > next) { third = next; next = worth; second = now; }
			else third = max(third, worth);
		}
	}
	near1 = first;
	near2 = second;
	shares = float3(best - third + 1e-6, next - third, known);      // the second one counts from zero on here too
}

float4 obf2MirrorLook(float4 near1, float4 near2, float3 shares, float3 place, float3 dir, float rough)
{
	if (shares.z <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
	float level = clamp((rough - 0.1) / 0.225, 0.0, 4.0);
	float part = shares.x, all = part + shares.y, sum = 0.0, sure = 0.0, things = 0.0, trust = 0.0;
	float3 seen = float3(0.0, 0.0, 0.0);
	[loop] for (int w = 0; w < 2; ++w)
	{
		float thing, metres;
		float4 one = obf2MirrorFrom(near1.w, near1.xyz, dir, level, thing, metres);
		// From far away a post hides much of the sky behind it. There the picture must be sure of the point. Close to its middle it sees nearly what the surface sees, sure or not.
		float there = OBF2_LOCAL_THERE(place + dir * metres, metres, length(near1.xyz));
		trust += part * there * max(one.a, 1.0 - smoothstep(10.0, 25.0, length(near1.xyz)));
		sure += part * one.a;
		part *= max(one.a, saturate(2.0 * level - 1.0));      // a dull surface sees a wide part of the room: how sure ONE point is must not draw an edge there
		sum += part;
		// A ray that goes up only a little and meets something far away: a texel of the picture is 2 degrees high, so it holds the sea or the ground below the horizon too. Far water got dark teeth from that, one for each texel.
		things += thing * there * part * (dir.y > 0.0 ? max(smoothstep(0.02, 0.07, dir.y), saturate(2.0 - metres / 60.0)) : 1.0);
		seen += lerp(OBF2_LOCAL_FOG, one.rgb * OBF2LocalMirror[3].rgb, lerp(1.0, OBF2_LOCAL_CLEAR(metres), thing)) * part;
		if (shares.y <= 0.0) break;
		part = shares.y;
		near1 = near2;
	}
	obf2LocalThing = things / sum;
	obf2LocalTrust = trust / all;
	obf2LocalKnown = shares.z;
	// A dull surface (a floor) keeps the blurred picture where no point is sure: the open sky in its place drew pale streaks along the edge of a hangar opening.
	return float4(seen / sum, shares.z * max(saturate(3.0 * sure / all), saturate(2.0 * level - 1.0)));
}

float4 OBF2_LocalMirror(float3 place, float3 dir, float rough)
{
	float4 near1, near2;
	float3 shares;
	obf2MirrorPick(place, near1, near2, shares);
	return obf2MirrorLook(near1, near2, shares, place, dir, rough);
}
#endif
