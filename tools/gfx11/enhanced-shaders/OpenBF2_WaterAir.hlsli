// OpenBF2: water under a helicopter and behind a low jet (openbf2.gfx.enhanced.wind, tier 2020 and up). Own code. Include after OpenBF2_WaterFoam.hlsli, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// The air of a rotor (OpenBF2_Wind.hlsli) runs over the water to all sides. It pushes short waves outwards in rings, tears white streaks into them and lifts spray where it is fastest.
#ifndef OBF2_WATERAIR_HLSLI
#define OBF2_WATERAIR_HLSLI
#include "shaders/OpenBF2_Wind.hlsli"

static float obf2AirSpray = 0.0;      // 0..1, how white the water is here

// The normal of the water with these waves. metres = distance to the camera
float3 OBF2_WaterAirNormal(float3 normal, float3 p, float metres)
{
	obf2AirSpray = 0.0;
	obf2FoamBlown = 0.0;
	[branch] if (OBF2AirMachines[0].w != 0.0)
	{
		float3 air = OBF2_MachineAir(p);
		float speed = length(air.xz);
		[branch] if (speed > 0.8)
		{
			float2 way = air.xz / speed;
			float t = OBF2WindParams.y * OBF2_WIND_TURN, power = saturate((speed - 0.8) / 14.0);
			obf2FoamBlown = saturate((speed - 0.8) / 5.0);
			// The distance along the air: the rings of a rotor lie round its middle, those of a jet lie across its way.
			float along = OBF2AirMachines[0].w > 0.0 ? length(p.xz - OBF2AirMachines[0].xz) : dot(p.xz, way);
			float uneven = obf2FoamHills(p.xz * 0.55 - way * (t * 163.0)) * 5.0, fine = saturate(1.5 - metres / 60.0), rough = saturate(2.0 - metres / 120.0);
			float slope = 0.34 * cos(along * 3.4 + uneven - t * 978.0) * rough + 0.30 * cos(along * 8.3 + 1.7 * uneven - t * 1711.0) * fine + 0.22 * cos(along * 17.0 + 2.6 * uneven - t * 2607.0) * fine * fine;
			float cross1 = (obf2FoamHills(p.xz * 2.3 - way * (t * 407.0)) - 0.5) * 0.7 * fine;
			float2 push = (way * slope + float2(-way.y, way.x) * cross1) * sqrt(power) * 0.8;
			normal = normalize(normal + float3(push.x, 0.0, push.y));
			// Streaks along the air, and the crests of the waves.
			float2 lane = float2(dot(p.xz, float2(-way.y, way.x)) * 1.6, along * 0.35 - t * 326.0);
			float streaks = smoothstep(0.45, 0.85, 0.6 * obf2FoamHills(lane) + 0.4 * obf2FoamHills(lane * 2.7 + 9.0));
			float crests = saturate(cos(along * 3.4 + uneven - t * 978.0) * 1.2 - 0.3);
			obf2AirSpray = saturate(power * power * (0.55 * streaks + 0.35 * crests * rough + 0.25));
		}
	}
	return normal;
}

// water = colour and alpha for the usual blending, shade = 1 in the sun
float4 OBF2_WaterAirSpray(float4 water, float shade)
{
	if (obf2AirSpray <= 0.0) return water;
	float3 light = OBF2WaterFoam[1].rgb * shade + OBF2WaterFoam[2].rgb;
	if (light.g <= 0.0) light = 0.35 + 0.45 * shade;           // switch waterFoam off: no light of the level is known here
	float covers = 0.75 * obf2AirSpray * saturate(water.a * 8.0);
	return float4(lerp(water.rgb, min(light, 0.92), covers), max(water.a, covers));
}
#endif
