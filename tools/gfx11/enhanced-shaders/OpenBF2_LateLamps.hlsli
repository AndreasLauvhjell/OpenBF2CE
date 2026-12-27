// OpenBF2: night levels, "2026 realistic", switch lampFog. Own code. In the vertex shader for smoke, dust, decals and debris (OpenBF2_LateFog.hlsli), in the pixel shader for leaves.
//
// openbf2_fogvolume.fx puts the light of the lamps into the air before everything that is in the picture by then. Smoke, dust, decals, flying debris and trees that fade in come later and had no lit air before
// them: far away they were black holes in the glow of a street (Night Flight and Devils Perch, 2026-12-27). At night that light is all the air has. By day nothing here counts.
// Include after RaCommon.fx or FXCommon.fx, OpenBF2_FogLight.hlsli and the line `float4 OBF2FogLight[4];`, inside `#if OBF2_REALISM && OBF2_SM5`.
#ifndef OBF2_LATELAMPS_HLSLI
#define OBF2_LATELAMPS_HLSLI
#include "shaders/OpenBF2_LampAir.hlsli"

// What the lit air before a place adds to a black thing, 0..OBF2_LAMP_AIR_MOST. clip = its place in the picture, before the division; way = metres that count for the fog (OBF2_FogWay). OBF2_AirOver lays it over a colour.
float3 OBF2_LateLampAir(float4 clip, float way)
{
	if (!OBF2_IsNight() || !OBF2_LampAirOn() || clip.w < 0.1) return float3(0.0, 0.0, 0.0);
	float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float metres = max(length(ray), 0.1);
	float2 uv = clamp(clip.xy / clip.w * float2(0.5, -0.5) + 0.5, 0.0, 0.9999);
	float3 light = OBF2_LampsInAir(float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w), ray / metres, metres, uv * OBF2ManyLightsParams.yz, FogRange, FogColor.w, way / metres, OBF2FogLight[3].w);
	obf2LampPoint = float3(0.0, 0.0, 0.0);       // the corners of a cloud cannot know a point of one pixel: a lamp right before a cloud keeps its glow only
	return OBF2_LampAirOnScreen(float3(0.0, 0.0, 0.0), light);
}

// Bright things show less of it, as on the screen of the fog pass.
float OBF2_AirLeaves(float3 air) { return 1.0 - max(air.r, max(air.g, air.b)); }
float3 OBF2_AirOver(float3 colour, float3 air) { return colour * OBF2_AirLeaves(air) + air; }
#endif
