// OpenBF2: shade of hills, houses and trees beyond the sun map (switch openbf2.gfx.enhanced.farShade, "2026 realistic"). Own code. Reads the ray traced NAME.sunshade of the level, the same file as the
// fog (OpenBF2_SunShade.hlsli). For plants and for things of the level without a light map. Include after OpenBF2_Tier.fxh and after OBF2ClipToWorld is declared.
//
//   OBF2FarShadeMap   x = share of the sun that reaches the ground, y = height where the shade ends
//   OBF2FarShade      [0] = lowest x, lowest z, 1 / metres per texel, lowest height    [1] = range of the heights, texels in x and in z, 1 when there is a map    [2] = direction to the sun
#ifndef OBF2_FARSHADE_HLSLI
#define OBF2_FARSHADE_HLSLI

#define OBF2_FARSHADE_FADE float2(230.0, 280.0)      // the same as OBF2_SUNMAP_FADE_WIDE: one goes out as the other comes in

float4 OBF2FarShade[3];
texture OBF2FarShadeMap;
sampler OBF2FarShadeSampler = sampler_state { Texture = (OBF2FarShadeMap); MinFilter = POINT; MagFilter = POINT; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

float obf2FarShadeTexel(float2 texel, float height)
{
	float2 v = tex2Dlod(OBF2FarShadeSampler, float4((texel + 0.5) / OBF2FarShade[1].yz, 0, 0)).xy;
	return height < OBF2FarShade[0].w + OBF2FarShade[1].x * v.y ? v.x : 1.0;
}

// Share of the sun, 0..1; 1 near the camera and without a map. skip = metres towards the sun that are passed over: the map holds the thing itself too, and its own leaves or walls must not shade it.
float OBF2_FarSun(float3 world, float skip)
{
	float sun = 1.0;
	[branch] if (OBF2FarShade[1].w > 0.0)
	{
		float far = smoothstep(OBF2_FARSHADE_FADE.x, OBF2_FARSHADE_FADE.y, length(world.xz - float2(OBF2ClipToWorld[0].w, OBF2ClipToWorld[2].w)));
		[branch] if (far > 0.0)
		{
			float3 place = world + OBF2FarShade[2].xyz * skip;
			float2 at = (place.xz - OBF2FarShade[0].xy) * OBF2FarShade[0].z - 0.5, low = floor(at), f = at - low;
			float2 a = float2(obf2FarShadeTexel(low, place.y), obf2FarShadeTexel(low + float2(1, 0), place.y));
			float2 b = float2(obf2FarShadeTexel(low + float2(0, 1), place.y), obf2FarShadeTexel(low + float2(1, 1), place.y));
			float2 row = lerp(a, b, f.y);
			sun = lerp(1.0, lerp(row.x, row.y, f.x), far);
		}
	}
	return sun;
}
#endif
