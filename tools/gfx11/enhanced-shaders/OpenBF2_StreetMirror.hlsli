// OpenBF2: windows, roads, sheet iron and vehicles mirror the street, not only the sky (switch openbf2.gfx.enhanced.streetMirror, "2026 realistic", needs skyShine). Own code, the usual method of
// reflections from the picture. Include after OpenBF2_RealLight.hlsli and OpenBF2_ManyLightsApply.hlsli (OBF2ClipToWorld), before OpenBF2_SkyShine.hlsli.
//
// skyShine takes the light of the open sky for everything that a surface mirrors. A road before a house then shines as if the house were not there. Here the mirrored ray is followed through the picture
// of the frame before (openbf2_watersource.fx: the world without water, smoke and the weapon, with the distance of each pixel). Where it meets a wall, a tree or a car, that takes the place of the sky.
// Everything else keeps the sky. So only things that are in the picture show, and nobody sees round a corner.
// A rough surface mirrors a wide part of the street: each pixel and each frame takes another direction, and temporalAA puts them together. Without it there is a fine grain.
//
//   OBF2StreetSource      rgb = the world one frame ago, a = distance along the view in metres
//   OBF2StreetMirror[4]   0..2: rows x, y, w of the camera of that frame, dot(row, float4(world, 1));  3: x = strength (0 = off), y, z = size of the picture, w free;  4: the fog of the map as calcFog has it;  5: its colour, w = least clear part
#ifndef OBF2_STREETMIRROR_HLSLI
#define OBF2_STREETMIRROR_HLSLI

float4 OBF2StreetMirror[6];
texture OBF2StreetSource;
sampler OBF2StreetSampler = sampler_state { Texture = (OBF2StreetSource); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

// Place in the picture (xy) and distance along the view (z) of a point on the ray
float3 obf2StreetAt(float3 start, float3 along, float metres)
{
	float3 c = start + along * metres;
	float w = max(c.z, 0.05);
	return float3(c.x / w * 0.5 + 0.5, 0.5 - c.y / w * 0.5, c.z);
}

// Colour in the picture to light, in the numbers of OBF2RealLight. The colour of the thing itself is not known: 0.35 is taken (plaster, sand, concrete). white = what the picture gives a white, open place.
float3 obf2StreetLight(float3 colour, float white)
{
	const float albedo = 0.35;
	float own = pow(albedo, 1.0 / 2.2) * white;
	return albedo * pow(max(colour, 0.0) / own, 1.0 / max(OBF2RealLight[2].y, 0.4));
}

// place = the surface, view = direction from the camera to it, n = its normal, all in the world. rough = roughness, noise = two numbers 0..1, white see above.
// rgb = light that comes from the street, a = share of it, 0 = nothing known, the sky counts.
float4 OBF2_Street(float3 place, float3 view, float3 n, float rough, float2 noise, float white)
{
	// Another small mirror for each pixel, spread as the roughness asks (GGX lobe)
	float a = rough * rough, turn = 6.2832 * noise.x, tilt = a * sqrt(noise.y / max(1.0 + (a * a - 1.0) * noise.y, 1e-3)) * 0.7;
	float3 side = normalize(abs(n.y) > 0.9 ? cross(n, float3(1, 0, 0)) : cross(n, float3(0, 1, 0))), other = cross(n, side);
	float3 small = normalize(n + (side * cos(turn) + other * sin(turn)) * tilt);
	float3 dir = reflect(view, small);
	dir = normalize(dir + n * max(0.02 - dot(dir, n), 0.0));                 // never into the surface

	place += n * 0.03;
	float3 start = float3(dot(OBF2StreetMirror[0], float4(place, 1)), dot(OBF2StreetMirror[1], float4(place, 1)), dot(OBF2StreetMirror[2], float4(place, 1)));
	float3 along = float3(dot(OBF2StreetMirror[0].xyz, dir), dot(OBF2StreetMirror[1].xyz, dir), dot(OBF2StreetMirror[2].xyz, dir));
	float before = 0.0, metres = 0.18 * (1.0 + 0.4 * frac(noise.x * 7.0 + noise.y)), hit = 0.0;
	float3 at = float3(0, 0, 0);
	[loop] for (int i = 0; i < OBF2_STREET_STEPS; ++i)
	{
		at = obf2StreetAt(start, along, metres);
		if (at.z < 0.1 || any(abs(at.xy - 0.5) > 0.5)) break;                 // left the picture
		float behind = at.z - tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0)).a;
		if (behind > 0.01 * at.z)
		{
			// A real hit only when the ray was before it one step ago. Things have no known thickness: allow the way of one step and half a metre.
			hit = behind < (metres - before) * max(abs(along.z), 0.25) + 0.5 ? 1.0 : 0.0;
			if (hit > 0.0) break;
		}
		before = metres;
		metres *= OBF2_STREET_GROW;
	}
	if (hit < 0.5) return float4(0, 0, 0, 0);
	float low = before, high = metres;
	[loop] for (int k = 0; k < 4; ++k)                                       // halve the last step
	{
		float middle = 0.5 * (low + high);
		at = obf2StreetAt(start, along, middle);
		if (at.z > 1.01 * tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0)).a) high = middle; else low = middle;
	}
	at = obf2StreetAt(start, along, high);
	float4 found = tex2Dlod(OBF2StreetSampler, float4(at.xy, 0, 0));
	// The picture holds the fog up to the thing, and the surface gets the fog up to the surface after this. That part is taken out here, or it would count twice and pass for light.
	float2 fog = start.z * OBF2StreetMirror[4].xy + OBF2StreetMirror[4].zw;
	float clear = max(saturate(max(fog.y, OBF2StreetMirror[5].w) - fog.x * fog.x * fog.x), 0.25);
	found.rgb = max((found.rgb - OBF2StreetMirror[5].rgb * (1.0 - clear)) / clear, 0.0);
	// Soft end at the sides of the picture and far away, where the picture is more fog than thing
	float2 edge = saturate((0.5 - abs(at.xy - 0.5)) * float2(10.0, 8.0));
	float sure = edge.x * edge.y * saturate(1.5 - abs(at.z - found.a) / (0.5 + 0.02 * found.a)) * saturate(2.0 - high / 40.0);
	return float4(obf2StreetLight(found.rgb, white), sure * OBF2StreetMirror[3].x);
}

// Two numbers 0..1, others for each pixel. The small shift of the picture that temporalAA uses gives new ones in each frame.
float2 obf2StreetNoise(float4 clip)
{
	float2 pixel = floor(clip.xy / clip.w * 4096.0);
	return frac(52.9829189 * frac(float2(dot(pixel, float2(0.06711056, 0.00583715)), dot(pixel, float2(0.00583715, 0.06711056)) + 0.37)));
}
#endif
