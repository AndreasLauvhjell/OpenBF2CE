// OpenBF2: light of the sky and light that comes back from ground and walls, worked out beforehand for a level ("2026 realistic", switch openbf2.gfx.enhanced.realLight). Own code.
// Include after OpenBF2_RealLight.hlsli. The renderer reads the file of the level (enhancedBounceMap in Geom/EnhancedRealLight.cpp) and packs it into one picture, so a shader needs only one more sampler.
//
// Every 2 m, in 8 layers from 0.5 m to 30 m over the ground, the file knows how much sky is seen, how much light comes back, and from where. So a wall beside a sunny road is lit from below and from
// the side, a shed is dark at its back wall and lighter at the door, and a soldier inside has the light of the shed.
//
//   OBF2BounceAtlas    four rows of pictures, one picture for each layer: 0 sky (direction, amount), 1 light that comes back (amount, height of its direction), 2 (x and z of its direction, walls between
//                      the points), 3 height of the ground in 16 bits
//                      With a file of the ground (NAME.groundlight) the picture is twice as high. Below: the light on the ground itself, OBF2_GROUND_FINE points for each point above in x and z.
//                      r = sky that is seen, g = root of the brightness of the light that comes back, 1 = the largest one above
//   OBF2BouncePlace[4] 0: lowest x, lowest z, 1 / metres between two points, 1 = the level has a map, + 1 = switch bumpLight is on, + 2 = the level has a file of the ground     1: points in x, z and up, height of the first layer
//                      2: largest light that comes back (rgb), stretch of the layers                     3: lowest ground, range of the ground, growth of the layers, light that
//                      a full blue of a new light map stands for (OpenBF2_ObjectLight.hlsli), 0 = the light maps have none
//                      4: 1 / width and height of the picture, above 0.5 = the file has fine points too (switch bounceFine), then this and 5, 6 are read by OpenBF2_BounceFine.hlsli. What is above 1 = strength of bounceSky, 8 more = the file has more directions (bounceDirections)
#ifndef OBF2_BOUNCEMAP_HLSLI
#define OBF2_BOUNCEMAP_HLSLI

