// OpenBF2: windows, roads, sheet iron and vehicles mirror the street, not only the sky (switch openbf2.gfx.enhanced.streetMirror, "2026 realistic", needs skyShine). Own code, the usual method of
// reflections from the picture. Include after OpenBF2_RealLight.hlsli and OpenBF2_ManyLightsApply.hlsli (OBF2ClipToWorld), before OpenBF2_SkyShine.hlsli.
//
// skyShine takes the light of the open sky for everything that a surface mirrors. A road before a house then shines as if the house were not there. Here the mirrored ray is followed through the picture
// of the frame before (openbf2_watersource.fx: the world without water, smoke and the weapon, with the distance of each pixel). Where it meets a wall, a tree or a car, that takes the place of the sky.
// Everything else keeps the sky. So only things that are in the picture show, and nobody sees round a corner.
// A rough surface mirrors a wide part of the street: each pixel and each frame takes another direction and a small spot round the hit. Each block of 2 x 2 pixels takes the mean of its four, and temporalAA puts the frames together.
//
// The way of the ray is cut in steps of the PICTURE, not of metres: the first one is a texel and a half, each one a quarter longer, up to a fortieth of the picture. So a thing that touches a floor is mirrored right from its foot, and a
// lamp post far away is not stepped over. (Before: the first step was 18 cm, and at 20 m a step was 7 m.)
// The picture and the rows of its camera: OpenBF2_ScreenPicture.hlsli.
#ifndef OBF2_STREETMIRROR_HLSLI
#define OBF2_STREETMIRROR_HLSLI
#include "shaders/OpenBF2_ScreenPicture.hlsli"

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
	// Switch mirrorDetail: half the steps, each longer, and no spot of four texels. At the cheapest level dull surfaces do not look at the street at all: they keep the sky and the pictures of the level
	const float cheaper = OBF2StreetMirror[6].x;
	[branch] if (cheaper > 1.5 && rough > OBF2_STREET_CLEAN) return float4(0, 0, 0, 0);
	// Another small mirror for each pixel, spread as the roughness asks (GGX lobe). Window glass is flat: one direction and one way of steps for all its pixels, or the few far directions of the lobe lie on it like powder
	float grain = smoothstep(0.1, 0.2, rough);
	float a = rough * rough, turn = 6.2832 * noise.x, tilt = grain * a * sqrt(noise.y / max(1.0 + (a * a - 1.0) * noise.y, 1e-3)) * 0.7;
	float3 side = normalize(abs(n.y) > 0.9 ? cross(n, float3(1, 0, 0)) : cross(n, float3(0, 1, 0))), other = cross(n, side);
	float3 small = normalize(n + (side * cos(turn) + other * sin(turn)) * tilt);
	float3 dir = reflect(view, small);
	dir = normalize(dir + n * max(0.02 - dot(dir, n), 0.0));                 // never into the surface

	float3 start = obf2PictureClip(place), along = obf2PictureWay(dir);
	// A ray that comes back to the camera meets things whose other side is in the picture. The sky and the pictures of the level know that side better
	float ahead = saturate((along.z + 0.7) * 2.5);
	if (start.z < 0.05 || ahead <= 0.0) return float4(0, 0, 0, 0);
	float2 size = OBF2StreetMirror[3].yz;
	float texel = 2.0 * start.z / (length(OBF2StreetMirror[0].xyz) * size.x);                       // metres that a texel covers here
	start = obf2PictureClip(place + n * (0.01 + texel));

	// The end of the ray: OBF2_STREET_REACH metres away, or just before the camera when it comes back
	float reach = OBF2_STREET_REACH;
	if (along.z < 0.0) reach = min(reach, (start.z - 0.1) / -along.z * 0.98);
	float3 last = start + along * reach;
	float2 from = obf2PictureAt(start), to = obf2PictureAt(last);
	float pixels = max(length((to - from) * size), 1.0);
	// On the line in the picture 1 / distance grows evenly. s = 0..1 along that line
	float2 turns = float2(1.0 / start.z, 1.0 / last.z);
	float step1 = OBF2_STREET_FIRST / pixels * lerp(1.0, 0.7 + 0.6 * frac(noise.x * 7.0 + noise.y), grain), s = step1, before = 0.0, hit = 0.0, zBefore = start.z, z = start.z, widest = OBF2_STREET_WIDEST * size.x / pixels * exp2(sign(cheaper));
	float2 at = from;
	const int steps = cheaper > 0.5 ? OBF2_STREET_STEPS / 2 : cheaper < -0.5 ? OBF2_STREET_STEPS * 2 : OBF2_STREET_STEPS;
	const float grow = cheaper > 0.5 ? OBF2_STREET_GROW * OBF2_STREET_GROW : cheaper < -0.5 ? sqrt(OBF2_STREET_GROW) : OBF2_STREET_GROW;
	[loop] for (int i = 0; i < steps; ++i)
	{
		s = min(s, 1.0);
		at = lerp(from, to, s);
		if (any(abs(at - 0.5) > 0.5)) break;                                  // left the picture
		z = 1.0 / lerp(turns.x, turns.y, s);
		float there = tex2Dlod(OBF2StreetSampler, float4(at, 0, 0)).a;
		// The ray goes behind the thing in this step, and it was before it, or not far behind it, one step ago. Things have no known thickness: OBF2_STREET_THICK.
		if (max(z, zBefore) > there * 1.002 + 0.01 && min(z, zBefore) < there + OBF2_STREET_THICK + 0.01 * there) { hit = 1.0; break; }
		if (s >= 1.0) break;
		zBefore = z;
		before = s;
		step1 = min(step1 * grow, widest);
		s += step1;
	}
	if (hit < 0.5) return float4(0, 0, 0, 0);
	float low = before, high = s;
	[loop] for (int k = 0; k < 5; ++k)                                       // halve the last step
	{
		float middle = 0.5 * (low + high);
		at = lerp(from, to, middle);
		z = 1.0 / lerp(turns.x, turns.y, middle);
		if (z > 1.002 * tex2Dlod(OBF2StreetSampler, float4(at, 0, 0)).a + 0.01) high = middle; else low = middle;
	}
	at = lerp(from, to, high);
	z = 1.0 / lerp(turns.x, turns.y, high);
	float4 found = tex2Dlod(OBF2StreetSampler, float4(at, 0, 0));
	// Metres from the surface to what it mirrors. Along the line in the picture they do not grow evenly, but z does along the ray
	float metres = abs(along.z) > 0.02 ? (z - start.z) / along.z : length(float2((at.x * 2.0 - 1.0) * z - start.x, (1.0 - at.y * 2.0) * z - start.y)) / max(length(along.xy), 0.02);
	metres = clamp(metres, 0.0, reach);

	// The four texels round the hit. They smooth the texels of a clean mirror, and they say how the thing lies: the ray must meet the side that the camera sees. The normal of the thing has the same sign with the ray and with the look of the camera then.
	// The picture and the places here are stretched in x and y alike for both, so the sign holds. Only for rays that go sideways or back: leaves lie in all directions, and what is met from the front needs no question
	float2 corner = (floor(at * size - 0.5) + 0.5) / size, part = saturate((at - corner) * size), next = 1.0 / size;
	float4 q0 = tex2Dlod(OBF2StreetSampler, float4(corner, 0, 0)), q1 = tex2Dlod(OBF2StreetSampler, float4(corner + float2(next.x, 0), 0, 0));
	float4 q2 = tex2Dlod(OBF2StreetSampler, float4(corner + float2(0, next.y), 0, 0)), q3 = tex2Dlod(OBF2StreetSampler, float4(corner + next, 0, 0));
	float2 c0 = corner * float2(2, -2) + float2(-1, 1), c1 = (corner + next) * float2(2, -2) + float2(-1, 1);
	float3 p0 = float3(c0, 1) * q0.a, p1 = float3(c1.x, c0.y, 1) * q1.a, p2 = float3(c0.x, c1.y, 1) * q2.a, p3 = float3(c1, 1) * q3.a;
	float3 across = abs(q1.a - q0.a) < abs(q3.a - q2.a) ? p1 - p0 : p3 - p2, down = abs(q2.a - q0.a) < abs(q3.a - q1.a) ? p2 - p0 : p3 - p1;
	float3 lies = cross(across, down), look = float3(at * float2(2, -2) + float2(-1, 1), 1);
	float front = dot(lies, along) * sign(dot(lies, look)) / max(length(lies) * length(along), 1e-9);
	ahead *= lerp(saturate(front * 10.0), 1.0, saturate(along.z * 4.0 - 1.0));
	if (ahead <= 0.0) return float4(0, 0, 0, 0);
	if (grain < 1.0)
	{
		float4 share = float4((1.0 - part.x) * (1.0 - part.y), part.x * (1.0 - part.y), (1.0 - part.x) * part.y, part.x * part.y);
		share *= saturate(2.0 - abs(float4(q0.a, q1.a, q2.a, q3.a) - found.a) / (0.3 + 0.05 * found.a));
		found.rgb = lerp((q0.rgb * share.x + q1.rgb * share.y + q2.rgb * share.z + q3.rgb * share.w + found.rgb * 1e-3) / (dot(share, 1.0) + 1e-3), found.rgb, grain);
	}

	// A rough surface sees a round spot of the thing, not one point. Four more texels of the spot, only those that lie at the same distance: that is most of the grain gone without a frame more.
	float spot = min(a * metres * length(OBF2StreetMirror[0].xyz) * size.x * 0.5 * 0.5 / max(z, 0.1), 12.0);
	[branch] if (spot > 0.7 && cheaper < 0.5)
	{
		float weight = 1.0;
		float2 way = float2(cos(turn * 3.0), sin(turn * 3.0)) * spot;
		[loop] for (int j = 0; j < 4; ++j)
		{
			float4 more = tex2Dlod(OBF2StreetSampler, float4(at + (j < 2 ? way : float2(-way.y, way.x)) * (j == 0 || j == 2 ? 1.0 : -0.6) / size, 0, 0));
			float same = saturate(2.0 - abs(more.a - found.a) / (0.3 + 0.05 * found.a));
			found.rgb += more.rgb * same;
			weight += same;
		}
		found.rgb /= weight;
	}
	// The picture holds the fog up to the thing, and the surface gets the fog up to the surface after this. That part is taken out here, or it would count twice and pass for light.
	float2 fog = start.z * OBF2StreetMirror[4].xy + OBF2StreetMirror[4].zw;
	float clear = max(saturate(max(fog.y, OBF2StreetMirror[5].w) - fog.x * fog.x * fog.x), 0.25);
	found.rgb = max((found.rgb - OBF2StreetMirror[5].rgb * (1.0 - clear)) / clear, 0.0);
	// Soft end at the sides of the picture and far away, where the picture is more fog than thing
	float2 edge = saturate((0.5 - abs(at - 0.5)) * float2(10.0, 8.0));
	float sure = ahead * edge.x * edge.y * saturate(1.5 - abs(z - found.a) / (0.3 + 0.02 * found.a)) * saturate(2.0 - metres / 40.0);
	return float4(obf2StreetLight(found.rgb, white), sure * OBF2StreetMirror[3].x);
}

