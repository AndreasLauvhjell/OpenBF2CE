// OpenBF2: lamps, muzzle flashes, fires and explosions light the air round them ("2026 realistic", switches manyLights, volumetricFog and lampFog). Own code.
// Used by openbf2_fogvolume.fx for the scene and by the water, which is drawn later: else a glow would end at the shore. Include after OpenBF2_FogLight.hlsli, inside `#if OBF2_REALISM && OBF2_SM5`.
//
// The light list is that of the surfaces (OpenBF2_ManyLightsTex.hlsli), with the same tiles: a tile knows all lights whose reach touches its pixels, and outside the reach nothing glows.
// For each light the sum along the way from the camera to the surface is a closed formula, so there are no steps, no noise and no pattern:
//   light = colour * air per metre * sum of (falloff * phase) along the way
// Falloff: C / (d^2 + C) with C = 0.25, d = distance in parts of the range, the core of lightFalloff 1. Phase: droplets throw more light on than back, the first three terms of Henyey-Greenstein with
// g = 0.5. So a lamp in fog has a bright middle and a wide soft edge, and a lamp behind the player's back lights little. The soft end at the range is a factor fitted to the full sum:
// at most 8 % off from the lamp out to 0.35 of the range, about 0.04 absolute further out (lampair, plain sum of 1500 steps).
//
// How much air: the fog of the map. A map with complete fog at 400 m has 3.9 / 400 = 0.01 per metre (sight of 400 m by the usual definition, 2 % contrast), a clear map much less, plus its dust.
// So this never adds fog, only light, and nobody sees less or farther. The light stops at the surface: a soldier in front of a lamp has less lit air before him than the wall behind.
// [CHOSEN]: walls stop the light of a lamp in the air only with lampShadow, and never on a night level (obf2NightLampAlong), and a light closer than 5 m counts less: the flash of the own weapon must not blind.
#ifndef OBF2_LAMPAIR_HLSLI
#define OBF2_LAMPAIR_HLSLI

#include "shaders/OpenBF2_ManyLightsTex.hlsli"

bool OBF2_LampAirOn() { return OBF2ManyLightsParams.x > 1.5; }            // 1 = lights on surfaces only, 2 = in the air too

// Sum of falloff * phase along a part of a ray. h = distance of the ray from the lamp, from..to = way along the ray, 0 = the place nearest to the lamp; all in parts of the range.
float obf2LampAlong(float h, float from, float to)
{
	float q = rsqrt(h * h + 0.25);
	float even = 0.25 * q * (atan(to * q) - atan(from * q));
	float ahead = 0.5 * (atan(2.0 * sqrt(h * h + from * from)) - atan(2.0 * sqrt(h * h + to * to)));      // light that goes on towards the camera counts more than light that goes back
	float k = 1.0 / max(h, 1e-3);
	float line2 = even * (1.0 + 4.0 * h * h) - h * (atan(to * k) - atan(from * k));
	float end = 1.0 - h * h * h * h;
	return max(0.885 * end * end * (1.0 - 0.5 * h) * (0.375 * even + 1.5 * ahead + 1.875 * line2), 0.0);
}

// A lamp of a night level. No shadow picture is asked: with this light alone in the air every edge of such a picture stood in the sky as a dark arc or cone, also with 8 places along the way
// (pictures of 2026-12-27). Instead the light lies close round the lamp, as real light does (1 / d^2, soft inside 0.07 of the range), so little of it passes a wall: a wall 3 m before a street lamp shows a tenth of its
// glow. The same all round. Nothing here has an edge. h, from, to as above.
float obf2NightLampAlong(float h, float from, float to)
{
	float q = rsqrt(h * h + 0.005), end = 1.0 - h * h;
	return OBF2_NIGHT_LAMP_AIR * 0.005 * q * (atan(to * q) - atan(from * q)) * end * end;
}