#include "shaders/OpenBF2_Night.hlsli"
texture OBF2BounceAtlas;
sampler OBF2BounceSampler = sampler_state { Texture = (OBF2BounceAtlas); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2BouncePlace[7];
static float3 obf2FineNormal = float3(0.0, 1.0, 0.0);      // normal with the bumps, in the world. Counts where obf2FineShare is above 0

// x, y = place between the points (whole number = a point), layer = whole number. Between points of one layer the graphics card mixes; a value never comes from the picture beside it, because
// x and y stay inside 0 .. size - 1.
#define OBF2_GROUND_FINE 4.0
float4 obf2BounceTexel(float row, float2 at, float layer)
{
	float3 size = OBF2BouncePlace[1].xyz;
	return tex2Dlod(OBF2BounceSampler, float4((float2(layer, row) * size.xy + at + 0.5) * OBF2BouncePlace[4].xy, 0, 0));
}
#include "shaders/OpenBF2_BounceFine.hlsli"
float4 obf2BounceAt(float row, float3 at)
{
	float3 size = obf2FineSize > 0.0 ? (float3)obf2FineSize : OBF2BouncePlace[1].xyz;                 // the fine points round this place, or those every 2 m
	float low = min(floor(at.z), size.z - 2.0);
	float2 there = obf2FineCorner + float2(low, row) * size.xy + at.xy + 0.5;
	return lerp(tex2Dlod(OBF2BounceSampler, float4(there * OBF2BouncePlace[4].xy, 0, 0)), tex2Dlod(OBF2BounceSampler, float4((there + float2(size.x, 0.0)) * OBF2BouncePlace[4].xy, 0, 0)), at.z - low);
}
// Switch bounceDirections: reads the five numbers more of this place for obf2BounceTo. Only blocks have them. Call after obf2BounceFind.
bool obf2BounceMore() { return OBF2BouncePlace[4].z > 6.0; }
void obf2BounceRest(float3 at)
{
	obf2RestSides = float3(0.0, 0.0, 0.0);                                                 // smoke asks for several places
	obf2RestAxes = float2(0.0, 0.0);
	[branch] if (obf2BounceMore() && obf2FineSize > 0.0)
	{
		const float most = OBF2_REST_MOST / 127.0;
		obf2RestSides = (obf2BounceAt(3.0, at).rgb * 255.0 - 128.0) * (1.7320508 * most);
		obf2RestAxes = (obf2BounceAt(4.0, at).rg * 255.0 - 128.0) * (float2(0.8660254, 1.5) * most);
	}
}
float obf2BounceGround(float2 at)
{
	float2 v = obf2BounceTexel(3.0, at, 0.0).xy;                                           // high and low byte: both can be mixed
	return OBF2BouncePlace[3].x + OBF2BouncePlace[3].y * (v.x * 65280.0 + v.y * 255.0) / 65535.0;
}

// Share of this light, less than 1 at the edge of the map
float obf2BounceShare(float3 place)
{
	float2 edge = (place.xz - OBF2BouncePlace[0].xy) * OBF2BouncePlace[0].z;
	edge = min(edge, OBF2BouncePlace[1].xy - 1.0 - edge);
	return saturate(min(edge.x, edge.y) / (10.0 * OBF2BouncePlace[0].z));                  // ends over 10 m
}

// The point space of a place: x, y = between the points, z = between the layers
float3 obf2BouncePoint(float3 p)
{
	float2 flat = clamp((p.xz - OBF2BouncePlace[0].xy) * OBF2BouncePlace[0].z, 0.0, OBF2BouncePlace[1].xy - 1.001);
	return float3(flat, min(log(max(p.y - obf2BounceGround(flat) - OBF2BouncePlace[1].w, 0.0) / OBF2BouncePlace[2].w + 1.0) / OBF2BouncePlace[3].z, OBF2BouncePlace[1].z - 1.001));
}

// Light on a side that looks to n
float3 obf2BounceLight(float3 at, float3 n)
{
	float4 sky = float4(0.0, 0.0, 0.0, 0.0), back = obf2BounceAt(1.0, at);
	float2 turn = float2(0.0, 0.0);
	[branch] if (abs(obf2SkyKnown) > 0.002) sky = obf2BounceAt(0.0, at);                         // a new light map knows how much sky is seen, but not where in the sky. 0 = no sky: nothing to read
	[branch] if (obf2BackKnown < 0.0 || obf2FineShare > 0.0)                            // a new light map has the brightness of the light that comes back: this would be thrown away below
	{
		turn = obf2BounceAt(2.0, at).xy;
		obf2BounceRest(at);
	}
	sky.rgb = sky.rgb * 2.0 - 1.0;
	obf2SkyWay = obf2SkyThere(sky.rgb, n);
	float face = dot(sky.rgb, n), narrow = dot(sky.rgb, sky.rgb);
	// Switch bounceSky: where houses and hills hide the low sky the light comes from a narrower part of it, and four numbers give a surface that faces up too little. The length of the direction tells how narrow: 0.5 =
	// the open sky, there and below nothing changes. Difference to a trace on five maps 10.1 to 8.0 % (light-simulation/v2/tools/sky-rule). Not for the light that comes back: that got worse.
	float seen = 0.5 * sky.a * sky.a * max(1.0 + 2.0 * face + max(OBF2BouncePlace[4].z - (obf2BounceMore() ? 9.0 : 1.0), 0.0) * max(sqrt(narrow) - 0.5, 0.0) * (face * face / max(narrow, 1e-4) - 1.0 / 3.0), 0.0);
	float3 light = back.rgb * back.rgb * OBF2BouncePlace[2].rgb;
	if (obf2BackKnown >= 0.0)                                                                    // a new light map has the brightness: only the colour is taken from here
	{
		light += 0.002 * OBF2BouncePlace[2].rgb;
		light *= obf2BackKnown / max(obf2Lum(light), 1e-6);
	}
	float3 from = float3(turn.x, back.a, turn.y) * 2.0 - 1.0;
	if (obf2BackKnown < 0.0) light *= max(obf2BounceTo(from, n), 0.0);
	if (obf2SkyKnown >= 0.0) seen = obf2SkyKnown;                                                // a new light map knows it better: no leaks through walls
	seen *= obf2SkyWay;
	float3 skyThere = lerp(OBF2RealLight[1].rgb, OBF2RealLight[3].rgb, (1.0 - saturate(n.y)) * OBF2RealLight[3].w);
	// Switch bumpLight: the upper side of a brick gets the blue light of the sky, the lower one the light of the sunny ground, the side towards a door the light of the door.
	[branch] if (obf2FineShare > 0.0)
	{
		float2 here = float2(1.0 + 2.0 * dot(sky.rgb, obf2FineNormal), obf2BounceTo(from, obf2FineNormal)), even = float2(1.0 + 2.0 * dot(sky.rgb, n), obf2BounceTo(from, n));
		here = clamp(here / max(even, 0.3), 0.2, 2.0);
		obf2Fine = lerp(float3(1.0, 1.0, 1.0), (skyThere * seen * here.x + light * here.y + 1e-4) / (skyThere * seen + light + 1e-4), obf2FineShare);
	}
	return max(skyThere * seen + light, OBF2RealLight[1].rgb * obf2Inside());
}

// Finds the points round a place and returns where it lies between them, for obf2BounceLight. Fine points where the file has them, else those every 2 m.
float3 obf2BounceFind(float3 place)
{
	float3 at = obf2BounceFine(place);
	[branch] if (obf2FineSize == 0.0) at = obf2BouncePoint(place);
	else at = obf2BounceBeside(at);
	return at;
}

// The same in the air (smoke): there is no surface that a point can lie behind. w = share.
float4 OBF2_BounceAir(float3 place, float3 n)
{
	float share = OBF2BouncePlace[0].w < 0.5 ? 0.0 : obf2BounceShare(place);
	if (share <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);
	return float4(obf2BounceLight(obf2BounceFind(place), n), share);
}

// The point space of a place in front of a surface, so that no light from behind a wall is mixed in
float3 obf2BounceNoLeak(float3 at, float3 place, float3 n)
{
	float3 size = OBF2BouncePlace[1].xyz;
	float first = OBF2BouncePlace[1].w, stretch = OBF2BouncePlace[2].w, growth = OBF2BouncePlace[3].z;
	float3 near = floor(at + 0.5);

	// The nearest point must lie in front of the surface.
	float3 across = n.xzy, big = abs(across);
	float3 axis = big.x >= max(big.y, big.z) ? float3(1, 0, 0) : big.y >= big.z ? float3(0, 1, 0) : float3(0, 0, 1);
	float3 there = float3(OBF2BouncePlace[0].x + near.x / OBF2BouncePlace[0].z, obf2BounceGround(near.xy) + first + stretch * (exp(growth * near.z) - 1.0), OBF2BouncePlace[0].y + near.y / OBF2BouncePlace[0].z);
	// Under a slope "in front" is 0.15 of the distance. Over a curved roof 4 cm thick a point outside lay just in front of the flat face below it, and the roof got the light of its sunny upper side
	// (hangar of Daqing). Against traced light: error there 0.125 before, 0.021 now. Walls and floors keep the old limit, they gain nothing from it.
	float3 way = there - place;
	bool slope = n.y < -0.1 && max(big.x, max(big.y, big.z)) < 0.98;
	bool behind = dot(way, n) < (slope ? max(0.05, 0.15 * length(way)) : 0.05);
	if (behind) near = clamp(near + axis * sign(across), 0.0, size - 1.0);

	// A point inside a wall is not a good start: take the next one.
	uint walls = uint(obf2BounceTexel(2.0, near.xy, near.z).b * 255.0 + 0.5);
	float3 off = at - near;
	if ((walls & 64u) != 0u)
	{
		float3 l = abs(off);
		float3 far = l.x >= max(l.y, l.z) ? float3(1, 0, 0) : l.y >= l.z ? float3(0, 1, 0) : float3(0, 0, 1);
		near = clamp(near + far * (dot(off, far) >= 0.0 ? 1.0 : -1.0), 0.0, size - 1.0);
		walls = uint(obf2BounceTexel(2.0, near.xy, near.z).b * 255.0 + 0.5);
		off = at - near;
	}
	off = clamp(off, -1.0, 1.0);
	if (behind) off *= 1.0 - axis;

	// Do not mix in points on the other side of a wall.
	if ((walls & (off.x < 0.0 ? 1u : 2u)) != 0u) off.x = 0.0;
	if ((walls & (off.y < 0.0 ? 4u : 8u)) != 0u) off.y = 0.0;
	if ((walls & (off.z < 0.0 ? 16u : 32u)) != 0u) off.z = 0.0;
	return clamp(near + off, 0.0, size - 1.001);
}

// Light without the direct sun at a place with this normal. w = share of this light, less than 1 at the edge of the map.
float4 OBF2_BounceMap(float3 place, float3 n)
{
	if (OBF2BouncePlace[0].w < 0.5) return float4(0.0, 0.0, 0.0, 0.0);
	float share = obf2BounceShare(place);
	if (share <= 0.0) return float4(0.0, 0.0, 0.0, 0.0);

	// The fine points know the walls of dark rooms (obf2BounceBeside). Everywhere else points inside things hold the light of the open points beside them, and that is enough.
	[branch] if (OBF2BouncePlace[4].z > 0.5) return float4(obf2BounceLight(obf2BounceFind(place + n * OBF2_FINE_FRONT), n), share);

	// Read a little in front of the surface. The way to the camera must not count here: which of the points is the nearest one then changed with the angle of view, and a wall with a window, where a point of the sunny
	// street can be the next one, got a sharp circle of light round the place straight before the eye (bunker on Mashtuur City, 2026-12-26). Against the fine points of that level this is as near as before.
	float3 at = obf2BouncePoint(place + n * 0.3);
	// Wall and ground with a new light map know how much light there is. Only its colour and the direction of the sky come from here, and nothing can leak through a wall. So all points round the place are mixed.
	// obf2BounceNoLeak stops halfway to a point behind a wall, and round a wreck or a crate that gave a box of 2 m with straight edges in the light on wall and ground (Sharqi Peninsula, 2026-12-25).
	[branch] if (obf2SkyKnown < 0.0 || obf2BackKnown < 0.0) at = obf2BounceNoLeak(at, place, n);
	return float4(obf2BounceLight(at, n), share);
}

// Side of the triangle that is seen, from the interpolated clip position. Pixel shader only.
float3 obf2SideOf(float4 clip)
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 n = cross(ddx(fromCam), ddy(fromCam));
	n *= rsqrt(max(dot(n, n), 1e-30));
	return dot(n, fromCam) > 0.0 ? -n : n;
}

