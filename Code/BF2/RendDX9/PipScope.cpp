// [CHOSEN, not recovered] OpenBF2 picture-in-picture (PiP) sniper scope prototype: the settings,
// the scope render target and the disc composite. See PipScope.h; the issue discussion of the
// approach is still pending, so this must not go into an upstream pull request as it stands.
//
// Console (all on the openbf2 object, access 1). They ride on the renderer's binding list, so they
// exist while RendDX9 is loaded and need no client openbf2 console object in BF2.exe:
//   openbf2.renderer.pipScope           0/1 (0 = vanilla): lens while zoomed with a listed weapon
//   openbf2.renderer.pipScopeWeapons    the weapons that get a lens, comma separated, no spaces:
//                                       name[=radius][/lod0], e.g. sasrif_fn2000=0.12,usrif_m24/lod0
//                                       radius: lens radius for that weapon; lod0: drop the
//                                       weapon's zoom LOD (2D overlay) and keep its 3D model
//   openbf2.renderer.pipScopeMainFov    main view FOV in degrees while zoomed (0 = camera FOV)
//   openbf2.renderer.pipScopeRadius     default lens radius, fraction of the screen height (0.18)
//   openbf2.renderer.pipScopeMaxSize    cap for the square scope target, pixels (2048)
//   openbf2.renderer.pipScopeOverWeapon 1 = draw the lens after the first-person layer (for a scope
//                                       model whose glass is opaque), 0 = before it (default)
//   openbf2.renderer.pipScopeLog        [TEMP] 1 = enter/leave and scope-pass time lines in the
//                                       RendDX9 log (default 1 while the prototype is tested)
//   openbf2.renderer.pipScopeZoomFov    written by BF2.exe: the zoomed vertical FOV in radians,
//                                       0 = no lens this frame
//   openbf2.renderer.pipScopeLensRadius written by BF2.exe: the active weapon's lens radius,
//                                       0 = pipScopeRadius
// BF2.exe decides the main view's FOV and which weapon is eligible (Game/Main/BF2Render.cpp,
// DefaultZoomComp.cpp), so it reads the switches through these bindings and writes the last two.
//
// 1:1 lens: the target side is the lens diameter in screen pixels (2 * radius * screen height,
// capped), and the scope view's vertical FOV is chosen so one target pixel covers the same angle
// as one screen pixel of the vanilla zoomed view: tan(scopeFov / 2) = tan(zoomFov / 2) * 2 * radius.
// The scope view's LOD zoom is set to the vanilla zoomed view's zoom, not derived from scopeFov.
//
// Device state: the composite changes device state directly inside a D3D state-block bracket, so
// the StateManager's device mirror stays valid. Render target and depth surface changes go through
// the StateManager setters.

#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/PluginAbi.h"
#if BF2_PLUGIN_ABI_NATIVE
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/PluginEntry.h"
#include "../../RendDX9Abi/Frontier.h"
#include "../Core/IBase.h"
#include "../Core/Types.h"
#include "RendDX9Base.h"
#include "PipScope.h"
#include "PostProductionFrameWork.h"     // rendererPostSelectBackBuffer

#include <cmath>
#include <string>

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_rendererBase;                      // RendDX9Init.cpp - dword_1023B970

