// [CHOSEN, not recovered] See SmokeLayers.h.
#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "SmokeLayers.h"
#include "DrawList.h"
#include "PipScope.h"
#include "RendDX9Base.h"
#include "ShaderParameter.h"
#include "Texture.h"
#include "../Geom/ParticleSystem/ParticleSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendMisc/IRenderView.h"

#include <atomic>

namespace dice { namespace hfe {

namespace geom { void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture); }      // XpLightManager.cpp

namespace dx9rend {

namespace {

constexpr unsigned int kSmaller = 8;           // each side of a field, against the picture of the world
constexpr unsigned int kFields = 4;            // on each side of the first target: 16 slices
constexpr float kLimit = 6.9315f;              // -log(1 / 1024): what is behind smoke that lets less light through is worth less than a third of a step of 255

struct Targets
{
    EngineTexture* thickness = 0;              // R16F, kFields x kFields fields
    EngineTexture* first = 0;                  // R16F, one field: the first slice that nobody sees
    unsigned int   width = 0, height = 0;      // of a field
};
Targets           g_targets;
std::atomic<bool> g_ready(false);              // the targets are there. A context of the frame before may still ask while the draw thread makes them
bool              g_failed = false;            // no memory, or the card cannot add in this format

// What one play of a list changed. Each thread that plays has its own.
struct Kept
{
    bool                active = false;
    IDirect3DSurface9*  target = 0;
    IDirect3DSurface9*  depth = 0;
    D3DVIEWPORT9        viewport;
};
thread_local Kept t_kept;

IDirect3DDevice9* deviceNow() { return static_cast<IDirect3DDevice9*>(renderDevice()); }

EngineTexture* createTarget(unsigned int width, unsigned int height)
{
    const int oldManaged = textureManagerSwapManaged(0);
    EngineTexture* const texture = static_cast<EngineTexture*>(textureManagerCreateEmpty(width, height, D3DFMT_R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    textureManagerSwapManaged(oldManaged);
    return texture;
}

// mode: x of OBF2SmokeLayers
void setNumbers(const SmokeLayersParameters& parameters, float mode)
{
    const float numbers[4] = { mode, static_cast<float>(g_targets.width), static_cast<float>(g_targets.height), kLimit };
    parameters.numbers->setValue(numbers, 0);
}

template <void (*Function)(const SmokeLayersParameters&)>
bool recorded(const SmokeLayersParameters& parameters)
{
    DrawList* const list = drawListRecording();
    if (!list)
        return false;
    struct Call { SmokeLayersParameters parameters; static void run(const void* p) { Function(static_cast<const Call*>(p)->parameters); } };
    const Call call = { parameters };
    drawListAdd(*list, call);
    return true;
}

} // anonymous namespace

void smokeLayersBeginFrame()
{
    if (g_ready.load(std::memory_order_relaxed) || g_failed || !geom::particles::layers().load(std::memory_order_relaxed) || !::bf2gfx11::active())
        return;
    const float* const viewport = rendererGetRenderView()->getViewport();
    const unsigned int width = static_cast<unsigned int>(viewport[2]), height = static_cast<unsigned int>(viewport[3]);
    if (width < 64 || height < 64)
        return;
    g_targets.width = (width + kSmaller - 1) / kSmaller;
    g_targets.height = (height + kSmaller - 1) / kSmaller;
    g_targets.thickness = createTarget(g_targets.width * kFields, g_targets.height * kFields);
    g_targets.first = createTarget(g_targets.width, g_targets.height);
    if (!g_targets.thickness || !g_targets.first)
    {
        smokeLayersRelease();
        g_failed = true;                       // until the device is made again
        return;
    }
    g_ready.store(true, std::memory_order_release);
}

void smokeLayersRelease()
{
    g_ready.store(false, std::memory_order_relaxed);
    if (g_targets.thickness)
        textureReleaseRef(g_targets.thickness);        // nulls the slot
    if (g_targets.first)
        textureReleaseRef(g_targets.first);
    g_failed = false;
}

void smokeLayersMeasure(const SmokeLayersParameters& parameters)
{
    if (recorded<smokeLayersMeasure>(parameters))
        return;
    Kept& kept = t_kept;
    kept.active = g_ready.load(std::memory_order_acquire) && !pipScopeInLens();     // the fields have the size of the main picture
    if (!kept.active)
    {
        setNumbers(parameters, 0.0f);          // the vertex shaders of both draws put everything into one point
        return;
    }
    IDirect3DDevice9* const device = deviceNow();
    flushRenderTargetsSeam();
    kept.target = kept.depth = 0;
    device->GetRenderTarget(0, &kept.target);
    device->GetDepthStencilSurface(&kept.depth);
    device->GetViewport(&kept.viewport);
    parameters.map->setValue(0, 0);
    // Straight to the device: the state manager of a context does not know the depth buffer that the context began with. It gets the same one back in smokeLayersUse.
    device->SetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, g_targets.thickness);
    stateManagerClear(D3DCLEAR_TARGET, 0u, 1.0f, 0);
    setNumbers(parameters, 1.0f);
}

void smokeLayersFind(const SmokeLayersParameters& parameters)
{
    if (recorded<smokeLayersFind>(parameters) || !t_kept.active)
        return;
    geom::lightManagerSetRenderTargetTexture(0, g_targets.first);
    flushRenderTargetsSeam();
    parameters.map->setValue(g_targets.thickness, 0);
    setNumbers(parameters, 2.0f);
}

void smokeLayersUse(const SmokeLayersParameters& parameters)
{
    if (recorded<smokeLayersUse>(parameters) || !t_kept.active)
        return;
    Kept& kept = t_kept;
    kept.active = false;
    IDirect3DDevice9* const device = deviceNow();
    stateManagerSetRenderTarget(0, kept.target);
    flushRenderTargetsSeam();                  // selecting a target sets the viewport to its full size
    device->SetDepthStencilSurface(kept.depth);
    device->SetViewport(&kept.viewport);
    if (kept.target)
        kept.target->Release();
    if (kept.depth)
        kept.depth->Release();
    kept.target = kept.depth = 0;
    parameters.map->setValue(g_targets.first, 0);
    setNumbers(parameters, 3.0f);
}

void smokeLayersEnd(const SmokeLayersParameters& parameters)
{
    if (recorded<smokeLayersEnd>(parameters))
        return;
    parameters.map->setValue(0, 0);
    setNumbers(parameters, 0.0f);
}

} } } // namespace dice::hfe::dx9rend
#endif // BF2_IMAGE_RENDDX9
