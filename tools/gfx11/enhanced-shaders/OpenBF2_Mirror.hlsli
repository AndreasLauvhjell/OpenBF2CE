// OpenBF2: a clearer picture of the surroundings on shiny vehicles, windows and metal (openbf2.gfx.enhanced.mirror, tier 2020 and up). Own code.
// Include only inside `#if OBF2_TIER >= 2020 && OBF2_SM5`, after OpenBF2_ManyLightsApply.hlsli (it uses the camera rows of that file).
//
// What is added is the reflection map MINUS its own very blurred picture. Over all directions that difference is zero, so the average light of a vehicle or a wall
// stays: sky and trees show as lighter and darker areas, nothing gets brighter as a whole. Calculated on the stock maps of 8 levels: vehicles +2 % at most (gloss
// 0.17: 1 %), walls 0.01 at most. (The older way, more of the reflection map itself, made vehicles 3 to 28 % brighter.)
// Roughness comes from the gloss map: matt = blurred picture, shiny = sharp picture.
//
// Constants and texture (Geom/EnhancedTextures.cpp, once per view on the draw thread):
//   OBF2MirrorParams : x = 1 when the switch is on and the map below exists
//   OBF2MirrorCube   : the reflection map of the level that the vehicles use now (houses have none of their own); never read without the flag: an unset texture is not black, it is whatever was bound before
#ifndef OBF2_MIRROR_HLSLI
#define OBF2_MIRROR_HLSLI

#define OBF2_MIRROR_BLUR 5.0         // level of the blurred picture: 4 x 4 texels for each side of the 128 texel cube

texture OBF2MirrorCube;
sampler OBF2MirrorCubeSampler = sampler_state { Texture = (OBF2MirrorCube); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = LINEAR; AddressU = CLAMP; AddressV = CLAMP; AddressW = CLAMP; };
float4 OBF2MirrorParams;

// The level for a direction: from the gloss, but never finer than the distance to the next pixel (else the picture sparkles). 6 = log2 of 64 texels for a direction
// change of 1 in a cube with 128 texels.
float OBF2_MirrorLevel(float3 dir, float gloss)
{
	float3 dx = ddx(dir), dy = ddy(dir);
	float pixel = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12)) + 6.0;
	return min(max(4.0 * (1.0 - sqrt(saturate(gloss))), pixel), OBF2_MIRROR_BLUR);
}
// A macro, so that it works with the reflection map of the vehicle shader and with the one above. dir = reflected direction in the world, length about 1.
#define OBF2_MIRROR(cube, dir, gloss) (texCUBElod(cube, float4(dir, OBF2_MirrorLevel(dir, gloss))).rgb - texCUBElod(cube, float4(dir, OBF2_MIRROR_BLUR)).rgb)

// For houses. clip = the interpolated clip position, openSky = how much sky the wall sees (baked), so rooms and roof undersides mirror nothing.
// Needs manyLights 1 as well (camera rows). The normal is the flat one of the triangle.
float3 OBF2_WallMirror(float4 clip, float gloss, float openSky)
{
	if (OBF2MirrorParams.x < 0.5 || !OBF2_ManyLightsOn()) return float3(0, 0, 0);
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float metres = max(length(fromCam), 1e-3);
	float3 ray = fromCam / metres;                                 // camera to surface
	float3 n = cross(ddx(fromCam), ddy(fromCam));
	n *= rsqrt(max(dot(n, n), 1e-30));
	float facing = dot(n, ray);
	float3 dir = ray - 2.0 * facing * n;                             // the same for both sides of the surface
	float grazing = 1.0 - saturate(abs(facing));
	gloss = gloss > 0.99 ? 0.2 : gloss;                              // 1 = the texture has no gloss picture at all (about every tenth house texture)
	float weight = OBF2_WALL_MIRROR * gloss * (0.3 + 0.7 * grazing * grazing * grazing) * openSky * saturate(2.0 - metres / 60.0);     // ends at 120 m: small triangles there
	float level = OBF2_MirrorLevel(dir, gloss);                      // has ddx and ddy: not in the branch
	float3 seen = float3(0.0, 0.0, 0.0);
	[branch] if (weight > 0.001) seen = weight * (texCUBElod(OBF2MirrorCubeSampler, float4(dir, level)).rgb - texCUBElod(OBF2MirrorCubeSampler, float4(dir, OBF2_MIRROR_BLUR)).rgb);
	return seen;
}
#endif
