// [CHOSEN, not recovered] dx12-enhanced: HDR10 (openbf2.gfx.hdr). What the renderer and the last passes of the picture tell each other. No engine types here.
//
// The game draws the same picture as on a common screen, into the same 8-bit back buffer: HUD, menus, films, picture in picture and screenshots do not change. Beside it the exposure pass
// (openbf2_exposure.fx, OpenBF2ExposureApplyHdr) writes how much brighter each pixel is on a screen that can show more than white. After the HUD the renderer puts the two together and writes HDR10:
// kHdrOutputShader. The idea is the one of a gain map in HDR photos (ISO 21496-1). Without gainMap the picture is the common one at the brightness of "white".
#pragma once
#include <atomic>

struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

struct HdrOutput {
    // Renderer to the passes. How much light the screen gives beside white of the picture: brightest nits / nits of white. 0 = no HDR now (switch off, no HDR screen, DX11, the swap chain was refused).
    std::atomic<float> room{ 0.0f };
    // The passes to the renderer, draw thread, one time in a frame, before the HUD is drawn. The renderer uses them in the next Present and then sets both to null. Both are as large as the back
    // buffer, else the renderer must not use them. They live longer than the frame; Present takes them before the draw thread can free them.
    IDirect3DBaseTexture9* gainMap = nullptr;       // A16B16G16R16F: rgb = factor on the gamma value, 1 = the same
    IDirect3DBaseTexture9* beforeHud = nullptr;     // the picture as it went into the back buffer, before the HUD
};

inline HdrOutput& hdrOutput()
{
    static HdrOutput one;
    return one;
}

// Pixel shader (ps_5_0) of the full-screen draw from the back buffer into the R10G10B10A2 swap chain with DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020.
// t0 = back buffer (8 bits, gamma), t1 = gainMap, t2 = beforeHud. b0: x = nits of white, y = brightest nits, z = 1: t1 and t2 are there, w = number of the frame (dither).
//
// Where the HUD covers the picture it must keep its own brightness, and the back buffer does not tell where that is. But a pixel that the HUD has changed differs from beforeHud, and from the difference
// follows the least cover that can have made it: (before - now) / before where it got darker, (now - before) / (1 - before) where it got brighter. Twice that counts, so half-clear panels
// do not shine. One step of 8 bits is left out: that is rounding.
static const char kHdrOutputShader[] = R"HDR(
Texture2D<float4> Now : register(t0);
Texture2D<float4> Gain : register(t1);
Texture2D<float4> Before : register(t2);
cbuffer Numbers : register(b0) { float White; float Brightest; float HasGain; float Frame; };

// SMPTE ST 2084: nits to signal
float3 toPq(float3 nits)
{
    float3 y = pow(saturate(nits / 10000.0), 0.1593017578125);
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375);
}

float4 main(float4 place : SV_Position) : SV_Target
{
    int3 at = int3(place.xy, 0);
    float3 now = saturate(Now.Load(at).rgb);
    float3 c = now;
    [branch] if (HasGain > 0.5)
    {
        float3 before = saturate(Before.Load(at).rgb);
        float3 change = now - before;
        float3 least = max(abs(change) - 1.0 / 255.0, 0.0) / max(change < 0.0 ? before : 1.0 - before, 8.0 / 255.0);
        float cover = saturate(2.0 * max(least.r, max(least.g, least.b)));
        c = max(now + before * (max(Gain.Load(at).rgb, 0.0) - 1.0) * (1.0 - cover), 0.0);
    }
    // the screen of the game has a plain gamma of 2.2; light of BT.709 to BT.2020
    float3 light = pow(c, 2.2);
    light = float3(dot(light, float3(0.627404, 0.329283, 0.043313)), dot(light, float3(0.069097, 0.919540, 0.011362)), dot(light, float3(0.016391, 0.088013, 0.895595)));
    float3 signal = toPq(min(light * White, Brightest));
    float noise = frac(52.9829189 * frac(dot(place.xy + 5.588238 * fmod(Frame, 64.0), float2(0.06711056, 0.00583715))));
    return float4(saturate(signal + (noise - 0.5) / 1023.0), 1.0);
}
)HDR";

} // namespace bf2gfx11
