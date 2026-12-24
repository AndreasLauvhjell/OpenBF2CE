// [CHOSEN, not recovered] See EnhancedSkyPicture.h.
#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/Frontier.h"                 // logf
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "EnhancedSkyPicture.h"
#include "EnhancedShaderRedirect.h"                    // enhancedTierRealism
#include "SkyDome.h"
#include "../GeomMisc/FSQuadDrawer.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/DrawListContexts.h"             // playListsJoin
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include <chrono>
#include <string>

namespace dice { namespace hfe {

namespace dx9rend { extern void* g_shaderManager; }    // ShaderManager.cpp

namespace geom {

extern IBase* g_SkyDome;                               // ModuleGeom.cpp
void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture);      // XpLightManager.cpp

namespace {
constexpr unsigned int kSize = 512, kWide = 768;       // as in OpenBF2_SkyMirror.hlsli
constexpr double kSeconds = 0.25;                      // clouds move slowly

struct Pictures
{
    dx9rend::EngineTexture* dome = 0;                  // the flat sky as the game shows it
    dx9rend::EngineTexture* light = 0;                 // what the shaders read
    bool   failed = false;
    bool   drawn = false;                              // `light` holds the sky of this level
    double when = 0.0;
};
Pictures g_pictures;                                   // draw thread only

double nowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
bool wanted()
{
    return ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().skyMirror.load(std::memory_order_relaxed) != 0 && enhancedTierRealism() != 0;
}
dx9rend::Effect* skyEffect()
{
    static dx9rend::Effect* effect = 0;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        if (dx9rend::effectSourceExists("shaders/openbf2_skypicture.fx"))      // a missing file would open the retail "not found" retry dialog
            effect = static_cast<dx9rend::Effect*>(dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_skypicture"));
    }
    return effect;
}
bool makeTextures()
{
    if (g_pictures.light) return true;
    if (g_pictures.failed) return false;
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_pictures.dome = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(kSize, kSize, D3DFMT_A8R8G8B8, 1, D3DUSAGE_RENDERTARGET, 0));
    g_pictures.light = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(kWide, kSize, D3DFMT_A16B16G16R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    const bool good = g_pictures.dome && g_pictures.light;
    ::renddx9abi::logf("[enhanced sky] picture of the sky %ux%u %s", kWide, kSize, good ? "created" : "FAILED");
    if (!good) { enhancedSkyPictureRelease(); g_pictures.failed = true; }
    return good;
}
} // namespace

void enhancedSkyPictureRelease()
{
    if (g_pictures.dome) dx9rend::textureReleaseRef(g_pictures.dome);          // nulls the slot
    if (g_pictures.light) dx9rend::textureReleaseRef(g_pictures.light);
    g_pictures = Pictures();
}

void enhancedSkyPictureDraw()
{
    if (!wanted())
    {
        g_pictures.drawn = false;                      // the textures stay for the next time: a map change must not free what a recorded list holds
        return;
    }
    SkyDome* const sky = static_cast<SkyDome*>(g_SkyDome);
    if (!sky || !sky->enhancedHasPicture()) { g_pictures.drawn = false; return; }
    const double now = nowSeconds();
    if (g_pictures.drawn && now - g_pictures.when < kSeconds) return;
    dx9rend::Effect* const effect = skyEffect();
    if (!effect || !makeTextures()) return;
    g_pictures.when = now;

    dx9rend::playListsJoin();                                                  // openbf2.mt.drawContexts, as enhancedLampShadowDraw
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    dx9rend::flushRenderTargetsSeam();
    D3DVIEWPORT9 viewport;
    device->GetViewport(&viewport);
    IDirect3DSurface9* const target = dx9rend::stateManagerGetRenderTarget(0);
    if (target) target->AddRef();
    dx9rend::stateManagerPush();
    dx9rend::stateManagerSetDepthStencilSurface(0);

    lightManagerSetRenderTargetTexture(0, g_pictures.dome);
    dx9rend::flushRenderTargetsSeam();
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SkyDome"));
    sky->enhancedDrawPicture(effect);

    lightManagerSetRenderTargetTexture(0, g_pictures.light);
    dx9rend::flushRenderTargetsSeam();
    dx9rend::ShaderParameter* const picture = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER0"));
    picture->setValue(g_pictures.dome, 0);
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SkyLobes"));
    dx9rend::effectBegin(effect);
    dx9rend::effectBeginPass(effect, 0);
    fsQuadDrawerDrawCurrentEffect(0u);
    dx9rend::effectEnd(effect);
    picture->setValue(0, 0);                                                   // the effect keeps no reference
    g_pictures.drawn = true;

    dx9rend::stateManagerPop();
    dx9rend::stateManagerSetRenderTarget(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::flushRenderTargetsSeam();                                         // selecting a target sets the viewport to its full size
    device->SetViewport(&viewport);
    if (target) target->Release();
}

const dx9rend::EngineTexture* enhancedSkyPicture(float (&values)[4])
{
    if (!g_pictures.drawn || !g_pictures.light || !wanted()) return 0;
    values[0] = 1.0f;
    return g_pictures.light;
}

} } }
#endif
