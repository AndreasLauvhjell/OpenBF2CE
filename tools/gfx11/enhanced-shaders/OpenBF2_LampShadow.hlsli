// OpenBF2: do walls stand between a lamp and this pixel? (openbf2.gfx.enhanced.lampShadow, both versions of 2026). Own code. Include only inside `#if OBF2_SM5`.
// Include after OBF2_FetchLampShadow (OpenBF2_ManyLightsTex.hlsli). The picture of each lamp is made by Geom/EnhancedLampShadow.cpp and openbf2_lampshadow.fx: a block of 3 x 2 sides (+x -x +y / -y +z -z), the way as a share of 256 m.
#ifndef OBF2_LAMPSHADOW_HLSLI
#define OBF2_LAMPSHADOW_HLSLI

texture OBF2LampShadowMap;
sampler OBF2LampShadowSampler = sampler_state { Texture = (OBF2LampShadowMap); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2LampShadowParams;       // x, y = size of one texel in the whole texture, z = texels on a side, w = 1 when there are pictures, 2 = with soft edges, 3 = soft edges with half of the reads (openbf2.gfx.enhanced.lampShadowSoft)
#define OBF2_LAMPS_CHEAP (OBF2LampShadowParams.w > 2.5)

// Metres from the middle to the edge of the light: a fire is wide and gives a soft shadow, a shot a sharp one. The caller sets it before OBF2_LampShadow; 0 = sharp.
static float obf2LampSize = 0.0;

// Metres before a leaf or a trunk that throw no shadow on it: its own crown, which moves in the wind while the picture stands still. The caller sets it for plants, 0 = a surface.
static float obf2LampLift = 0.0;

// The turn of the places that a soft shadow reads, 0..1. Below 0 = from the place in the world, another one for each pixel. The caller sets it where one place stands for many pixels (OpenBF2_SmokeLamps.hlsli).
static float obf2LampTurn = -1.0;

// Metres that the mesh on the screen can lie inside the one in the picture: that is the finest one, and a round tank farther away has flat sides. The caller sets it from the distance to the camera.
static float obf2LampSimpler = 0.0;
float obf2SimplerAt(float metres) { return 0.12 * smoothstep(12.0, 45.0, metres); }       // as obf2SunMapSimpler

static float3 obf2LampNormal = float3(0, 0, 0);    // the normal of the surface in the world, and along the axes of the side: right, up, ahead
static float3 obf2LampPlane = float3(0, 0, 0);
static float obf2LampDepth = 0.0;                  // normal . way from the lamp, below 0. 0 = no surface: then the two above do not count

// How far the light has to get in these four texels (each one inside the side) to reach the surface. The surface is a plane, so each texel has its own way to it: walls get no stripes, and a wall right before
// a floor still counts. All the maths of a texel stands here once, for four texels at a time: written per texel, the compiler took seconds longer for each shader.
float4 obf2LampLimit(float4 x, float4 y, float reach, float3 plane)
{
	float size = OBF2LampShadowParams.z;
	float4 right = (x - 0.5 * size + 0.5) / (0.5 * (size - 4.0)), up = (0.5 * size - 0.5 - y) / (0.5 * (size - 4.0));
	float4 down = plane.x * right + plane.y * up + plane.z;
	float4 limit = obf2LampDepth < 0.0 && down < -1e-4 ? clamp(obf2LampDepth * sqrt(1.0 + right * right + up * up) / min(down, -1e-4), 0.5 * reach, 1.5 * reach) : reach;
	return limit - (0.03 + reach * 0.001 + obf2LampLift);                                      // 0.001: the picture has 11 bits
}

// Metres to the first thing in this texel
float obf2LampAt(float2 texel, float2 sideCorner) { return tex2Dlod(OBF2LampShadowSampler, float4((sideCorner + texel + 0.5) * OBF2LampShadowParams.xy, 0, 0)).r * 256.0; }

static float obf2LampBlock = 0.0;                  // the lamp of this pixel: its block of the still world, blocks side by side ...
static float obf2LampColumns = 1.0;
static float4 obf2LampLive = float4(0, 0, 0, 0);   // ... and the pictures of this frame, as OBF2_FetchLampShadow(light + 1024) gives them. x, y, z = 0: none
#if OBF2_TIER >= 2026
static bool obf2LampOnlyMoving = false;            // true = only things that move, and only where no wall stops the light already (lamps of night levels, whose light is in the light map)
#endif
#ifdef OBF2_LAMP_CLOTH
static bool obf2LampOnlyStill = false;             // true = things that move throw no shadow here: a flag. It is one of them itself, and when the wind turns it to the lamp all of it lies in its own shadow
#endif
static float obf2LampSide = 0.0;                   // the side that the pixel lies in, 0..5

// First texel of a side of this lamp in the picture of the still world.
float2 obf2LampStillCorner(float side)
{
	return (float2(fmod(obf2LampBlock, obf2LampColumns) * 3.0, floor(obf2LampBlock / obf2LampColumns + 0.001) * 2.0) + float2(fmod(side, 3.0), floor(side / 3.0))) * OBF2LampShadowParams.z;
}
// First texel of the side that counts. Things that move stand in a picture of their own.
float2 obf2LampCorner(float side)
{
	float number = obf2LampBlock, two = side < 1.5 ? obf2LampLive.x : side < 3.5 ? obf2LampLive.y : obf2LampLive.z;
	float live = fmod(side, 2.0) < 0.5 ? fmod(two, 4096.0) : floor(two / 4096.0);                  // two numbers of 12 bits
	if (live > 0.5) { live -= 1.0; number = obf2LampLive.w + floor(live / 6.0 + 0.01); side = floor(fmod(live + 0.01, 6.0)); }
	return (float2(fmod(number, obf2LampColumns) * 3.0, floor(number / obf2LampColumns + 0.001) * 2.0) + float2(fmod(side, 3.0), floor(side / 3.0))) * OBF2LampShadowParams.z;
}

// The axes of a side: right, up, ahead. As in drawSlice of EnhancedLampShadow.cpp
float3 obf2LampToSide(float3 v, float side) { float3 o = side < 1.5 ? v.zyx : side < 3.5 ? v.xzy : v.xyz; o.z *= fmod(side, 2.0) < 0.5 ? 1.0 : -1.0; return o; }
float3 obf2LampFromSide(float3 v, float side) { v.z *= fmod(side, 2.0) < 0.5 ? 1.0 : -1.0; return side < 1.5 ? v.zyx : side < 3.5 ? v.xzy : v.xyz; }
float obf2LampSideOf(float3 way)
{
	float3 a = abs(way);
	return a.x >= max(a.y, a.z) ? (way.x > 0.0 ? 0.0 : 1.0) : a.y >= a.z ? (way.y > 0.0 ? 2.0 : 3.0) : (way.z > 0.0 ? 4.0 : 5.0);
}

// `count` places on a disc round `at` (texels of a side). x = the part that the light reaches, y = the mean way in metres of what stands before the surface, 0 = nothing
// A place over the edge of the side is read in the side next to it. When it stayed in this one, a soft shadow ended in a hard line where two sides meet: a diagonal on a wall.
float2 obf2LampDisc(float2 at, float radius, float2 sideCorner, float reach, float turn, int count)
{
	float way = 0.0, hits = 0.0, size = OBF2LampShadowParams.z, halfSide = 0.5 * (size - 4.0), middle = 0.5 * size - 0.5;
	float2 dir = float2(cos(turn), sin(turn));
	[loop] for (int i = 0; i < count; ++i, dir = float2(dot(dir, float2(-0.7373667, -0.6754927)), dot(dir, float2(0.6754927, -0.7373667))))      // turned by 2.39996 each time: a spiral with even spaces
	{
		float2 place = at + (radius * sqrt((i + 0.5) / count)) * dir, corner = sideCorner;
		float side = obf2LampSide;
		float3 plane = obf2LampPlane;
		[branch] if (max(abs(place.x - middle), abs(place.y - middle)) > halfSide)
		{
			float3 to = obf2LampFromSide(float3((place.x - middle) / halfSide, (middle - place.y) / halfSide, 1.0), obf2LampSide);
			side = obf2LampSideOf(to);
			float3 there = obf2LampToSide(to, side);
			place = float2(there.x, -there.y) / there.z * halfSide + middle;
			corner = obf2LampCorner(side);
			plane = obf2LampToSide(obf2LampNormal, side);
		}
		float2 texel = clamp(floor(place + 0.5), 0.0, size - 1.0);
		float metres = obf2LampAt(texel, corner);
		float limit = obf2LampLimit(texel.x, texel.y, reach, plane).x;
#if OBF2_TIER >= 2026
		[branch] if (obf2LampOnlyMoving && metres < limit) metres = obf2LampAt(texel, obf2LampStillCorner(side)) < limit ? 256.0 : metres;
#endif
		if (metres < limit) { way += metres; hits += 1.0; }
	}
	return float2(1.0 - hits / count, hits > 0.0 ? way / hits : 0.0);
}

// Four texels from `corner` on (x and y, one step to the right, one step down, both): 1 = the light gets past
float4 obf2LampFour(float2 corner, float2 low, float reach)
{
	float size = OBF2LampShadowParams.z;
	float4 x = clamp(corner.x + float4(0, 1, 0, 1), 0.0, size - 1.0), y = clamp(corner.y + float4(0, 0, 1, 1), 0.0, size - 1.0);      // never into the next side
	float4 there = float4(obf2LampAt(float2(x.x, y.x), low), obf2LampAt(float2(x.y, y.y), low), obf2LampAt(float2(x.z, y.z), low), obf2LampAt(float2(x.w, y.w), low));
	float4 limit = obf2LampLimit(x, y, reach, obf2LampPlane), open = there < limit ? 0.0 : 1.0;
#if OBF2_TIER >= 2026
	[branch] if (obf2LampOnlyMoving)
	{
		low = obf2LampStillCorner(obf2LampSide);
		there = float4(obf2LampAt(float2(x.x, y.x), low), obf2LampAt(float2(x.y, y.y), low), obf2LampAt(float2(x.z, y.z), low), obf2LampAt(float2(x.w, y.w), low));
		open = there < limit ? 1.0 : open;
	}
#endif
	return open;
}

// 1 = the light reaches the pixel, 0 = something stands between, soft over one texel or more. light = its number in the list.
// List: xyz the place of the picture, w its number (-1 = the light has none, -1.25 = a short light that should have one and has none), + 0.5 when things that move stand in the light: then some sides have a picture of this frame.
// normal = away from the surface, zero for smoke and air.
float OBF2_LampShadow(float light, float3 worldPos, float3 normal)
{
	float4 lamp = OBF2_FetchLampShadow(light);
	float3 way = worldPos - lamp.xyz;
	if (lamp.w < -1.1) return saturate((10.0 - length(way)) / 6.0);        // an explosion or a shot without its picture: all within 4 metres, nothing from 10 on, or it would shine through the houses
	if (lamp.w < -0.5 || OBF2LampShadowParams.w < 0.5) return 1.0;
	float size = OBF2LampShadowParams.z;
	float reach = length(way);
	bool surface = dot(normal, normal) > 0.01 && obf2LampLift <= 0.0;
	float front = 1.0;
	if (surface)
	{
		// The back of a wall gets no light through the wall, also not the little that the soft shading of the lights gives there. A wide fire reaches a little round the edge.
		front = saturate((obf2LampSize - dot(normal, way)) / max(reach, 0.05) * 25.0);
		if (front <= 0.0) return 0.0;
		way += normal * (0.02 + reach * 1.5 / size + obf2LampSimpler);             // a texel is 2 / size of the way wide: a surface must not lie in its own shade
		reach = length(way);
	}
	if (reach < 0.12) return front;                               // the light itself
	obf2LampSide = obf2LampSideOf(way);
	float3 seen = obf2LampToSide(way, obf2LampSide);
	obf2LampNormal = normal;
	obf2LampPlane = obf2LampToSide(normal, obf2LampSide);
	obf2LampDepth = surface ? dot(normal, way) : 0.0;
	float2 at = float2(seen.x, -seen.y) / seen.z * (0.5 * (size - 4.0)) + 0.5 * size - 0.5;
	obf2LampColumns = floor(1.0 / (OBF2LampShadowParams.x * 3.0 * size) + 0.01);                 // columnsOf in EnhancedLampShadow.cpp
	obf2LampBlock = floor(lamp.w);
	obf2LampLive = float4(0, 0, 0, 0);
#ifdef OBF2_LAMP_CLOTH
	if (obf2LampOnlyStill) lamp.w = obf2LampBlock;
#endif
	[branch] if (lamp.w - obf2LampBlock > 0.25) obf2LampLive = OBF2_FetchLampShadow(light + 1024.0);      // w = the first block for things that move
	float2 low = obf2LampCorner(obf2LampSide);
	bool edge = false;                                             // the end of a shadow lies near, and it is sharp
	[branch] if (OBF2LampShadowParams.w > 1.5 && obf2LampSize > 0.0)
	{
		// The half shade is as wide as the light looks from the wall that stops it. texels = those for a slope of 1 in the picture
		float texels = 0.5 * (size - 4.0), widest = 0.10 * size;       // 0.10: up to 11 degrees to each side
		float search = min(obf2LampSize * texels * 3.0 / reach, widest);                       // finds a wall that stands a quarter of the way from the light, or farther
		if (search > 1.0)
		{
			float turn = 6.2832 * (obf2LampTurn >= 0.0 ? obf2LampTurn : frac(sin(dot(frac(worldPos * 7.31), float3(12.9898, 78.233, 37.719))) * 43758.5453));      // fixed to the place in the world: it does not swim
			float wide = search, soft = -1.0;
			[loop] for (int turnNo = 0; turnNo < 2; ++turnNo)                                        // first 12 places to find the wall, then 24 in the width of the half shade (lampShadowSoft 2: 6 and 12)
			{
				float2 found = obf2LampDisc(at, wide, low, reach, turn, (turnNo ? 24 : 12) / (OBF2_LAMPS_CHEAP ? 2 : 1));
				if (turnNo) { soft = found.x; break; }
				wide = found.y > 0.0 ? min(obf2LampSize * texels * (1.0 / max(found.y, 0.1) - 1.0 / reach), widest) : 0.0;
				if (wide <= 1.0) { edge = found.x > 0.0 && found.x < 1.0; break; }
				if (found.x <= 0.0 && wide <= search) { soft = 0.0; break; }                      // all are dark, and the next ones would lie between them: the middle of a shadow
			}
			if (soft >= 0.0) return front * soft;
		}
	}
	float2 corner = floor(at), part = at - corner;
	[branch] if (edge)
	{
		// A thing close before the surface: its shadow is too sharp for the disc above, and with four texels its slanting ends had teeth as large as a texel (a boat in a shed on Leviathan, 2026-12-29). The
		// mean over 3 x 3 texels has none. Four times four texels with these weights, only where the search has found an end.
		float sum = 0.0;
		const float2 one = 1.0 - part;
		[loop] for (int k = 0; k < 4; ++k)
		{
			const float2 quad = float2(k & 1, k >> 1);
			const float4 four = obf2LampFour(corner - 1.0 + 2.0 * quad, low, reach);
			const float2 first = lerp(one, 1.0, quad), second = lerp(1.0, part, quad);
			sum += dot(four, float4(first.x * first.y, second.x * first.y, first.x * second.y, second.x * second.y));
		}
		return front * sum / 9.0;
	}
	float4 open = obf2LampFour(corner, low, reach);
	open.xy = lerp(open.xz, open.yw, part.x);
	return front * lerp(open.x, open.y, part.y);
}
#endif
