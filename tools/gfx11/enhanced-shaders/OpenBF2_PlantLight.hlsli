// OpenBF2: lamps, fires, explosions, shots and headlights light trees too (switch openbf2.gfx.enhanced.manyLights, tier 2020 and up). Own code. Before, a tree beside a fire stayed dark: only the
// ground and the houses round it had the light. Include after OpenBF2_Tier.fxh, inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// Leaves are thin and stand in all directions, so a crown has no hard edge between light and dark: the side that looks at the lamp gets most, the edge a third, the far side nothing.
// The walls between lamp and tree count (switch lampShadow).
#ifndef OBF2_PLANTLIGHT_HLSLI
#define OBF2_PLANTLIGHT_HLSLI
#ifdef OBF2_LEAVES
// Lamps of a night level on leaves, as parts of OBF2_LEAF_FRONT: middle, and how much the side changes it (OpenBF2_ManyLightsTex.hlsli). From traced pictures of Devils Perch: with the formula of the
// other lights a crown beside a street lamp was 2.1 times too bright on the near side and half as bright as it should be on the far side.
#define OBF2_LEAF_NIGHT 0.17
#define OBF2_LEAF_NIGHT_SIDE 0.10
#endif
#include "shaders/OpenBF2_ManyLightsApply.hlsli"

#define OBF2_LEAF_ROUND 0.5              // length of the normal for leaves, 1 = a hard surface
#define OBF2_LEAF_OWN 1.5                // metres: what stands closer before a leaf or a trunk throws no lamp shadow on it. It is the tree itself (Geom/EnhancedLampShadow.cpp has the trees)
#define OBF2_TRUNK_OWN 0.8
#define OBF2_LEAF_FRONT 1.6              // the side that looks at the lamp gets nearly what a wall there gets

float3 obf2PlantPlace(float4 clip)       // the place in the world, from the interpolated clip position
{
	return float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w, dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w);
}

// Light to add to sun and sky. clip = the interpolated clip position, normal = in the world, need not have the length 1. The point-light passes of the original give nothing while the switch is on.
float3 OBF2_LeafLamps(float3 normal, float4 clip)
{
	if (!OBF2_ManyLightsOn()) return float3(0, 0, 0);
	float2 ndc = clip.xy / clip.w;
	obf2LampLift = OBF2_LEAF_OWN;
	return OBF2_LEAF_FRONT * OBF2_ManyLightsDiffuse(obf2PlantPlace(clip), normal * (OBF2_LEAF_ROUND * rsqrt(max(dot(normal, normal), 1e-6))), float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * OBF2ManyLightsParams.yz, 0.0);
}
float3 OBF2_TrunkLamps(float3 normal, float4 clip) { obf2LampLift = OBF2_TRUNK_OWN; return OBF2_ManyLightsAtWorld(obf2PlantPlace(clip), normal, clip); }
#endif
