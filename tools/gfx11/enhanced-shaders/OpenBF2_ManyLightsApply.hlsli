// OpenBF2 many dynamic lights: the ONE helper every shader includes. Own code. Include only inside `#if OBF2_TIER >= 2015 && OBF2_SM5`.
//
// What a shader does (three lines, the same in every shader):
//   1. vertex output gets   float4 OBF2Clip : TEXCOORDn (a free one);   and the vertex shader writes  Out.OBF2Clip = Out.Pos;
//   2. the pixel shader adds   OBF2_ManyLights(indata.OBF2Clip)   (a diffuse sum in the units of the retail point-light pass) times 2 * albedo
//   3. the legacy point-light pass of that shader returns 0 while OBF2_ManyLightsOn() is true (guard against lighting a light twice)
//
// Why the clip position: the retail shaders work in object space and do not bind the world matrix (it is not in their parameter lists, and the
// permutator only binds what the .mfx lists). The interpolated clip position is enough: x, y and w are 0 at the camera, so three per-view rows
// (OBF2ClipToWorld) give the pixel's position relative to the camera. z is not used: the near plane of 0.041 m makes a full inverse view-projection
// useless in 32 bit floats (normals about 20 degrees wrong). No SV_Position, no depth texture needed.
// The world normal is the faceted normal of the screen derivatives of that position (flipped towards the camera); bump normals are not used, so the dynamic
// lights show on the geometry, not on the normal map. [CHOSEN]
//
// Constants (set per view on the draw thread by Geom/EnhancedTextures.cpp, see its threading rule):
//   OBF2ManyLightsParams : x = 1 when the many-lights path is on for this view (switch on, textures valid), y = view width, z = view height (pixels)
//   OBF2ClipToWorld[3]   : row i: xyz . (clip.x, clip.y, clip.w) = (world - camera)[i]; w = camera[i]
// With x = 0 (or the constants never set) the helper returns 0 and the guard does nothing, so the result equals the stock path.
#ifndef OBF2_MANYLIGHTS_APPLY_HLSLI
#define OBF2_MANYLIGHTS_APPLY_HLSLI

#include "shaders/OpenBF2_ManyLightsTex.hlsli"

// (OBF2ManyLightsParams is declared in OpenBF2_ManyLightsTex.hlsli: its attenuation reads .w)
#ifndef OBF2_CLIPTOWORLD       // also in OpenBF2_CloudShade.hlsli
#define OBF2_CLIPTOWORLD
float4   OBF2ClipToWorld[3];   // plain float4s, no matrix-order ambiguity
#endif

bool OBF2_ManyLightsOn() { return OBF2ManyLightsParams.x > 0.5; }

// Same loop when the shader already has the world position and a normal (terrain). clipXY/clipW = interpolated clip position (pixel xy only).
float3 OBF2_ManyLightsAtWorld(float3 worldPos, float3 normal, float4 clip)
{
	if (!OBF2_ManyLightsOn()) return float3(0, 0, 0);
	float2 ndc = clip.xy / clip.w;
	float2 pixel = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * OBF2ManyLightsParams.yz;
	obf2LampSimpler = obf2SimplerAt(length(worldPos - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w)));
	float nn = dot(normal, normal);   // zero normal = scatter mode of the light loop (no normalize: NaN)
	return OBF2_ManyLightsDiffuse(worldPos, nn < 0.01 ? float3(0, 0, 0) : normal * rsqrt(nn), pixel, 0.0);
}

// Only the effect flash lights (negative invRangeSq in the list, see OpenBF2_ManyLightsTex.hlsli): for xpack maps, where the legacy dynamic lights already sit in the accumulation buffer.
float3 OBF2_FlashLightsAtWorld(float3 worldPos, float3 normal, float4 clip)
{
	if (!OBF2_ManyLightsOn()) return float3(0, 0, 0);
	float2 ndc = clip.xy / clip.w;
	float2 pixel = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * OBF2ManyLightsParams.yz;
	obf2LampSimpler = obf2SimplerAt(length(worldPos - float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w)));
	float nn = dot(normal, normal);
	return OBF2_ManyLightsDiffuseEx(worldPos, nn < 0.01 ? float3(0, 0, 0) : normal * rsqrt(nn), pixel, 0.0, 1.0);
}

// The round normal of this pixel in the world, for the lamps of a night level (OpenBF2_NightSide.hlsli). Zero = the side of the triangle: enough for a flash, but a barrel under a lamp showed its flat sides.
static float3 obf2ThingRound = float3(0, 0, 0);
float3 OBF2_ThingRoundOr(float3 side) { return dot(obf2ThingRound, obf2ThingRound) > 0.5 ? obf2ThingRound : side; }

// clip = the interpolated clip position of the pixel (float4, w kept). Returns the summed diffuse light of every light in the pixel's tile.
float3 OBF2_ManyLights(float4 clip)
{
	if (!OBF2_ManyLightsOn()) return float3(0, 0, 0);
	float3 fromCam = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
	float3 worldPos = fromCam + float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w);
	float3 ray = fromCam * rsqrt(max(dot(fromCam, fromCam), 1e-30));             // camera to surface
	float3 n = cross(ddx(fromCam), ddy(fromCam));                                // from the camera-relative position: full precision
	n *= rsqrt(max(dot(n, n), 1e-30));                                           // a long thin triangle can give 0 here: normalize() would make an invalid number
	n = (dot(n, ray) > 0.0) ? -n : n;                                            // towards the camera
	n = OBF2_ThingRoundOr(n);
	OBF2_MLView = -ray;                                                          // used by the tier 2026 sheen only
	obf2LampSimpler = obf2SimplerAt(length(fromCam));
	float2 ndc = clip.xy / clip.w;
	float2 pixel = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) * OBF2ManyLightsParams.yz;
	return OBF2_ManyLightsDiffuse(worldPos, n, pixel, 0.0);
}
#endif
