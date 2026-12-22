// OpenBF2 enhanced path: sun shadows for terrain, overgrowth and undergrowth receivers. UNCOMPILED, UNTESTED. Own code.
// Inspiration: retail Xpack TerrainShader_Shadows.hlsl (structure only). Design: docs/bf2ce/dx12-pimped.md
//
// The engine already renders the sun shadow map (mode 4: one sun-aligned ortho map, R16F or D16, depth compared by hand).
// Receivers need: the map, ShadowTrapMat (world -> shadow clip, same matrix the static meshes use), and the texel size.
#ifndef OPENBF2_SHADOWS_HLSLI
#define OPENBF2_SHADOWS_HLSLI

sampler2D  OBF2_ShadowMap;       // the existing ShadowMap parameter of the receiver effect
float4x4   OBF2_ShadowTrapMat;   // ShadowTrapMat
float4     OBF2_ShadowParams;    // x = 1/mapSize (texel), y = bias in light depth units, z = softness in texels (0.5 = vanilla), w = blend start 0..1

// 1 = lit, 0 = shadowed. 4 taps of a rotated grid, bilinear weights by hand (R16F cannot use hardware PCF).
float OBF2_SunShadow(float3 worldPos)
{
    const float4 clip = mul(float4(worldPos, 1.0), OBF2_ShadowTrapMat);
    const float3 p = clip.xyz / clip.w;
    const float2 uv = p.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0)) return 1.0;          // outside the map: unshadowed (same as retail)
    const float t = OBF2_ShadowParams.x, soft = OBF2_ShadowParams.z;
    const float2 o = soft * t;
    float lit = 0;
    lit += (tex2Dlod(OBF2_ShadowMap, float4(uv + float2( o.x,  o.y), 0, 0)).r + OBF2_ShadowParams.y >= p.z) ? 1 : 0;
    lit += (tex2Dlod(OBF2_ShadowMap, float4(uv + float2(-o.x,  o.y), 0, 0)).r + OBF2_ShadowParams.y >= p.z) ? 1 : 0;
    lit += (tex2Dlod(OBF2_ShadowMap, float4(uv + float2( o.x, -o.y), 0, 0)).r + OBF2_ShadowParams.y >= p.z) ? 1 : 0;
    lit += (tex2Dlod(OBF2_ShadowMap, float4(uv + float2(-o.x, -o.y), 0, 0)).r + OBF2_ShadowParams.y >= p.z) ? 1 : 0;
    // fade out at the map edge so the shadow does not end in a line
    const float2 edge = saturate((0.5 - abs(uv - 0.5)) / max(1.0 - OBF2_ShadowParams.w, 1e-3) * 0.5);
    return lerp(1.0, lit * 0.25, min(edge.x, edge.y));
}

// No double shadow: terrain and objects carry baked sun shadow in the lightmap green channel. Dynamic shadow is applied
// only where the baked value says "sun reaches here"; where the lightmap is already dark, the product would shadow twice.
// bakedSun = lightmap.g. Returns the factor for the sun term.
float OBF2_CombineBakedAndDynamic(float bakedSun, float dynamicLit)
{
    return bakedSun * lerp(dynamicLit, 1.0, saturate(1.0 - bakedSun * 2.0));
}
#endif
