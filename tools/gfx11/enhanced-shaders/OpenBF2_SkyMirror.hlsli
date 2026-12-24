// OpenBF2: the sky that shiny things, glass, water and puddles mirror (switch openbf2.gfx.enhanced.skyMirror, "2026 realistic", off by default). Own code.
//
// In place of the reflection maps of the original game: the sky with the clouds that stand there now (openbf2_skypicture.fx). It holds only the sky. The ground, walls and things come from
// OBF2_Street (the picture on the screen) and OBF2_LocalMirror (pictures of the level).
//
//   OBF2SkyPicture         768 x 512, light (the picture of the sky to the power of 2.2). Left: sharp. Right: blurred by the GGX lobe of roughness 0.1 + 0.225 * level
//   OBF2SkyPictureParams   x = 1: the picture is there
#ifndef OBF2_SKYMIRROR_HLSLI
#define OBF2_SKYMIRROR_HLSLI

#define OBF2_SKYPICTURE_SIZE 512.0
#define OBF2_SKYPICTURE_WIDE 768.0
#define OBF2_SKYPICTURE_EDGE 1.1            // the horizon lies at 1 / 1.1 of the half size

// Corner and size of a blurred version, in texels
float3 obf2SkyBlock(float level)
{
	return level < 0.5 ? float3(0, 0, 512) : level < 1.5 ? float3(512, 0, 256) : level < 2.5 ? float3(512, 256, 128) : level < 3.5 ? float3(640, 256, 64) : float3(704, 256, 64);
}
// Place of a direction in one version, 0..1. Below the horizon the edge of the sky goes on.
float2 obf2SkyFlat(float3 dir)
{
	dir.y = max(dir.y, 0.012);
	dir = normalize(dir);
	return dir.xz / ((1.0 + dir.y) * OBF2_SKYPICTURE_EDGE) * float2(0.5, -0.5) + 0.5;
}

#ifndef OBF2_SKYMIRROR_LAYOUT_ONLY
texture OBF2SkyPicture;
sampler OBF2SkyPictureSampler = sampler_state { Texture = (OBF2SkyPicture); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };
float4 OBF2SkyPictureParams;

bool OBF2_SkyIsThere() { return OBF2SkyPictureParams.x > 0.5; }

float3 obf2SkyRead(float2 flat, float level)
{
	float3 block = obf2SkyBlock(level);
	return tex2Dlod(OBF2SkyPictureSampler, float4((block.xy + flat * block.z) / float2(OBF2_SKYPICTURE_WIDE, OBF2_SKYPICTURE_SIZE), 0, 0)).rgb;
}
// Light of the sky in this direction, 1 = white of the picture. rough = roughness. least = lowest level that a pixel may read, or small things sparkle (0 = the sharp one)
float3 OBF2_SkySeen(float3 dir, float rough, float least)
{
	float level = clamp(max((rough - 0.1) / 0.225, least), 0.0, 4.0), low = min(floor(level), 3.0);
	float2 flat = obf2SkyFlat(dir);
	return lerp(obf2SkyRead(flat, low), obf2SkyRead(flat, low + 1.0), level - low);
}
// Clouds and the bright part round the sun as a factor on the light of the sky, mean near 1. For places where the real light of the sky is known.
float3 OBF2_SkyPattern(float3 dir, float rough, float least)
{
	return clamp(OBF2_SkySeen(dir, rough, least) / max(obf2SkyRead(obf2SkyFlat(dir), 4.0), 0.01), 0.25, 4.0);
}
// The level at which a texel is as large as a pixel. dir = mirrored direction. Has ddx and ddy: not in a branch
float OBF2_SkyLeast(float3 dir)
{
	float3 dx = ddx(dir), dy = ddy(dir);
	return clamp(0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1e-12)) + 7.8, 0.0, 4.0);      // 233 texels for a direction change of 1
}
#endif
#endif
