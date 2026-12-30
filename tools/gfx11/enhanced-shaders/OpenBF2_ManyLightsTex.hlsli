// OpenBF2 many dynamic lights, TEXTURE variant (tiled forward). Own code.
// Needs the DX11/DX12 layer (OBF2_SM5): uses tex2Dlod, uint math and a loop. Include only inside `#if OBF2_SM5`.
// Data layout: Platform/Gfx11/d9/D9LightList.h, "What the shaders read". One RGBA32F texture, POINT sampling: row 0 the lights, row 1 their shadow pictures, rows 2 to 5 the lights of each tile.
#ifndef OBF2_MANYLIGHTS_TEX_HLSLI
#define OBF2_MANYLIGHTS_TEX_HLSLI

#define OBF2_LIGHTS_WIDTH 3840.0        // kTexWidth: 4 * 960 tiles
#define OBF2_LIGHTS_ROWS 6.0            // kTexRows

#ifndef OBF2_FLASH_LIMIT
#define OBF2_FLASH_LIMIT 1.2            // see OpenBF2_Strength.fxh
#endif

// Lamps with a direction. Traced for the hangars of Clean Sweep (24 December 2026): real lamps of 15 000 lumen give 2 % of the light that the day brings in. They are LIGHT times stronger here
// [CHOSEN], so that one sees that they are on (0.30 = a real one close to its glass, 0.65 = middle colour of the list; the HDRIntensity of all lamps is 1). GLASS = area of the glass / pi in square metres: close to a big glass the light does not grow without end.
#ifndef OBF2_LAMP_LIGHT
#define OBF2_LAMP_LIGHT 8.0             // see OpenBF2_Strength.fxh
#endif
#define OBF2_LAMP_GLASS 0.24
// Flames (Geom/EnhancedFlames.cpp, switch flameLight): their light is made from their pictures, on the same scale. With it a fire is about 10 times as strong as a real sooty one [CHOSEN], as the lamps are: it is meant to show by day too.
#ifndef OBF2_FLAME_LIGHT
#define OBF2_FLAME_LIGHT 3.0            // see OpenBF2_Strength.fxh
#endif