namespace {

const char kRendererConsoleTag[] = "dx9rend.renderer";

const float kPi = 3.14159265358979f;
const unsigned int kDiscSegments = 96;

struct PipScopeSettings
{
    bool  enabled;        // openbf2.renderer.pipScope
    float mainFovDeg;     // openbf2.renderer.pipScopeMainFov
    float radius;         // openbf2.renderer.pipScopeRadius
    int   maxSize;        // openbf2.renderer.pipScopeMaxSize
    bool  log;            // openbf2.renderer.pipScopeLog [TEMP]
    bool  overWeapon;     // openbf2.renderer.pipScopeOverWeapon
    float zoomFov;        // openbf2.renderer.pipScopeZoomFov (published by BF2.exe)
    float lensRadius;     // openbf2.renderer.pipScopeLensRadius (published by BF2.exe)
};

PipScopeSettings g_settings = { false, 0.0f, 0.18f, 2048, true, false, 0.0f, 0.0f };
std::string g_weapons("sasrif_fn2000");     // openbf2.renderer.pipScopeWeapons

struct DiscVertex
{
    float x, y, z, rhw;
    float u, v;
};
const DWORD kDiscFvf = D3DFVF_XYZRHW | D3DFVF_TEX1;

template <class T>
void safeRelease(T*& p)
{
    if (p)
    {
        p->Release();
        p = 0;
    }
}

float clampRadius(float v)
{
    return v < 0.02f ? 0.02f : (v > 0.5f ? 0.5f : v);
}

// Owns the scope target, its depth surface and the composite state block. Default-pool objects are
// released on device loss and rebuilt on the next frame that needs them.
class PipScopePass : public DeviceLostResetListener
{
public:
    PipScopePass()
        : m_registered(false), m_active(false), m_wasActive(false), m_size(0),
          m_format(D3DFMT_UNKNOWN), m_target(0), m_targetSurface(0), m_depth(0),
          m_stateBlock(0), m_savedTarget(0), m_savedDepth(0), m_savedTempBackBuffer(0),
          m_depthWidth(0), m_depthHeight(0), m_screenWidth(0),
          m_screenHeight(0), m_lensRadius(0.18f), m_loggedCreateFailure(false), m_overlayPending(false),
          m_timeSum(0.0), m_timeMax(0.0), m_timeCount(0), m_timeWindowStart(0)
    {
    }

    virtual void onDeviceLost()    { releaseAll(); }
    virtual void onDeviceReset()   {}
    virtual void onDeviceDestroy() { releaseAll(); m_registered = false; }

    bool begin(PipScopeFrame& frame, float referenceFov);
    void endAndComposite();
    void compositeOverWeapon();
    void reportPassTime(double milliseconds);

private:
    IDirect3DDevice9* device() const
    {
        RendDX9Base* const base = static_cast<RendDX9Base*>(g_rendererBase);
        return base ? base->device : 0;
    }

    bool ensureTarget(IDirect3DDevice9* dev, unsigned int size, D3DFORMAT format,
                      unsigned int depthWidth, unsigned int depthHeight);
    void releaseAll();
    void releaseSaved();
    void logTransition(bool active, const PipScopeFrame* frame);
    void flushTimeLog();
    void drawDisc(IDirect3DDevice9* dev);

    bool  m_registered;
    bool  m_active;          // begin() bound the scope target this frame
    bool  m_wasActive;       // for the enter / leave log lines
    unsigned int m_size;
    D3DFORMAT m_format;
    IDirect3DTexture9*    m_target;
    IDirect3DSurface9*    m_targetSurface;
    IDirect3DSurface9*    m_depth;
    IDirect3DStateBlock9* m_stateBlock;
    IDirect3DSurface9*    m_savedTarget;   // held from begin() to endAndComposite()
    IDirect3DSurface9*    m_savedDepth;    // held from begin() to endAndComposite()
    IDirect3DSurface9*    m_savedTempBackBuffer;   // RendDX9Base::tempBackBuffer before the pass
    unsigned int m_depthWidth;
    unsigned int m_depthHeight;
    unsigned int m_screenWidth;
    unsigned int m_screenHeight;
    float m_lensRadius;                    // this frame's lens radius (fraction of screen height)
    bool m_loggedCreateFailure;
    bool m_overlayPending;                 // the lens waits for compositeOverWeapon
    // [TEMP] scope-pass CPU time, averaged over about two seconds while the lens is shown.
    double m_timeSum;
    double m_timeMax;
    unsigned int m_timeCount;
    DWORD m_timeWindowStart;
};

PipScopePass g_pass;

void PipScopePass::releaseSaved()
{
    safeRelease(m_savedTarget);
    safeRelease(m_savedDepth);
}

void PipScopePass::releaseAll()
{
    releaseSaved();
    safeRelease(m_stateBlock);
    safeRelease(m_depth);
    safeRelease(m_targetSurface);
    safeRelease(m_target);
    m_size = 0;
    m_format = D3DFMT_UNKNOWN;
    m_active = false;
}

bool PipScopePass::ensureTarget(IDirect3DDevice9* dev, unsigned int size, D3DFORMAT format,
                                unsigned int depthWidth, unsigned int depthHeight)
{
    if (m_target && m_size == size && m_format == format && m_depthWidth == depthWidth
        && m_depthHeight == depthHeight)
        return true;
    safeRelease(m_stateBlock);
    safeRelease(m_depth);
    safeRelease(m_targetSurface);
    safeRelease(m_target);
    m_size = 0;
    m_format = D3DFMT_UNKNOWN;

    const bool ok =
        SUCCEEDED(dev->CreateTexture(size, size, 1, D3DUSAGE_RENDERTARGET, format,
                                     D3DPOOL_DEFAULT, &m_target, 0))
     && SUCCEEDED(m_target->GetSurfaceLevel(0, &m_targetSurface))
     && SUCCEEDED(dev->CreateDepthStencilSurface(depthWidth, depthHeight, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0,
                                                 TRUE, &m_depth, 0))
     && SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &m_stateBlock));
    if (!ok)
    {
        if (!m_loggedCreateFailure)
            ::renddx9abi::logf("pipScope: creating the %ux%u scope target failed; the scope pass "
                               "stays off until the size changes", size, size);
        m_loggedCreateFailure = true;
        safeRelease(m_stateBlock);
        safeRelease(m_depth);
        safeRelease(m_targetSurface);
        safeRelease(m_target);
        return false;
    }
    m_loggedCreateFailure = false;
    m_size = size;
    m_format = format;
    m_depthWidth = depthWidth;
    m_depthHeight = depthHeight;
    ::renddx9abi::logf("pipScope: scope target created %ux%u format %u", size, size,
                       static_cast<unsigned int>(format));
    return true;
}

