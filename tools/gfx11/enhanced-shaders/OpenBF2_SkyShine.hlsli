// OpenBF2: the sky shows in roads, metal, windows, walls, vehicles and weapons, most of all at a flat angle (switch openbf2.gfx.pimped.skyShine, "2026 realistic", needs realLight). Own code, text book formulas
// (GGX, Smith, Schlick). Include after OpenBF2_RealLight.hlsli and OpenBF2_ManyLightsApply.hlsli, inside `#if OBF2_REALISM && OBF2_SM5`.
//
// Every surface mirrors a part of the light at a flat angle, also a rough one: asphalt far down the road is lighter than at your feet, and the sheet iron of a roof gets a grey sheen. The original
// game has nothing of this, so all things look like paper. The colour of a texture already holds what a surface mirrors when you look straight at it. So only the part that grows with the angle is added:
//     part = exp(0.628 - 4.296 r + 0.253 r^2 - n (6.346 - 2.385 r))       r = roughness, n = normal . direction to the eye
// It is fitted to our own sum over the GGX lobe, within 0.02 for r above 0.45, and it goes towards 0 at a straight look.
// What is mirrored: the light of the sky of the level, and below the horizon the sunlit ground. Where the light map sees no sky, nothing shines.
//
//   OBF2RealLight[4].w = strength (skyShine), 0 = off
#ifndef OBF2_SKYSHINE_HLSLI
#define OBF2_SKYSHINE_HLSLI

// Direction from the camera to the surface, in the world. clip = the interpolated clip position.
float3 obf2ShineRay(float4 clip) { return normalize(float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw))); }

// up = height of the mirrored direction and ny = height of the normal, both in the world, -1..1. facing = normal . direction to the eye, with the bumps. open = part of the sky that is seen, 0..1.
float3 obf2SkyShine(float up, float ny, float facing, float rough, float open)
{
	facing = clamp(facing, 0.03, 1.0);
	float part = exp(0.628 + rough * (0.253 * rough - 4.296) - facing * (6.346 - 2.385 * rough));
	float high = lerp(smoothstep(-0.7 * rough, 0.7 * rough, up), 1.0, saturate(2.0 * ny - 1.0));         // a rough wall sees sky and ground at the same time, a floor only what is above it
	float3 sky = OBF2RealLight[1].rgb;
	sky = lerp(sky, obf2Lum(sky), OBF2_SHINE_PALE * (1.0 - saturate(up)));                               // near the horizon the sky is less blue
	float3 ground = OBF2RealLight[0].rgb * OBF2_REAL_GROUND * (0.7 * OBF2RealLight[2].z * OBF2RealLight[1].w);
	return lerp(ground, sky, high) * (part * open * open * OBF2RealLight[4].w);
}

#ifdef OBF2_REALLIGHT_WALL
// Houses. Include OpenBF2_Surface.hlsli before. bumped = normal of the pixel . direction to the eye, below 0 = not known. blue = the light map as it is. shown = colour of the texture times what the shader multiplies it with later.
void OBF2_WallShine(float4 clip, float bumped, OBF2Surface surf, float blue, float3 shown)
{
	float3 n = OBF2_FlatNormal(clip);
	[branch] if (OBF2RealLight[4].w > 0.0 && OBF2RealLight[0].w > 0.0)
	{
		float3 ray = obf2ShineRay(clip);
		float rough = surf.a2 > 0.0 ? sqrt(sqrt(surf.a2)) : OBF2_SHINE_ROUGH;
		float open = obf2BakedOpenWall(blue);
		obf2ShineOn = shown;
		obf2Shine = obf2SkyShine(ray.y - 2.0 * dot(ray, n) * n.y, n.y, bumped >= 0.0 ? bumped : -dot(n, ray), rough, open) * (1.0 - 0.6 * surf.metal);       // metal is strong from the front already, and that is in its texture
	}
}
#endif

#ifdef OBF2_SURFACE_HLSLI
// Vehicles, weapons, crates. Not soldiers: nobody gets easier or harder to see. toSun and toHalf = direction to the sun and halfway to the eye, length 1, in the same space as the normal.
// ny = height of the normal in the world. open = sky that the roof over it leaves.
void OBF2_ThingShine(float4 clip, float3 normal, float3 toSun, float3 toHalf, float ny, OBF2Surface surf, float gloss, float open, float3 shown)
{
	[branch] if (OBF2RealLight[4].w > 0.0 && OBF2RealLight[0].w > 0.0)
	{
		float facing = saturate(dot(normal, 2.0 * dot(toSun, toHalf) * toHalf - toSun));
		float rough = surf.a2 > 0.0 ? sqrt(sqrt(surf.a2)) : lerp(0.9, OBF2_SHINE_PAINT, saturate(2.0 * gloss));      // tyres and canvas have hardly any gloss
		obf2ShineOn = shown;
		obf2Shine = obf2SkyShine(obf2ShineRay(clip).y + 2.0 * facing * ny, ny, facing, rough, open) * (1.0 - 0.6 * surf.metal);
	}
}
#endif

// Roads lie on the ground: the normal is up, or the triangles of the ground would show. Asphalt is grey and smooth, a dirt road has a colour and is rough.
void OBF2_RoadShine(float4 clip, float3 accum, float3 skyColour, float3 shown)
{
	[branch] if (OBF2RealLight[4].w > 0.0 && OBF2RealLight[0].w > 0.0)
	{
		float3 ray = obf2ShineRay(clip);
		float most = max(shown.r, max(shown.g, shown.b)), least = min(shown.r, min(shown.g, shown.b));
		float rough = lerp(OBF2_SHINE_ASPHALT, 1.0, smoothstep(0.12, 0.35, (most - least) / max(most, 0.01)));
		obf2ShineOn = shown;
		obf2Shine = obf2SkyShine(-ray.y, 1.0, -ray.y, rough, obf2BakedOpen(obf2Lum(accum) / max(obf2Lum(skyColour), 0.004), OBF2RealLight[5].y, OBF2RealLight[5].z));
	}
}
#endif
