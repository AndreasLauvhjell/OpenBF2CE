// OpenBF2: fog on what is drawn after the fog pass: smoke, dust, trails, flying debris ("2026 realistic", switch volumetricFog). Own code. Include after FXCommon.fx and OpenBF2_Tier.fxh, inside
// `#if OBF2_REALISM && OBF2_SM5`.
//
// openbf2_fogvolume.fx gives the fog of the world the light of the sun and the sky. The fixed fog of a pass has one colour for all directions, so smoke far away stood out against the hill behind it:
// too blue against the sun, too bright away from it. Here it gets the same colour and the same dust in the air as the land and the water. The amount of fog stays that of the map.
// Glowing effects (fire, flashes) add their light and have no fog in the original game, so they have none here.
#ifndef OBF2_LATEFOG_HLSLI
#define OBF2_LATEFOG_HLSLI
#include "shaders/OpenBF2_FogLight.hlsli"

float4 OBF2FogLight[4];         // see OpenBF2_FogLight.hlsli; [2].w = 1 when the switch is on and the level has values, else all zero
#include "shaders/OpenBF2_LateLamps.hlsli"

// Vertex shader: what the fixed fog of the pass gets. 1 = no fog, the pixel shader does it.
bool OBF2_LateFogOn() { return OBF2FogLight[2].w > 0.5 || (OBF2_IsNight() && OBF2_LampAirOn()); }      // a night level has no sun and so no values: its fog keeps the colour of the map
float OBF2_LateFogFixed(float clear) { return OBF2_LateFogOn() ? 1.0 : clear; }

// Vertex shader. fromCam = place in the world - camera, toSun = direction to the sun, clear = calcFog of the place.
// rgb = colour of complete fog in this direction, w = part of the picture that gets through it, below 0 = the fixed fog does it. dust = light of the sun on the dust before the place.
// clip = output of the vertex shader: at night the lamps light the air before it (OpenBF2_LateLamps.hlsli).
float4 OBF2_LateFogAt(float3 fromCam, float3 toSun, float clear, float4 clip, out float dust)
{
	dust = 0.0;
	if (!OBF2_LateFogOn()) return float4(0.0, 0.0, 0.0, -1.0);
	clear = saturate(clear);
	[branch] if (OBF2_IsNight())
	{
		float3 air = OBF2_LateLampAir(clip, OBF2_FogWay(clip));
		float left = clear * OBF2_AirLeaves(air);                 // OBF2_LateFog: colour * w + rgb * (1 - w)
		return float4((FogColor.rgb * (1.0 - clear) * OBF2_AirLeaves(air) + air) / max(1.0 - left, 1e-3), left);
	}
	float metres = max(length(fromCam), 1e-3);
	float3 view = fromCam / metres;
	float c = dot(view, toSun);
	dust = OBF2FogLight[3].w * obf2OpenAir(OBF2FogLight[2].w) * OBF2_DUST_REACH * OBF2_DustAlong(metres, clear) * exp(-OBF2FogLight[0].w) * obf2FogHG(c, OBF2_DUST_FORWARD);
	float3 light = OBF2_FogGlow(OBF2FogLight, OBF2_FogOnScreen(OBF2FogLight, c, view.y, 1.0), FogColor.rgb, view.y);
	return float4(lerp(FogColor.rgb, light, OBF2_FogLow(view.y)), clear);
}

float3 OBF2_LateFog(float3 colour, float4 fog, float dust)
{
	[branch] if (fog.w >= 0.0)
	{
		colour = lerp(fog.rgb, colour, fog.w);
		[branch] if (dust > 0.0005)            // as OBF2_DustOnScreen
		{
			float3 before = obf2FogCurveBack(colour);
			colour += obf2DustLimit(obf2FogCurve(before + OBF2FogLight[0].rgb * dust) - clamp(colour, 1e-3, 0.99), 1.0 - fog.w);
		}
	}
	return colour;
}
#endif