#include "shaders/OpenBF2_ThingNormal.hlsli"
// Switch bumpLight: a normal of a normal map in the world.
float4 obf2ToWorld(float3 normal, float3 plain, float3 toSun, float3 toEye, float3 ray, float3 side) { return obf2CarryNormal(normal, plain, toSun, toEye, OBF2RealLight[6].xyz, ray, side); }
float3 obf2RayTo(float4 clip)
{
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	return fromCam * rsqrt(max(dot(fromCam, fromCam), 1e-6));
}
bool OBF2_BumpLightOn() { return (abs(OBF2BouncePlace[0].w - 3.0) == 1.0) && OBF2RealLight[0].w > 0.0; }        // 2 or 4

// The bumps on the flat wall in place of the round normal of the vertices. A new light map has the light of the flat surface, and the bumps only divide it. Some roofs have vertex normals that are bent by 45 degrees
// (hangars mi_hangar and us_hangar on Fushe Pass): compared with the flat roof that alone took four fifths of the light away from one half and doubled that of the other, up to the two limits in obf2BounceLight.
float3 obf2OnFlat(float3 fine, float3 toSun, float3 toEye, float3 ray, float3 side)
{
	float4 plain = obf2ToWorld(float3(0.0, 0.0, 1.0), float3(0.0, 0.0, 1.0), toSun, toEye, ray, side);
	return normalize(fine - plain.xyz + side * 1.001);
}