texture OBF2LightsTexture;
sampler OBF2LightsSampler = sampler_state { Texture = (OBF2LightsTexture); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

float4 obf2FetchList(float texel, float row) { return tex2Dlod(OBF2LightsSampler, float4((texel + 0.5) / OBF2_LIGHTS_WIDTH, (row + 0.5) / OBF2_LIGHTS_ROWS, 0, 0)); }
float4 OBF2_FetchLights(float texel) { return obf2FetchList(texel, 0.0); }
float4 OBF2_FetchLampShadow(float light) { return obf2FetchList(light, 1.0); }                       // for OBF2_LampShadow
// Part 0 .. 15 of the mask of a tile: 4 chunks of 16 lights, 64 lights in all
float4 OBF2_FetchMasks(float tile, float part) { return obf2FetchList(tile * 4.0 + fmod(part, 4.0), 2.0 + floor(part * 0.25)); }

#include "shaders/OpenBF2_LampShadow.hlsli"
#if OBF2_TIER >= 2026
#include "shaders/OpenBF2_Night.hlsli"
#endif

// A fire in a car (Geom/EnhancedFlamePlace.h): its light comes out of the windows, over the doors. up = how steep the light stands over this place, 0 = level, 1 = straight above. Dark under the car, full
// light about a metre beside it. The mesh of a wreck often has no floor, and then its picture alone let hard patches of light through to the ground.
float OBF2_BesideThing(float up) { return 1.0 - smoothstep(0.50, 0.75, up); }
// A shader for solid surfaces defines OBF2_LAMPCONTACT before it includes this file (switch lampContact). It costs one sampler where the shader has no mirrors.
#if defined(OBF2_LAMPCONTACT) && OBF2_TIER >= 2026
#define OBF2_CONTACT 1
#include "shaders/OpenBF2_LampContact.hlsli"
#endif

// Tier 2026 [CHOSEN]: softer light shading. (1) Diffuse is wrapped (0.2) so a light does not cut off hard at the terminator; (2) a broad soft specular sheen per light when the caller
// sets OBF2_MLView (the unit vector from the surface to the camera; zero = no specular). The sheen is small (0.12) and sits next to the diffuse sum, so the average brightness near a light
// stays within a few percent and the colour stays the light's colour. Tier 2015/2020 keep the plain Lambert sum of the retail units.
static float3 OBF2_MLView = float3(0, 0, 0);
// Part of the light on the other side that comes through and shows on this one: thin cloth, a flag. The caller sets it, 0 = nothing comes through.
static float obf2LampThrough = 0.0;
// The question for the shadow of a lamp in the light loop. A shader with cloth in it asks another one (obf2_bf2_RaShaderSM.fx), and a macro leaves the text of all the others as it is.
#ifndef OBF2_LAMP_OPEN
#define OBF2_LAMP_OPEN(id, place, normal, dir) OBF2_LampShadow(id, place, normal)
#endif

// Placed lamps (Geom/EnhancedLamps.cpp). Their light is in the red of the light maps already, so a house with a light map sets obf2LampsBaked = 1. A lamp that lights all round is then left out, as in the
// original game. A lamp with a direction (switch lampDirection) lights the house, and obf2LampsTaken says which part of the red has to go away: all inside the reach of the original lamp.
static float obf2LampsBaked = 0.0;
static float obf2LampsTaken = 0.0;
#if OBF2_TIER >= 2026
static float obf2LampsHere = 0.0;            // 1 = the lamp itself or the wall right beside it, not for lamps with a glass (they know their glass)
#endif

float4 OBF2ManyLightsParams;   // x on flag (1 = surfaces, 2 = the air too, see OpenBF2_LampAir.hlsli), y/z view size in pixels, w = 1 when openbf2.gfx.enhanced.lightFalloff is on

// Light of the lamps (scale of real light, 1 = open ground in the sun) as a sum of the units here, which are those of the picture. How much brighter a surface gets depends on the light that is there
// already; this loop does not know it and takes 0.1, the daylight in a hangar.
float3 obf2LampsShown(float3 light)
{
	const float day = 0.1;
	return pow(day + light, 1.0 / 2.2) - pow(day, 1.0 / 2.2);
}

// Below this, all weak lights of a pixel together, nobody sees whether a wall stands before a light: a surface shows at most twice of it, and the eye in a dark room makes it at most 7 times brighter
// (OBF2_EXPOSURE_MOST and localExposure). With half of the light the fault stays under half a step of 255. Leaves show
// it up to 5 times, but no tree stands in a dark room. The end of the reach of each lamp and each fire lies below it, and most of what lies behind a lamp.
#define OBF2_LIGHT_UNSEEN 0.00025
// lampShadowSoft 2, explosions and shots: a hundredth of the sun, for less than a second. Their reach is long, and most of the ground in it gets less than this.
#define OBF2_BURST_UNSEEN 0.01

// Smoke, dust and grass have no side of their own, so they take the same share of the light from everywhere. But a field of grass gets no more light than its ground: a fire beside it lights it at a flat angle, and the blades
// stand in the shade of each other. With 0.6 the grass round a fire was twice as bright as the ground, bright yellow on Songhua and orange on Wake. The grass shader sets obf2ScatterField.
static float obf2ScatterField = 0.0;
float obf2Scatter(float up) { return lerp(0.6, 0.15 + 0.7 * saturate(up), obf2ScatterField); }      // up = height of the light over the horizon, as a sine

// Range falloff. w = 0: the retail per-vertex curve (1 - d^2 / range^2, clamped), same look with more lights.
// w = 1 [CHOSEN, not recovered]: smooth inverse-square with a window that reaches exactly 0 at the range:
// window = saturate(1 - (d/r)^4)^2, core = c / (d^2 + c) with c = 0.25 r^2 (1 at the light, 0.5 at d = r/2). Punchier near, softer far, no hard edge.
float OBF2_Attenuation(float distSq, float invRangeSq)
{
	float x = distSq * invRangeSq;
	if (OBF2ManyLightsParams.w < 0.5) return saturate(1.0 - x);
	float window = saturate(1.0 - x * x);
	return window * window * (0.25 / (x + 0.25));
}

#if OBF2_TIER >= 2026
// Lamps of a night level: the part of their light that the housing round the bulb lets out this way. axis = the way the lamp lights, scale = its two angles in one number (enhancedNightLamp in Geom/EnhancedLamps.cpp),
// below 1 = all round, 1000 more = the lamp stands at its glass. ahead = from the lamp to the place.
float OBF2_NightCone(float3 axis, float scale, float3 ahead)
{
	if (scale < 1.0) return 1.0;
	float ends = fmod(floor(scale - 1.0), 1000.0) * 0.005 - 1.0;
	float part = saturate((dot(ahead, axis) - ends) / max(2.0 * frac(scale), 0.02));
	return part * part * (3.0 - 2.0 * part);
}
#endif

// Sum of the diffuse light of every light in the pixel's tile. `pixelXY` = screen pixel (vpos). `skip` = number of leading lights the legacy
// path already applied (0 when the legacy lights are replaced, the recommended setup).
float3 OBF2_ManyLightsDiffuseEx(float3 worldPos, float3 normal, float2 pixelXY, float skip, float flashOnly);
float3 OBF2_ManyLightsDiffuse(float3 worldPos, float3 normal, float2 pixelXY, float skip) { return OBF2_ManyLightsDiffuseEx(worldPos, normal, pixelXY, skip, 0.0); }
// flashOnly = 1: only the effect flash lights (the feed stores them with a NEGATIVE invRangeSq); 0: every light.
float3 OBF2_ManyLightsDiffuseEx(float3 worldPos, float3 normal, float2 pixelXY, float skip, float flashOnly)
{
	float4 head = OBF2_FetchLights(0);                               // tilesX, tilesY, tilePixels, lightCount
	if (head.w < 0.5) return 0;                                      // no light published for this view: skip every mask fetch
	float2 tile = min(floor(pixelXY / head.z), head.xy - 1.0);
	float tileIndex = tile.y * head.x + tile.x;
	float unseen = 0.0;                                              // what all the lights that are too weak to be seen give together here
	float3 sum = 0, flash = 0, lamps = 0, burst = 0;                            // flash = the part of explosions and fires, limited at the end; burst = the same on the scale of real light
#ifdef OBF2_CONTACT
	// The two lights that give most here, for lampContact: number + 1, below 0 for the scale of real light, and what they gave. Where they are is read again at the end: what waits in this loop takes room for
	// other pixels away.
	float first = 0.0, second = 0.0;
	float3 firstGave = 0, secondGave = 0;
	const bool contact = OBF2StreetMirror[3].w > 0.0 && OBF2StreetMirror[3].y > 0.0 && dot(normal, normal) > 0.01;
#endif
	// A mask texel holds 4 chunks of 16 lights = 64 lights. Only the texels that can hold bits are read: one with 64 or fewer lights in the picture.
	const int texelCount = (int)ceil(head.w * (1.0 / 64.0));
	[loop] for (int chunk4 = 0; chunk4 < texelCount; ++chunk4)       // 16 texels per tile at most, 4 chunks (16 lights each) per texel
	{
		float4 chunks = OBF2_FetchMasks(tileIndex, chunk4);
		[loop] for (int c = 0; c < 4; ++c, chunks = chunks.yzwx)      // not unrolled: that made four copies of the whole light in every shader
		{
			float firstLight = (chunk4 * 4 + c) * 16.0;
			uint bits = firstLight < head.w ? (uint)chunks.x : 0u;   // chunks past the last light are empty by construction: do not even look
			[loop] while (bits != 0)
			{
				uint bit = firstbitlow(bits);
				bits &= bits - 1;
				float id = firstLight + bit;
				if (id < skip || id >= head.w) continue;
				float base = 1.0 + 3.0 * id;
				float4 a = OBF2_FetchLights(base);                   // position, invRangeSq (negative = effect flash light)
				bool isFlash = a.w < 0.0;
				if (flashOnly > 0.5 && !isFlash) continue;
				a.w = abs(a.w);
				float3 toLight = a.xyz - worldPos;
				float distSq = dot(toLight, toLight);
				float att = OBF2_Attenuation(distSq, a.w);
				if (att <= 0.0) continue;
				float3 dir = toLight * rsqrt(max(distSq, 1e-6));
				// a zero normal means "scatter" (smoke billboards: no surface, constant 0.6 instead of N.L)
				bool scatter = dot(normal, normal) < 0.01;
				float amount;
#if defined(OBF2_TIER) && OBF2_TIER >= 2026
				float ndl = scatter ? obf2Scatter(dir.y) : max(saturate((dot(normal, dir) + 0.2) * (1.0 / 1.2)), obf2LampThrough * max(-dot(normal, dir), OBF2_CLOTH_FOLD));
				amount = att * ndl;
				if (!scatter && dot(OBF2_MLView, OBF2_MLView) > 0.5)
				{
					float3 between = dir + OBF2_MLView;                // 0 when the light is right behind the surface
					float nh = saturate(dot(normal, between) * rsqrt(max(dot(between, between), 1e-6)));
					float nl = saturate(dot(normal, dir));
					amount += att * 0.12 * nl * pow(nh, 24.0);
				}
#ifdef OBF2_LEAF_NIGHT
				// Leaves let much of a light through, so by a lamp of the night the far side of a crown is not black and the near side gets a third of what a wall there gets.
				float leaf = att * (OBF2_LEAF_NIGHT + OBF2_LEAF_NIGHT_SIDE * dot(normal, dir));
				if (OBF2_IsNight()) amount = max(amount, 1e-4);            // the light behind the leaf counts too: below it is known what kind of light it is
#endif
#else
				float ndl = scatter ? obf2Scatter(dir.y) : saturate(dot(normal, dir));
				amount = att * ndl;
#endif
				if (amount <= 0.0 && obf2LampsBaked < 0.5) continue; // the surface looks away: its colour is not needed
				float4 b = OBF2_FetchLights(base + 1.0);             // colour * intensity, spotScale
				float3 plain = 0;                                    // the light on the scale of the picture, or (real) on the scale of real light
				bool real = false;
				float3 outside = 0;                                  // of a fire in a window, on the wall round the window
				bool isBurst = false;
#if OBF2_TIER >= 2026
				float night = 0.0;                                   // what a baked lamp gives here, when things that move stand in its light. -1 = such a lamp on a soldier or a vehicle
#endif
				obf2LampSize = isFlash ? 0.06 : 0.15;                 // a shot, a bulb with its shade. With 0.06 the boards of a hut threw thin dark lines over 15 metres of water (Dragon Valley)
				if (b.w < -0.5) amount *= OBF2_BesideThing(dir.y);        // the light that the effect of a burning car has from the original game
				if (b.w > 0.0)
				{
					float4 d = OBF2_FetchLights(base + 2.0);          // spot axis, cos of the outer half angle
					float whole = length(d.xyz);                     // less than 1 while a lamp fades out (ManyLightsFeed.cpp). Of a flame, a shot or an explosion: its size, see below
					d.xyz /= max(whole, 1e-3);
					float straight = dot(-dir, d.xyz);
					amount *= saturate((straight - d.w) * b.w);
					if (d.w < -0.2 && d.w > -2.0)                    // a lamp with a direction: a flat glass lights most straight ahead, and nothing behind it but a little light from the room.
																 // Other lamps (-0.26) stand out from the wall or are bulbs: they light the wall round them too
					{
						float x = distSq * a.w, window = saturate(1.0 - x * x);
#if OBF2_TIER >= 2026
						plain = b.xyz * (OBF2_LAMP_LIGHT * 0.30 / 0.65) * (window * window * (OBF2_LAMP_GLASS / (distSq + OBF2_LAMP_GLASS)) * (d.w > -0.255 ? 0.04 + 0.96 * saturate(straight) : 0.30 + 0.70 * saturate(straight)) * (scatter ? obf2Scatter(dir.y) : saturate(dot(normal, dir))));
#else
						plain = b.xyz * (OBF2_LAMP_LIGHT * 0.30 / 0.65) * (window * window * (OBF2_LAMP_GLASS / (distSq + OBF2_LAMP_GLASS)) * (0.04 + 0.96 * saturate(straight)) * (scatter ? obf2Scatter(dir.y) : saturate(dot(normal, dir))));
#endif
						real = true;
						obf2LampSize = 0.25;                         // the glass
					}
					else if (d.w < -2.0 && d.w > -100.0)             // a flame: a glowing surface of pi * whole square metres (d.xyz = its longest direction). A ball of that size: near a surface, a part of it is still over the horizon when its middle is not (fire in a window lights the wall round it)
					{
						float x = distSq * a.w, window = saturate(1.0 - x * x);
						isBurst = d.w < -3.5;                          // a shot or an explosion with switch realFlash (Geom/EnhancedRealFlash.cpp)
						// [CHOSEN] A small fire counts as a ball with a radius of a metre: OBF2_FLAME_LIGHT was chosen by eye with that. A larger one has a ball of its real size, and from 9 square metres on it gives the light of that size too
						// A shot or an explosion has exactly the size that was worked out for it.
						float ball = max(whole, isBurst ? 1e-4 : 1.0), gives = isBurst ? ball : max(whole / OBF2_FLAME_LIGHT, 1.0);
						obf2LampSize = min(sqrt(ball), 1.5);       // the ball
						// A long flame, high or wide: three balls along it that give the light of one together, each as thin as the flame. One ball in the middle gave the ground at the foot of a high fire half of its light.
						// b.w = 0.5 + metres from the middle to each end, 0.5 for a round one. Against the light of all points of the flame: mostly within 15 percent (calculated). The shadow comes from the middle.
						float tip = isBurst ? 0.0 : b.w - 0.5, thin = (sqrt(16.0 * tip * tip + 39.4784 * gives) - 4.0 * tip) * 0.159155;
						int balls = tip > 0.05 ? 3 : 1;
						float each2 = max(thin * thin, gives * (1.0 / 6.0)), light = 0.0;
						[loop] for (int k = 0; k < balls; ++k)
						{
							float3 toBall = toLight + d.xyz * (tip * 0.7071 * (k == 0 ? 0.0 : k == 1 ? -1.0 : 1.0));
							float ballSq = dot(toBall, toBall), edgeSq = each2 * ball / gives, edge = sqrt(edgeSq / (ballSq + edgeSq));
							float look = dot(normal, toBall) * rsqrt(max(ballSq, 1e-6));
							light += gives / (ballSq + each2) * (scatter ? obf2Scatter(toBall.y * rsqrt(max(ballSq, 1e-6))) : look > edge ? look : pow(max(look + edge, 0.0), 2.0) / (4.0 * max(edge, 1e-3)));
						}
						plain = b.xyz * (window * window * light / balls);
						if (!isBurst) plain *= OBF2_FLAME_LIGHT;
						if (!isBurst && d.w < -3.1) plain *= OBF2_BesideThing(dir.y);
						// A fire in a window: its middle is in the room or in the opening, so the wall stops its light to the wall's own outside. But the flames come out. When the middle lies less than its own size
						// behind the plane of the wall AND nothing stands between it and a place outside (straight out: only an opening lets that through), the part that is outside lights the wall.
						// A fire behind a closed wall still gives nothing. Only walls of houses: people and vehicles would get light round their own corners.
						float over = dot(normal, toLight), size = obf2LampSize;                                 // metres, below 0 = behind the wall
						float part = saturate(1.0 + over / max(size, 0.05)) * saturate(1.0 - over / (0.15 * size + 0.01));       // none for a fire that burns before the wall
						[branch] if (!isBurst && obf2LampsBaked > 0.5 && abs(normal.y) < 0.6 && size > 0.2 && part > 0.0)
						{
							float3 to = toLight + normal * (0.5 * size - over);                                   // from here to the flames that are outside
							float far2 = dot(to, to), close = saturate(1.0 - far2 / (36.0 * size * size));          // what stands between the two is not known: not farther than 6 times the size
							obf2LampSize = 0.0;
							outside = b.xyz * (OBF2_FLAME_LIGHT * part * close * window * window * gives / (far2 + gives) * 0.5 * size * rsqrt(max(far2, 1e-4)));
							[branch] if (close > 0.0) outside *= OBF2_LampShadow(id, a.xyz + normal * (size - over), float3(0, 0, 0));
							obf2LampSize = size;
						}
						real = true;
					}
#if OBF2_TIER >= 2026
					else if (d.w < -100.0 && obf2LampsBaked + obf2NightRed > 0.5)
					{
						// A lamp of a night level (-2000 - its strength, EnhancedLamps.cpp): the light map has its light, but not the shadow of a soldier. Only where things that move stand in its light
						// the shader works out what it gives, with the formula of the light maps, and further down how much of that these things take away.
						if (d.w > -1999.5) continue;
						float far1 = rsqrt(a.w), straightOn = dot(normal, dir), cone = OBF2_NightCone(d.xyz, b.w, -dir);
						night = min((-2000.0 - d.w) * saturate((far1 - sqrt(distSq)) / max(far1 - 0.5, 0.1)), 1.0) * whole;
						// A little for a side that looks away: a light map is coarse and has light there too
						obf2NightAll += night * max(straightOn, 0.02);
						obf2NightCone += night * max(straightOn, 0.02) * cone;
#if OBF2_REALISM
						obf2NightBumped += night * max(dot(obf2NightBump(), dir), 0.0) * cone;
#endif
						night *= saturate(straightOn) * cone;
						float number = OBF2_FetchLampShadow(id).w;
						if (number < 0.0 || frac(number) < 0.25 || night < 0.004) continue;
						real = true;
						plain = night;
					}
					else if (d.w < -100.0 && OBF2_IsNight())
					{
						night = -1.0;
#ifdef OBF2_LEAF_NIGHT
						amount = leaf;                              // the colour knows how much of the lamp there is
#endif
						amount *= OBF2_NightCone(d.xyz, b.w, -dir);
					}
#else
					else if (obf2LampsBaked > 0.5 && d.w < -100.0) continue;
#endif
					if (obf2LampsBaked > 0.5 && d.w < -0.2 && d.w > -2.0)          // no light of a gun or a vehicle has such a wide cone
					{
						float own = d.w > -0.255 ? 1.0 / 16.0 : 1.0 / 4.0;         // reach of the original lamp against the one here, squared (kReachGlass and kReachOther in EnhancedLamps.cpp)
						float taken = saturate((1.5 * own - distSq * a.w) / (0.4 * own));
						float ahead = dot(worldPos - a.xyz, d.xyz);                // the glass itself, 0.22 to 0.25 m behind the light, keeps its baked light
						if (d.w > -0.255 && ahead > -0.32 && ahead < -0.14 && distSq < 0.9 && dot(normal, d.xyz) > 0.9) taken = 0.0;
#if OBF2_TIER >= 2026
#ifdef OBF2_LAMPBESIDE
						if (d.w < -0.255)
						{
							// The wall that the lamp hangs on keeps its spot. Another surface beside it, the post of the door under the lamp, has red 1 a metre away too, and its light ended there in a line (Sharqi
							// Peninsula, tv_house). There it fades out softly from the lamp on.
							float near1 = saturate(1.25 - 1.25 * distSq);
							obf2LampsHere = max(obf2LampsHere, near1 * lerp(near1 * near1, 1.0, smoothstep(0.3, 0.7, dot(normal, d.xyz))));
						}
#else
						if (d.w < -0.255) obf2LampsHere = max(obf2LampsHere, saturate(1.25 - 1.25 * distSq));
#endif
#endif
						obf2LampsTaken = max(obf2LampsTaken, taken * whole);
					}
				}
				if (!real) plain = b.xyz * amount;
				if (dot(plain + outside, 1.0) <= 0.0) continue;
#ifdef OBF2_CONTACT
				bool front = dot(normal, dir) > 0.03;
#endif
				float faint = max(plain.r, max(plain.g, plain.b)) * (real ? 1.6 : 1.0);
				float open = 0.5;                                     // too weak to be seen: half of it, without a search for its shadow
				bool quick = isBurst && OBF2_LAMPS_CHEAP;
				if (quick) obf2LampSize = 0.0;                          // a sharp shadow, 4 reads: it is over before the eye finds its edge
#if OBF2_TIER >= 2026
				obf2LampOnlyMoving = night > 0.0;
				if (night < 0.0) faint = 1.0;                          // on a soldier or a vehicle always with its shadow, also when it is weak: half of it would make him darker. The original game asks once for each lamp and object, with a ray to
																 // its middle (LightManager::gatherLights), so there the whole soldier goes dark behind a corner. Here each pixel has its own answer
#endif
				[branch] if (faint + unseen >= (quick ? OBF2_BURST_UNSEEN : OBF2_LIGHT_UNSEEN)) { open = OBF2_LAMP_OPEN(id, worldPos, normal, dir); faint = 0.0; }      // last: it reads 4 to 40 texels
#if OBF2_TIER >= 2026
				if (night > 0.0) { obf2NightLost += night - night * open; continue; }
#endif
				unseen += faint;
				plain *= open;
				if (isBurst) burst += plain;
				else if (real) lamps += max(plain, outside);
				else if (isFlash) flash += plain;
				else sum += plain;
#ifdef OBF2_CONTACT
				// Not explosions and shots: they are over before the eye finds the shadow of a kerb, and their sum is bent below.
				if (contact && !isBurst && !isFlash && front)
				{
					float now = real ? -1.0 - id : 1.0 + id, much = dot(plain, 1.0);
					if (much > dot(firstGave, 1.0)) { second = first; secondGave = firstGave; first = now; firstGave = plain; }
					else if (much > dot(secondGave, 1.0)) { second = now; secondGave = plain; }
				}
#endif
			}
		}
	}
#ifdef OBF2_CONTACT
	[branch] if (dot(firstGave, 1.0) > 0.01)                       // less than that nobody sees
	{
		float noise = frac(52.9829189 * frac(dot(floor(pixelXY * 8.0), float2(0.06711056, 0.00583715))));      // temporalAA shifts the picture by parts of a pixel, so each frame gets other numbers
		float least = 0.25 * dot(firstGave, 1.0);
		[loop] for (int k = 0; k < 2; ++k)                               // a loop, not two calls: the ray stands once in the shader
		{
			float3 to = OBF2_FetchLights(3.0 * abs(first) - 2.0).xyz - worldPos;
			float farSq = dot(to, to);
			float3 gone = firstGave * (1.0 - obf2LampContact(worldPos, normal, to * rsqrt(max(farSq, 1e-6)), sqrt(farSq), noise));
			if (first < 0.0) lamps -= gone; else sum -= gone;
			if (dot(secondGave, 1.0) <= least || OBF2_LAMPS_CHEAP) break;      // lampShadowSoft 2: only the strongest lamp
			first = second; firstGave = secondGave; noise = frac(noise + 0.618);
		}
		lamps = max(lamps, 0.0);
		sum = max(sum, 0.0);
	}
#endif
	// Beside a grenade there is a hundred times the light of the sun for a moment. No picture shows that: the light never gets over 4 suns, with its colour kept.
	float bright = max(burst.r, max(burst.g, burst.b));
	if (bright > 1e-4) lamps += burst * (4.0 * (1.0 - exp(-0.25 * bright)) / bright);
	[branch] if (lamps.r > 0.0) sum += obf2LampsShown(lamps);
	// Explosions: peaks of 5 to 9 added up made grass and walls white. Limit * (1 - exp(-x / limit)): unchanged when small, never above the limit. One factor for the three colours keeps the hue.
	float most = max(flash.r, max(flash.g, flash.b));
	return sum + flash * (most > 1e-4 ? OBF2_FLASH_LIMIT * (1.0 - exp(-most / OBF2_FLASH_LIMIT)) / most : 1.0);
}
#endif
