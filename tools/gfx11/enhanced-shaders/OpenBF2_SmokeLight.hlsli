// OpenBF2: smoke and dust in the light of the real sun and sky ("2026 realistic", switch openbf2.gfx.enhanced.realLight). Own code. Include after OpenBF2_Tier.fxh and FXCommon.fx, inside
// `#if OBF2_REALISM && OBF2_SM5`. The alpha is never touched, so smoke hides as much as in the stock game.
//
// The stock light of a particle (calcParticleLighting) goes from effectShadowColor to effectSunColor. Here the same lookup of the sun (hemi map and height) drives the real sun and sky of the map, with
// the same film curve as the ground (OpenBF2_RealLight.hlsli). In full sun, seen from the side, smoke keeps the brightness that effectSunColor gives it; in the shade of a house it gets as dark as the wall.
//
// Each picture is lit as a ball of smoke. Smoke throws most light forward: with the sun behind the camera it is flat and darker, against the sun its thin edges shine and its middle is grey. The numbers
// were fitted to a path traced ball (optical diameter 6, 97 % of the light kept, Henyey-Greenstein 0.6): rms error 0.09 of the picture brightness over all directions, note 22-realistic-2026.md.
//
// The sun in the smoke (switch sunMap): the original game asks once for each picture whether its middle has the sun. Here three places on the way through the ball ask the picture of the still
// world (OpenBF2_SunMap.hlsli), eight where sun and shade meet. So the shadow of a wall goes through a cloud of smoke, and a window throws a beam into it. The places move a little from pixel to
// pixel, or each picture would show hard lines. Compared with traced rays in two streets of Mashtuur City: rms error 0.018 and 0.031 of the picture, with the original question 0.062 and 0.069.
#ifndef OBF2_SMOKELIGHT_HLSLI
#define OBF2_SMOKELIGHT_HLSLI
#include "shaders/OpenBF2_SmokeSwitch.hlsli"
#include "shaders/OpenBF2_RealLight.hlsli"
#include "shaders/OpenBF2_BounceMap.hlsli"
#include "shaders/OpenBF2_SunMap.hlsli"

float4 OBF2AirPattern;                                       // x, y = where this frame reads (0.5 without temporalAA), z, w = size of the view in pixels (Geom/EnhancedTextures.cpp)

static float2 obf2SmokeLit  = float2(0.0, 1.0);              // light of the sun on this pixel, 1 = mean of a ball seen from the side: x = where the sun map gives the answer, y = where the lookup of
                                                             // the original game does (to be multiplied with its value)
static float2 obf2SmokeSeen = float2(0.0, 1.0);              // the same without the shape of the ball: how much of the way through it has the sun
static float2 obf2SmokeShare = float2(0.0, 1.0);             // the same, but smoke near the camera and near the sun counts more: what lies deep in the ball is hardly seen
static float  obf2SmokeHill = 1.0;                           // 0 = in the shade of a mountain (switch hillShade)
static float  obf2SmokeSky  = 0.5;                           // share of the sky that this pixel sees
static float  obf2SmokeOpen = 1.0;                           // light from everywhere that reaches this pixel: below 1 between the lumps (OpenBF2_SixWaySmoke.hlsli)
static float4 obf2SmokeAround = float4(0.0, 0.0, 0.0, 0.0);  // light without the direct sun from the file of the level, w = its share

// The line of sight through the smoke: light space of the sun map
static float  obf2AirKnown = 0.0;                            // how much the sun map counts here
static int    obf2AirPicture = 0;
static float3 obf2AirPlace = float3(0.0, 0.0, 0.0);          // where the line meets the picture of the smoke: texels, metres along the light
static float3 obf2AirStep  = float3(0.0, 0.0, 0.0);          // ... to the back of the ball
static float  obf2AirRoom  = 1.0e6;                          // ... where a solid thing ends the line, in the same steps
static float  obf2AirNoise = 0.5;