// Call before OBF2_UseBounceMap. normal, toSun, toEye = length 1, in the space of the texture. side = side of the triangle in the world. Returns the normal without the bumps for OBF2_UseBounceMap: the round
// one of the vertices when round = true (a wing had a step in its shade at each triangle), else side.
float3 OBF2_BumpLight(float4 clip, float3 normal, float3 toSun, float3 toEye, float3 side, bool round)
{
	[branch] if (OBF2_BumpLightOn())
	{
		float3 ray = obf2RayTo(clip);
		float4 fine = obf2ToWorld(normal, float3(0.0, 0.0, 1.0), toSun, toEye, ray, side);
		obf2FineNormal = fine.xyz;
		obf2FineShare = fine.w;
		if (round)
		{
			float4 plain = obf2ToWorld(float3(0.0, 0.0, 1.0), float3(0.0, 0.0, 1.0), toSun, toEye, ray, side);
			side = normalize(lerp(side, plain.xyz, plain.w));
		}
		else if (obf2SkyKnown >= 0.0 || obf2BackKnown >= 0.0) obf2FineNormal = obf2OnFlat(fine.xyz, toSun, toEye, ray, side);
	}
	return side;
}

// Call before OBF2_RealLight, OBF2_RealGround or OBF2_RealWall: they take this light in place of their own light of the sky. clip = the interpolated clip position.
void OBF2_UseBounceMap(float4 clip, float3 n)
{
	if (OBF2BouncePlace[0].w < 0.5 || OBF2RealLight[0].w <= 0.0) return;
	obf2AroundFine = OBF2BouncePlace[4].z;
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	obf2Around = OBF2_BounceMap(fromCam + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), n);
}

