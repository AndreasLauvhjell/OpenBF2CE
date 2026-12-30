// OpenBF2: smoke and dust as soft clouds that stop the sun (Geom/EnhancedSmokeShade.h). Used for the shadow on things (smokeShade, openbf2_bounce.fx) and in the air (smokeAir, openbf2_fogvolume.fx).
// Own code. The file that includes this one has HazeSun = towards the sun.
#ifndef OBF2_SMOKESHADE_HLSLI
#define OBF2_SMOKESHADE_HLSLI
float4 SmokeBalls[64] : SMOKEBALLS;                           // middle relative to the camera, 1 / (2 * square of its size)
float4 SmokeThick[16] : SMOKETHICK;                           // thickness through the middle, four clouds in each
float4 SmokeCount : SMOKECOUNT = { 0.0, 0.0, 0.0, 0.0 };      // x = how many, y = strength, z = 1: as calculated (smokeShade 2), only for the shadow on things
#define OBF2_SMOKE_REACH 5.3          // `power` from which on no lump reaches

// Thickness of a cloud beside its middle, as a part of the thickness through the middle. A cloud is thickest in its middle and ends at a lumpy edge, so its shadow has the shape of smoke. The lumps belong
// to the cloud: they move and grow with it. at = from the middle, across the light, in units of the size. power = dot(at, at).
float obf2SmokeCover(float3 at, float power)
{
	const float3x3 turned = { 1.9, 1.1, -0.8, -1.3, 1.7, 1.0, 0.6, -1.5, 2.1 };            // no lump lies along an axis of the map
	float3 large = sin(mul(turned, at) + float3(0.4, 2.1, 4.4)), fine = sin(mul(turned, at.yzx) * 2.1 + large.yzx * 1.2 + float3(1.3, 3.9, 0.2));
	float lumps = dot(large + 0.7 * fine, float3(0.15, 0.15, 0.15));
	return saturate(1.0 - power / 3.0 + lumps * min(power, 1.0)) * (2.0 / 3.0);             // 2/3: as much smoke as in the soft ball of the same size
}
#endif