// [TEMP] the enter/leave lines (openbf2.renderer.pipScopeLog).
void PipScopePass::logTransition(bool active, const PipScopeFrame* frame)
{
    if (active == m_wasActive)
        return;
    m_wasActive = active;
    if (!active)
        flushTimeLog();
    if (!g_settings.log)
        return;
    if (active && frame)
        ::renddx9abi::logf("[TEMP pipScope] enter - target %ux%u, screen %ux%u, lens radius %.3f, "
                           "zoom FOV %.2f deg, scope FOV %.2f deg, LOD zoom %.2f",
                           frame->targetSize, frame->targetSize, m_screenWidth, m_screenHeight,
                           frame->lensRadius, frame->zoomFov * 180.0f / kPi,
                           frame->scopeFov * 180.0f / kPi, frame->lodZoom);
    else
        ::renddx9abi::logf("[TEMP pipScope] leave");
}

// [TEMP] one line per window: frames, average and worst scope-pass CPU time.
void PipScopePass::flushTimeLog()
{
    if (m_timeCount != 0 && g_settings.log)
        ::renddx9abi::logf("[TEMP pipScope] scope pass %u frames, avg %.3f ms, max %.3f ms",
                           m_timeCount, m_timeSum / m_timeCount, m_timeMax);
    m_timeSum = 0.0;
    m_timeMax = 0.0;
    m_timeCount = 0;
    m_timeWindowStart = GetTickCount();
}

void PipScopePass::reportPassTime(double milliseconds)
{
    if (m_timeCount == 0)
        m_timeWindowStart = GetTickCount();
    m_timeSum += milliseconds;
    if (milliseconds > m_timeMax)
        m_timeMax = milliseconds;
    ++m_timeCount;
    if (GetTickCount() - m_timeWindowStart >= 2000u)
        flushTimeLog();
}