// The same for the ground, the roads and the grass on it. The points above are 2 m apart, so under a bridge or in a shed they mixed in light from outside: the floor of the hangars on Daqing Oilfields had
// 1.5 times its light, the ground under the bridge 1.9 times. The file of the ground was traced on the ground itself, every 0.5 m. It gives the amounts, the points above the colour and the direction.
void OBF2_UseGroundLight(float4 clip, float3 n)
{
	[branch] if (OBF2BouncePlace[0].w > 2.5 && OBF2RealLight[0].w > 0.0)
	{
		float3 place = float3(dot(OBF2ClipToWorld[0], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[1], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[2], float4(clip.xyw, 1.0)));
		float2 size = OBF2BouncePlace[1].xy, at = (place.xz - OBF2BouncePlace[0].xy) * OBF2BouncePlace[0].z;
		[branch] if (all(at > 0.0) && all(at < size - 1.0) && abs(place.y - obf2BounceGround(at)) < 1.5)          // a road on a bridge is not the ground
		{
			float2 there = (float2(0.0, 4.0 * size.y) + at * OBF2_GROUND_FINE + 0.5) * OBF2BouncePlace[4].xy;
			float2 known = tex2Dlod(OBF2BounceSampler, float4(there, 0, 0)).rg;
			obf2SkyKnown = known.x;
			obf2BackKnown = known.y * known.y * obf2Lum(OBF2BouncePlace[2].rgb);
		}
	}
	OBF2_UseBounceMap(clip, n);
}