// ray = from the camera to the place, world = the place, radius = metres from the middle of the ball to its edge
void obf2SmokeWay(float3 ray, float3 world, float radius)
{
	float sharp = obf2SunMapKnown(world, 0);
	obf2AirPicture = sharp > 0.5 ? 0 : OBF2_SUNMAP_WIDE;
	obf2AirKnown = sharp > 0.5 ? 1.0 : obf2SunMapKnown(world, OBF2_SUNMAP_WIDE);
	int m = obf2AirPicture;
	float metres = max(length(ray), 1e-3);
	ray *= radius / metres;
	obf2AirPlace = obf2SunMapPlace(world, m);
	obf2AirStep = float3(float2(dot(OBF2SunMap[m].xyz, ray), dot(OBF2SunMap[m + 1].xyz, ray)) / OBF2SunMap[m + 3].x, dot(OBF2SunMap[m + 2].xyz, ray));
}
// clip = the interpolated clip position, phase = 0..1, another number for each picture. radius = metres from the middle of the ball to its edge, behind = metres of depth from the picture to the
// solid world behind it. Call it before OBF2_SmokeBall or OBF2_SmokePlace.
void OBF2_SmokeLine(float4 clip, float phase, float radius, float behind)
{
	float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 world = ray + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w);
	obf2SmokeHill = min(OBF2_HillSun(world), OBF2_FarSun(world, 0.0));      // far away the shade of houses and trees too (switch farShade)
	if (!OBF2_SunMapOn()) return;
	obf2SmokeWay(ray, world, radius);
	obf2AirRoom = behind * max(length(ray), 1e-3) / max(clip.w * radius, 1e-3);
	float2 pixel = floor(float2(clip.x / clip.w * 0.5 + 0.5, 0.5 - clip.y / clip.w * 0.5) * OBF2AirPattern.zw + 0.5);
	obf2AirNoise = frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715)) + phase) + OBF2AirPattern.x);
}

// deep = place on the line, -1 = front of the ball, 1 = its back. x = 1: the sun map sees the sun there. y = 1: the lookup of the original game must say it. Both 0 = shade.
float2 obf2SmokeSunAt(float deep, float2 off)
{
	float3 at = obf2AirPlace + obf2AirStep * min(deep, obf2AirRoom);
	at.xy += off * 2.0 - 1.0;                              // a texel to each side: no steps at the edge of a shadow
	float way = obf2SunMapWay(floor(at.xy), obf2AirPicture);
	float open = way > at.z - 0.1 ? obf2AirKnown : 0.0;     // dust on a floor is not in the shade of the floor
	// The light goes on to the ground: that can lie in the shade of a hill, which the sun map does not know.
	float ground = way > 0.998 * OBF2SunMap[obf2AirPicture + 3].z ? 1.0 : 0.0;
	return float2(open * (1.0 - ground), open * ground + 1.0 - obf2AirKnown);
}

// Flat dust and flying pieces: one place, on the picture itself.
void OBF2_SmokePlace()
{
	[branch] if (obf2AirKnown > 0.0) obf2SmokeSeen = obf2SmokeSunAt(0.0, frac(obf2AirNoise * float2(7.3, 13.7)));
	obf2SmokeLit = obf2SmokeSeen;
}

// The side of the ball of smoke that this pixel sees: length 1, in the world. Also the way from the middle of the ball to that side, so smoke beside a fire is bright on the side of the fire.
float3 OBF2_SmokeSide(float2 ball, float4 clip)
{
	float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 along = ray * rsqrt(max(dot(ray, ray), 1e-6));
	float3 right = float3(along.z, 0.0, -along.x) * rsqrt(max(along.x * along.x + along.z * along.z, 1e-6));
	ball *= min(1.0, 0.9 * rsqrt(max(dot(ball, ball), 1e-6)));
	return right * ball.x + cross(along, right) * ball.y - along * sqrt(1.0 - dot(ball, ball));
}

// Light of the sky and of the walls round this pixel, on maps that have a file for it: smoke in a shed is as dark as the shed.
void OBF2_SmokeRoom(float2 ball, float4 clip)
{
	[branch] if (OBF2BouncePlace[0].w > 0.5 && OBF2RealLight[0].w > 0.0)
	{
		float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
		float3 n = OBF2_SmokeSide(ball, clip);
		obf2SmokeAround = OBF2_BounceAir(ray + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), n);
	}
}

