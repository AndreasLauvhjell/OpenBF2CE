// bf2ce-enhanced: volumetric fog (openbf2.gfx.enhanced.volumetricFog). The fog of the map gets light and shade of its own: it is brighter towards the sun, darker where trees and houses
// keep the sun away, and soft beams of light lie in it along the rays of the sun. Own code; marching along the view ray and summing the light per step is the common method.
//
// Four draws after the solid world, the sky, the contact shadow and the warm haze; before decals, smoke, water, glass, the first person weapon and the HUD:
//   1. OpenBF2FogDepth   half size: distance of every pixel, with small things (soldiers, poles, trunks) filled in with what stands behind them
//   2. OpenBF2FogLight   half size: walks along the view ray, asks at every step how much sun arrives there, and sums the difference to even light
//   3. OpenBF2FogSmooth  half size, A16B16G16R16F: draw 2 through a filter of 4 x 4 that keeps edges, and the distance of draw 1. At half size this costs a quarter of what it costs in the last draw
//   4. OpenBF2FogApply   full size: takes the 2 x 2 places next to the pixel, then the difference is added to the picture
//
// The AMOUNT of fog is not touched. A pixel of the scene is   colour * f + FogColor * (1 - f)   with f = calcFog(view z). The light of the fog between two distances is
// FogColor * (f(near) - f(far)), so this pass adds   FogColor * sum over the steps of (light - 1) * (f(step start) - f(step end)).   Where the fog hides everything (f = 0) in the stock
// game it hides everything here too: behind that distance nothing is added any more, whatever stands there.
// No visibility advantage: a soldier whom the fog nearly hides gets exactly the same light added as the background right beside him (draw 1), so the step in brightness between them, which makes him visible, stays
// the same number as in the stock game. Small things also throw no shade into the fog, so no dark beam points at a soldier. See our offline test fogsim.
// The average stays: beams are 0 on average, the light towards the sun is 0 on average round the horizon, and shade is counted against the usual share of shade (OBF2_FOG_SHADE_USUAL).
//
// All that is the version for "2026 faithful" and for tier 2020. "2026 realistic" (OBF2_REALISM 1) has light like real fog, see the part `realistic` below:
//   * droplets throw most light forward: a wide bright glow towards the sun, grey and darker fog with the sun in the back
//   * shade from everything that throws a shadow on the ground, also outside the picture: each step goes along the ray of the sun down to the ground and reads the baked shadow map there
//   * with the switch sunMap: close to the camera the shade of houses is that of the real walls, so beams come in through windows and doors (OpenBF2_SunMap.hlsli)
//   * thin dust close to the camera that shows the rays of the sun between houses and trees, also where the fog of the map begins far away. It adds light and never hides anything more
//   * lamps, flashes and explosions light the air round them (switch lampFog, OpenBF2_LampAir.hlsli)
//   * thin mist on low ground. The fog of the map is never thinner than in the stock game, so nobody sees farther
//   Where the fog of the map hides a soldier by three quarters or more, the step in brightness to the background stays as in the stock game. Nearer than that the soldier is in plain sight anyway.
//
// Inputs by SEMANTIC (RendDX9/EnhancedDepthEffects.cpp):
//   TEXLAYER0 scene depth (INTZ, not linear)   TEXLAYER1 scene copy   TEXLAYER2 target of draw 1   TEXLAYER3 target of draw 2, for the last draw that of draw 3
//   HAZERIGHT, HAZEUP, HAZEFORWARD, HAZESUN, HAZEFOG, HAZEFOGCOLOR as in openbf2_sunhaze.fx
//   TEXLAYER4 ground of the level: x = 1 in the sun and 0 in shade, y = height in metres (Geom/EnhancedRealLight.cpp), only for "2026 realistic"
//   TEXLAYER6 numbers for clouds and mist, see fogNoise
//   TEXLAYER5, SUNSHADEPLACE, SUNSHADESIZE  ray traced sun shadow map of the level, see OpenBF2_SunShade.hlsli
//   FOGVSUN, FOGVREST0, FOGVREST5, FOGVREST20  light of the fog and amount of dust, see OpenBF2_FogLight.hlsli      FOGVGROUND  x = metres to a part of TEXLAYER4, y = 1 when it is there,
//              w = 1 or 3: temporal anti-aliasing puts several frames together, so half the steps are enough, and z (0..1) moves them in each frame. w = 2 or 3: switch godRays
//   SMOKEBALLS, SMOKETHICK, SMOKECOUNT  smoke that throws dark rays (switch smokeAir), see OpenBF2_SmokeShade.hlsli
//   FOGVDETAIL x = steps along the ray, as a share of the usual ones (switch fogDetail)
//   FOGVSIZE   1/width, 1/height of the scene, 1/width, 1/height of the half-size targets      FOGVCAMERA  world position of the camera, w = seconds
#include "shaders/RaDefines.fx"   // virtual file: defines OBF2_SM5 on the DX11/DX12 layer (the tier header needs it)
#include "shaders/OpenBF2_Tier.fxh"
#if OBF2_TIER >= 2026
	#define OBF2_FOGV_STEPS 12       // along the view ray
	#define OBF2_FOGV_SUNSTEPS 5     // from each of them towards the sun
#else
	#define OBF2_FOGV_STEPS 8
	#define OBF2_FOGV_SUNSTEPS 4
