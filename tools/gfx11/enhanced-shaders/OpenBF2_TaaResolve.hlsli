// bf2ce-enhanced: smooth edges over time, the step that puts the old and the new picture together. Used by the pixel shader (openbf2_taa.fx, draw 2) and by the compute shader (openbf2_taa_resolve.hlsl), so both
// give the same picture. openbf2_taa.fx explains the method and the names. Include it after OpenBF2_Temporal.hlsli. The file that includes this one says how a neighbour is read:
//   OBF2_TAA_COLOUR(q)  toMix of the scene at pixel q      OBF2_TAA_RAW(q)  rawDepth there
#ifndef OBF2_TAARESOLVE_HLSLI
#define OBF2_TAARESOLVE_HLSLI

float3 fromMix(float3 m)
{
	float a = m.x - m.z;
	float3 c = max(float3(a + m.y, m.x + m.z, a - m.y), 0.0);
	return c / max(1.0 - max(c.r, max(c.g, c.b)), 0.004);
}

// The old picture between its pixels, with a filter that keeps it sharp (Catmull-Rom, five fetches).
float3 oldPicture(float2 uv)
{
	float2 at = uv * TaaOut.zw, middle = floor(at - 0.5) + 0.5, f = at - middle;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2;
	float2 p0 = (middle - 1.0) * TaaOut.xy, p12 = (middle + w2 / w12) * TaaOut.xy, p3 = (middle + 2.0) * TaaOut.xy;
	float up = w12.x * w0.y, left = w0.x * w12.y, centre = w12.x * w12.y, right = w3.x * w12.y, down = w12.x * w3.y;
	float3 sum = tex2Dlod(OldSampler, float4(p12.x, p0.y, 0, 0)).rgb * up + tex2Dlod(OldSampler, float4(p0.x, p12.y, 0, 0)).rgb * left
	           + tex2Dlod(OldSampler, float4(p12.x, p12.y, 0, 0)).rgb * centre + tex2Dlod(OldSampler, float4(p3.x, p12.y, 0, 0)).rgb * right
	           + tex2Dlod(OldSampler, float4(p12.x, p3.y, 0, 0)).rgb * down;
	return max(sum / (up + left + centre + right + down), 0.0);
}