// Adds up the light at `count` places on the way through the ball: how much smoke lies before each, seen from the camera and from the sun. once = light that was scattered once or little, often = light that
// was scattered often, seen = without the shape of the ball; x and y as obf2SmokeSeen. whole = the first two without any shade. `count` must be a plain number: a loop that is written out costs less.
void obf2SmokePlaces(const int count, float2 ball, float3 toSun, float r2, float z, out float2 once, out float2 often, out float2 seen, out float2 whole)
{
	once = often = seen = whole = float2(0.0, 0.0);
	[unroll] for (int j = 0; j < count; ++j)
	{
		float t = 2.0 * z * (float(j) + 0.5) / float(count), deep = t - z;
		float b = dot(ball, toSun.xy) + deep * toSun.z;
		float way = t - b + sqrt(max(b * b + 1.0 - r2 - deep * deep, 0.0));
		float2 sun = float2(0.0, 1.0);
		[branch] if (obf2AirKnown > 0.0)
			sun = obf2SmokeSunAt(2.0 * z * (float(j) + frac(obf2AirNoise + 0.618 * float(j))) / float(count) - z, frac(obf2AirNoise * float2(7.3, 13.7) + float(j) * float2(0.31, 0.77)));
		float2 reach = float2(exp(-2.25 * way), exp(-0.25 * way));
		once += reach.x * sun;
		often += reach.y * sun;
		whole += reach;
		seen += sun;
	}
}

// ball = place on the picture (-1..1). toSun = direction to the sun: x and y as the picture, z = away from the camera along the line of sight. up = z of the direction upwards in the same axes.
void OBF2_SmokeBall(float2 ball, float3 toSun, float up)
{
	float r2 = dot(ball, ball);
	ball *= r2 > 0.81 ? 0.9 * rsqrt(r2) : 1.0;         // the corners of the picture lie outside the ball
	r2 = min(r2, 0.81);
	float z = sqrt(1.0 - r2);                          // half of the way through the ball
	float2 once, often, seen, whole;
	float places = 3.0;
	obf2SmokePlaces(3, ball, toSun, r2, z, once, often, seen, whole);
	// Sun and shade on the same way: three places are too few there, one would see grain.
	[branch] if (abs(seen.x + seen.y - 1.5) <= 1.49)
	{
		obf2SmokePlaces(8, ball, toSun, r2, z, once, often, seen, whole);
		places = 8.0;
	}
	float thick = 2.0 * z / places;
	once *= thick;
	often *= thick;
	obf2SmokeSeen = seen / places;
	float phase = 0.75 * pow(max(1.25 - toSun.z, 0.05), -1.5);
	obf2SmokeLit = lerp((0.68 + 0.36 * phase) * obf2SmokeSeen, 5.28 * phase * once + 0.633 * often, OBF2_SMOKE_BALL);      // many pictures lie over each other and even it out
	obf2SmokeShare = (5.28 * phase * once + 0.633 * often) / (dot(float2(5.28 * phase, 0.633), whole) * thick);
	float side = ball.y * sqrt(saturate(1.0 - up * up)) - z * up;                // height of the side of the ball that is seen, -1..1
	obf2SmokeSky = 0.5 + 0.5 * side;
}

// The same ball where the vertices know how much of the way has the sun (switch smokeLightFast 2). sun = that share, x and y as obf2SmokeSeen.
void OBF2_SmokeBallKnown(float2 ball, float3 toSun, float up, float2 sun)
{
	float r2 = dot(ball, ball);
	ball *= r2 > 0.81 ? 0.9 * rsqrt(r2) : 1.0;
	r2 = min(r2, 0.81);
	float z = sqrt(1.0 - r2);
	float2 whole = float2(0.0, 0.0);
	[unroll] for (int j = 0; j < 3; ++j)
	{
		float deep = z * (2.0 * float(j) - 2.0) / 3.0, b = dot(ball, toSun.xy) + deep * toSun.z;
		float way = deep + z - b + sqrt(max(b * b + 1.0 - r2 - deep * deep, 0.0));
		whole += float2(exp(-2.25 * way), exp(-0.25 * way));
	}
	float phase = 0.75 * pow(max(1.25 - toSun.z, 0.05), -1.5);
	float shape = dot(float2(5.28 * phase, 0.633), whole) * (2.0 * z / 3.0);
	obf2SmokeSeen = obf2SmokeShare = sun;
	obf2SmokeLit = lerp(0.68 + 0.36 * phase, shape, OBF2_SMOKE_BALL) * sun;
	obf2SmokeSky = 0.5 + 0.5 * (ball.y * sqrt(saturate(1.0 - up * up)) - z * up);
}

