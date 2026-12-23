// OpenBF2: sand and earth beside the water are wet: darker, and with a shine at a flat angle (openbf2.gfx.enhanced.waterFoam, off by default). Own code. For the near ground passes.
//
//   OBF2WaterFoam[4]    3: x = height of the water in metres, y = height over it that is wet, z = strength (0 = off), w free. The rest is for OpenBF2_WaterFoam.hlsli
#ifndef OBF2_SHOREWET_HLSLI
#define OBF2_SHOREWET_HLSLI

float4 OBF2WaterFoam[4];

float obf2WetHash(float2 cell)
{
	float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
	p += dot(p, p.yzx + 33.33);
	return frac((p.x + p.y) * p.z);
}
float obf2WetHills(float2 at)
{
	float2 cell = floor(at), part = at - cell;
	part = part * part * (3.0 - 2.0 * part);
	return lerp(lerp(obf2WetHash(cell), obf2WetHash(cell + float2(1, 0)), part.x), lerp(obf2WetHash(cell + float2(0, 1)), obf2WetHash(cell + float2(1, 1)), part.x), part.y);
}

// How wet the ground is, 0..1. Waves reach higher at some places than at others. Under the water the ground gets its own colour back: the makers of the map painted it for that.
float OBF2_ShoreWet(float3 world)
{
	float wet = 0.0, over = world.y - OBF2WaterFoam[3].x;
	[branch] if (OBF2WaterFoam[3].z > 0.0 && over > -1.2 && over < 1.6 * OBF2WaterFoam[3].y)
	{
		float top = OBF2WaterFoam[3].y * (0.55 + 0.7 * obf2WetHills(world.xz * 0.22) + 0.3 * obf2WetHills(world.xz * 1.3));
		wet = smoothstep(top, 0.45 * top, over) * smoothstep(-1.2, -0.2, over) * OBF2WaterFoam[3].z;
	}
	return wet;
}

// colour = the lit ground before the fog, sky = light of the sky that reaches it, in the same numbers as the light. toEye and n: length 1.
float3 OBF2_ShoreWetColour(float3 colour, float wet, float3 sky, float3 toEye, float3 n)
{
	float flat = 1.0 - saturate(dot(toEye, n)), part = flat * flat;
	part = 0.02 + 0.6 * part * part * flat;                                        // Schlick; 0.6: grains of sand break the mirror
	return colour * lerp(1.0, OBF2_SHORE_DARK, wet) + sky * (0.5 * part * wet);
}
#endif
