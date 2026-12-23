// OpenBF2: smoke and dust in the light of the real sun and sky ("2026 realistic", switch openbf2.gfx.pimped.realLight). Own code. Include after OpenBF2_Tier.fxh and FXCommon.fx, inside
// `#if OBF2_REALISM && OBF2_SM5`. The alpha is never touched, so smoke hides as much as in the stock game.
//
// The stock light of a particle (calcParticleLighting) goes from effectShadowColor to effectSunColor. Here the same lookup of the sun (hemi map and height) drives the real sun and sky of the map, with
// the same film curve as the ground (OpenBF2_RealLight.hlsli). In full sun, seen from the side, smoke keeps the brightness that effectSunColor gives it; in the shade of a house it gets as dark as the wall.
//
// Each picture is lit as a ball of smoke. Smoke throws most light forward: with the sun behind the camera it is flat and darker, against the sun its thin edges shine and its middle is grey. The numbers
// were fitted to a path traced ball (optical diameter 6, 97 % of the light kept, Henyey-Greenstein 0.6): rms error 0.09 of the picture brightness over all directions, note 22-realistic-2026.md.
#ifndef OBF2_SMOKELIGHT_HLSLI
#define OBF2_SMOKELIGHT_HLSLI
#include "shaders/OpenBF2_RealLight.hlsli"

static float2 obf2SmokeShape = float2(1.0, 0.5);      // light of the sun on this pixel (1 = mean of a ball seen from the side), share of the sky that it sees

// ball = place on the picture (-1..1). toSun = direction to the sun: x and y as the picture, z = away from the camera along the line of sight. up = z of the direction upwards in the same axes.
float2 OBF2_SmokeBall(float2 ball, float3 toSun, float up)
{
	float r2 = dot(ball, ball);
	ball *= r2 > 0.81 ? 0.9 * rsqrt(r2) : 1.0;         // the corners of the picture lie outside the ball
	r2 = min(r2, 0.81);
	float z = sqrt(1.0 - r2);                          // half of the way through the ball
	float2 light = float2(0.0, 0.0);
	[unroll] for (int j = 0; j < 3; ++j)               // three places on the way: how much smoke lies before them, seen from the camera and from the sun
	{
		float t = 2.0 * z * (float(j) + 0.5) / 3.0, deep = t - z;
		float b = dot(ball, toSun.xy) + deep * toSun.z;
		float way = t - b + sqrt(max(b * b + 1.0 - r2 - deep * deep, 0.0));
		light += exp(float2(-2.25, -0.25) * way);      // light that was scattered once or little, light that was scattered often
	}
	light *= 2.0 * z / 3.0;
	float phase = 0.75 * pow(max(1.25 - toSun.z, 0.05), -1.5);
	float lit = 5.28 * phase * light.x + 0.633 * light.y;
	lit = lerp(0.68 + 0.36 * phase, lit, OBF2_SMOKE_BALL);      // many pictures lie over each other and even it out
	float side = ball.y * sqrt(saturate(1.0 - up * up)) - z * up;                // height of the side of the ball that is seen, -1..1
	return float2(min(lit, OBF2_SMOKE_SUN_MOST), 0.5 + 0.5 * side);
}

// Vertex shader: the axes that OBF2_SmokeBall wants, for a picture whose middle lies at `centre` (view space). xyz = to the sun, w = up. The line of sight counts, not the middle of the screen.
float4 OBF2_SmokeAxes(float3 centre, float3 toSunView, float3 upView)
{
	float3 along = normalize(centre + float3(0.0, 0.0, 1e-3));
	float3 right = normalize(cross(float3(0.0, 1.0, 0.0), along));
	return float4(dot(toSunView, right), dot(toSunView, cross(along, right)), dot(toSunView, along), dot(upView, along));
}

// In place of calcParticleLighting. factor = light factor of the particle, 0 for fire and sparks: unchanged.
float3 OBF2_SmokeLight(float lm, float lmOffset, float factor)
{
	float lut = saturate(lm + lmOffset);
	float3 stock = lerp(effectShadowColor, effectSunColor, lut);
	float3 sun = OBF2RealLight[0].rgb, sky = OBF2RealLight[1].rgb;
	float height = OBF2RealLight[1].w;
	const float ground = 0.2;                          // of the light on the ground comes back up
	float3 around = lerp(ground * (sun * height * lut + sky), sky, obf2SmokeShape.y);
	float open = obf2Lum(sun + 0.5 * sky + 0.5 * ground * (sun * height + sky));
	float3 real = obf2Lum(effectSunColor) * obf2Film((sun * lut * obf2SmokeShape.x + around) / max(open, 0.01));
	return lerp(float3(1.0, 1.0, 1.0), lerp(stock, real, OBF2RealLight[0].w), factor);
}
#define calcParticleLighting(lm, lmOffset, lightFactor) OBF2_SmokeLight(lm, lmOffset, lightFactor)
#endif
