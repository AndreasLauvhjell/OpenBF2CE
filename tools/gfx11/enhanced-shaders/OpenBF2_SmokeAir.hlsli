// OpenBF2: rotors and jets blow smoke and dust aside ("2026 realistic", switches openbf2.gfx.enhanced.wind and smokeBlown). Own code. Vertex shader only.
//
// The game moves the pictures of an effect on the processor and knows nothing of this air. Here a picture stands as far away from its place as the air there carries it in OBF2_SMOKE_AIR seconds. It
// grows from 0 with the age of the picture, so smoke still leaves the place where it comes from. When the rotor goes away the cloud comes to rest again.
// Smoke is cover. A large cloud moves at most OBF2_SMOKE_AIR_COVER of half its width, and all its pictures the same way, so it goes on hiding what it hid. Size, number and alpha stay.
#ifndef OBF2_SMOKEAIR_HLSLI
#define OBF2_SMOKEAIR_HLSLI
#include "shaders/OpenBF2_Wind.hlsli"
#include "shaders/OpenBF2_SmokeSwitch.hlsli"

// age = 0..1, most = half the width of the picture at its largest, in metres, factor = its light factor: 0 = fire and sparks, they only lean over
float3 OBF2_SmokeAir(float3 place, float age, float most, float factor)
{
	float3 move = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2AirMachines[0].w != 0.0 && OBF2_SMOKEBLOWN_ON)
	{
		// A jet makes its flame and its thin trail inside this tube of air, and they fly with it. The air pushed them metres out to both sides, more with more speed (F/A-18, 2026-12-26). They are small
		// pictures; clouds of smoke and dust that a jet flies through are large.
		move = obf2MachineAir(place, 0.0, smoothstep(2.0, 3.5, most)) * (OBF2_SMOKE_AIR * (1.0 - exp(-4.0 * saturate(age))));
		move.y *= 0.3;                                                   // the ground stops the air that comes down
		float far = length(move), limit = lerp(5.0, OBF2_SMOKE_AIR_COVER * most, smoothstep(1.0, 2.5, most));
		if (factor < 0.05) limit = 0.3 * most;
		move *= limit / (limit + far);                                   // soft: neighbours never jump over each other
	}
	return move;
}
#endif
