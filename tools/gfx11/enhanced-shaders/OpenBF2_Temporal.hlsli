// bf2ce-enhanced: where each pixel was one frame ago. Shared by the smooth edges over time (openbf2_taa.fx) and the input of FSR (openbf2_fsrinput.fx), so that both see the same movement.
// Include it after the declarations of TaaX, TaaY, TaaZ, TaaView, TaaSize, TaaTiles, TaaFog, TaaFogColor and of DepthSampler, WorldSampler, SoftSampler, OldSampler, MotionSampler (openbf2_taa.fx explains them).
#ifndef OBF2_TEMPORAL_HLSLI
#define OBF2_TEMPORAL_HLSLI

// The mixing works in brightness and two colour differences. Very bright values are pressed together first, else one bright pixel flickers through all frames.
float3 toMix(float3 c)
{
	c = min(max(c, 0.0), 1000.0);            // a float scene can hold an invalid number or one without end: max gives 0 for the first, min stops the second
	c /= 1.0 + max(c.r, max(c.g, c.b));
	return float3(dot(c, float3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), 0.5 * c.g - 0.25 * (c.r + c.b));
}
float brightness(float3 c) { return toMix(c).x; }

// Depth of the world, or -1 where the weapon is. The weapon has other values than the world in the depth buffer; where it is not, that holds 1 (cleared) or still the world.
float rawDepth(float2 uv)
{
	float world = tex2Dlod(WorldSampler, float4(uv, 0, 0)).r, last = tex2Dlod(DepthSampler, float4(uv, 0, 0)).r;
	return last < 1.0 && last != world ? -1.0 : world;
}

// The lens of a picture in picture scope lies in the picture as a disc: xy = its middle in parts of the picture, zw = 1 / radius in such parts. All zero = there is none. z below 0 = it lies on top of the
// weapon too. The depth there belongs to the world behind it, so nobody knows where its points were one frame ago: no older frame may be used. Drawn without the shift, so it needs none.
#ifndef OBF2_TAA_DISC_GIVEN
float4 TaaDisc : TAADISC;
#endif
bool inLens(float2 uv)
{
	float2 d = (uv - TaaDisc.xy) * TaaDisc.zw;
	return TaaDisc.w > 0.0 && dot(d, d) < 1.0 && (TaaDisc.z < 0.0 || rawDepth(uv) >= 0.0);      // the reticle and the rim are parts of the weapon
}

// Where a thing that stands still was on the old screen: the step from its place now, in parts of the screen. False (y of the place = 10) when it was behind the camera.
float2 stepOfStill(float2 pixel, float raw)
{
	if (raw < 0.0) return float2(0.0, 0.0);                                                // the weapon
	float z = TaaView.y / (raw - TaaView.x);
	float2 fogVals = z * TaaFog.xy + TaaFog.zw;
	float clear = saturate(max(fogVals.y, TaaFogColor.w) - fogVals.x * fogVals.x * fogVals.x);      // calcFog: 1 = no fog
	// The sky goes with the camera: it turns with the view but does not come nearer. It has the largest depth, or the fog of the map lies before it. With a short view distance in the video menu the depth ends before
	// the fog does. Then the fog alone took the sky for a wall at that distance, and clouds got soft while the player moved.
	float close = OBF2_IS_SKY(raw) ? 0.0 : saturate(clear * 8.0);
	float2 uv = (pixel + 0.5) * TaaSize.xy;
	float3 s = float3(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0);
	float3 old = float3(dot(TaaX.xyz, s), dot(TaaY.xyz, s), dot(TaaZ.xyz, s)) * z + float3(TaaX.w, TaaY.w, TaaZ.w) * close;
	if (old.z < 0.05) return float2(0.0, 10.0);
	return float2(old.x / old.z * 0.5 + 0.5, 0.5 - old.y / old.z * 0.5) - uv;
}

// Did something here move by itself? Then one of the four tiles round this pixel knows how far. The one that fits best at this pixel is taken.
// centre = the place in the scene in pixels, middleUv = the same in parts of the screen, from = where a still thing was. Answer in pixels of the scene, on top of the step to `from`.
float2 ownMovement(float2 centre, float2 middleUv, float2 from)
{
	float2 own = 0.0;
	float2 corner = floor(centre / 8.0 - 0.5);
	float4 tile[4];
	float moved = 0.0;
	for (int k = 0; k < 4; ++k)
	{
		tile[k] = tex2Dlod(MotionSampler, float4((corner + float2(k % 2, k / 2) + 0.5) * TaaTiles.xy, 0, 0));
		moved += abs(tile[k].x) + abs(tile[k].y);
	}
	if (moved > 0.0 && TaaUse.x > 0.5)
	{
		float now[5];
		float2 arm[5];
		for (int m = 0; m < 5; ++m)
		{
			arm[m] = float2(m == 1 ? 1.0 : m == 2 ? -1.0 : 0.0, m == 3 ? 1.0 : m == 4 ? -1.0 : 0.0) * TaaSize.xy;
			now[m] = brightness(tex2Dlod(SoftSampler, float4(middleUv + arm[m] + TaaView.zw * TaaSize.xy, 0, 0)).rgb);
		}
		float least = 0.0;
		for (int n = 0; n < 5; ++n) least += abs(brightness(tex2Dlod(OldSampler, float4(from + arm[n], 0, 0)).rgb) - now[n]);
		least = least * 0.8 - 0.01 * clamp((now[0] + now[1] + now[2] + now[3] + now[4]) * 2.0, 0.15, 1.0);      // a still thing is more likely. In the shade all differences are small
		for (int t = 0; t < 4; ++t)
		{
			if (abs(tile[t].x) + abs(tile[t].y) > 0.0)
			{
				float bad = 0.0;
				for (int p = 0; p < 5; ++p) bad += abs(brightness(tex2Dlod(OldSampler, float4(from + tile[t].xy * TaaSize.xy + arm[p], 0, 0)).rgb) - now[p]);
				if (bad < least) { least = bad; own = tile[t].xy; }
			}
		}
	}
	return own;
}

#endif
