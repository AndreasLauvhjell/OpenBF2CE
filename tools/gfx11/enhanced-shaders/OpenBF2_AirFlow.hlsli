// OpenBF2: moving air from machines. Own code. Include only inside `#if OBF2_TIER >= 2015 && OBF2_SM5`.
//
// One format for grass, trees and water: the speed of the air at a place, in metres each second, along the axes of the world. 0 = calm. Rotors, jet engines and explosions are in it, weather is not.
// Whoever uses it turns the speed into a bend or a wave of its own.
#ifndef OBF2_AIRFLOW_HLSLI
#define OBF2_AIRFLOW_HLSLI
#include "shaders/OpenBF2_Wind.hlsli"

#define OBF2_AIR_FULL 25.0      // m/s for a push of length 1 from the blast of an explosion

float3 OBF2_AirFlow(float3 p)
{
	float2 blast = obf2EffectPush(p) * OBF2_AIR_FULL;
	return float3(blast.x, 0.0, blast.y) + OBF2_MachineAir(p);
}
#endif
