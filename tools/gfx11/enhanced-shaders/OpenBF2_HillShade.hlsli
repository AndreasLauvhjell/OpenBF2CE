// OpenBF2: the shade of hills and mountains on things without a light map (switch openbf2.gfx.enhanced.hillShade, both versions of 2026). Own code. Include after OpenBF2_Tier.fxh, inside
// `#if OBF2_SHARP_SUN`. Worked out by Geom/EnhancedHillShade.cpp when a level starts.
//
//   OBF2HillShadeMap   x = height above which a place sees the whole sun, y = height below which it sees nothing of it
//   OBF2HillShade      [0] x, y = place in the map from x and z of the world: xz * x + y, z, w = metres that the edge of the shade rises per metre along x and z    [1] x = 1 when there is a map
#ifndef OBF2_HILLSHADE_HLSLI
#define OBF2_HILLSHADE_HLSLI

float4 OBF2HillShade[2];
texture OBF2HillShadeMap;
sampler OBF2HillShadeSampler = sampler_state { Texture = (OBF2HillShadeMap); MinFilter = LINEAR; MagFilter = LINEAR; MipFilter = NONE; AddressU = CLAMP; AddressV = CLAMP; };

float obf2HillEdge(float height, float dark, float width) { return smoothstep(0.0, 1.0, (height - dark) / max(width, 0.5)); }

// Share of the sun, 0..1, at any place in the world.
float OBF2_HillSun(float3 world)
{
	if (OBF2HillShade[1].x < 0.5) return 1.0;
	float2 edge = tex2Dlod(OBF2HillShadeSampler, float4(world.xz * OBF2HillShade[0].x + OBF2HillShade[0].y, 0, 0)).xy;
	return obf2HillEdge(world.y, edge.y, edge.x - edge.y);
}

// The same for a soldier, a vehicle or a weapon, without a read: its pixel shader has no texture left. packed = enhancedHillAt() of the whole thing, in Lights[0].specularColor.w.
float OBF2_HillThing(float3 world, float packed)
{
	if (OBF2HillShade[1].x < 0.5 || packed < -1.0e8) return 1.0;
	float whole = floor(packed);
	return obf2HillEdge(world.y, whole / 16.0 + dot(OBF2HillShade[0].zw, world.xz), (packed - whole) * 32.0);
}
#endif
