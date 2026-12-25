// OpenBF2: the light of lamps, fires and explosions on smoke, worked out in the vertex shader (openbf2.gfx.enhanced.smokeLightFast, off by default). Own code.
// Include only inside `#if OBF2_TIER >= 2015 && OBF2_SM5`, after OpenBF2_ManyLightsApply.hlsli (and OpenBF2_SmokeLight.hlsli in "2026 realistic").
//
// The search through the lamps is the dearest part of a smoke pixel, and dozens of pictures lie over each other in thick smoke. This light changes slowly over one picture, so five places are
// enough: the middle and four round it. The pixel shader only puts them together. Each vertex works out the same numbers, so no edge shows between the two triangles.
// "2026 faithful" gives the whole picture the light of its middle, in the pixel shader too: there one place is enough.
#ifndef OBF2_SMOKELAMPS_HLSLI
#define OBF2_SMOKELAMPS_HLSLI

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
	[branch] if (OBF2_ManyLightsOn() && amount > 0.002)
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
#else
void OBF2_SmokeLampsVertex(float4 centre, float3 view, float4x4 proj, float amount, float turn, out float3 middle)
{
	middle = float3(0.0, 0.0, 0.0);
	[branch] if (OBF2_ManyLightsOn() && amount > 0.002) middle = obf2SmokeLampsHere(centre.xyz, mul(float4(view, 1.0), proj), turn);
}
#endif
#endif