// One direction for each pixel is grain on a rough surface: temporalAA shifts the picture to eight places only, so eight directions are all that a pixel in a still view ever gets, and the paint of a dark nose or the rim of a
// canopy looked like sand. So the four pixels that a graphics card always draws together (2 x 2) share their work: obf2StreetNoise gives them four directions that are spread evenly, and obf2StreetMean
// gives each of them the mean. That is four times as many directions for the price of one. Both ask the neighbours, so they may not stand in a branch.

// Where the pixel stands in its block of 2 x 2: -0.5 or 0.5 for x and y, the way to the middle in steps of ddx_fine and ddy_fine. For any number r the middle between two neighbours a and b is
// (b * b - a * a) / 2 = middle * (b - a). frac keeps enough digits; that it jumps does no harm.
float2 obf2BlockSide(float4 clip)
{
	float2 r = frac(clip.xy / clip.w * 64.0);
	return float2(r.x * ddx_fine(r.x) < 0.5 * ddx_fine(r.x * r.x) ? 0.5 : -0.5, r.y * ddy_fine(r.y) < 0.5 * ddy_fine(r.y * r.y) ? 0.5 : -0.5);
}

// Two numbers 0..1, others for each pixel. The small shift of the picture that temporalAA uses gives new ones in each frame.
float2 obf2StreetNoise(float4 clip)
{
	float2 at = clip.xy / clip.w, side = obf2BlockSide(clip), second = 0.5 - side;       // second = 0 or 1
	float2 block = floor((at + side * float2(ddx_fine(at.x), ddy_fine(at.y))) * 4096.0);
	float2 noise = frac(52.9829189 * frac(float2(dot(block, float2(0.06711056, 0.00583715)), dot(block, float2(0.00583715, 0.06711056)) + 0.37)));
	return float2(frac(noise.x + 0.5 * abs(second.x - second.y) + 0.25 * second.y), 0.25 * (noise.y + second.x + 2.0 * second.y));
}

// The mean of the block. side = obf2BlockSide
float4 obf2BlockMean(float4 v, float2 side)
{
	v += side.x * ddx_fine(v);
	return v + side.y * ddy_fine(v);
}

// street = what OBF2_Street found, a = its share. A clean mirror keeps its own pixel.
float4 obf2StreetMean(float4 clip, float4 street, float rough)
{
	float4 mean = max(obf2BlockMean(float4(street.rgb * street.a, street.a), obf2BlockSide(clip)), 0.0);
	return lerp(street, float4(mean.rgb / max(mean.a, 1e-4), mean.a), smoothstep(0.15, OBF2_STREET_CLEAN, rough));
}
#endif
