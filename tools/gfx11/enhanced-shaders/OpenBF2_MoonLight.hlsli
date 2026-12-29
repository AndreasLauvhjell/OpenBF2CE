// OpenBF2: a very weak light of the moon on night levels (switch openbf2.gfx.enhanced.moonLight, 2026 realistic). Own code. Include after OpenBF2_SunMap.hlsli.
//
// The original game has none: its night levels have a black sun that stands where the moon is in the picture of the sky, and only the shadows of soldiers and vehicles use it. Here that place gives a
// little light too. The shadows of houses and trees come from the sharp picture of the sun map (switch sunMap), so without it there is no light of the moon. It gets darker with the distance as the sky does
// (OBF2_NightAmbient) and is gone before the picture ends: nobody sees farther than in the original game.
#ifndef OBF2_MOONLIGHT_HLSLI
#define OBF2_MOONLIGHT_HLSLI
#include "shaders/OpenBF2_Night.hlsli"

bool OBF2_MoonOn() { return OBF2_NIGHT_NUMBER(3).w * OBF2SunMap[3].w < 0.0; }

// How much a flat surface looks at the moon
float OBF2_MoonFacing(float3 n) { return saturate(-dot(n, OBF2SunMap[2].xyz)); }

// Share of the moonlight that houses and trees leave, times `seen`, what the caller knows already (its angle, the shadows of moving things, the distance). n = flat direction of the surface.
float OBF2_MoonShare(float4 clip, float3 n, float seen)
{
	float3 world = OBF2_SunMapWorld(clip);
	[branch] if (!OBF2_MoonOn() || seen <= 0.002) return 0.0;
	float known = obf2SunMapThere(world, 0);
	[branch] if (known > 0.0)
	{
		// As obf2SunMapSurface, with four reads and no wide edges: this light is too weak to show more.
		float facing = min(dot(n, OBF2SunMap[2].xyz), -0.1);
		float2 slope = float2(dot(n, OBF2SunMap[0].xyz), dot(n, OBF2SunMap[1].xyz)) * (OBF2SunMap[3].y / OBF2SunMap[3].x * OBF2SunMap[3].y / -facing);
		known *= obf2SunMapFourQuick(obf2SunMapPlace(world, 0), slope, 0.03 + 0.25 * length(slope) + obf2SunMapSimpler(world, facing) * obf2SunMapSelf, 0);
	}
	return known * seen;
}
#endif
