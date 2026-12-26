// OpenBF2: the light of lamps, fires and explosions on smoke, worked out in the vertex shader (openbf2.gfx.enhanced.smokeLightFast, off by default). Own code.
// Include only inside `#if OBF2_TIER >= 2015 && OBF2_SM5`, after OpenBF2_ManyLightsApply.hlsli (and OpenBF2_SmokeLight.hlsli in "2026 realistic").
//
// The search through the lamps is the dearest part of a smoke pixel, and dozens of pictures lie over each other in thick smoke. This light changes slowly over one picture, so five places are
// enough: the middle and four round it. The pixel shader only puts them together. Each vertex works out the same numbers, so no edge shows between the two triangles.
// "2026 faithful" gives the whole picture the light of its middle, in the pixel shader too: there one place is enough.
#ifndef OBF2_SMOKELAMPS_HLSLI
#define OBF2_SMOKELAMPS_HLSLI
#include "shaders/OpenBF2_SmokeSwitch.hlsli"

// Light at one place. clip = where it lies on the screen; the lights of the nearest tile count for a place beside the picture. turn = fixed for each picture of smoke, or a soft shadow flickers while it moves.
float3 obf2SmokeLampsHere(float3 world, float4 clip, float turn)
{
	if (clip.w <= 0.0) return float3(0.0, 0.0, 0.0);
	clip.xy = clamp(clip.xy, -clip.w, clip.w);
	obf2LampTurn = turn;
	return OBF2_ManyLightsAtWorld(world, float3(0.0, 0.0, 0.0), clip);
}

// Vertex shader. centre = middle of the picture (w = its size), view = the same in the space of the camera, amount = light factor * alpha as the pixel shader has them.
#if OBF2_REALISM
#define OBF2_SMOKELAMPS_AT 0.6364            // 0.9 / sqrt(2): four places on the edge of the ball that OBF2_SmokeSide draws
void OBF2_SmokeLampsVertex(float4 centre, float3 view, float4x4 proj, float amount, float turn, out float3 middle, out float3 right, out float3 up, out float3 rim)
{
	middle = right = up = rim = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2_ManyLightsOn() && OBF2_SMOKELAMPS_ON && amount > 0.002)
	{
		[loop] for (int k = 0; k < 5; ++k)
		{
			float2 ball = k == 4 ? float2(0.0, 0.0) : float2(k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0) * OBF2_SMOKELAMPS_AT;
			float4 clip = mul(float4(view.xy + ball * (0.5 * centre.w), view.z, 1.0), proj);
			float3 light = obf2SmokeLampsHere(centre.xyz + OBF2_SmokeSide(ball, clip) * (0.5 * centre.w), clip, turn);
			if (k == 4) middle = light;
			else
			{
				right += light * (ball.x * (0.25 / (OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT)));
				up += light * (ball.y * (0.25 / (OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT)));
				rim += light * 0.25;
			}
		}
		rim = (rim - middle) / (2.0 * OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT);
	}
}

// Pixel shader: a curved surface through the five places. ball = place on the picture, as in OBF2_SmokeSide.
float3 OBF2_SmokeLamps(float2 ball, float3 middle, float3 right, float3 up, float3 rim)
{
	ball *= min(1.0, 0.9 * rsqrt(max(dot(ball, ball), 1e-6)));
	return max(middle + right * ball.x + up * ball.y + rim * dot(ball, ball), 0.0);
}