// Vertex shader: the axes that OBF2_SmokeBall wants, for a picture whose middle lies at `centre` (view space). xyz = to the sun, w = up. The line of sight counts, not the middle of the screen.
float4 OBF2_SmokeAxes(float3 centre, float3 toSunView, float3 upView)
{
	float3 along = normalize(centre + float3(0.0, 0.0, 1e-3));
	float3 right = normalize(cross(float3(0.0, 1.0, 0.0), along));
	return float4(dot(toSunView, right), dot(toSunView, cross(along, right)), dot(toSunView, along), dot(upView, along));
}

// Fire (light factor 0) gives light of its own. The pictures of the game end at white, so with the switch glare nothing of a fire was bright enough to glow. Here its bright parts go up to
// OBF2_FIRE_TOP, darker ones and smoke stay. around = mean colour of the wide surroundings in the picture of the particle: a fire is orange there, also where its middle is white, and steam is not.
#ifndef OBF2_SWITCHSTATE
#define OBF2_SWITCHSTATE
float4 OBF2SwitchState;        // z = 1: glare with a float scene
#endif
float3 OBF2_FireLight(float3 colour, float3 around)
{
	float warm = saturate((around.r - around.b) / max(max(around.r, around.g), 0.02) * 3.0 - 0.9);
	float top = max(colour.r, max(colour.g, colour.b));
	colour *= lerp(1.0, max(OBF2_FIRE_TOP / max(top, 0.01), 1.0), warm * smoothstep(0.6, 1.0, top));
	// What is too bright for the eye turns from orange to yellow and then white, because red is full first. The bend at the end of the picture (openbf2_exposure.fx) keeps the hue, so the middle of a flame was
	// salmon pink (Strike at Karkand, 2026-12-24). Here green and blue follow red as if red had stopped at white.
	return lerp(colour, max(colour.r, 1.0) * min(colour, 1.0), 0.6 * warm);
}

// In place of calcParticleLighting. factor = light factor of the particle, 0 for fire and sparks: unchanged.
float3 OBF2_SmokeLight(float lm, float lmOffset, float factor)
{
	float lut = saturate(lm + lmOffset);
	lut = lerp(lut, obf2SunMapUnsmear(lut), obf2AirKnown);      // the lookup has 2 m and more for each texel: beside the shadow of a house it is half dark in the sun too
	float seen = min(obf2SmokeSeen.x + obf2SmokeSeen.y * lut, obf2SmokeHill);
	float lit = min(obf2SmokeLit.x + obf2SmokeLit.y * lut, OBF2_SMOKE_SUN_MOST) * obf2SmokeHill;
	float3 stock = lerp(effectShadowColor, effectSunColor, seen);
	float3 sun = OBF2RealLight[0].rgb, sky = OBF2RealLight[1].rgb;
	float height = OBF2RealLight[1].w;
	const float ground = 0.2;                          // of the light on the ground comes back up
	float3 around = lerp(ground * (sun * height * seen + sky), sky, obf2SmokeSky);
	around = lerp(around, obf2SmokeAround.rgb, obf2SmokeAround.w) * obf2SmokeOpen;
	float open = obf2Lum(sun + 0.5 * sky + 0.5 * ground * (sun * height + sky));
	float3 real = obf2Lum(effectSunColor) * obf2Film((sun * lit + around) / max(open, 0.01));
	return lerp(float3(1.0, 1.0, 1.0), lerp(stock, real, OBF2_SMOKELIGHT_ON ? OBF2RealLight[0].w : 0.0), factor);
}
#define calcParticleLighting(lm, lmOffset, lightFactor) OBF2_SmokeLight(lm, lmOffset, lightFactor)
#endif
