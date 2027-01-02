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
    EngineTexture* light = 0;                  // RGBA16F, kLight x kLight: openbf2.gfx.smokeLightMap
};
constexpr unsigned int kLight = 1024;
Targets           g_targets;
std::atomic<bool> g_ready(false);              // the targets are there. A context of the frame before may still ask while the draw thread makes them
bool              g_failed = false;            // no memory, or the card cannot add in this format
std::atomic<bool> g_lightReady(false);
bool              g_lightFailed = false;

// What one play of a list changed. Each thread that plays has its own.
struct Kept
{
    bool                active = false;
    IDirect3DSurface9*  target = 0;
    IDirect3DSurface9*  depth = 0;
    D3DVIEWPORT9        viewport;
};
thread_local Kept t_kept;

// The device that this thread draws with. A list of particles can play on a drawing context (openbf2.mt.drawContexts) while the draw thread goes on: the target, the depth buffer and the viewport
// of the draw thread are then those of a later part of the frame.
IDirect3DDevice9* deviceNow()
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
#if defined(BF2_GFX_DX11)
    return ::bf2gfx11::contextDevice(device);
#else
    return device;
#endif
}

EngineTexture* createTarget(unsigned int width, unsigned int height, D3DFORMAT format = D3DFMT_R16F)
{
    const int oldManaged = textureManagerSwapManaged(0);
    EngineTexture* const texture = static_cast<EngineTexture*>(textureManagerCreateEmpty(width, height, format, 1, D3DUSAGE_RENDERTARGET, 0));
    textureManagerSwapManaged(oldManaged);
    return texture;
}

// mode: x of OBF2SmokeLayers
void setNumbers(const SmokeLayersParameters& parameters, float mode)
{
    const float numbers[4] = { mode, static_cast<float>(g_targets.width), static_cast<float>(g_targets.height), kLimit };
    parameters.numbers->setValue(numbers, 0);
}

void setLightNumbers(const SmokeLayersParameters& parameters, float mode, unsigned int square)
{
    const float numbers[4] = { mode, static_cast<float>(kLight), static_cast<float>(kLight), static_cast<float>(square) };
    parameters.numbers->setValue(numbers, 0);
}

// Remembers what is drawn into, and selects `first`, empty and without a depth buffer.
void selectFirst(Kept& kept, const SmokeLayersParameters& parameters, EngineTexture* first)
{
    IDirect3DDevice9* const device = deviceNow();
    flushRenderTargetsSeam();
    kept.target = kept.depth = 0;
    device->GetRenderTarget(0, &kept.target);
    device->GetDepthStencilSurface(&kept.depth);
    device->GetViewport(&kept.viewport);
    parameters.map->setValue(0, 0);
    // Straight to the device: the state manager of a context does not know the depth buffer that the context began with. It gets the same one back in selectKept.
    device->SetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, first);
    stateManagerClear(D3DCLEAR_TARGET, 0u, 1.0f, 0);
}

void selectKept(Kept& kept)
{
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
}

// The same for the two functions with a size of the square.
template <void (*Function)(const SmokeLayersParameters&, unsigned int)>
bool recordedWith(const SmokeLayersParameters& parameters, unsigned int square)
{
    DrawList* const list = drawListRecording();
    if (!list)
        return false;
    struct Call { SmokeLayersParameters parameters; unsigned int square; static void run(const void* p) { const Call& c = *static_cast<const Call*>(p); Function(c.parameters, c.square); } };
    const Call call = { parameters, square };
    drawListAdd(*list, call);
    return true;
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
    if (!g_lightReady.load(std::memory_order_relaxed) && !g_lightFailed && geom::particles::lightMap().load(std::memory_order_relaxed) && ::bf2gfx11::active())
    {
        g_targets.light = createTarget(kLight, kLight, D3DFMT_A16B16G16R16F);
        g_lightFailed = !g_targets.light;      // until the device is made again
        g_lightReady.store(!g_lightFailed, std::memory_order_release);
    }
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
    g_lightReady.store(false, std::memory_order_relaxed);
    if (g_targets.light)
        textureReleaseRef(g_targets.light);
    g_lightFailed = false;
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
    selectFirst(kept, parameters, g_targets.thickness);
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
    selectKept(t_kept);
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

unsigned int smokeLightMapSquare(unsigned int pictures)
{
    if (!g_lightReady.load(std::memory_order_acquire))
        return 0;
    for (unsigned int square = 32; square >= 8; square /= 2)       // with 32 no pixel is more than half a step of 255 away from light for each pixel, with 16 a few are a step away, with 8 two steps
        if (pictures <= (kLight / square) * (kLight / square))
            return square;
    return 0;
}

void smokeLightMapWrite(const SmokeLayersParameters& parameters, unsigned int square)
{
    if (recordedWith<smokeLightMapWrite>(parameters, square))
        return;
    Kept& kept = t_kept;
    kept.active = g_lightReady.load(std::memory_order_acquire);
    if (!kept.active)
        return;
    selectFirst(kept, parameters, g_targets.light);
    setLightNumbers(parameters, 4.0f, square);
}

void smokeLightMapUse(const SmokeLayersParameters& parameters, unsigned int square)
{
    if (recordedWith<smokeLightMapUse>(parameters, square) || !t_kept.active)
        return;
    selectKept(t_kept);
    parameters.map->setValue(g_targets.light, 0);
    setLightNumbers(parameters, 5.0f, square);
}

} } } // namespace dice::hfe::dx9rend
#endif // BF2_IMAGE_RENDDX9
