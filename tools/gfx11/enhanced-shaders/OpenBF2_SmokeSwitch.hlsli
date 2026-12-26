// OpenBF2: parts of the light and movement of smoke that can be turned off while playing (openbf2.gfx.enhanced.smokeLight, smokeLamps, smokeBlown, and smokeEffects for all smoke). Own code.
// Smoke hides the same with all of them: none of them changes the alpha.
#ifndef OBF2_SMOKESWITCH_HLSLI
#define OBF2_SMOKESWITCH_HLSLI
#ifdef OBF2_NOT_SMOKE              // flying pieces share the light of smoke, but are none
#define OBF2_SMOKELIGHT_ON true
#define OBF2_SMOKELAMPS_ON true
#else
float4 OBF2SmokeSwitch;            // 1 = off: x light of sun and sky and the shade of houses (then the light of the original game), y light of lamps, fires and explosions, z rotors and jets blow smoke
                                   // aside. All zero = everything is on, also when the program is older than this file (Geom/EnhancedTextures.cpp)
#define OBF2_SMOKELIGHT_ON (OBF2SmokeSwitch.x < 0.5)
#define OBF2_SMOKELAMPS_ON (OBF2SmokeSwitch.y < 0.5)
#define OBF2_SMOKEBLOWN_ON (OBF2SmokeSwitch.z < 0.5)
#endif
// The light of lamps, fires and explosions on one place of the smoke. Only where OpenBF2_ManyLightsApply.hlsli comes before this file.
#ifdef OBF2_MANYLIGHTS_APPLY_HLSLI
float3 OBF2_SmokeLampsAt(float3 world, float4 clip)
{
	float3 light = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2_SMOKELAMPS_ON) light = OBF2_ManyLightsAtWorld(world, float3(0.0, 0.0, 0.0), clip);
	return light;
}
#endif
#endif