// A lamp is seen from afar (switch lampSeen). A thing in the fog sends little light, a lamp a lot, so in real fog the lamp is still seen where the wall beside it is not. Two parts, only for lamps of a night level:
//   its glow gets the fog of a place nearer by, so it ends OBF2Night[4].x times as far away as everything else;
//   its bulb or glass is a small bright point, at least one pixel wide. It has the shape of the housing: nothing over a street lamp, nothing behind a flood light.
//     Only for a lamp that stands at the glass of its mesh.
// Walls hide it. For soldiers and vehicles in the fog see lampEnd in openbf2_fogvolume.fx (switch lampSilhouettes).
static float3 obf2LampPoint = float3(0.0, 0.0, 0.0);
#define OBF2_LAMP_POINT 0.10             // radius of the glass, metres
#define OBF2_LAMP_DEEP 0.35              // metres: the place of a lamp lies this much inside its glass at most

// camera = its place in the world, direction = unit vector to the pixel, metres = distance of the surface, pixel = place in the picture, in pixels of the view as the list counts them (OBF2ManyLightsParams.yz; the picture itself can be smaller, see temporalScale). fog, least = FogRange and FogColor.w of the engine (calcFog),
// alongView = part of a metre along the ray that counts as distance along the view, dust = optical depth per metre. Result: light on the scale of OpenBF2_FogLight.hlsli.
float3 OBF2_LampsInAir(float3 camera, float3 direction, float metres, float2 pixel, float4 fog, float least, float alongView, float dust)
{
	float4 head = OBF2_FetchLights(0);                               // tilesX, tilesY, tilePixels, lightCount
	if (head.w < 0.5) return float3(0, 0, 0);
	float2 tile = min(floor(pixel / head.z), head.xy - 1.0);
	float tileIndex = tile.y * head.x + tile.x;
	float air = min(3.9 * fog.x / max(1.0 - fog.z, 1e-3), 0.02) + dust;
	float3 sum = float3(0, 0, 0);
	const float seen = OBF2_NIGHT_NUMBER(4).x >= 1.0 ? 1.0 / OBF2Night[4].x : 1.0;
	const bool points = OBF2_NIGHT_NUMBER(4).x >= 1.0;
	obf2LampPoint = float3(0.0, 0.0, 0.0);
	const int texelCount = (int)ceil(head.w * (1.0 / 64.0));
	[loop] for (int chunk4 = 0; chunk4 < texelCount; ++chunk4)       // as in OBF2_ManyLightsDiffuseEx
	{
		float4 chunks = OBF2_FetchMasks(tileIndex, chunk4);
		[loop] for (int c = 0; c < 4; ++c, chunks = chunks.yzwx)
		{
			float firstLight = (chunk4 * 4 + c) * 16.0;
			uint bits = firstLight < head.w ? (uint)chunks.x : 0u;
			[loop] while (bits != 0)
			{
				uint bit = firstbitlow(bits);
				bits &= bits - 1;
				float id = firstLight + bit;
				if (id >= head.w) continue;
				float base = 1.0 + 3.0 * id;
				float4 a = OBF2_FetchLights(base);                   // position, 1 / range^2 (negative = flash of an effect)
				float3 to = a.xyz - camera;
				float nearest = dot(to, direction), scale = sqrt(abs(a.w));                      // metres along the ray to the place nearest to the lamp
				float h2 = max(dot(to, to) - nearest * nearest, 0.0) * abs(a.w);
				if (h2 >= 1.0) continue;                             // the ray passes outside the reach
				float reach = sqrt(1.0 - h2);
				float from = max(-nearest * scale, -reach), end = min((metres - nearest) * scale, reach);
				if (end <= from) continue;                           // the reach begins behind the surface, or lies behind the camera
				float4 b = OBF2_FetchLights(base + 1.0);             // colour * intensity, spotScale
				float place = clamp(nearest, 0.0, metres);           // the brightest place on the way
				float amount = obf2LampAlong(sqrt(h2), from, end) / scale;
				bool atNight = false;
				float farther = 1.0;
				if (b.w > 0.0)
				{
					float4 d = OBF2_FetchLights(base + 2.0);          // spot axis, cos of the outer half angle
					if (d.w < -1400.0 && d.w > -1999.5) continue;      // the second copy of a lamp of a night level (EnhancedLamps.cpp)
					atNight = d.w < -1999.5;
					if (atNight)
					{
						amount = obf2NightLampAlong(sqrt(h2), from, end) / scale;
						b.rgb *= rsqrt(max(max(b.r, max(b.g, b.b)), 1.0));      // the levels have lamps of 0.5 to 6: the root, else the air of Devils Perch is grey everywhere
						// The housing. Right at the lamp the air has light from all of its glass, so the middle of the glow has half of it on either side.
						float whole = max(length(d.xyz), 1e-3), off = sqrt(h2) / scale;
						d.xyz /= whole;
						amount *= lerp(0.5, OBF2_NightCone(d.xyz, b.w, normalize(direction * place - to)), off / (off + 0.4));
						farther = seen;
						[branch] if (points && b.w > 1000.0 && nearest > 0.0 && metres > nearest - OBF2_LAMP_DEEP)
						{
							float wide = OBF2_LAMP_POINT + 0.8 * nearest / OBF2ManyLightsParams.z, w = nearest * alongView * farther;      // a pixel is about 1 / height of the distance wide
							float2 f = w * fog.xy + fog.zw;
							obf2LampPoint += b.rgb / max(max(b.r, max(b.g, b.b)), 1e-3) * (whole * saturate(max(f.y, least) - f.x * f.x * f.x) * exp(-off * off / (wide * wide)) * OBF2_NightCone(d.xyz, b.w, -direction));
						}
						b.w = 1.0; d = float4(0.0, 0.0, 0.0, -2000.0);          // done: nothing for the lines below
					}
					if (d.w < -2.0 && d.w > -100.0)                   // a flame: b is light already, and the length of d says how big it is. From afar as much as its light on surfaces
					{
						amount *= min(4.0 * length(d.xyz) * abs(a.w), 1.0);
						b.rgb = b.rgb < 1.0 ? pow(max(b.rgb, 0.0), 1.0 / 2.2) : b.rgb;
						d.xyz = float3(0.0, 0.0, 0.0);
					}
					amount *= saturate((dot(normalize(direction * place - to), d.xyz / max(length(d.xyz), 1e-3)) - d.w) * b.w);
				}
				float2 v = place * alongView * farther * fog.xy + fog.zw;       // calcFog: the fog between the lamp and the camera
				amount *= saturate(max(v.y, least) - v.x * v.x * v.x) * smoothstep(1.0, 5.0, length(to));
				if (amount <= 0.0) continue;
				[branch] if (!atNight) amount *= OBF2_LampShadow(id, camera + direction * place, 0.0);      // at the brightest place only
				sum += (b.rgb < 1.0 ? pow(max(b.rgb, 0.0), 2.2) : b.rgb) * amount;
			}
		}
	}
	return sum * (0.15 * OBF2_LAMP_AIR * air);                       // 0.6 = a white wall under light 1 on the scale of the fog light; a quarter of that, because the air throws it to all sides
}

// Only light is added, on the scale of light, with a soft limit: bright day hides the glow of a lamp, a dark street shows it.
float3 OBF2_LampAirOnScreen(float3 picture, float3 light)
{
	picture = max(picture, picture + (1.0 - picture) * saturate(OBF2_LAMP_POINT_LIGHT * obf2LampPoint));      // the point covers what lies behind it
	if (OBF2_NIGHT_NUMBER(4).w > 0.5) picture += 40.0 * obf2LampPoint;      // goggles on: the tube has to know a lamp from a wall in its light (openbf2_nightvision.fx), and it cuts the light off itself
	if (max(light.r, max(light.g, light.b)) < 1e-5) return picture;
	float3 before = obf2FogCurveBack(picture);
	float3 more = max(obf2FogCurve(before + light) - clamp(picture, 1e-3, 0.99), 0.0);
	return picture + OBF2_LAMP_AIR_MOST * (1.0 - exp(-more / OBF2_LAMP_AIR_MOST));
}
#endif
