// OpenBF2: puddles and mud (switch openbf2.gfx.enhanced.wetGround, off by default). Own code. [CHOSEN, not recovered] For the ground layers with an environment map (Hi_PS_FullDetailWithEnvMap), tier 2020 and up.
//
// The makers of the game gave a few layers of the ground an environment map, and the alpha of the detail texture says where it shows: in the puddles. There the original game mixes in the same share of the map
// from every side, and the puddle itself is painted grey. So it looks like light paint. Water does something else: seen from above one looks through it at dark mud, at a flat angle it is a mirror.
//   * In a puddle the painted grey goes away, the mud under the water is dark, and the surface mirrors with the angle (Schlick).
//   * It mirrors what the picture of the frame before shows there: clouds, houses, trees, vehicles. So only things that are in the picture show, and nobody sees round a corner.
//   * The mud round a puddle is wet: darker, with a weak shine at a flat angle.
// Only layers with an environment map and a mask in the alpha of their texture get this (mud, swamp, spilled oil), so dry ground does not change.
//
//   OBF2GroundLook.w = strength      OBF2StreetSource, OBF2StreetMirror: see OpenBF2_ScreenPicture.hlsli
#ifndef OBF2_WETGROUND_HLSLI
#define OBF2_WETGROUND_HLSLI

#include "shaders/OpenBF2_ScreenPicture.hlsli"

float3 obf2WetAt(float3 start, float3 along, float metres)
{
	float3 c = start + along * metres;
	float w = max(c.z, 0.05);
	return float3(c.x / w * 0.5 + 0.5, 0.5 - c.y / w * 0.5, c.z);
}

// Colour that a level surface at `place` mirrors, as the picture shows it. dir = the mirrored direction, length 1. sky = colour for everything that is not known. near = colour of a wall that the pictures of the
// level know there (switch localMirror), a = how sure. All with the fog of the place.
float3 obf2WetMirror(float3 place, float3 dir, float3 sky, float4 near)
{
	float3 colour = lerp(sky, near.rgb, near.a);
	[branch] if (OBF2StreetMirror[3].y > 0.0)
	{
		place.y += 0.02;
		float3 start = float3(dot(OBF2StreetMirror[0], float4(place, 1)), dot(OBF2StreetMirror[1], float4(place, 1)), dot(OBF2StreetMirror[2], float4(place, 1)));
		float3 along = float3(dot(OBF2StreetMirror[0].xyz, dir), dot(OBF2StreetMirror[1].xyz, dir), dot(OBF2StreetMirror[2].xyz, dir));
		// The sky and all that is far away: the place where the ray leaves for. At the edge of the picture the last clouds go on.
		float2 away = clamp(float2(along.x, -along.y) / max(along.z, 0.02) * 0.5 + 0.5, 0.02, 0.98);
		// A blade of grass that stands before that place says nothing about it. The sky colour came in there, and pale upright lines lay in the rice fields of Songhua. So look past it to both sides too.
		float4 seen = float4(0, 0, 0, 0);
		float sure = 0.0;
		[unroll] for (int side = 0; side < 5; ++side)
		{
			float4 there = tex2Dlod(OBF2StreetSampler, float4(clamp(away.x + (side == 0 ? 0.0 : side == 1 ? -0.008 : side == 2 ? 0.008 : side == 3 ? -0.024 : 0.024), 0.02, 0.98), away.y, 0, 0));
			float knows = saturate(there.a / 40.0 - 1.0), use = knows * (1.0 - sure);
			seen += there * use;
			sure += use;
		}
		seen /= max(sure, 1e-3);
		sure *= saturate(along.z * 6.0);
		colour = lerp(lerp(sky, seen.rgb, sure), near.rgb, near.a * (1.0 - sure * saturate(4.0 - seen.a / 1000.0)));      // the sky behind a roof that is not in the picture must not show
		// Things that stand near
		float before = 0.0, metres = 0.15, hit = 0.0;
		float3 at = float3(0, 0, 0);
		[loop] for (int i = 0; i < OBF2_WET_STEPS; ++i)
		{
			at = obf2WetAt(start, along, metres);
			if (at.z < 0.1 || any(abs(at.xy - 0.5) > 0.5)) break;             // left the picture
			float behind = at.z - tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0)).a;
			if (behind > 0.01 * at.z)
			{
				hit = behind < (metres - before) * max(abs(along.z), 0.25) + 0.5 ? 1.0 : 0.0;      // things have no known thickness: allow the way of one step and half a metre
				if (hit > 0.0) break;
			}
			before = metres;
			metres *= 1.35;
		}
		[branch] if (hit > 0.5)
		{
			float low = before, high = metres;
			[loop] for (int k = 0; k < 4; ++k)                               // halve the last step
			{
				float middle = 0.5 * (low + high);
				at = obf2WetAt(start, along, middle);
				if (at.z > 1.01 * tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0)).a) high = middle; else low = middle;
			}
			at = obf2WetAt(start, along, high);
			float4 found = tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0));
			float2 edge = saturate((0.5 - abs(at.xy - 0.5)) * float2(10.0, 8.0));
			colour = lerp(colour, found.rgb, edge.x * edge.y * saturate(1.5 - abs(at.z - found.a) / (0.5 + 0.02 * found.a)));
		}
	}
	return colour;
}

// How much of a pixel is water (x) and how wet the ground is (y). alpha = of the detail texture here, wide = the same, a few steps smaller, so that it reaches past the edge of the puddle.
float2 obf2WetMask(float alpha, float wide)
{
	float water = smoothstep(OBF2_WET_FROM, OBF2_WET_TO, alpha);
	return float2(water, max(water, lerp(OBF2_WET_MUD, 1.0, smoothstep(0.0, OBF2_WET_TO, wide)))) * OBF2GroundLook.w;
}

// shown = the lit ground as the picture shows it, before the fog. mask of obf2WetMask. toEye: length 1. sky = what shows where nothing is known. near see obf2WetMirror, but without fog. fog = its colour, clear = share that the
// fog of this place leaves: the shader puts the fog over the result, and the picture that is mirrored has fog in it already. So take that much out first, or a far puddle was a white spot.
float3 obf2WetColour(float3 shown, float2 mask, float3 place, float3 toEye, float3 sky, float4 near, float3 fog, float clear)
{
	float flat = 1.0 - saturate(toEye.y), part = flat * flat;
	part = 0.02 + 0.98 * part * part * flat;                                 // Schlick, water
	part *= lerp(OBF2_WET_MUD_SHINE * mask.y, 1.0, mask.x);                  // grains of mud break the mirror
	shown *= lerp(1.0, OBF2_SHORE_DARK, mask.y * (1.0 - mask.x));            // in the puddle the colour of the mud is set before the light
	part = max(part - 0.004, 0.0) / 0.996;                                   // no step where the mirror begins
	[branch] if (part > 0.0)
	{
		float3 mirrored = obf2WetMirror(place, normalize(float3(-toEye.x, max(toEye.y, 0.01), -toEye.z)), lerp(fog, sky, clear), float4(lerp(fog, near.rgb, clear), near.a));
		mirrored = max(mirrored - fog * (1.0 - clear), 0.0) / max(clear, 0.2);
		shown = pow(lerp(pow(max(shown, 1e-4), 2.2), pow(max(mirrored, 1e-4), 2.2), part), 1.0 / 2.2);      // light adds up in light, not in the numbers of the picture
	}
	return shown;
}
#endif