// smokeLightFast 2: the shade of houses in the smoke and the light of the sky and of the walls round it come from the vertices too. The places are the same four, and the middle for the second one.
// sunX, sunY = share of the way through the ball that has the sun, at the four places (obf2SmokeSeen.x and .y). room.. = OBF2_SmokeLampsVertex for the light round the place. known.x = share of that light,
// known.y = obf2AirKnown. What this gives up: the edge of a shadow in the smoke is as wide as one picture of smoke, and the depth of the smoke before a wall does not count.
// No texture for hills and far shade here: a vertex shader has four textures, and lamps, their shadows, the sun map and the light of the level take them.
void OBF2_SmokeWorldVertex(float4 centre, float3 view, float4x4 proj, float amount, out float4 sunX, out float4 sunY, out float3 middle, out float3 right, out float3 up, out float3 rim, out float2 known)
{
	sunX = float4(0.0, 0.0, 0.0, 0.0);
	sunY = float4(1.0, 1.0, 1.0, 1.0);
	middle = right = up = rim = float3(0.0, 0.0, 0.0);
	known = float2(0.0, 0.0);
	[branch] if (amount > 0.002 && OBF2_SMOKELIGHT_ON)
	{
		float3 eye = float3(OBF2ClipToWorld[0].w, OBF2ClipToWorld[1].w, OBF2ClipToWorld[2].w);
		bool sunOn = OBF2_SunMapOn(), roomOn = OBF2BouncePlace[0].w > 0.5 && OBF2RealLight[0].w > 0.0;
		[loop] for (int k = 0; k < 5; ++k)
		{
			float2 ball = k == 4 ? float2(0.0, 0.0) : float2(k & 1 ? 1.0 : -1.0, k & 2 ? 1.0 : -1.0) * OBF2_SMOKELAMPS_AT;
			float4 clip = mul(float4(view.xy + ball * centre.w, view.z, 1.0), proj);
			float3 ray = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw), dot(OBF2ClipToWorld[1].xyz, clip.xyw), dot(OBF2ClipToWorld[2].xyz, clip.xyw));
			float3 world = ray + eye;
			[branch] if (roomOn)
			{
				float4 light = OBF2_BounceAir(world, OBF2_SmokeSide(ball, clip));
				if (k == 4) { middle = light.rgb; known.x = light.a; }
				else
				{
					right += light.rgb * (ball.x * (0.25 / (OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT)));
					up += light.rgb * (ball.y * (0.25 / (OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT)));
					rim += light.rgb * 0.25;
				}
			}
			[branch] if (sunOn && k < 4)
			{
				// Eight points in this quarter of the ball, from its front to its back and spread to the sides. The lower half of a picture often lies in the floor, where nobody sees it and no sun is: such a place moves up.
				float lift = max(centre.y - 0.25 * centre.w - world.y, 0.0);
				obf2SmokeWay(ray, world + float3(0.0, lift, 0.0), centre.w);
				float2 sum = float2(0.0, 0.0);
				float wide = 0.3 * centre.w / OBF2SunMap[obf2AirPicture + 3].y;      // texels
				[loop] for (int j = 0; j < 8; ++j)
				{
					float turn = 2.4 * float(j);
					float2 off = float2(cos(turn), sin(turn)) * wide;
					sum += obf2SmokeSunAt(0.7 * (float(j) - 3.5) / 4.0, off * 0.5 + 0.5);      // 0..1 there means a texel to each side
				}
				sum *= 0.125;
				if (k == 0) { sunX.x = sum.x; sunY.x = sum.y; }
				else if (k == 1) { sunX.y = sum.x; sunY.y = sum.y; }
				else if (k == 2) { sunX.z = sum.x; sunY.z = sum.y; }
				else { sunX.w = sum.x; sunY.w = sum.y; }
				known.y += 0.25 * obf2AirKnown;
			}
		}
		rim = (rim - middle) / (2.0 * OBF2_SMOKELAMPS_AT * OBF2_SMOKELAMPS_AT);
	}
}

// Pixel shader, in place of OBF2_SmokeLine and OBF2_SmokeBall. ball = place on the picture.
void OBF2_SmokeBallFast(float2 ball, float4 clip, float3 toSun, float up, float4 sunX, float4 sunY, float known)
{
	float3 world = float3(dot(OBF2ClipToWorld[0].xyz, clip.xyw) + OBF2ClipToWorld[0].w, dot(OBF2ClipToWorld[1].xyz, clip.xyw) + OBF2ClipToWorld[1].w, dot(OBF2ClipToWorld[2].xyz, clip.xyw) + OBF2ClipToWorld[2].w);
	obf2SmokeHill = min(OBF2_HillSun(world), OBF2_FarSun(world, 0.0));
	obf2AirKnown = known;
	float2 at = saturate(ball * (0.5 / OBF2_SMOKELAMPS_AT) + 0.5);
	float4 part = float4((1.0 - at.x) * (1.0 - at.y), at.x * (1.0 - at.y), (1.0 - at.x) * at.y, at.x * at.y);
	OBF2_SmokeBallKnown(ball, toSun, up, float2(dot(sunX, part), dot(sunY, part)));
}
#else
void OBF2_SmokeLampsVertex(float4 centre, float3 view, float4x4 proj, float amount, float turn, out float3 middle)
{
	middle = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2_ManyLightsOn() && OBF2_SMOKELAMPS_ON && amount > 0.002) middle = obf2SmokeLampsHere(centre.xyz, mul(float4(view, 1.0), proj), turn);
}
#endif
#endif