float4 resolveAt(float2 tex)
{
	float2 middleUv = (floor(tex * TaaOut.zw) + 0.5) * TaaOut.xy;
	[branch] if (inLens(middleUv)) return float4(min(max(tex2Dlod(SoftSampler, float4(middleUv, 0, 0)).rgb, 0.0), 1000.0), 0.0);      // as it is. The limits as in toMix
	float2 centre = middleUv * TaaSize.zw, pixel = floor(centre);                          // this place and its pixel in the scene
	float2 stretch = TaaOut.zw * TaaSize.xy;                                               // pixels of the finished picture in one pixel of the scene
	float2 last = TaaSize.zw - 2.0;                                                        // the shift can leave the outermost row and column undrawn: they take their neighbour
	float3 sum = 0.0, square = 0.0, low = 10.0, high = -10.0, fresh = 0.0;
	float weights = 0.0, nearest = 2.0;
	float2 place = pixel;
	for (int y = -1; y <= 1; ++y)
	{
		for (int x = -1; x <= 1; ++x)
		{
			float2 q = clamp(pixel + float2(x, y), 1.0, last);
			float3 c = OBF2_TAA_COLOUR(q);
			sum += c;
			square += c * c;
			low = min(low, c);
			high = max(high, c);
			// Pixel q shows the point q - shift of the picture without shift. The nearer to the middle of our pixel, the more it counts.
			float2 d = (q + 0.5 - TaaView.zw - centre) * stretch;
			float w = exp(-OBF2_TAA_FILTER * dot(d, d));
			fresh += c * w;
			weights += w;
			float raw = OBF2_TAA_RAW(q);
			if (raw < nearest) { nearest = raw; place = q; }                               // an edge moves with the thing in front
		}
	}
	fresh /= max(weights, 1e-6);
	// A smaller scene does not have a sample in every pixel of the finished picture in every frame. Then the new picture counts less there, and the old one keeps its detail.
	float sampled = stretch.x > 1.01 ? saturate(weights * OBF2_TAA_SAMPLED) : 1.0;
	float2 from = middleUv + stepOfStill(place, nearest);

	// Still view, full-size scene: how often did this pixel show the same as 8 frames before? The alpha of the old picture counts it, 1 = 32 times.
	float again = 0.0, steady = 0.0;
	float2 range = 0.0;                                                                    // darkest and brightest of the last 8 frames
	// Not for the weapon in our hands: it moves while the camera stands still. In the shade it differs so little from the ground that it seemed to repeat itself, and its old pixels stayed where it had been.
	[branch] if (TaaUse.x > 0.5 && TaaUse.y > 0.5 && stretch.x < 1.01 && nearest >= 0.0)
	{
		float4 at = float4((pixel + 0.5) * TaaSize.xy, 0, 0), older = tex2Dlod(OldSampler, float4(from, 0, 0));
		float4 first = tex2Dlod(FirstSampler, at), second = tex2Dlod(SecondSampler, at);
		range = float2(min(min(min(first.x, first.y), min(first.z, first.w)), min(min(second.x, second.y), min(second.z, second.w))),
		               max(max(max(first.x, first.y), max(first.z, first.w)), max(max(second.x, second.y), max(second.z, second.w))));
		float4 part = TaaUse.z > 3.5 ? second : first;
		float then = dot(part, float4(abs(TaaUse.zzzz - (TaaUse.z > 3.5 ? 4.0 : 0.0) - float4(0, 1, 2, 3)) < 0.5));
		float now = brightness(tex2Dlod(SceneSampler, at).rgb);
		float differs = abs(now - then) / (min(OBF2_TAA_AGAIN, 0.002 + OBF2_TAA_AGAIN_DARK * max(now, then)) + OBF2_TAA_AGAIN_PART * abs(brightness(older.rgb) - now));
		again = older.a * 32.0;
		again = differs > 2.5 ? 0.0 : differs < 1.0 ? min(again + 1.0, 32.0) : max(again - 3.0 * (differs - 1.0), 0.0);
		steady = saturate((again - 7.0) / 8.0) * saturate((range.y - range.x - OBF2_TAA_THIN) / 0.03);
	}
	[branch] if (steady <= 0.0) from += ownMovement(centre, middleUv, from) * TaaSize.xy;  // a thing that repeats itself does not move, also when its flicker looks like that
	if (TaaUse.x < 0.5 || min(from.x, from.y) < 0.0 || max(from.x, from.y) > 1.0) return float4(fromMix(fresh), 0.0);

	float3 mean = sum / 9.0, spread = sqrt(max(square / 9.0 - mean * mean, 0.0)) * OBF2_TAA_SPREAD + 0.0005;
	// Alpha of the old picture = how much the brightness of this place usually differs between frames. A wire or a joint in a wall that only some frames hit may differ that much, so it is not
	// taken for something wrong. Where a thing went away, the old place did not flicker, and the limit stays narrow. Only for a smaller scene. At full size a trail would stay behind
	// soldiers, so `steady` does this work there, and alpha counts for it.
	float usual = tex2Dlod(OldSampler, float4(from, 0, 0)).a;
	float3 extra = usual * OBF2_TAA_USUAL * saturate(stretch.x * 2.0 - 2.0) * float3(1.0, 0.5, 0.5);
	float3 most = min(mean + spread, high) + extra, least3 = max(mean - spread, low) - extra;
	float3 middle = 0.5 * (most + least3), room = max(0.5 * (most - least3), 0.0005);
	float3 before = toMix(oldPicture(from));
	float3 off = (before - middle) / room;
	float outside = max(abs(off.x), max(abs(off.y), abs(off.z)));
	float3 kept = outside > 1.0 ? middle + (before - middle) / outside : before;
	float3 whole = before;                                                                 // steady: anything that the last 8 frames showed here may stay
	whole.x = clamp(before.x, min(range.x - 0.01, least3.x), max(range.y + 0.01, most.x));
	kept = lerp(kept, whole, steady);
	// How much of the old picture had to go, in brightness that one can see. Much = something moved here, or the light changed: then take more of the new picture.
	float wrong = saturate((abs(before.x - kept.x) - 0.01) / OBF2_TAA_WRONG);
	float speed = saturate(length((from - middleUv) * TaaOut.zw) * 0.25);
	float fraction = lerp(lerp(OBF2_TAA_NEW, OBF2_TAA_NEW_MOVING, speed) * sampled, OBF2_TAA_NEW_WRONG, wrong);
	fraction = lerp(fraction, max(1.0 / (again + 1.0), 1.0 / 32.0), steady);
	if (stretch.x < 1.01) return float4(fromMix(lerp(kept, fresh, fraction)), again / 32.0);
	return float4(fromMix(lerp(kept, fresh, fraction)), lerp(usual, min(abs(before.x - fresh.x), 0.25), lerp(OBF2_TAA_USUAL_NEW * sampled, 0.5, wrong)));
}
#endif
