// OpenBF2: a calm shine on things far away (switch openbf2.gfx.enhanced.specularAA, tier 2020 and up, off by default). Own code, text book formulas.
// Include inside `#if OBF2_TIER >= 2020 && OBF2_SM5`.
//
// A smooth surface with bumps or edges that are smaller than a pixel mirrors the sun in some pixels and not in the next ones, and in the next frame in others: the picture glitters. What the eye should see is the
// mean over the pixel, and that is a wider and weaker highlight. So the surface counts as rougher where its normal differs inside one pixel:
//   1. how far the normal and the half vector turn from this pixel to the next one (Kaplanyan and others 2016, Tokuyoshi and Kaplanyan 2019). The half vector lies in the frame of the surface, so it turns with
//      a round barrel or a fender too, where the normal of the bumps alone knows nothing
//   2. how much the bumps under this pixel differ from each other, where a pixel covers more than one texel of the normal map (as Toksvig 2005, but measured with four reads: the small mip levels of this game may
//      have normals of length 1 again, and then their length says nothing)
// The larger of the two counts, since they see the same bumps. Close to a surface both are 0 and nothing changes.
// The light of the highlight, summed over all directions, stays: where it gets wider it gets weaker by the same amount.
//
//   OBF2SurfaceParams.x = 1 for the switch surface, plus a quarter of the strength of this switch. So everybody who asks for `surface` compares with 0.5
#ifndef OBF2_SPECULARAA_HLSLI
#define OBF2_SPECULARAA_HLSLI

float4 OBF2SurfaceParams;            // see OpenBF2_Surface.hlsli

float OBF2_SpecAA() { return saturate(4.0 * frac(OBF2SurfaceParams.x)); }

// What a turn of the lobe inside one pixel adds to a2 (roughness to the power of 4). apart = normal - half vector, both of length 1 and in the same frame. Not inside a branch.
float OBF2_SpecTurn(float3 apart)
{
	float3 x = ddx(apart), y = ddy(apart);
	return min(0.5 * (dot(x, x) + dot(y, y)), OBF2_SPECAA_MOST);
}

// The same from the bumps under this pixel. dx, dy = size of the pixel in uv, sizes = size of the texture (enhancedSizeCode, OpenBF2_CloseDetail.hlsli). Below 1 = not known: 0
float OBF2_SpecBumps(sampler2D bumps, float2 uv, float2 dx, float2 dy, float sizes)
{
	float high = floor(abs(sizes) / 4096.0);
	float2 size = 4.0 * float2(abs(sizes) - 4096.0 * high, high);
	float share = saturate(0.5 * log2(max(max(length(dx * size), length(dy * size)), 1.0)));      // 0 where a texel is as large as a pixel, 1 from four texels on
	float spread = 0.0;
	[branch] if (share > 0.0 && OBF2SurfaceParams.x > 0.0 && frac(OBF2SurfaceParams.x) > 0.0)
	{
		// Four places in the pixel, turned against its rows, with the mip level two steps finer than the pixel. Checked by calculation on a random bumpy surface, 16 texels in a pixel: the error against the true mean
		// halves, and the pixels differ about as much from each other as they should. Without this the highlight was up to 1.5 times too bright in all, and twice as restless.
		float2 fx = 0.25 * dx, fy = 0.25 * dy;
		float3 a = tex2Dgrad(bumps, uv + 0.125 * dx + 0.375 * dy, fx, fy).xyz * 2.0 - 1.0, b = tex2Dgrad(bumps, uv - 0.375 * dx + 0.125 * dy, fx, fy).xyz * 2.0 - 1.0;
		float3 c = tex2Dgrad(bumps, uv - 0.125 * dx - 0.375 * dy, fx, fy).xyz * 2.0 - 1.0, d = tex2Dgrad(bumps, uv + 0.375 * dx - 0.125 * dy, fx, fy).xyz * 2.0 - 1.0;
		float4 lengths = max(float4(length(a), length(b), length(c), length(d)), 0.2);
		float mean = length(a / lengths.x + b / lengths.y + c / lengths.z + d / lengths.w) * 0.25;
		// A mip level that did average the normals has shorter ones. The compression of the texture makes them a little shorter or longer too: that much says nothing
		float within = max(1.0 - OBF2_SPECAA_NOISE - 0.25 * dot(lengths, float4(1.0, 1.0, 1.0, 1.0)), 0.0);
		spread = share * min(2.0 * (1.333 * (1.0 - mean) + within), OBF2_SPECAA_MOST);      // 1.333: four samples show three quarters of the spread
	}
	return spread;
}

// Roughness with what a pixel adds to it. more = added a2
float OBF2_SpecRough(float rough, float more)
{
	rough *= rough;
	return more > 0.0 ? sqrt(sqrt(min(rough * rough + more, 1.0))) : sqrt(rough);
}

// pow(c, power) of a highlight round the mirrored direction, wider by `more` and weaker by as much. more = OBF2_SpecTurn of the mirrored direction (it turns twice as far as the normal)
float OBF2_SpecPow(float c, float power, float more)
{
	float a = 2.0 / (power + 2.0), wider = 2.0 / max(min(a + more, max(a, 0.4)), 1e-5) - 2.0;
	return more > 0.0 ? pow(max(c, 1e-4), wider) * (wider + 1.0) / (power + 1.0) : pow(c, power);
}
#endif
