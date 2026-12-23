// bf2ce-pimped: volumetric fog (openbf2.gfx.pimped.volumetricFog). The fog of the map gets light and shade of its own: it is brighter towards the sun, darker where trees and houses
// keep the sun away, and soft beams of light lie in it along the rays of the sun. Own code; marching along the view ray and summing the light per step is the common method.
//
// Three draws after the solid world, the sky, the contact shadow and the warm haze; before decals, smoke, water, glass, the first person weapon and the HUD:
//   1. OpenBF2FogDepth   half size: distance of every pixel, with small things (soldiers, poles, trunks) filled in with what stands behind them
//   2. OpenBF2FogLight   half size: walks along the view ray, asks at every step how much sun arrives there, and sums the difference to even light
//   3. OpenBF2FogApply   full size: 4 x 4 filter that keeps edges, then the difference is added to the picture
//
// The AMOUNT of fog is not touched. A pixel of the scene is   colour * f + FogColor * (1 - f)   with f = calcFog(view z). The light of the fog between two distances is
// FogColor * (f(near) - f(far)), so this pass adds   FogColor * sum over the steps of (light - 1) * (f(step start) - f(step end)).   Where the fog hides everything (f = 0) in the stock
// game it hides everything here too: behind that distance nothing is added any more, whatever stands there.
// No visibility advantage: a soldier gets exactly the same light added as the background right beside him (draw 1), so the step in brightness between them, which makes him visible, stays
// the same number as in the stock game. Small things also throw no shade into the fog, so no dark beam points at a soldier. See our offline test fogsim.
// The average stays: beams are 0 on average, the light towards the sun is 0 on average round the horizon, and shade is counted against the usual share of shade (OBF2_FOG_SHADE_USUAL).
//
// All that is the version for "2026 faithful" and for tier 2020. "2026 realistic" (OBF2_REALISM 1) has light like real fog, see the part `realistic` below:
//   * droplets throw most light forward: a wide bright glow towards the sun, grey and darker fog with the sun in the back
//   * shade from everything that throws a shadow on the ground, also outside the picture: each step goes along the ray of the sun down to the ground and reads the baked shadow map there
//   * thin mist on low ground. The fog of the map is never thinner than in the stock game, so nobody sees farther
//   The step in brightness between a soldier farther away than 25 m and the background stays as in the stock game or gets smaller, as above.
//
// Inputs by SEMANTIC (RendDX9/PimpedDepthEffects.cpp):
//   TEXLAYER0 scene depth (INTZ, not linear)   TEXLAYER1 scene copy   TEXLAYER2 target of draw 1   TEXLAYER3 target of draw 2
//   HAZERIGHT, HAZEUP, HAZEFORWARD, HAZESUN, HAZEFOG, HAZEFOGCOLOR as in openbf2_sunhaze.fx
//   TEXLAYER4 ground of the level: x = 1 in the sun and 0 in shade, y = height in metres (Geom/PimpedRealLight.cpp), only for "2026 realistic"
//   FOGVSUN, FOGVSKY  colour of the light from the sun and from the sky      FOGVGROUND  x = metres to a part of TEXLAYER4, y = 1 when it is there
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
float4 FogvSky      : FOGVSKY;
float4 FogvGround   : FOGVGROUND;
texture DepthTex : TEXLAYER0;
texture SceneTex : TEXLAYER1;
texture FarTex   : TEXLAYER2;
texture LightTex : TEXLAYER3;
texture GroundTex : TEXLAYER4;
sampler DepthSampler = sampler_state { Texture = (DepthTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler SceneSampler = sampler_state { Texture = (SceneTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler FarSampler   = sampler_state { Texture = (FarTex);   MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler GroundSampler = sampler_state { Texture = (GroundTex); MinFilter = Linear; MagFilter = Linear; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };
sampler LightSampler = sampler_state { Texture = (LightTex); MinFilter = Point; MagFilter = Point; MipFilter = None; AddressU = Clamp; AddressV = Clamp; };

struct VS_OUT { float4 Pos : POSITION; float2 Tex : TEXCOORD0; };
VS_OUT fogVS(float4 pos : POSITION, float2 tex : TEXCOORD0) { VS_OUT o; o.Pos = float4(pos.xy, 0, 1); o.Tex = tex; return o; }

float2 pack16(float v) { v = saturate(v) * 255.0; return float2(floor(v) / 255.0, frac(v)); }
float unpack16(float2 v) { return v.x + v.y / 255.0; }

float viewZ(float2 uv) { return HazeUp.w / (tex2Dlod(DepthSampler, float4(uv, 0, 0)).r - HazeRight.w); }
float clearAt(float z)      // calcFog: 1 = no fog
{
	float2 v = z * HazeFog.xy + HazeFog.zw;
	return saturate(max(v.y, HazeFogColor.w) - v.x * v.x * v.x);
}
float3 viewRay(float2 uv)   // world direction with a length of 1 along the view, so ray * z is the place at view depth z
{
	return (uv.x * 2.0 - 1.0) * HazeRight.xyz + (1.0 - uv.y * 2.0) * HazeUp.xyz + HazeForward.xyz;
}

// Distance of the pixel, or of the background when the pixel lies on something narrower than 5 m that has free space on BOTH sides: then the nearer one of the two sides counts. On a wall or
// at the edge of a house one side is the house itself, so nothing changes there.
float backgroundZ(float2 uv)
{
	float z = viewZ(uv);
	float metre = 0.5 / (z * sqrt(dot(HazeRight.xyz, HazeRight.xyz)));                     // one metre at this distance, as a part of the picture width
	float back = z;
	for (int i = 0; i < 3; ++i)
	{
		float2 side = float2(min(metre * (0.6 * exp2(float(i))), 0.25), 0.0);              // 0.6, 1.2 and 2.4 metres
		float a = uv.x - side.x < 0.0 ? 1e6 : viewZ(uv - side), b = uv.x + side.x > 1.0 ? 1e6 : viewZ(uv + side);      // outside the picture only the other side can tell
		float both = min(a, b);
		back = max(back, both > 9e5 ? z : both);
	}
	return back;
}

float4 depthPS(VS_OUT i) : COLOR
{
	float2 uv = (floor(i.Tex / FogvSize.zw) * 2.0 + 0.5) * FogvSize.xy;                   // the full-size pixel that belongs to this one (lightPS and applyPS count in the same way)
	return float4(pack16(backgroundZ(uv) / OBF2_FOGV_RANGE), 0.0, 1.0);
}

// Value noise from a small integer hash, -1..1, average 0 (the same as in OpenBF2_CloudShade.hlsli, without its constants).
float fogPoint(int2 cell)
{
	uint2 c = uint2(cell & 63);
	uint h = c.x * 374761393u + c.y * 668265263u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h = h ^ (h >> 16);
	return float(h & 0xffffu) * (2.0 / 65535.0) - 1.0;
}
float fogNoise(float2 p)
{
	float2 base = floor(p), f = p - base;
	int2 c = int2(base);
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(fogPoint(c), fogPoint(c + int2(1, 0)), f.x), lerp(fogPoint(c + int2(0, 1)), fogPoint(c + int2(1, 1)), f.x), f.y);
}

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
		float beams = 0.6 * fogNoise(p) + 0.4 * fogNoise(float2(p.x + p.y, p.y - p.x) * 1.5 + 7.3);
		float light = towards + OBF2_FOG_BEAMS * beams + OBF2_FOG_SHADE * (sunReaches(q, jitter2) - 1.0 + OBF2_FOG_SHADE_USUAL);
		sum += light * amount;
	}
	sum *= 1.0 - smoothstep(0.05, OBF2_HAZE_HEIGHT + 0.15, direction.y);                  // the fog of the map lies low: high up the sky picture stays as it is
	return float4(pack16(sum * 0.5 / OBF2_FOG_MOST + 0.5), stored.rg);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / FogvSize.xy);
	float2 uv = (pixel + 0.5) * FogvSize.xy;
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float z = viewZ(uv), back = min(backgroundZ(uv), OBF2_FOGV_RANGE);
	float2 centre = floor(pixel * 0.5);
	float2 between = pixel - centre * 2.0;                                                 // as in openbf2_gtao.fx: each of the 16 offsets counts once, and the middle is this pixel
	float2 sum = float2(0.0, 0.0), loose = float2(0.0, 0.0);
	for (int y = -2; y <= 2; ++y)
	{
		for (int x = -2; x <= 2; ++x)
		{
			float2 place = abs(float2(x, y)), low = float2(x, y);
			float2 share = between > 0.5 ? (low > -1.5 ? 1.0 : 0.0) : (place > 1.5 ? 0.5 : 1.0);
			if (share.x * share.y == 0.0) continue;
			float4 o = tex2Dlod(LightSampler, float4((centre + float2(x, y) + 0.5) * FogvSize.zw, 0, 0));
			float weight = share.x * share.y;
			float near = saturate(1.0 - abs(unpack16(o.ba) * OBF2_FOGV_RANGE - back) / (0.5 + 0.08 * back));
			sum += float2(unpack16(o.rg), 1.0) * (weight * near);
			loose += float2(unpack16(o.rg), 1.0) * weight;
		}
	}
	float value = sum.y > 0.5 ? sum.x / sum.y : loose.x / loose.y;
	value = (value * 2.0 - 1.0) * OBF2_FOG_MOST;                                           // -1 = the whole fog light away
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
#define OBF2_FOGR_STEPS 16            // along the view ray
#define OBF2_FOGR_MOST 32.0            // largest light in the half-size target: right in front of the sun
#include "shaders/OpenBF2_FogLight.hlsli"

float2 groundAt(float2 place) { return tex2Dlod(GroundSampler, float4(place * FogvGround.x + 0.5, 0, 0)).xy; }      // x = sun, y = height
// 1 = the sun reaches this place. The ray of the sun goes on to the ground, and what stands in it throws its shadow there. High over the ground the thing can stand below the place, so there
// the answer counts less and less: from 7 m (houses, trees) to 26 m.
float sunAt(float3 place, float height)
{
	float2 slope = HazeSun.xz / max(HazeSun.y, 0.15);                                      // metres along the ground per metre of height
	float up = max(place.y - height, 0.0);
	float2 foot = place.xz - slope * up;
	up = max(place.y - groundAt(foot).y, 0.0);
	foot = place.xz - slope * up;
	return lerp(groundAt(foot).x, 1.0, smoothstep(7.0, 26.0, up));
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
	float full = (1.0 - HazeFog.z) / max(HazeFog.x, 1e-6);                                 // distance where the fog of the map is complete
	float end = min(z, full);
	float mist = FogvGround.y > 0.5 ? OBF2_FOGR_MIST * saturate((600.0 - full) / 300.0) / full : 0.0;      // extra fog per metre
	float drift = FogvCamera.w * 0.02;
	float c = dot(ray, HazeSun.xyz) / metres, up = ray.y / metres;
	float sigma = 3.912 / full, all = sigma * OBF2_FOGR_LAYER;                             // from the distance where the fog of the map hides everything
	float top = (FogvGround.y > 0.5 ? groundAt(FogvCamera.xz).y : FogvCamera.y - 2.0) + OBF2_FOGR_LAYER;
	float through = 1.0;                                                                   // light of the scene that gets through the extra fog
	float before = pow(clearAt(0.0), OBF2_FOG_F), weights = 1e-5;
	float2 light = float2(0.0, 0.0);                                                       // from the sun, from the sky
	for (int k = 0; k < OBF2_FOGR_STEPS; ++k)
	{
		float a = float(k) / OBF2_FOGR_STEPS, b = float(k + 1) / OBF2_FOGR_STEPS;
		float za = end * a * sqrt(a), zb = end * b * sqrt(b);                              // short steps close to the camera
		float3 place = ray * lerp(za, zb, jitter) + FogvCamera.xyz;
		float sun = 1.0;
		if (FogvGround.y > 0.5)
		{
			float height = groundAt(place.xz).y;
			sun = sunAt(place, height);
			float2 p = place.xz / OBF2_FOGR_MIST_SIZE + float2(drift, drift * 0.5);
			float patch = saturate(0.5 + 0.35 * fogNoise(p) + 0.25 * fogNoise(p * 2.7 + 3.1));      // 0..1: thicker and thinner places, never below none
			through *= exp(-mist * 2.0 * patch * exp(-max(place.y - height, 0.0) / OBF2_FOGR_MIST_HEIGHT) * (zb - za) * metres);
		}
		// The weight is what the fog takes away between the two places, so the sum is right for any number of steps and no light comes from nothing.
		float after = pow(clearAt(zb) * through, OBF2_FOG_F);
		float amount = max(before - after, 0.0);
		before = after;
		weights += amount;
		light += amount * OBF2_FogSource(c, up, HazeSun.y, sigma * max(top - place.y, 0.0), all, sun);
	}
	light /= weights;
	return float4(pack16(sqrt(min(light.x / OBF2_FOGR_MOST, 1.0))), sqrt(saturate(light.y * 0.5)), through);
}

float4 applyPS(VS_OUT i) : COLOR
{
	float2 pixel = floor(i.Tex / FogvSize.xy);
	float2 uv = (pixel + 0.5) * FogvSize.xy;
	float4 scene = tex2Dlod(SceneSampler, float4(uv, 0, 0));
	float z = viewZ(uv), back = min(backgroundZ(uv), OBF2_FOGV_RANGE);
	float2 centre = floor(pixel * 0.5);
	float2 between = pixel - centre * 2.0;
	float4 sum = float4(0.0, 0.0, 0.0, 0.0), loose = float4(0.0, 0.0, 0.0, 0.0);
	for (int y = -2; y <= 2; ++y)
	{
		for (int x = -2; x <= 2; ++x)
		{
			float2 place = abs(float2(x, y)), low = float2(x, y);
			float2 share = between > 0.5 ? (low > -1.5 ? 1.0 : 0.0) : (place > 1.5 ? 0.5 : 1.0);
			if (share.x * share.y == 0.0) continue;
			float4 at = float4((centre + float2(x, y) + 0.5) * FogvSize.zw, 0, 0);
			float4 o = tex2Dlod(LightSampler, at);
			float far = unpack16(tex2Dlod(FarSampler, at).rg) * OBF2_FOGV_RANGE;
			float weight = share.x * share.y;
			float near = saturate(1.0 - abs(far - back) / (0.5 + 0.08 * back));
			float part = unpack16(o.rg);
			float4 v = float4(part * part * OBF2_FOGR_MOST, o.b * o.b * 2.0, o.a, 1.0) * weight;
			sum += v * near;
			loose += v;
		}
	}
	float3 value = sum.w > 0.5 ? sum.xyz / sum.w : loose.xyz / loose.w;                   // light of the fog from the sun and from the sky, part of the picture that gets through the mist
	float3 direction = normalize(viewRay(uv));
	// Things up to 12 m away get the light of the fog in front of THEM. From 25 m on a small thing (soldier, pole) gets that of the background beside it, see the head of this file.
	float own = lerp(z, back, smoothstep(12.0, 25.0, z));
	float through = pow(max(value.z, 1e-3), saturate(own / max(back, 0.1)));
	float low = OBF2_FogLow(direction.y);
	float full = (1.0 - HazeFog.z) / max(HazeFog.x, 1e-6);
	float3 light = OBF2_FogColour(HazeFogColor.rgb, value.xy, HazeSun.y, 3.912 / full * OBF2_FOGR_LAYER, FogvSun.rgb, FogvSky.rgb);
	// The scene holds   colour * f + FogColor * (1 - f).   Wanted is   colour * f * through + light * (1 - (f * through)^F).
	float f = clearAt(own);
	float3 change = light * (1.0 - pow(max(f * through, 1e-6), OBF2_FOG_F)) - HazeFogColor.rgb * ((1.0 - f) * through);
	return float4(saturate(lerp(scene.rgb, scene.rgb * through + change, low)), scene.a);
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

technique OpenBF2FogApply
{
	pass P0
	{
		VertexShader = compile vs_2_0 fogVS();
		PixelShader  = compile ps_3_0 applyPS();
		ZEnable = FALSE; ZWriteEnable = FALSE; AlphaBlendEnable = FALSE; AlphaTestEnable = FALSE; CullMode = NONE; FogEnable = FALSE; StencilEnable = FALSE;
		ColorWriteEnable = RED|GREEN|BLUE|ALPHA;
	}
}
