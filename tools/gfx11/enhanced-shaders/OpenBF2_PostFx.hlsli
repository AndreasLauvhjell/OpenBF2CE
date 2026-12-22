// OpenBF2 enhanced path: HDR tone map, depth of field, soft particles, SSAO helpers. UNCOMPILED, UNTESTED. Own code.
#ifndef OPENBF2_POSTFX_HLSLI
#define OPENBF2_POSTFX_HLSLI

// ---- HDR resolve ----
// Default must reproduce the vanilla (clamped 8 bit) look: with exposure 1 and mode 0 the curve is the identity
// clamp, so only values above 1.0 (which vanilla lost) differ from the old picture. Mode 1 = Reinhard-extended shoulder
// that starts at `shoulderStart`, mode 2 = ACES-style fit.
float3 OBF2_ToneMap(float3 c, float exposure, int mode, float shoulderStart)
{
    c *= exposure;
    if (mode == 0) return saturate(c);
    if (mode == 1) {
        const float3 over = max(c - shoulderStart, 0.0);
        const float room = 1.0 - shoulderStart;
        return min(c, shoulderStart) + room * over / (over + room);
    }
    const float a = 2.51, b = 0.03, d = 2.43, e = 0.59, f = 0.14;
    return saturate((c * (a * c + b)) / (c * (d * c + e) + f));
}

// ---- soft particles ----
// sceneDepth and particleDepth are linear view depths in metres. Returns the alpha multiplier.
float OBF2_SoftParticle(float sceneDepth, float particleDepth, float fadeDistance)
{
    return saturate((sceneDepth - particleDepth) / max(fadeDistance, 1e-3));
}

// ---- depth of field: circle of confusion in pixels, thin lens ----
float OBF2_CocPixels(float linearDepth, float focusDistance, float focalLengthMm, float apertureF, float sensorMm, float screenHeightPx)
{
    const float f = focalLengthMm * 0.001, s = focusDistance;
    const float coc = abs(linearDepth - s) / max(linearDepth, 1e-3) * (f * f) / (apertureF * max(s - f, 1e-3));
    return coc / (sensorMm * 0.001) * screenHeightPx;
}

// ---- SSAO: hemisphere samples in view space, horizon-style, 8 taps ----
// depthTex holds linear view depth; `invProj` rebuilds the view position. Radius in metres. Returns occlusion 0 (open)..1.
float OBF2_Ssao(Texture2D<float> depthTex, SamplerState pointClamp, float2 uv, float3 viewPos, float3 viewNormal,
                float4x4 proj, float radius, float bias, float2 noise)
{
    static const float2 taps[8] = { float2(0.71, 0.0), float2(-0.5, 0.5), float2(0.0, -0.9), float2(0.8, 0.6),
                                    float2(-0.9, -0.2), float2(0.3, 0.3), float2(-0.3, -0.7), float2(0.6, -0.5) };
    float occ = 0;
    [unroll] for (int i = 0; i < 8; ++i) {
        const float2 r = float2(taps[i].x * noise.x - taps[i].y * noise.y, taps[i].x * noise.y + taps[i].y * noise.x);
        const float3 samplePos = viewPos + (float3(r, 0.5 + 0.5 * frac(i * 0.618)) * radius);
        const float4 clip = mul(float4(samplePos, 1.0), proj);
        const float2 suv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
        const float sceneZ = depthTex.SampleLevel(pointClamp, suv, 0);
        const float range = smoothstep(0.0, 1.0, radius / max(abs(viewPos.z - sceneZ), 1e-3));
        occ += (sceneZ < samplePos.z - bias ? 1.0 : 0.0) * range;
    }
    return occ * 0.125;
}
#endif
