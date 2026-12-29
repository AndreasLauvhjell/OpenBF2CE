// [CHOSEN, not recovered] See EnhancedWaterDefines.h. Built 2026-12-22; the water look itself is not tested.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedWaterDefines.h"
#include "EnhancedNight.h"                // enhancedNightOn
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"   // bf2gfx11::active(): DX11/DX12 renderer chosen by BF2_GFX_DX11 / BF2_GFX_DX12

namespace dice { namespace hfe { namespace geom {

std::string enhancedWaterDefines()
{
    const ::bf2gfx11::enhanced::Switches& s = ::bf2gfx11::enhanced::get();
    const bool fresnel = s.waterFresnel.load(std::memory_order_relaxed) != 0;
    const bool glitter = s.waterGlitter.load(std::memory_order_relaxed) != 0;
    const bool depth = s.waterDepthColor.load(std::memory_order_relaxed) != 0;
    // OBF2_SM5 = 1 only when the DX11/DX12 layer is the renderer (every pass is then compiled as ps_5_0/vs_5_0, see Sm5Compiler.cpp sm5Profile).
    // Shaders of the 2015/2026 tiers branch on it and keep the D3D9 content in the #else part. Defining an unused macro changes nothing.
    std::string text(::bf2gfx11::active() ? "\n#define OBF2_SM5 1\n" : "");   // D3D9: nothing, so `#if OBF2_SM5` is 0 and the text stays exactly stock
    // The shaders of 2026 leave the code of the night out (OpenBF2_Night.hlsli). In this text and not only in the list of ShaderManager.cpp, because the text also names the cache folder: a level of the
    // night never gets an effect of the day. Renderer::handleLevelPreLoad loads all shaders again when the kind of the level changes.
    if (::bf2gfx11::active() && !enhancedNightOn()) text += "#define OBF2_DAY_LEVEL 1\n";
    if (!fresnel && !glitter && !depth)
        return text;
    if (text.empty()) text = "\n";
    text += "#define OBF2_WATER_LOOK 1\n";
    if (fresnel) text += "#define OBF2_WATER_FRESNEL 1\n";
    if (glitter) text += "#define OBF2_WATER_GLITTER 1\n";
    if (depth)   text += "#define OBF2_WATER_DEPTHCOLOR 1\n";
    return text;
}

} } }
#endif