#endif
#define OBF2_FOGV_RANGE 1024.0       // metres in the 16 bit distance of the targets
#define OBF2_FOGV_SUNREACH 40.0      // metres towards the sun that are searched for trees and houses
#define OBF2_FOGV_THICK 9.0          // metres: how thick a thing in the picture is taken to be. Behind that the sun may come in from the side

float4 HazeRight    : HAZERIGHT;     // right axis * tan(half field of view), w = projection m22
float4 HazeUp       : HAZEUP;        // up axis * tan(half field of view), w = projection m32
float4 HazeForward  : HAZEFORWARD;
float4 HazeSun      : HAZESUN;       // towards the sun
float4 HazeFog      : HAZEFOG;
float4 HazeFogColor : HAZEFOGCOLOR;
float4 FogvSize     : FOGVSIZE;
float4 FogvCamera   : FOGVCAMERA;
float4 FogvSun      : FOGVSUN;
float4 FogvRest0    : FOGVREST0;
float4 FogvRest5    : FOGVREST5;
float4 FogvRest20   : FOGVREST20;
float4 FogvGround   : FOGVGROUND;
float4 FogvDetail   : FOGVDETAIL = { 1.0, 0.0, 0.0, 0.0 };
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture FarTex   : TEXLAYER2;
texture LightTex : TEXLAYER3;
texture GroundTex : TEXLAYER4;
texture NoiseTex  : TEXLAYER6;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler FarSampler   = sampler_state { Texture = (FarTex);   MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GroundSampler = sampler_state { Texture = (GroundTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler LightSampler = sampler_state { Texture = (LightTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler NoiseSampler = sampler_state { Texture = (NoiseTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Wrap; AddressV = Wrap; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT fogVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float2 pack16(float v) { v = saturate(v) * 255.0; return float2(floor(v) / 255.0, frac(v)); }
float unpack16(float2 v) { return v.x + v.y / 255.0; }

float viewZ(float2 uv) { return HazeUp.w / (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - HazeRight.w); }
static float obf2FogWay = 1.0;      // metres to the camera for one metre straight ahead at this pixel, with the switch radialFog. Each pixel shader sets it first
void fogWayAt(float2 uv) { obf2FogWay = HazeForward.w > 0.5 ? length((uv.x * 2.0 - 1.0) * HazeRight.xyz + (1.0 - uv.y * 2.0) * HazeUp.xyz + HazeForward.xyz) : 1.0; }
float clearAt(float z)      // calcFog: 1 = no fog
{
	float2 v = OBF2_RADIAL_WAY(z, z * obf2FogWay, HazeFog, HazeForward.w) * HazeFog.xy + HazeFog.zw;
	return saturate(max(v.y, HazeFogColor.w) - v.x * v.x * v.x);
}
float3 viewRay(float2 uv)   // world direction with a length of 1 along the view, so ray * z is the place at view depth z
{
	return (uv.x * 2.0 - 1.0) * HazeRight.xyz + (1.0 - uv.y * 2.0) * HazeUp.xyz + HazeForward.xyz;
}

// How far a small thing takes the light of the air behind it, see the head of this file: 0 = plain to see, 1 = the fog of the map hides it.
float hiddenAt(float z) { return smoothstep(12.0, 25.0, z) * smoothstep(0.35, 0.75, 1.0 - clearAt(z)); }

// Distance of the pixel, or of the background when the pixel lies on something narrower than 2.4 m (a soldier, a pole) that has free space on BOTH sides: then the nearer one of the two sides counts. On a
// wall or at the edge of a house one side is the house itself, so nothing changes there. It was 5 m before: the middle of a round tank of 4 m got the air of the open ground behind it, a dark strip with
// sharp edges in the shape of what stood beside it (Mashtuur City). At the left and right edge of the picture only one side can be seen, and that is not enough: a wall there got the air of an opening
// beside it, a bright strip with a hard edge along the picture. So the answer fades away where a side leaves the picture.
float backgroundZ(float2 uv)
{
	float z = viewZ(uv), hidden = hiddenAt(z);
	float back = z;
	[branch] if (hidden > 0.0)                                                             // in plain sight a thing has only the air before it: no need to look at its sides
	{
		float metre = 0.5 / (z * sqrt(dot(HazeRight.xyz, HazeRight.xyz)));                 // one metre at this distance, as a part of the picture width
		for (int i = 0; i < 2; ++i)
		{
			float2 side = float2(min(metre * (0.6 * exp2(float(i))), 0.25), 0.0);          // 0.6 and 1.2 metres
			float both = min(viewZ(uv - side), viewZ(uv + side));
			back = max(back, lerp(z, both, saturate((min(uv.x, 1.0 - uv.x) - side.x) * 40.0)));      // 40: the fade is a fortieth of the picture wide
		}
	}
	return lerp(z, back, hidden);
}

float4 depthPS(VS_OUT i) : COLOR
{
	float2 uv = (floor(i.Tex / FogvSize.zw) * 2.0 + 0.5) * FogvSize.xy;                   // the full-size pixel that belongs to this one (lightPS and applyPS count in the same way)
	fogWayAt(uv);
	return float4(pack16(backgroundZ(uv) / OBF2_FOGV_RANGE), 0.0, 1.0);
}

// How much a place with the background distance `far` belongs to one with the distance `back`.
float sameAir(float far, float back) { return saturate(1.0 - abs(far - back) / (0.5 + 0.08 * back)); }

// The 2 x 2 places of the target of draw 3 next to a pixel, put together (rgb). Each of them holds the window from two places to the left to one to the right, so the mean of two neighbours is a
// window with its middle on an even pixel, and the next place alone is one with its middle on an odd pixel. The other one counts a little, for pixels where the next one lies behind an edge.
float4 smoothAt(float2 pixel, float back)      // w = distance to which these values were summed: another one than `back` at leaves and wires that the half-size targets miss
{
	float2 centre = floor(pixel * 0.5), between = pixel - centre * 2.0;
	float4 sum = float4(0.0, 0.0, 0.0, 0.0), loose = float4(0.0, 0.0, 0.0, 0.0);
	float far = 0.0, farLoose = 0.0;
	for (int y = 0; y <= 1; ++y)
	{
		for (int x = 0; x <= 1; ++x)
		{
			float2 low = float2(x, y);
			float2 share = lerp(float2(0.5, 0.5), 0.06 + 0.88 * low, between);
			float4 o = tex2Dlod(LightSampler, float4((centre + low + 0.5) * FogvSize.zw, 0, 0));
			float4 v = float4(o.rgb, 1.0) * (share.x * share.y);
			float same = sameAir(o.a, back);
			sum += v * same;
			far += o.a * v.w * same;
			loose += v;
			farLoose += o.a * v.w;
		}
	}
	return sum.w > 0.002 ? float4(sum.rgb, far) / sum.w : float4(loose.rgb, farLoose) / loose.w;
}

// Value noise, -1..1, average 0: the same numbers as in OpenBF2_CloudShade.hlsli, but read from a picture of 64 x 64 (TEXLAYER6, made by RendDX9/EnhancedDepthEffects.cpp). A pixel asks up to
// 80 times, and working the numbers out each time was more than half of the work of draw 2. Without the picture the answer is 0: even mist, no clouds.
float fogNoise(float2 p)
{
	float2 base = floor(p), f = p - base;
	f = f * f * (3.0 - 2.0 * f);
	float2 read = tex2Dlod(NoiseSampler, float4((base + f + 0.5) / 64.0, 0, 0)).xy;       // y = 1 when the picture is there
	return (read.x * 2.0 - 1.0) * read.y;
}
#define OBF2_CLOUD_NOISE(p) fogNoise(p)

#if !OBF2_REALISM
// 1 = the sun reaches this place, 0 = a tree or a house in the picture stands in the way. `q` = place relative to the camera. Things outside the picture cannot be known: they count as open.
float sunReaches(float3 q, float jitter)
{
	float2 tan2 = float2(dot(HazeRight.xyz, HazeRight.xyz), dot(HazeUp.xyz, HazeUp.xyz));
	float open = 1.0;
	for (int k = 0; k < OBF2_FOGV_SUNSTEPS; ++k)
	{
		float t = (float(k) + jitter) / OBF2_FOGV_SUNSTEPS;
		float3 s = q + HazeSun.xyz * (1.0 + OBF2_FOGV_SUNREACH * t * t);
		float z = dot(s, HazeForward.xyz);
		if (z < 0.5) break;
		float2 ndc = float2(dot(s, HazeRight.xyz), dot(s, HazeUp.xyz)) / (tan2 * z);
		float2 uv = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
		float inside = saturate((1.0 - max(abs(ndc.x), abs(ndc.y))) * 8.0);                // soft at the border of the picture
		if (inside <= 0.0) break;
		float solid = unpack16(tex2Dlod(FarSampler, float4(uv, 0, 0)).rg) * OBF2_FOGV_RANGE;
		float behind = z - solid;                                                          // metres that the place lies behind what is seen there
		float hit = saturate((behind - 0.5) * 2.0) * saturate((OBF2_FOGV_THICK - behind) * 0.5);
		open = min(open, 1.0 - hit * inside);
	}
	return open;
}

float4 lightPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float2 uv = (own * 2.0 + 0.5) * FogvSize.xy;
	fogWayAt(uv);
	float4 stored = tex2Dlod(FarSampler, float4((own + 0.5) * FogvSize.zw, 0, 0));
	float z = unpack16(stored.rg) * OBF2_FOGV_RANGE;
	float3 ray = viewRay(uv);
	float3 direction = normalize(ray);
	// pattern of 4 x 4 pixels: 16 offsets, each used once in the filter of the last draw
	float2 cell = fmod(own, 4.0);
	float jitter = (fmod(cell.x + cell.y, 4.0) * 4.0 + cell.x + 0.5) / 16.0;
	float jitter2 = frac(jitter * 4.0 + 0.37);
	float end = min(z, (1.0 - HazeFog.z) / max(HazeFog.x, 1e-6));                          // where the fog is complete nothing more can be added
	float3 sun = HazeSun.xyz;
	// Towards the sun the fog is brighter: a third power on the compass, average 5/16 round the horizon taken off (as in openbf2_sunhaze.fx).
	float2 flat = direction.xz * rsqrt(max(dot(direction.xz, direction.xz), 1e-6));
	float sunFlat = length(sun.xz);
	float side = 0.5 + 0.5 * dot(flat, sun.xz / max(sunFlat, 1e-3));
	float towards = OBF2_FOG_TOWARDS * (side * side * side - 0.3125) * saturate(sunFlat * 1.5);
	float2 slope = sun.xz / max(sun.y, 0.25);                                              // metres that a ray of the sun moves per metre of height
	float2 wind = FogvCamera.w * float2(0.055, 0.027);                                     // the beams wander slowly
	float sum = 0.0;
	float before = clearAt(0.0);
	for (int k = 0; k < OBF2_FOGV_STEPS; ++k)
	{
		float a = float(k) / OBF2_FOGV_STEPS, b = float(k + 1) / OBF2_FOGV_STEPS;
		float zb = end * b * sqrt(b), za = end * a * sqrt(a);                             // short steps close to the camera
		float after = clearAt(zb);
		float amount = before - after;                                                     // the share of the picture that the fog between the two places takes
		before = after;
		if (amount <= 0.0005) continue;
		float3 q = ray * lerp(za, zb, jitter);
		float3 place = q + FogvCamera.xyz;
		float2 p = (place.xz - slope * place.y) / OBF2_FOG_BEAM_SIZE + wind;              // the same number along a ray of the sun: a beam
		float beams = 0.0;
		if (OBF2_FOG_BEAMS > 0.0) beams = 0.6 * fogNoise(p) + 0.4 * fogNoise(float2(p.x + p.y, p.y - p.x) * 1.5 + 7.3);
		float light = towards + OBF2_FOG_BEAMS * beams + OBF2_FOG_SHADE * (sunReaches(q, jitter2) - 1.0 + OBF2_FOG_SHADE_USUAL);
		sum += light * amount;
	}
	sum *= 1.0 - smoothstep(0.05, OBF2_HAZE_HEIGHT + 0.15, direction.y);                  // the fog of the map lies low: high up the sky picture stays as it is
	return float4(pack16(sum * 0.5 / OBF2_FOG_MOST + 0.5), stored.rg);
}

// Each of the 16 offsets of the pattern counts once.
float4 smoothPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float back = unpack16(tex2Dlod(LightSampler, float4((own + 0.5) * FogvSize.zw, 0, 0)).ba) * OBF2_FOGV_RANGE;
	float2 sum = float2(0.0, 0.0);
	for (int y = -2; y <= 1; ++y)
	{
		for (int x = -2; x <= 1; ++x)
		{
			float4 o = tex2Dlod(LightSampler, float4((own + float2(x, y) + 0.5) * FogvSize.zw, 0, 0));
			sum += float2(unpack16(o.rg), 1.0) * sameAir(unpack16(o.ba) * OBF2_FOGV_RANGE, back);
		}
	}
	float value = (sum.x / sum.y * 2.0 - 1.0) * OBF2_FOG_MOST;                             // -1 = the whole fog light away. The sum has this place itself, so it is never 0
	return float4(value, value, value, back);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / FogvSize.xy);
	float2 uv = (pixel + 0.5) * FogvSize.xy;
	fogWayAt(uv);
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float z = viewZ(uv), back = min(backgroundZ(uv), OBF2_FOGV_RANGE);
	float value = smoothAt(pixel, back).r;
	// Leaves and wires that the fog hardly touches get only the light of the fog in front of them, not that of the sky behind them (they got white against the sun).
	value *= lerp((1.0 - clearAt(z)) / max(1.0 - clearAt(back), 0.004), 1.0, smoothstep(0.35, 0.75, 1.0 - clearAt(z)));
	const float3 weight = float3(0.299, 0.587, 0.114);
	// More light has the colour of the sun, less light is without colour. The sun colour has the brightness 1, so the brightness is the same either way.
	const float3 warm = float3(1.16, 0.98, 0.70) / dot(float3(1.16, 0.98, 0.70), weight);
	float3 change = HazeFogColor.rgb * value;
	if (value > 0.0)
	{
		// White fog has little room above it, so the light bends softly towards white: room * (1 - exp(-x / room)). Small light passes unchanged. The result depends on `value` and the fog
		// colour only, so it is the same for a soldier and for what is behind him.
		float3 room = max(1.0 - HazeFogColor.rgb, 0.004);
		change = room * (1.0 - exp(-change * warm / room));
	}
	// Never take away more light than the fog in front of this pixel has given to it (only matters within a few metres of the camera).
	change = max(change, -HazeFogColor.rgb * (1.0 - clearAt(z)));
	return float4(saturate(scene.rgb + change), scene.a);
}

#else   // ---------------------------------------------------------------- realistic ----------------------------------------------------------------
#define OBF2_FOGR_FRAMES (fmod(FogvGround.w, 2.0) > 0.5)         // temporal anti-aliasing puts several frames together
#define OBF2_FOGR_RAYS (FogvGround.w > 1.5)                      // switch godRays
#define OBF2_FOGR_STEPS (OBF2_FOGR_FRAMES ? 8.0 : 16.0)          // along the view ray
#define OBF2_FOGR_SHAFTSTEPS (OBF2_FOGR_FRAMES ? 10.0 : 16.0)    // through the dust close to the camera
// Switch fogDetail. Each of the 16 pixels of the pattern begins at another place, so also with half the steps the filter sees many places of the ray. The amount of fog does not depend on the steps
int obf2FogSteps(float usual) { return int(max(usual * FogvDetail.x + 0.5, 3.0)); }
#include "shaders/OpenBF2_FogLight.hlsli"
#include "shaders/OpenBF2_CloudShade.hlsli"
#include "shaders/OpenBF2_SunShade.hlsli"
#include "shaders/OpenBF2_SunMap.hlsli"
#include "shaders/OpenBF2_LampAir.hlsli"
#include "shaders/OpenBF2_SmokeShade.hlsli"
#include "shaders/OpenBF2_SkyMirror.hlsli"
#define OBF2_FOGR_NOTHING 0.0004      // a step of the way with less fog or dust than this part of the picture asks for no sun
#define OBF2_FOGR_LIT_MOST 1.25       // largest part of the sun that the target holds: a light place between two clouds has more than 1

float2 groundAt(float2 place) { return tex2Dlod(GroundSampler, float4(place * FogvGround.x + 0.5, 0, 0)).xy; }      // x = sun, y = height
// 1 = the sun reaches this place. The ray of the sun goes on to the ground, and what stands in it throws its shadow there. High over the ground the thing can stand below the place, so there
// the answer counts less and less, down to nothing at 16 m. Fitted to path traced streets with houses of 3 to 12 m.
float sunAt(float3 place, float height)
{
	float2 slope = HazeSun.xz / max(HazeSun.y, 0.15);                                      // metres along the ground per metre of height
	float up = max(place.y - height, 0.0);
	float2 foot = place.xz - slope * up;
	up = max(place.y - groundAt(foot).y, 0.0);
	foot = place.xz - slope * up;
	return lerp(groundAt(foot).x, 1.0, smoothstep(0.0, 16.0, up));
}

// Part of the sun that arrives at a place in the air. down = metres along the light to the terrain, height = of the terrain below. Each question is asked only where the answers before it leave it open:
// inside the picture of the walls the map of the level is not needed, and in the shade nobody asks for clouds, hills or vehicles.
float airSun(float3 place, float down, float height, bool things)
{
	float2 walls = OBF2_SunMapAir(place, down);
	float sun = walls.x;
	[branch] if (walls.y < 1.0)
	{
		float shaded = 1.0;                                                                // the ray traced map of the level where there is one, else sunAt
		if (SunShadeSize.w > 0.5) shaded = OBF2_SunShadeAt(place);
		else if (FogvGround.y > 0.5) shaded = sunAt(place, height);
		sun = lerp(shaded, walls.x, walls.y);
	}
	[branch] if (sun > 0.0) sun = min(sun, OBF2_HillSun(place));
	[branch] if (sun > 0.0)
	{
		sun *= OBF2_CloudShade(place);                                                     // the same clouds as on the ground below (openbf2.gfx.enhanced.cloudShade); 1 = off
		if (things) sun *= OBF2_ThingAir(place);
	}
	return sun;
}

// Sun shafts (switch godRays). The dust above lies along the whole way through the fog, with a first step of several metres: a beam through a window or between two leaves fell between the steps. Here the
// steps follow the dust itself, so most of them lie close to the camera, and each one counts the same. Returns the dust in the sun as a part of all the dust, for OBF2_DustOnScreen.
float shaftsAt(float3 ray, float metres, float z, float jitter)
{
	const int steps = obf2FogSteps(OBF2_FOGR_SHAFTSTEPS);
	float all = 1.0 - exp(-z * metres / OBF2_DUST_REACH);                                  // the dust before the thing that the pixel shows
	float open = 0.0, openNear = 0.0, thickness = 1e-4;
	[loop] for (int k = 0; k < steps; ++k)
	{
		float way = -OBF2_DUST_REACH * log(1.0 - all * (float(k) + jitter) / float(steps));  // metres
		float3 place = ray * (way / metres) + FogvCamera.xyz;
		float thick = clearAt(way / metres), height = 0.0, down = 1000.0;                       // behind fog no dust is seen
		if (FogvGround.y > 0.5)
		{
			height = groundAt(place.xz).y;
			float up = max(place.y - height, 0.0);
			down = up / max(HazeSun.y, 0.15);
			float2 p = place.xz / OBF2_FOGR_MIST_SIZE + FogvCamera.w * float2(0.02, 0.01);
			thick *= (1.0 + 0.35 * fogNoise(p) + 0.25 * fogNoise(p * 2.7 + 3.1)) * exp(-up / OBF2_DUST_HEIGHT);
		}
		float sun = 0.0;
		[branch] if (thick > 0.001) sun = airSun(place, down, height, true);
		thickness += thick;
		open += thick * sun;
		openNear += thick * sun * (1.0 - smoothstep(40.0, 110.0, way));
	}
	float part = open / thickness;                                                         // 0 = all in the shade, 1 = all in the sun
	float dark = saturate(1.0 - part);
	// [CHOSEN] A few metres of sun in a dark room or a wood light real, swirling dust more than this even dust. So a small part in the sun counts up to twice, and in short dark places up to
	// OBF2_RAYS_INSIDE times more. In the open sun nothing changes. Only sun within a street's length counts up: the sunny air high over a shaded valley, behind the trees, made a flat grey
	// haze before the mountain (Fushe Pass, 2026-12-24).
	float shown = part + openNear / thickness * 0.5 * (dark + dark * dark);
	shown *= 1.0 + (OBF2_RAYS_INSIDE - 1.0) * dark * exp(-z * metres / 30.0);
	// Switch clearAir: in the open the air is only as thick as the light of the sun on this level says. A dark place of a few metres keeps its dust, and with it the beams through doors and windows.
	shown *= lerp(obf2OpenAir(FogvRest5.w), 1.0, smoothstep(0.35, 0.85, dark) * exp(-z * metres / 30.0));
	return shown * thickness / float(steps) * all;
}

// Switch smokeAir: dark rays in the air behind smoke. The part of the lit fog (x) and of the lit dust (y) on this way that lies outside the shadow of all smoke. A cloud throws a shaft of shade away from
// the sun, and a view ray crosses it on one piece of its way. How long that piece is follows from the shape of the cloud, so each cloud costs one answer for the whole way and not one for each step.
float2 airPastSmoke(float3 ray, float metres, float z, float end)
{
	float3 direction = ray / metres;
	float facing = dot(direction, HazeSun.xyz), reach = z * metres;
	float3 across = direction - HazeSun.xyz * facing;
	float slant = max(dot(across, across), 0.002);
	float fogAll = clearAt(0.0) - clearAt(end), dustAll = 1.0 - exp(-reach / OBF2_DUST_REACH);
	float2 open = float2(1.0, 1.0);
	const int count = min(int(SmokeCount.x + 0.5), 64);
	[loop] for (int k = 0; k < count; ++k)
	{
		float4 ball = SmokeBalls[k];
		float along = dot(ball.xyz, HazeSun.xyz);
		float3 middle = ball.xyz - HazeSun.xyz * along;
		float nearest = dot(across, middle) / slant;                                       // metres to the place where the ray is closest to the middle of the shaft
		float3 at = across * nearest - middle;
		float power = dot(at, at) * ball.w;
		[branch] if (power > OBF2_SMOKE_REACH) continue;
		float thick = obf2SmokeCover(at * sqrt(ball.w), power) * SmokeThick[k >> 2][k & 3];
		float half_ = 1.5 * rsqrt(2.0 * ball.w * slant) * thick / (1.0 + 0.45 * thick);   // half of the dark metres: the integral of 1 - exp(-thickness) along the ray, near enough
		float from = nearest - half_, to = nearest + half_;
		float level = along / (abs(facing) < 0.001 ? 0.001 : facing);                      // here the ray passes the middle of the cloud: only the side away from the sun is dark
		if (facing < 0.0) from = max(from, level); else to = min(to, level);
		from = clamp(from, 0.0, reach);
		to = clamp(to, from, reach);
		float2 dark = float2((clearAt(from / metres) - clearAt(min(to / metres, end))) / max(fogAll, 1e-4), (exp(-from / OBF2_DUST_REACH) - exp(-to / OBF2_DUST_REACH)) / max(dustAll, 1e-4));
		open *= 1.0 - saturate(dark);
	}
	return lerp(float2(1.0, 1.0), open, OBF2_SMOKE_SHADE * SmokeCount.y);
}

float4 lightPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float2 uv = (own * 2.0 + 0.5) * FogvSize.xy;
	float z = unpack16(tex2Dlod(FarSampler, float4((own + 0.5) * FogvSize.zw, 0, 0)).rg) * OBF2_FOGV_RANGE;
	float3 ray = viewRay(uv);
	float metres = length(ray);
	float2 cell = fmod(own, 4.0);                                                          // 16 offsets, each used once in the filter of the last draw
	float jitter = (fmod(cell.x + cell.y, 4.0) * 4.0 + cell.x + 0.5) / 16.0;
	if (OBF2_FOGR_FRAMES) jitter = frac(jitter + FogvGround.z);
	const int steps = obf2FogSteps(OBF2_FOGR_STEPS);
	float full = (1.0 - HazeFog.z) / max(HazeFog.x, 1e-6);                                 // distance where the fog of the map is complete
	fogWayAt(uv);
	float end = min(z, full);
	float mist = FogvGround.y > 0.5 ? OBF2_FOGR_MIST * saturate((600.0 - full) / 300.0) / full : 0.0;      // extra fog per metre
	float drift = FogvCamera.w * 0.02;
	float through = 1.0;                                                                   // light of the scene that gets through the extra fog
	float before = clearAt(0.0), weights = 1e-5, lit = 1e-5;                               // no fog on the way: nothing shades it
	float dust = 0.0, dustBefore = 1.0;                                                    // metres of dust in the sun on the way, counted less far away and high up
	const bool shafts = OBF2_FOGR_RAYS, lightKnown = FogvRest5.w > 0.5, dusty = FogvRest20.w > 0.0;      // at night the fog has the colour of the map, and without dust nobody asks for it
	[loop] for (int k = 0; k < steps; ++k)
	{
		float a = float(k) / float(steps), b = float(k + 1) / float(steps);
		float za = end * a * sqrt(a), zb = end * b * sqrt(b);                              // short steps close to the camera
		float along = lerp(za, zb, jitter);
		float3 place = ray * along + FogvCamera.xyz;
		float thick = 0.0, height = 0.0;
		float down = 1000.0;                                                               // metres along the light to the terrain
		const bool early = FogvGround.y > 0.5 && (mist > 0.0 || !shafts);                  // with godRays the dust comes from shaftsAt
		[branch] if (early)
		{
			height = groundAt(place.xz).y;
			float2 p = place.xz / OBF2_FOGR_MIST_SIZE + float2(drift, drift * 0.5);
			float patch = saturate(0.5 + 0.35 * fogNoise(p) + 0.25 * fogNoise(p * 2.7 + 3.1));      // 0..1: thicker and thinner places, never below none
			through *= exp(-mist * 2.0 * patch * exp(-max(place.y - height, 0.0) / OBF2_FOGR_MIST_HEIGHT) * (zb - za) * metres);
			thick = (0.5 + patch) * exp(-max(place.y - height, 0.0) / OBF2_DUST_HEIGHT);       // 1 on average
		}
		// The weight is what the fog takes away between the two places, so the sum is right for any number of steps.
		float after = clearAt(zb) * through;
		float amount = max(before - after, 0.0);
		before = after;
		float dustAfter = exp(-zb * metres / OBF2_DUST_REACH);
		float share = shafts || !dusty ? 0.0 : (dustBefore - dustAfter) * thick * clearAt(along) * through;      // behind fog no dust is seen
		dustBefore = dustAfter;
		// Before the fog begins, and where it lets nothing more through, a step has no part in the picture. All steps left out here together stay below half a step of the 255 of the screen.
		bool foggy = lightKnown && amount > OBF2_FOGR_NOTHING;
		[branch] if (foggy || share > OBF2_FOGR_NOTHING)
		{
			if (FogvGround.y > 0.5)
			{
				[branch] if (!early) height = groundAt(place.xz).y;
				down = max(place.y - height, 0.0) / max(HazeSun.y, 0.15);
			}
			float sun = airSun(place, down, height, shafts);
			if (foggy) { weights += amount; lit += amount * sun; }
			dust += share * sun;
		}
	}
	[branch] if (shafts && dusty) dust = shaftsAt(ray, metres, z, jitter);
	else dust *= obf2OpenAir(FogvRest5.w);
	[branch] if (SmokeCount.x > 0.5)
	{
		float2 open = airPastSmoke(ray, metres, z, end);
		lit *= open.x;
		dust *= open.y;
	}
	// 8 bits are enough for the first two: the last draw takes the mean of 16 places. The square root keeps thin dust.
	return float4(lit / weights / OBF2_FOGR_LIT_MOST, sqrt(saturate(dust / OBF2_FOGR_LIT_MOST)), pack16(through));
}

// Each of the 16 offsets of the pattern counts once.
float4 smoothPS(VS_OUT i) : COLOR
{
	float2 own = floor(i.Tex / FogvSize.zw);
	float back = unpack16(tex2Dlod(FarSampler, float4((own + 0.5) * FogvSize.zw, 0, 0)).rg) * OBF2_FOGV_RANGE;
	float4 sum = float4(0.0, 0.0, 0.0, 0.0);
	for (int y = -2; y <= 1; ++y)
	{
		for (int x = -2; x <= 1; ++x)
		{
			float4 at = float4((own + float2(x, y) + 0.5) * FogvSize.zw, 0, 0);
			float4 o = tex2Dlod(LightSampler, at);
			sum += float4(o.r, unpack16(o.ba), o.g * o.g, 1.0) * sameAir(unpack16(tex2Dlod(FarSampler, at).rg) * OBF2_FOGV_RANGE, back);
		}
	}
	return float4(sum.xyz / sum.w, back);                                                  // the sum has this place itself, so it is never 0
}

struct APPLY_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; float Bright : TEXCOORD1; };      // Bright: the same at all corners, so it is worked out three times and not in each pixel
APPLY_OUT applyVS(float4 pos : POSITION, float2 tex : TEXCOORD0)
{
	APPLY_OUT o;
	o.Pos = float4(pos.xy, 0, 1);
	o.Tex = tex;
	float4 fog[4] = { FogvSun, FogvRest0, FogvRest5, FogvRest20 };
	o.Bright = OBF2_DustBright(fog);
	return o;
}

// Night levels: view distance up to which lamps light the air of this pixel. back, hidden = as in applyPS.
// A lamp behind a tank in the fog would draw the tank as a black shape before its glow, on a level where the fog hides it. So such a thing gets the glow of the way to the background too, now up to 9 m wide (a tank from
// the side; backgroundZ knows only soldiers and poles). A shed that the fog hides lets the glow through as well. With the switch lampSilhouettes nothing of this: what stands before a lamp is a dark shape.
float lampEnd(float2 uv, float z, float back, float hidden)
{
	float end = lerp(z, back, hidden);
	if (OBF2_NIGHT_ON < 0.5) return end;
	if (OBF2_NIGHT_NUMBER(4).y > 0.5) end = z;
	else [branch] if (hidden > 0.0)
	{
		float metre = 0.5 / (z * sqrt(dot(HazeRight.xyz, HazeRight.xyz)));
		for (int k = 0; k < 3; ++k)
		{
			float2 side = float2(min(metre * (2.4 * exp2(float(k))), 0.25), 0.0);           // 2.4, 4.8 and 9.6 metres
			float both = min(viewZ(uv - side), viewZ(uv + side));
			end = max(end, lerp(z, both, hidden * saturate((min(uv.x, 1.0 - uv.x) - side.x) * 40.0)));
		}
	}
	// The level is drawn only a few metres farther than its fog, so before the sky there is no end to that way (switch lampSeen).
	return OBF2_NIGHT_NUMBER(4).x >= 1.0 && end > 0.97 * HazeUp.w / (1.0 - HazeRight.w) ? OBF2_FOGV_RANGE : end;
}

float4 applyPS(APPLY_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / FogvSize.xy);
	float2 uv = (pixel + 0.5) * FogvSize.xy;
	fogWayAt(uv);
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float z = viewZ(uv), back = min(backgroundZ(uv), OBF2_FOGV_RANGE);
	float4 value = smoothAt(pixel, back);                                                  // part of the fog in the sun, part of the picture that gets through the mist, dust in the sun
	value.xz *= OBF2_FOGR_LIT_MOST;
	float3 direction = normalize(viewRay(uv));
	// A thing gets the light of the fog in front of IT. Only where the fog of the map hides a small thing (soldier, pole) already by a third or more, it gets more and more that of the background beside
	// it, see the head of this file. Before, every small thing from 25 m on got that, and leaves in front of the sky took the full change of the sky: white against the sun and orange away from it.
	float hidden = hiddenAt(z), summed = max(value.w, 0.1);
	float through = pow(max(value.y, 1e-3), lerp(saturate(z / summed), 1.0, hidden));
	float low = OBF2_FogLow(direction.y);
	float4 fog[4] = { FogvSun, FogvRest0, FogvRest5, FogvRest20 };
	float3 light = fog[2].w > 0.5 ? OBF2_FogGlow(fog, OBF2_FogOnScreen(fog, dot(direction, HazeSun.xyz), direction.y, value.x), HazeFogColor.rgb, direction.y) : HazeFogColor.rgb;       // night: the colour of the map
	// The scene holds   colour * f + FogColor * (1 - f).   Wanted is   colour * f * through + light * (1 - f * through).
	float f = lerp(clearAt(z), clearAt(back), hidden);
	float3 change = light * (1.0 - f * through) - HazeFogColor.rgb * ((1.0 - f) * through);
	float3 colour = lerp(scene.rgb, scene.rgb * through + change, low);
	// Haze has the colour of the sky behind it. With the one fog colour of the map a palm or a hill far away stood as a flat, bright shape before a blue sky. So over the horizon complete fog goes towards the
	// soft picture of the sky in that direction (switch skyMirror draws it). The amount of fog stays. A small thing takes its fog from the background (hidden), so its step to the sky beside it gets no
	// larger. Low over the horizon and below it nothing changes: the painted sky and the water have the fog colour there. On levels with fog of large droplets or grey weather (Songhua) the fog
	// keeps its own colour. Only what it hides nearly all takes the sky: a mountain there was a flat blue shape before a grey sky.
	bool sky = OBF2_IS_SKY(tex2Dlod(DepthSampler, float4(uv, 0, 0)).r);
	float hazy = 1.0 - f * through;
	[branch] if (OBF2_SkyIsThere() && fog[2].w > 0.5 && direction.y > 0.06 && !sky)
	{
		float3 behind = min(pow(max(OBF2_SkySeen(direction, 0.325, 0.0), 0.0), 1.0 / 2.2), 1.0);
		// The sky beside the thing got the light of the fog in this same draw. Without that here, palms in the fog of Karkand kept the older, darker colour of the sky and stood out twice as much as in the original game.
		behind = lerp(behind, max(behind * through + light - HazeFogColor.rgb * through, 0.0), low);
		colour += (behind - lerp(HazeFogColor.rgb, light, low)) * (OBF2_FOGR_BEHIND * smoothstep(0.06, 0.28, direction.y) * smoothstep(fog[1].w < 7.5 ? 0.5 : 0.85, fog[1].w < 7.5 ? 0.95 : 1.0, hazy) * hazy);
	}
	// The dust in front of this pixel: for things close to the camera only the part of the way that lies before them.
	float metres = length(viewRay(uv));
	float part = lerp(saturate((1.0 - exp(-z * metres / OBF2_DUST_REACH)) / max(1.0 - exp(-summed * metres / OBF2_DUST_REACH), 1e-3)), 1.0, hidden);
	colour = OBF2_DustOnScreen(fog, colour, dot(direction, HazeSun.xyz), value.z * part, sky ? 1.0 : hazy, i.Bright);
	// Lamps, flashes and explosions in the air before this pixel. A small thing that the fog hides gets the light of the way to the background, as above.
	[branch] if (OBF2_LampAirOn())
		colour = OBF2_LampAirOnScreen(colour, OBF2_LampsInAir(FogvCamera.xyz, direction, lampEnd(uv, z, back, hidden) * metres, uv * OBF2ManyLightsParams.yz, HazeFog, HazeFogColor.w, (1.0 + HazeForward.w * (obf2FogWay - 1.0)) / metres, fog[3].w));
	return float4(max(colour, 0.0), scene.a);                                              // light above white stays for the float scene
}
#endif

technique OpenBF2FogDepth
{
	pass P0
	{
		VertexShader = compile vs_2_0 fogVS();
		PixelShader  = compile ps_3_0 depthPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2FogLight
{
	pass P0
	{
		VertexShader = compile vs_2_0 fogVS();
		PixelShader  = compile ps_3_0 lightPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2FogSmooth
{
	pass P0
	{
		VertexShader = compile vs_2_0 fogVS();
		PixelShader  = compile ps_3_0 smoothPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}

technique OpenBF2FogApply
{
	pass P0
	{
#if OBF2_REALISM
		VertexShader = compile vs_2_0 applyVS();
#else
		VertexShader = compile vs_2_0 fogVS();
#endif
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