bool PipScopePass::begin(PipScopeFrame& frame, float referenceFov)
{
    m_active = false;
    const float zoomFov = g_settings.zoomFov;
    if (!g_settings.enabled || !(zoomFov > 0.0f) || !(zoomFov < kPi))
    {
        logTransition(false, 0);
        return false;
    }

    IDirect3DDevice9* const dev = device();
    if (!dev)
        return false;
    if (!m_registered)
    {
        registerDeviceLostResetListener(static_cast<DeviceLostResetListener*>(this), 3);
        m_registered = true;
    }

    // Commit the StateManager's pending targets, then hold the ones the main pass draws into.
    flushRenderTargetsSeam();
    if (FAILED(dev->GetRenderTarget(0, &m_savedTarget)) || !m_savedTarget)
    {
        releaseSaved();
        return false;
    }
    if (FAILED(dev->GetDepthStencilSurface(&m_savedDepth)))
        m_savedDepth = 0;

    D3DSURFACE_DESC desc;
    if (FAILED(m_savedTarget->GetDesc(&desc)) || desc.Height == 0)
    {
        releaseSaved();
        return false;
    }
    m_screenWidth = desc.Width;
    m_screenHeight = desc.Height;

    const float radius = g_settings.lensRadius > 0.0f ? clampRadius(g_settings.lensRadius)
                                                      : g_settings.radius;
    m_lensRadius = radius;
    unsigned int size = static_cast<unsigned int>(2.0f * radius * static_cast<float>(desc.Height)
                                                  + 0.5f);
    if (size > static_cast<unsigned int>(g_settings.maxSize))
        size = static_cast<unsigned int>(g_settings.maxSize);
    if (size < 16u)
        size = 16u;
    // The scope target has no multisampling; keep the main target's colour format. Its depth
    // surface is at least screen sized: inside the pass Terrain::drawMain (PE 0x100E0940) binds the
    // screen-sized accumulation target (Renderer +0x774) while this depth surface stays bound.
    const unsigned int depthWidth = desc.Width > size ? desc.Width : size;
    const unsigned int depthHeight = desc.Height > size ? desc.Height : size;
    if (!ensureTarget(dev, size, desc.Format, depthWidth, depthHeight))
    {
        releaseSaved();
        return false;
    }

    frame.targetSize = size;
    frame.zoomFov = zoomFov;
    frame.lensRadius = radius;
    frame.scopeFov = 2.0f * std::atan(std::tan(0.5f * zoomFov) * 2.0f * radius);
    // The zoom RenderView::setFov would give the vanilla zoomed view: cot(zoom/2) / cot(ref/2).
    const float zoomTan = std::tan(0.5f * zoomFov);
    frame.lodZoom = (referenceFov > 0.0f && zoomTan > 0.0f)
        ? std::tan(0.5f * referenceFov) / zoomTan : 0.0f;

    // The scope target goes in as the base's temporary back buffer (+0xF4), as the env-map face
    // render (PE 0x10028B00) does: passes that borrow render target 0 inside the world pass (the
    // terrain accumulation, roads) restore it through the 0x10005920 fallback, which takes +0xF4.
    RendDX9Base* const base = static_cast<RendDX9Base*>(g_rendererBase);
    m_savedTempBackBuffer = base->tempBackBuffer;
    base->tempBackBuffer = m_targetSurface;
    rendererPostSelectBackBuffer();
    stateManagerSetDepthStencilSurface(m_depth);
    stateManagerClear(D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);

    logTransition(true, &frame);
    m_active = true;
    return true;
}

void PipScopePass::drawDisc(IDirect3DDevice9* dev)
{
    const float cx = 0.5f * static_cast<float>(m_screenWidth) - 0.5f;
    const float cy = 0.5f * static_cast<float>(m_screenHeight) - 0.5f;
    const float r = m_lensRadius * static_cast<float>(m_screenHeight);

    DiscVertex fan[kDiscSegments + 2];
    fan[0].x = cx;
    fan[0].y = cy;
    fan[0].z = 0.0f;
    fan[0].rhw = 1.0f;
    fan[0].u = 0.5f;
    fan[0].v = 0.5f;
    for (unsigned int i = 0; i <= kDiscSegments; ++i)
    {
        const float a = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kDiscSegments);
        const float c = std::cos(a);
        const float s = std::sin(a);
        DiscVertex& v = fan[i + 1];
        v.x = cx + c * r;
        v.y = cy + s * r;
        v.z = 0.0f;
        v.rhw = 1.0f;
        v.u = 0.5f + 0.5f * c;
        v.v = 0.5f + 0.5f * s;
    }

    m_stateBlock->Capture();

    dev->SetVertexShader(0);
    dev->SetPixelShader(0);
    dev->SetFVF(kDiscFvf);
    dev->SetTexture(0, m_target);
    dev->SetTexture(1, 0);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, 0);

    dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0F);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);

    D3DVIEWPORT9 viewport = { 0, 0, m_screenWidth, m_screenHeight, 0.0f, 1.0f };
    dev->SetViewport(&viewport);

    dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, kDiscSegments, fan, sizeof(DiscVertex));

    m_stateBlock->Apply();
}

