// The colour of steep ground (switch openbf2.gfx.enhanced.steepColour, 0..1, off by default). Own code. [CHOSEN, not recovered]
// Include after OpenBF2_GroundFilter.hlsli, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`. Used by the passes of the ground of bf2, near and far.
//
// The colour map of a level lies on the ground from straight above, one texel for each 50 cm. On a steep slope each texel is pulled out downhill, so the rock gets streaks from top to bottom. The detail texture
// and the far map come from the side there (OBF2_GROUND_SIDES), so they can draw the rock. Here the colour map keeps only its large colours on such ground: it is read wider ALONG the slope, about 6 m.
//   * Downhill it stays as it is, so grass at the top of a cliff does not run down into the rock.
//   * It is still the colour of that place, only a mean of it, so the colour does not jump where the ground gets steeper. Nothing up to 35 degrees, all of it from 55 degrees.
//   * Each patch of the ground (256 m) has its own colour map, and two neighbours have the same colours only on their common edge. So in the last 3 m before an edge the reading turns until it runs along the edge:
//     both patches then read the same places, and no line shows. Only at the corner of a patch the colour map stays as it is.
#ifndef OBF2_STEEPCOLOUR_HLSLI
#define OBF2_STEEPCOLOUR_HLSLI
#define OBF2_STEEP_FROM 0.82                 // upward part of the normal: 35 degrees
#define OBF2_STEEP_FULL 0.57                 // 55 degrees
#define OBF2_STEEP_WIDE (12.0 / 512.0)       // width along the slope as a part of the patch; the colour map has 512 texels on all levels of the game

float4 OBF2SteepColour;                      // x = steepColour (Geom/EnhancedTextures.cpp)
static float3 obf2ColourNormal = float3(0.0, 1.0, 0.0);      // for the pass of the original that gets no normal

float4 OBF2_GroundColour(sampler2D map, float2 uv, float3 normal)
{
	float4 colour = tex2D(map, uv);
#if HIGHTERRAIN      // the lowest terrain setting has no textures from the side
	float2 dx = ddx(uv), dy = ddy(uv);
	normal = normalize(normal);
	float share = OBF2SteepColour.x * (1.0 - smoothstep(OBF2_STEEP_FULL, OBF2_STEEP_FROM, normal.y));
	[branch] if (share > 0.0)
	{
		float2 slope = normalize(normal.xz + float2(1e-5, 0.0)), along = float2(-slope.y, slope.x);     // uv grows with x and z of the world
		float2 room = 2.0 * max(min(uv, 1.0 - uv), 0.0);
		float2 reach = min(abs(along) * OBF2_STEEP_WIDE, room);
		reach = max(reach, min(sqrt(max(OBF2_STEEP_WIDE * OBF2_STEEP_WIDE * 0.25 - reach.yx * reach.yx, 0.0)), room));      // changes nothing away from an edge
		float wide = length(reach);
		[flatten] if (wide > 1e-5) along = (along < 0.0 ? -reach : reach) / wide;
		float2 down = float2(-along.y, along.x);
		wide = max(wide, abs(dot(dx, along)) + abs(dot(dy, along)));                                  // far away a pixel is wider than that
		float high = max(abs(dot(dx, down)) + abs(dot(dy, down)), wide / 8.0);                        // 8 = OBF2_COLOUR_ANISOTROPY: the filter reads up to eight places in a row
		colour = lerp(colour, tex2Dgrad(map, uv, along * wide, down * high), share);
	}
#endif
	return colour;
}
#endif