// Night levels (OpenBF2_Night.hlsli, switch nightBounce): the light of the lamps that ground and walls throw back. The file has it on the scale of the walls of the original game: red 1 of a light map = 4 times
// SinglePointColor, before the paint. Lamps and sky stay as the light maps have them; only this comes on top. part = what this shader needs of that scale, have = the light that the place has already.
// The original game is nearly black in places where the calculated light is not, and players hide there. So it never adds more than OBF2Night[2].w times the light that is there: black stays black, and what the
// distance makes dark stays dark.
// Switch backgroundLight 0: a dark room has no other light then, so what lamps send back into it stays, dimmed by nightBounce. Far away it ends with the light of the sky, as everything else at night.
float3 obf2NightHeld(float3 light, float3 have, float w)
{
	float most = OBF2Night[2].w * max(obf2Lum(have), 0.0);
	float held = most / max(most + obf2Lum(light), 1e-6);
	return light * max(held, OBF2Night[5].x * min(OBF2Night[2].w, 1.0) * OBF2_NightAmbient(w));
}
// Switch backgroundLight: the light maps of the original game give rooms an even light of the sky, and things without a light map get all of it, also in a hall. Here it is what the calculated file says that the
// place sees of the sky, as light in the picture: 0 = none, 1 = open ground. up = part of the sky over a surface that looks up, side = the same for a wall there.
// [CHOSEN] The power is that of the screen, as by day (obf2Film). 0.006: what leaks through walls in closed rooms (traced: 0.004 on average, a tenth of the places 0.007).
// y = the same for a surface that looks up, from the points before this one. One search for both: every copy of it makes all shaders larger, by day too.
float2 obf2NightSeen(float3 place, float3 n)
{
	float share = obf2BounceShare(place);
	[branch] if (share <= 0.0) return float2(1.0, 1.0);
	float3 at;
	[branch] if (OBF2BouncePlace[4].z > 0.5) at = obf2BounceFind(place + n * OBF2_FINE_FRONT);
	else at = obf2BounceNoLeak(obf2BouncePoint(place + n * 0.3), place, n);
	float4 sky = obf2BounceAt(0.0, at);
	float2 seen = 0.5 * sky.a * sky.a * max(1.0 + 2.0 * float2(dot(sky.rgb * 2.0 - 1.0, n), sky.g * 2.0 - 1.0), 0.0);
	return lerp(float2(1.0, 1.0), saturate(seen), share);
}
// Water, day and night. x: 1 = open sky over it, 0 = a closed dock. y: light on it, 1 = open water in the shade; by day with what ground and walls send back. The points 1 m over the water, and no test for walls:
// that is enough for a wide, flat thing.
float2 OBF2_WaterRoof(float3 place)
{
	[branch] if (OBF2Night[5].x <= 0.0 || OBF2BouncePlace[0].w < 0.5) return float2(1.0, 1.0);
	float3 at = obf2BouncePoint(place + float3(0.0, 1.0, 0.0));
	float4 sky = obf2BounceAt(0.0, at), back = obf2BounceAt(1.0, at);
	float seen = saturate(0.5 * sky.a * sky.a * max(4.0 * sky.g - 1.0, 0.0)), lit = seen, open = obf2Lum(OBF2RealLight[1].rgb);
	if (!OBF2_IsNight() && open > 0.0) lit = saturate(seen + obf2Lum(back.rgb * back.rgb * OBF2BouncePlace[2].rgb) * max(1.0 + 2.0 * (2.0 * back.a - 1.0), 0.0) / open);
	return lerp(float2(1.0, 1.0), float2(seen, lit), obf2BounceShare(place) * OBF2Night[5].x);
}
float obf2NightShown(float seen) { return pow(max(seen - 0.006, 0.0) / 0.994, 1.0 / 2.2); }
float3 obf2NightPlace(float4 clip) { return float3(dot(OBF2ClipToWorld[0], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[1], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[2], float4(clip.xyw, 1.0))); }
bool obf2NightNoBackground() { return OBF2_NIGHT_ON > 0.5 && OBF2Night[5].x > 0.0 && OBF2BouncePlace[0].w > 0.5; }
// Walls: blue = that of the light map, n = the flat wall. A side that looks down gets a fifth of the light back from the ground. Never more than the light map has: it knows closed rooms without a leak.
static float obf2NightPage = -1.0;                           // a new light map of a night level (OBF2_ObjectLight): root of the lamp light that comes back there. Below 0 = the original light map
static float obf2NightMoonSeen = 1.0;                        // ... and the part of the moon that is seen
float OBF2_NightSkyWall(float4 clip, float3 n, float blue)
{
	const bool page = obf2NightPage >= 0.0;                      // blue = the sky that is seen, traced, with the angle
	const float down = 0.1 * (1.0 - n.y);
	float2 seen = float2(0.0, 0.0);
	[branch] if (OBF2_IsNight() && OBF2BouncePlace[0].w > 0.5 && (page ? down > 0.01 : OBF2Night[5].x > 0.0)) seen = obf2NightSeen(obf2NightPlace(clip), n);
	else if (!page) return blue;
	[flatten] if (page) return pow(saturate(blue + down * seen.y), 1.0 / 2.2);
	return lerp(blue, min(blue, obf2NightShown(saturate(seen.x + down * seen.y))), OBF2Night[5].x);
}
// Soldiers, vehicles: the part of their light from all sides that is left. Their shaders know already which side looks up.
float OBF2_NightSkyThing(float4 clip)
{
	[branch] if (!obf2NightNoBackground()) return 1.0;
	return lerp(1.0, obf2NightShown(obf2NightSeen(obf2NightPlace(clip), float3(0.0, 1.0, 0.0)).x), OBF2Night[5].x);
}
// Ground, roads and grass
float OBF2_NightSkyGround(float4 clip, float blue)
{
	[branch] if (!obf2NightNoBackground()) return blue;
	float3 place = obf2NightPlace(clip);
	float seen = -1.0;
	[branch] if (OBF2BouncePlace[0].w > 2.5)
	{
		float2 size = OBF2BouncePlace[1].xy, at = (place.xz - OBF2BouncePlace[0].xy) * OBF2BouncePlace[0].z;
		[branch] if (all(at > 0.0) && all(at < size - 1.0) && abs(place.y - obf2BounceGround(at)) < 1.5)
			seen = lerp(1.0, tex2Dlod(OBF2BounceSampler, float4((float2(0.0, 4.0 * size.y) + at * OBF2_GROUND_FINE + 0.5) * OBF2BouncePlace[4].xy, 0, 0)).r, obf2BounceShare(place));
	}
	[branch] if (seen < 0.0) seen = obf2NightSeen(place, float3(0.0, 1.0, 0.0)).x;
	return lerp(blue, min(blue, obf2NightShown(seen)), OBF2Night[5].x);
}
static float obf2NightRelief = 1.0;                          // light from ground and walls on the bumps, 1 = as on the flat wall
// Call before OBF2_ManyLights and OBF2_NightBounce, with what OBF2_BumpLight gets by day. sunWay = OBF2SunDirection: the sky light of the level, also at night, when it is black.
void OBF2_NightWallBumps(float4 clip, float3 normal, float3 toSun, float3 toEye, float3 sunWay, float3 side)
{
	[branch] if (OBF2_IsNight() && abs(OBF2BouncePlace[0].w - 3.0) == 1.0)
	{
		float3 up = float3(0.0, 0.0, 1.0), ray = obf2RayTo(clip);
		float4 fine = obf2CarryNormal(normal, up, toSun, toEye, -sunWay, ray, side), plain = obf2CarryNormal(up, up, toSun, toEye, -sunWay, ray, side);
		obf2NightBumpsAre(normalize(side + (fine.xyz - plain.xyz + side * 1e-3) * fine.w));      // as obf2OnFlat
	}
}
float3 obf2NightBack(float3 place, float3 n)
{
	float share = obf2BounceShare(place);
	[branch] if (share <= 0.0) return float3(0.0, 0.0, 0.0);
	float3 at;
	[branch] if (OBF2BouncePlace[4].z > 0.5) at = obf2BounceFind(place + n * OBF2_FINE_FRONT);
	else at = obf2BounceNoLeak(obf2BouncePoint(place + n * 0.3), place, n);
	float4 back = obf2BounceAt(1.0, at);
	float2 turn = obf2BounceAt(2.0, at).xy;
	obf2BounceRest(at);
	float3 from = float3(turn.x, back.a, turn.y) * 2.0 - 1.0;
	float plain = max(obf2BounceTo(from, n), 0.0);
	if (obf2NightBumps != 0u) obf2NightRelief = clamp(obf2BounceTo(from, obf2NightBump()) / max(plain, 0.3), 0.2, 2.0);
	return back.rgb * back.rgb * OBF2BouncePlace[2].rgb * (share * plain);
}
float3 OBF2_NightBounce(float4 clip, float3 n, float3 have, float part)
{
	[branch] if (OBF2_NIGHT_NUMBER(2).w <= 0.0 || OBF2BouncePlace[0].w < 0.5) return float3(0.0, 0.0, 0.0);
	float3 place = float3(dot(OBF2ClipToWorld[0], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[1], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[2], float4(clip.xyw, 1.0)));
	float3 light = obf2NightBack(place, n);
	[branch] if (obf2NightPage >= 0.0 && OBF2BouncePlace[3].w > 0.0)      // the page has the brightness, the points only the colour
	{
		light += 0.002 * OBF2BouncePlace[2].rgb;
		light *= obf2NightPage * obf2NightPage * OBF2BouncePlace[3].w / max(obf2Lum(light), 1e-6);
	}
	return obf2NightHeld(light * (part * obf2NightRelief), have, clip.w);
}
// Ground and roads: red 1 is only 2 times SinglePointColor there, so half of it. The file of the ground knows the brightness better than the points above (OBF2_UseGroundLight).
float3 OBF2_NightGroundBounce(float4 clip, float3 n, float3 have, float part)
{
	[branch] if (OBF2_NIGHT_NUMBER(2).w <= 0.0 || OBF2BouncePlace[0].w < 0.5) return float3(0.0, 0.0, 0.0);
	float3 place = float3(dot(OBF2ClipToWorld[0], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[1], float4(clip.xyw, 1.0)), dot(OBF2ClipToWorld[2], float4(clip.xyw, 1.0)));
	float3 light = obf2NightBack(place, n);
	[branch] if (OBF2BouncePlace[0].w > 2.5)
	{
		float2 size = OBF2BouncePlace[1].xy, at = (place.xz - OBF2BouncePlace[0].xy) * OBF2BouncePlace[0].z;
		[branch] if (all(at > 0.0) && all(at < size - 1.0) && abs(place.y - obf2BounceGround(at)) < 1.5)          // a road on a bridge is not the ground
		{
			float known = tex2Dlod(OBF2BounceSampler, float4((float2(0.0, 4.0 * size.y) + at * OBF2_GROUND_FINE + 0.5) * OBF2BouncePlace[4].xy, 0, 0)).g;
			known *= known * obf2Lum(OBF2BouncePlace[2].rgb) * obf2BounceShare(place);
			light += 0.002 * OBF2BouncePlace[2].rgb;
			light *= known / max(obf2Lum(light), 1e-6);
		}
	}
	return obf2NightHeld(light * (0.5 * part), have, clip.w);
}
#endif