void PipScopePass::endAndComposite()
{
    if (!m_active)
        return;
    m_active = false;

    IDirect3DDevice9* const dev = device();
    static_cast<RendDX9Base*>(g_rendererBase)->tempBackBuffer = m_savedTempBackBuffer;
    m_savedTempBackBuffer = 0;
    stateManagerSetRenderTarget(0, m_savedTarget);
    stateManagerSetDepthStencilSurface(m_savedDepth);
    flushRenderTargetsSeam();
    if (g_settings.overWeapon)
        m_overlayPending = true;
    else if (dev)
        drawDisc(dev);
    releaseSaved();
}

void PipScopePass::compositeOverWeapon()
{
    if (!m_overlayPending)
        return;
    m_overlayPending = false;
    IDirect3DDevice9* const dev = device();
    if (!dev || !m_target || !m_stateBlock)
        return;
    flushRenderTargetsSeam();
    drawDisc(dev);
}

// Console accessors.
bool  getEnabled()              { return g_settings.enabled; }
void  setEnabled(bool v)        { g_settings.enabled = v; }
float getMainFov()              { return g_settings.mainFovDeg; }
void  setMainFov(float v)       { g_settings.mainFovDeg = v < 0.0f ? 0.0f : (v > 170.0f ? 170.0f : v); }
float getRadius()               { return g_settings.radius; }
void  setRadius(float v)        { g_settings.radius = clampRadius(v); }
int   getMaxSize()              { return g_settings.maxSize; }
void  setMaxSize(int v)         { g_settings.maxSize = v < 64 ? 64 : (v > 4096 ? 4096 : v); }
bool  getOverWeapon()           { return g_settings.overWeapon; }
void  setOverWeapon(bool v)     { g_settings.overWeapon = v; }
bool  getLog()                  { return g_settings.log; }
void  setLog(bool v)            { g_settings.log = v; }
std::string getWeapons()        { return g_weapons; }
void  setWeapons(const std::string& v) { g_weapons = v; }
float getZoomFov()              { return g_settings.zoomFov; }
void  setZoomFov(float v)       { g_settings.zoomFov = v > 0.0f ? v : 0.0f; }
float getLensRadius()           { return g_settings.lensRadius; }
void  setLensRadius(float v)    { g_settings.lensRadius = v > 0.0f ? v : 0.0f; }

// openbf2.renderer.pipScope* - OpenBF2 extensions on the openbf2 object; access 1, so the in-game
// console may change them. They ride on the renderer's binding list, so they exist while RendDX9
// is loaded.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScope", bool, true, getEnabled(), setEnabled,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeWeapons", std::string, true, getWeapons(),
                              setWeapons, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeMainFov", float, true, getMainFov(), setMainFov,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeRadius", float, true, getRadius(), setRadius,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeMaxSize", int, true, getMaxSize(), setMaxSize,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeOverWeapon", bool, true, getOverWeapon(),
                              setOverWeapon, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeLog", bool, true, getLog(), setLog,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeZoomFov", float, true, getZoomFov(), setZoomFov,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeLensRadius", float, true, getLensRadius(),
                              setLensRadius, kRendererConsoleTag)

} // anonymous namespace

bool pipScopeBegin(PipScopeFrame& frame, float referenceFov)
{
    return g_pass.begin(frame, referenceFov);
}

void pipScopeEndAndComposite()
{
    g_pass.endAndComposite();
}

void pipScopeCompositeOverWeapon()
{
    g_pass.compositeOverWeapon();
}

void pipScopeReportPassTime(double milliseconds)
{
    g_pass.reportPassTime(milliseconds);
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_PLUGIN_ABI_NATIVE
#endif // BF2_IMAGE_RENDDX9
