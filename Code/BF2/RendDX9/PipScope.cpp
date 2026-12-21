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
//   openbf2.renderer.pipScopeShadow     1 = dark band at the lens rim that shifts against camera turns
//                                       (scope shadow wobble), 0 = off (default)
//   openbf2.renderer.pipScopeShadowStrength darkness of the band at the rim, 0..1 (1)
//   openbf2.renderer.pipScopeShadowSize how far the band reaches in from the rim, lens radii, 0.05..1
//                                       (0.5)
//   openbf2.renderer.pipScopeShadowHardness 0 = soft ramp over the whole band, 1 = hard edge (0.5)
//   openbf2.renderer.pipScopeShadowWalk shift in lens radii at walking speed, 0..1 (0.2)
//   openbf2.renderer.pipScopeShadowSway shift in lens radii per rad/s of camera turn, 0..2 (0.15)
//   openbf2.renderer.pipScopeInterval   draw the lens picture every Nth frame, 1..4 (1 = every frame).
//                                       In between the last picture is turned with the camera
//   openbf2.renderer.pipScopeMainInterval draw the world outside the lens every Nth frame, 1..4 (1 =
//                                       every frame). In between the last one is turned with the
//                                       camera; lens, weapon and HUD are always drawn
//   openbf2.renderer.pipScopeCheapMain  1 = draw less of the world outside the lens while it shows,
//                                       0 = off (default). The lens keeps full detail
//   openbf2.renderer.pipScopeCheapMainDetail with pipScopeCheapMain: detail and object draw distance
//                                       outside the lens, 0.25..1 of normal (0.5)
//   openbf2.renderer.pipScopeCheapMainGrass with pipScopeCheapMain: 1 = draw grass outside the lens,
//                                       0 = none (default)
//   openbf2.renderer.pipScopeOuterBlur  blur of the world outside the lens, 0..1 (0 = off)
//   openbf2.renderer.pipScopeOuterBlurSize width of that blur, 1..3 (2)
//   openbf2.renderer.pipScopeOuterDark  darkness of the world outside the lens, 0..1 (0 = none)
//   openbf2.renderer.pipScopeSuppression how much being suppressed shows on top of the above while a
//                                       lens shows, 0..1 (1): the world outside gets darker and, with
//                                       pipScopeOuterBlur, more blurred, and the dark band closes in
//                                       on the picture in the lens, also with pipScopeShadow 0
//   openbf2.renderer.pipScopeFollowAim  1 = with free aim the lens sits where the aim is and shows
//                                       what the aim points at (default), 0 = screen centre
//   openbf2.renderer.pipScopeFollowModel 1 = the lens moves with the scope in the weapon's
//                                       animations, such as firing (default), 0 = it stays on the aim
//   openbf2.renderer.pipScopeFollowDistance metres from the eye to the scope's eyepiece, 0.03..0.5
//                                       (0.1); smaller moves the lens more for the same animation
//   openbf2.renderer.pipScopeHoldBreathZoom extra zoom of a held breath (sway.holdZoomFactor):
//                                       0 = none, 1 = only the picture in the lens,
//                                       2 = the whole view: world, weapon and lens grow alike (default)
//   openbf2.renderer.pipScopeTreeDetail 0 = trees and bushes in the lens split near/far at the main
//                                       view's distance, so neither view rebuilds them (default),
//                                       1 = at the lens's own LOD zoom: more detail far away in the
//                                       lens, but both views rebuild the tree lists every frame
//   openbf2.renderer.pipScopeTags       nametags over the lens: 0 = as without a lens (drawn where the
//                                       main view has them), 1 = soldier nametags follow the lens
//                                       (default), 2 = every nametag and 3D icon follows the lens,
//                                       3 = PiP leaves the tags alone: the nametag code draws its own
//                                       lens copy from pipScopeGetLens (nothing happens without it)
//   Lens filter: how a real scope changes the picture (META/notes/graphics/
//   pip-scope-lens-filter-research.md). One small pixel shader on the lens picture, only while a
//   value differs from "off"; applied before the scope shadow and suppression, which still add.
//   openbf2.renderer.pipScopeTransmission 0.5..1 (1 = off): light through the glass, darker picture
//   openbf2.renderer.pipScopeHaze       0..0.5 (0 = off): veiling glare, blacks turn grey
//   openbf2.renderer.pipScopeSaturation 0..1 (1 = off): paler colours
//   openbf2.renderer.pipScopeContrast   0.5..1 (1 = off): flatter picture
//   openbf2.renderer.pipScopeTint       "r g b" ("1 1 1" = off): colour cast of the coatings
//   openbf2.renderer.pipScopeFringe     0..3 (0 = off): colour fringes, growing towards the rim
//   openbf2.renderer.pipScopeVignette   0..1 (0 = off): darker rim of the picture
//   openbf2.renderer.pipScopeDusk       0..1 (0 = off): darker the higher the magnification (exit pupil)
//   openbf2.renderer.pipScopeLensPreset 0 off, 1 clean modern optic, 2 budget or old optic,
//                                       3 hazy or dusk, 4 strong (for testing): sets all eight
//                                       above; a single switch set afterwards overrides its value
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
// With pipScopeInterval above 1 the picture gets a kReuseMargin wider border, so it can be turned
// with the camera for a few frames without an empty edge; the scale in the lens stays 1:1.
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

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <cstdio>
#include <atomic>
#include "../../RendDX9Abi/D3dx9Sdk.h"   // D3DXAssembleShader - the lens filter

namespace dice {
namespace hfe {
namespace dx9rend {

extern void* g_rendererBase;                      // RendDX9Init.cpp - dword_1023B970

namespace {

// [CHOSEN, not recovered] openbf2.renderer.pipScopeTags (pipScopeMapTag): 0 off, 1 soldier nametags,
// 2 every nametag and 3D icon, 3 the nametag code's own lens pass (pipScopeGetLens).
int g_tags = 1;

// The lens as the last composite drew it, for the nametags (PipScopeLens). The nametags may be
// updated on the game thread (openbf2.mt.nametagUpdate): the one writer (the composite) makes the
// sequence odd while it writes, and a reader copies until it saw the same even sequence before and
// after its copy, so it never gets half of one frame and half of the next.
typedef PipScopeLens TagLens;
TagLens g_tagLens = TagLens();
std::atomic<unsigned int> g_tagLensSequence(0);
float g_tagPendingAxes[12];   // the camera pipScopeBegin was given this frame

void publishTagLens(const TagLens& lens)
{
    const unsigned int sequence = g_tagLensSequence.load(std::memory_order_relaxed);
    g_tagLensSequence.store(sequence + 1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    g_tagLens = lens;
    g_tagLensSequence.store(sequence + 2u, std::memory_order_release);
}

void publishNoTagLens()
{
    if (!g_tagLens.shown)          // only the writer's own thread gets here
        return;
    TagLens lens = TagLens();
    lens.shown = false;
    publishTagLens(lens);
}

// A consistent copy of the last published lens; false when none is shown now (a lens not drawn for
// a quarter second is gone: a frame without a scope pass publishes nothing).
bool readTagLens(TagLens& lens)
{
    for (int attempt = 0; attempt < 64; ++attempt)
    {
        const unsigned int before = g_tagLensSequence.load(std::memory_order_acquire);
        if (before & 1u)
            continue;
        lens = g_tagLens;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (g_tagLensSequence.load(std::memory_order_relaxed) == before)
            return lens.shown && GetTickCount() - lens.tick <= 250u
                && lens.radius > 0.0f && lens.tan > 0.0f;
    }
    return false;
}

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
    bool  shadow;         // openbf2.renderer.pipScopeShadow
    float shadowStrength; // openbf2.renderer.pipScopeShadowStrength: edge darkness 0..1
    float shadowSway;     // openbf2.renderer.pipScopeShadowSway: lens radii per rad/s of turn
    float shadowSize;     // openbf2.renderer.pipScopeShadowSize: band width, lens radii
    float shadowHardness; // openbf2.renderer.pipScopeShadowHardness: 0 soft, 1 hard edge
    float shadowWalk;     // openbf2.renderer.pipScopeShadowWalk: lens radii at walking speed
    int   interval;       // openbf2.renderer.pipScopeInterval
    int   mainInterval;   // openbf2.renderer.pipScopeMainInterval
    bool  cheapMain;      // openbf2.renderer.pipScopeCheapMain
    float cheapDetail;    // openbf2.renderer.pipScopeCheapMainDetail
    bool  cheapGrass;     // openbf2.renderer.pipScopeCheapMainGrass
    float outerBlur;      // openbf2.renderer.pipScopeOuterBlur
    int   outerBlurSize;  // openbf2.renderer.pipScopeOuterBlurSize
    float outerDark;      // openbf2.renderer.pipScopeOuterDark
    float suppression;    // openbf2.renderer.pipScopeSuppression
    bool  followAim;      // openbf2.renderer.pipScopeFollowAim
    int   followModel;    // openbf2.renderer.pipScopeFollowModel (read by BF2.exe)
    float followDistance; // openbf2.renderer.pipScopeFollowDistance (read by BF2.exe)
    int   holdBreathZoom; // openbf2.renderer.pipScopeHoldBreathZoom (read by BF2.exe)
    float zoomFov;        // openbf2.renderer.pipScopeZoomFov (published by BF2.exe)
    float lensRadius;     // openbf2.renderer.pipScopeLensRadius (published by BF2.exe)
    int   treeDetail;     // openbf2.renderer.pipScopeTreeDetail
};

PipScopeSettings g_settings = { false, 0.0f, 0.18f, 2048, true, false, false, 1.0f, 0.15f, 0.5f,
                               0.5f, 0.2f, 1, 1, false, 0.5f, false, 0.0f, 2, 0.0f, 1.0f, true, 1,
                               0.1f, 2, 0.0f, 0.0f, 0 };

// openbf2.mt.lensRing: the draw thread reads the settings as they were when the game thread prepared its frame.
PipScopeSettings g_frameSettings[2];
thread_local const PipScopeSettings* t_drawnSettings = 0;
inline const PipScopeSettings& drawn() { return t_drawnSettings ? *t_drawnSettings : g_settings; }
std::atomic<bool> g_pictureMissing(false);      // the draw was told to reuse a picture it does not have

// [TEMP] BF2_PIP=1 turns the lens on and BF2_PIP_INTERVAL=<n> sets pipScopeInterval, for the numbered start bats.
struct PipScopeEnvironment
{
    PipScopeEnvironment()
    {
        if (const char* const on = std::getenv("BF2_PIP"))
            g_settings.enabled = std::atoi(on) != 0;
        if (const char* const interval = std::getenv("BF2_PIP_INTERVAL"))
        {
            const int n = std::atoi(interval);
            g_settings.interval = n < 1 ? 1 : (n > 4 ? 4 : n);
        }
    }
} g_environment;

// Picture size relative to the lens while pictures are reused (openbf2.renderer.pipScopeInterval).
const float kReuseMargin = 1.15f;

// A held world picture (openbf2.renderer.pipScopeMainInterval) has no border: a turn may uncover at
// most kWorldEdge of its width or height, filled with its edge pixels, and the camera may move
// kWorldMove metres (more is a vehicle or a respawn). Beyond that the world is drawn.
const float kWorldEdge = 0.04f;
const float kWorldMove = 0.5f;

// Blur steps: each halves the picture once more. openbf2.renderer.pipScopeOuterBlurSize 1..3 uses
// the first size + 1 of them.
const int kBlurSteps = 4;

// Scope shadow: the dark band covers the outer shadowSize of the lens radius around the shifted
// centre; the shift never exceeds kShadowMaxOffset lens radii and follows its target with the time
// constant kShadowSmoothSeconds. While the camera moves along the ground the shift also swings
// sideways once and up and down twice per kWalkCycleMetres, at full size from kWalkFullSpeed on.
// Above kWalkMaxSpeed (vehicles, respawn) there is no walking swing.
const float kWalkCycleMetres = 1.8f;
const float kWalkFullSpeed = 3.0f;      // m/s
const float kWalkMaxSpeed = 12.0f;      // m/s
const float kShadowMaxOffset = 0.6f;
const float kShadowSmoothSeconds = 0.1f;
const unsigned int kShadowSegments = 64;

// Full suppression: this much of the world's light outside the lens is gone, and the dark band in
// the lens covers at least kSuppressedBand of the lens radius.
const float kSuppressedDark = 0.6f;
const float kSuppressedBand = 0.8f;

struct ShadeVertex
{
    float x, y, z, rhw;
    D3DCOLOR colour;
};
const DWORD kShadeFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
std::string g_weapons("sasrif_fn2000=0.3");     // openbf2.renderer.pipScopeWeapons

// [CHOSEN, not recovered] The lens filter's switches (openbf2.renderer.pipScopeTransmission ...).
struct LensFilterSettings
{
    float transmission;   // 1 = off
    float haze;           // 0 = off
    float saturation;     // 1 = off
    float contrast;       // 1 = off
    float tint[3];        // 1 1 1 = off
    float fringe;         // 0 = off
    float vignette;       // 0 = off
    float dusk;           // 0 = off
    int   preset;         // the last preset set; the single switches may have changed since
};
LensFilterSettings g_filter = { 1.0f, 0.0f, 1.0f, 1.0f, { 1.0f, 1.0f, 1.0f }, 0.0f, 0.0f, 0.0f, 0 };

// The haze is the scene's light scattered inside the tube; a light, slightly blue grey stands in for
// the average sky and ground light.
const float kHazeColour[3] = { 0.55f, 0.57f, 0.60f };
// Fringe 1 shifts red outward and blue inward by this share of the picture at the rim: about two
// pixels of a 960-pixel picture.
const float kFringeUv = 0.002f;
// Dusk: the magnification at which the darkening is full, and how dark it is then (exit pupil).
const float kDuskFullMagnification = 10.0f;
const float kDuskDarkest = 0.5f;

bool lensFilterActive()
{
    return g_filter.transmission != 1.0f || g_filter.haze > 0.0f || g_filter.saturation != 1.0f
        || g_filter.contrast != 1.0f || g_filter.tint[0] != 1.0f || g_filter.tint[1] != 1.0f
        || g_filter.tint[2] != 1.0f || g_filter.fringe > 0.0f || g_filter.vignette > 0.0f
        || g_filter.dusk > 0.0f;
}

// ps_2_0. c0 = tint x transmission, c1 = haze colour (w = amount), c2 = saturation, contrast,
// vignette, fringe offset; c3 = lens centre in the picture (xy), 1 / lens radius in the picture (z).
// r1.z = (distance from the centre / lens radius)^2: 0 in the middle, 1 at the rim, so the middle
// stays sharp and untouched by fringe and vignette.
const char kLensFilterShader[] =
    "ps_2_0\n"
    "def c4, 0.299, 0.587, 0.114, 0.0\n"
    "def c5, 0.0, 1.0, 0.5, 2.0\n"
    "dcl t0.xy\n"
    "dcl_2d s0\n"
    "sub r0.xy, t0, c3\n"
    "mul r1.xy, r0, c3.z\n"
    "dp2add r1.z, r1, r1, c5.x\n"
    "mul r2.xy, r0, r1.z\n"
    "mul r2.xy, r2, c2.w\n"
    "mov r3, c5.x\n"
    "mov r4, c5.x\n"
    "add r3.xy, t0, r2\n"
    "sub r4.xy, t0, r2\n"
    "texld r5, t0, s0\n"
    "texld r6, r3, s0\n"
    "texld r7, r4, s0\n"
    "mov r5.x, r6.x\n"
    "mov r5.z, r7.z\n"
    "dp3 r8.x, r5, c4\n"
    "lrp r5.xyz, c2.x, r5, r8.x\n"
    "sub r5.xyz, r5, c5.z\n"
    "mad r5.xyz, r5, c2.y, c5.z\n"
    "lrp r5.xyz, c1.w, c1, r5\n"
    "mul r9.x, r1.z, r1.z\n"
    "mad r9.x, -r9.x, c2.z, c5.y\n"
    "mul r5.xyz, r5, r9.x\n"
    "mul r5.xyz, r5, c0\n"
    "mov r5.w, c5.y\n"
    "mov oC0, r5\n";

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

// The suppression the game last sent, 0..1. The performance tree has no suppression feature, so the level stays 0.
// [RETIRE-WHEN: suppression-in-base] take the event listener of ce/feature/pip-scope-aim back.
struct SuppressionLevel { float shown; };
SuppressionLevel g_suppressionListener = { 0.0f };

// How much suppression adds to the picture around and in the lens now, 0..1. The suppression
// effect itself is a blur of the last frames over the finished picture, which hardly shows on a
// world that is already blurred; darkness still does.
float suppressionShare()
{
    return drawn().suppression * g_suppressionListener.shown;
}

float clampRadius(float v)
{
    return v < 0.02f ? 0.02f : (v > 0.5f ? 0.5f : v);
}

// A render target texture with its surface.
struct BlurLevel
{
    IDirect3DTexture9* texture;
    IDirect3DSurface9* surface;
    unsigned int width;
    unsigned int height;
};

// Owns the scope target, its depth surface, the blur targets and the composite state block.
// Default-pool objects are released on device loss and rebuilt on the next frame that needs them.
class PipScopePass : public DeviceLostResetListener
{
public:
    PipScopePass()
        : m_registered(false), m_active(false), m_wasActive(false), m_size(0),
          m_format(D3DFMT_UNKNOWN), m_target(0), m_targetSurface(0), m_depth(0),
          m_stateBlock(0), m_savedTarget(0), m_savedDepth(0), m_savedTempBackBuffer(0),
          m_depthWidth(0), m_depthHeight(0), m_screenWidth(0),
          m_screenHeight(0), m_lensRadius(0.18f), m_lensX(0.0f), m_lensY(0.0f), m_loggedCreateFailure(false), m_overlayPending(false),
          m_timeSum(0.0), m_timeMax(0.0), m_logTreeMain(0),
          m_logTreeLens(0), m_logTreeMax(0), m_timeCount(0), m_timeWindowStart(0),
          m_haveLastView(false), m_lastViewTime(0), m_shadowX(0.0f), m_shadowY(0.0f),
          m_walkPhase(0.0f), m_walkSpeed(0.0f),
          m_shadowLogMax(0.0f), m_reuse(false), m_haveImage(false), m_imageAge(0),
          m_imageZoomFov(0.0f), m_imageRadius(0.0f), m_imageTan(1.0f), m_lensTan(1.0f),
          m_logReused(0), m_logPlace(), m_logTurned(0),
          m_blurSteps(0), m_blurFormat(D3DFMT_UNKNOWN),
          m_filterShader(0), m_filterFailed(false), m_magnification(1.0f), m_logFiltered(0), m_blurFailed(false),
          m_haveWorld(false), m_worldFailed(false), m_worldFormat(D3DFMT_UNKNOWN), m_worldAge(0),
          m_worldProjX(1.0f), m_worldProjY(1.0f), m_logWorldDrawn(0), m_logWorldHeld(0),
          m_logWorldTurned(0), m_logWorldMoved(0), m_logSuppression(0.0f)
    {
        std::memset(&m_world, 0, sizeof(m_world));
        std::memset(m_worldView, 0, sizeof(m_worldView));
        std::memset(m_frameView, 0, sizeof(m_frameView));
        std::memset(m_worldCorner, 0, sizeof(m_worldCorner));
        for (int i = 0; i < 9; ++i)
        {
            m_imageAxes[i] = i % 4 == 0 ? 1.0f : 0.0f;
            m_lensToImage[i] = m_imageAxes[i];
        }
        std::memset(m_blurDown, 0, sizeof(m_blurDown));
        std::memset(&m_blurUp, 0, sizeof(m_blurUp));
    }

    virtual void onDeviceLost()    { releaseAll(); }
    virtual void onDeviceReset()   {}
    virtual void onDeviceDestroy();

    bool begin(PipScopeFrame& frame, float referenceFov, const float* viewMatrix,
               const PipScopePlace& place, const PipScopeFrame* planned);
    void skip();
    void endAndComposite();
    void compositeOverWeapon();
    void reportPassTime(double milliseconds);
    void reportTreeRebuilds(int mainView, int lens)
    {
        m_logTreeMain += static_cast<unsigned int>(mainView);
        m_logTreeLens += static_cast<unsigned int>(lens);
        if (static_cast<unsigned int>(mainView + lens) > m_logTreeMax)
            m_logTreeMax = static_cast<unsigned int>(mainView + lens);
    }
    bool holdsWorld(const float* viewMatrix, const float* projection);
    void worldPicture(bool held);
    IDirect3DSurface9* activeTarget() const { return m_active ? m_targetSurface : 0; }

private:
    IDirect3DDevice9* device() const
    {
        RendDX9Base* const base = static_cast<RendDX9Base*>(g_rendererBase);
        return base ? base->device : 0;
    }

    void registerListeners();
    bool ensureTarget(IDirect3DDevice9* dev, unsigned int size, D3DFORMAT format,
                      unsigned int depthWidth, unsigned int depthHeight);
    void releaseAll();
    void releaseSaved();
    void logTransition(bool active, const PipScopeFrame* frame);
    void flushTimeLog();
    void drawDisc(IDirect3DDevice9* dev);
    void updateShadow(const float* viewMatrix);
    void aimPicture(const float* viewMatrix);
    bool ensureBlur(IDirect3DDevice9* dev, const D3DSURFACE_DESC& desc, int steps);
    void releaseBlur();
    void drawOuterBlur(IDirect3DDevice9* dev);
    void drawOuterDark(IDirect3DDevice9* dev);
    void setShadeStates(IDirect3DDevice9* dev);
    void setOverlayStates(IDirect3DDevice9* dev, IDirect3DTexture9* texture);
    bool lensToPicture(float x, float y, float& u, float& v) const;
    bool pictureCoversLens() const;
    void drawShadow(IDirect3DDevice9* dev, float cx, float cy, float radius);
    bool bindLensFilter(IDirect3DDevice9* dev, const DiscVertex* fan);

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
    float m_lensRadius;                    // this frame's drawn lens radius (fraction of screen height)
    float m_lensX;                         // this frame's lens centre, -1..1 (PipScopePlace)
    float m_lensY;
    bool m_loggedCreateFailure;
    bool m_overlayPending;                 // the lens waits for compositeOverWeapon
    // [TEMP] scope-pass CPU time, averaged over about two seconds while the lens is shown.
    double m_timeSum;
    double m_timeMax;
    unsigned int m_logTreeMain;       // [TEMP] tree cells rebuilt in the main view this window
    unsigned int m_logTreeLens;       // [TEMP] the same in the lens pass
    unsigned int m_logTreeMax;        // [TEMP] most in one frame
    unsigned int m_timeCount;
    DWORD m_timeWindowStart;
    // Scope shadow: the camera forward axis of the last lens frame and the smoothed shadow shift
    // (lens radii, screen x right / y down).
    bool  m_haveLastView;
    float m_lastForward[3];
    LONGLONG m_lastViewTime;
    float m_shadowX;
    float m_shadowY;
    float m_lastPosition[3];   // camera position of the last lens frame
    float m_walkPhase;         // radians within the step cycle
    float m_walkSpeed;         // smoothed ground speed, m/s
    float m_shadowLogMax;   // [TEMP] largest shadow shift in the current log window
    // The lens picture and the camera it was drawn with (openbf2.renderer.pipScopeInterval).
    bool  m_reuse;             // begin() kept the last picture this frame
    bool  m_haveImage;         // m_target holds a finished picture
    int   m_imageAge;          // frames shown since it was drawn
    float m_imageZoomFov;
    float m_imageRadius;
    float m_imageTan;          // tangent of the picture's half FOV
    float m_imageAxes[9];      // its camera's right, up and forward axes
    float m_lensTan;           // tangent of the lens's half FOV this frame
    float m_lensToImage[9];    // rotation from this frame's camera axes to the picture's
    unsigned int m_logReused;  // [TEMP] frames that kept the picture in the current log window
    PipScopePlace m_logPlace;    // [TEMP] the largest of each part of the lens placement in the log window
    unsigned int m_logTurned;  // [TEMP] pictures redrawn early because the camera turned too far
    // Outer blur: the full-size copy (which also resolves multisampling), its halvings, and the
    // smoothed result one step larger than the smallest.
    BlurLevel m_blurDown[kBlurSteps + 1];
    BlurLevel m_blurUp;
    int       m_blurSteps;     // halvings the targets were made for, 0 = none
    D3DFORMAT m_blurFormat;
    IDirect3DPixelShader9* m_filterShader;   // the lens filter, made on first use
    bool      m_filterFailed;  // assembling or creating it failed; no filter until the device is reset
    float     m_magnification; // the lens's magnification this frame (frame.lodZoom), for the dusk
    unsigned int m_logFiltered; // [TEMP] lens frames drawn with the filter this window
    bool      m_blurFailed;    // creating or copying failed; off until the device is reset
    // The world outside the lens (openbf2.renderer.pipScopeMainInterval).
    void releaseWorld();
    BlurLevel m_world;         // the finished world without multisampling
    bool      m_haveWorld;
    bool      m_worldFailed;   // creating or copying failed; off until the device is reset
    D3DFORMAT m_worldFormat;
    int       m_worldAge;      // frames shown since it was drawn
    float     m_worldProjX;    // its projection's x and y scale
    float     m_worldProjY;
    float     m_worldView[16]; // its camera
    float     m_frameView[16]; // this frame's camera
    struct WorldCorner { float u, v, depth; };
    WorldCorner m_worldCorner[4];   // where this frame's screen corners are in the picture
    // [TEMP] the same over the current log window: worlds drawn, shown again, and drawn early by a
    // turn or a move; the largest suppression.
    unsigned int m_logWorldDrawn;
    unsigned int m_logWorldHeld;
    unsigned int m_logWorldTurned;
    unsigned int m_logWorldMoved;
    float        m_logSuppression;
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
    releaseBlur();
    m_blurFailed = false;
    safeRelease(m_filterShader);
    m_filterFailed = false;
    releaseWorld();
    m_worldFailed = false;
    safeRelease(m_stateBlock);
    safeRelease(m_depth);
    safeRelease(m_targetSurface);
    safeRelease(m_target);
    m_size = 0;
    m_format = D3DFMT_UNKNOWN;
    m_active = false;
    m_reuse = false;
    m_haveImage = false;
    m_overlayPending = false;
}

// Every frame, also without a lens, so that the suppression level is known when one appears.
void PipScopePass::registerListeners()
{
    if (m_registered || !device())
        return;
    registerDeviceLostResetListener(static_cast<DeviceLostResetListener*>(this), 3);
    m_registered = true;
}

// The renderer shuts down: nothing may point into it any more.
void PipScopePass::onDeviceDestroy()
{
    releaseAll();
    m_registered = false;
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
    m_haveImage = false;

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
    if (!drawn().log)
        return;
    if (active && frame)
    {
        ::renddx9abi::logf("[TEMP pipScope] enter - target %ux%u, screen %ux%u, lens radius %.3f, "
                           "zoom FOV %.2f deg, scope FOV %.2f deg, LOD zoom %.2f",
                           frame->targetSize, frame->targetSize, m_screenWidth, m_screenHeight,
                           frame->lensRadius, frame->zoomFov * 180.0f / kPi,
                           frame->scopeFov * 180.0f / kPi, frame->lodZoom);
        const RendDX9Base* const base = static_cast<const RendDX9Base*>(g_rendererBase);
        ::renddx9abi::logf("[TEMP pipScope] multisampling %s (forced on %u, forced off %u, alpha to "
                           "coverage %u)", multiSampleListActive(base) ? "on" : "off",
                           static_cast<unsigned int>(base->forceMultisample),
                           static_cast<unsigned int>(base->disableMultisample),
                           static_cast<unsigned int>(base->hasAlphaToCoverage));
    }
    else
        ::renddx9abi::logf("[TEMP pipScope] leave");
}

// [TEMP] one line per window: frames, average and worst scope-pass CPU time.
void PipScopePass::flushTimeLog()
{
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] scope pass %u frames, avg %.3f ms, max %.3f ms",
                           m_timeCount, m_timeSum / m_timeCount, m_timeMax);
    // [TEMP] the scope shadow over the same window (openbf2.renderer.pipScopeShadow).
    if (m_timeCount != 0 && drawn().log && drawn().shadow)
        ::renddx9abi::logf("[TEMP pipScope] shadow strength %.2f, size %.2f, hardness %.2f, sway %.2f, "
                           "walk %.2f, max shift %.3f lens radii, now %.3f / %.3f, ground speed %.2f m/s",
                           drawn().shadowStrength, drawn().shadowSize,
                           drawn().shadowHardness, drawn().shadowSway, drawn().shadowWalk,
                           m_shadowLogMax, m_shadowX, m_shadowY, m_walkSpeed);
    // [TEMP] the frame-rate switches over the same window.
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] interval %d: %u pictures drawn, %u frames reused one, %u "
                           "drawn early by a turn; cheap main %u (detail %.2f, grass %u), outer blur "
                           "%.2f size %d%s",
                           drawn().interval, m_timeCount, m_logReused, m_logTurned,
                           drawn().cheapMain ? 1u : 0u, drawn().cheapDetail,
                           drawn().cheapGrass ? 1u : 0u, drawn().outerBlur,
                           drawn().outerBlurSize, m_blurFailed ? " (failed)" : "");
    // [TEMP] where the lens was over the same window (screen halves; 0, 0 is the middle).
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] place: follow aim %u, follow model %d (%.2f m), hold breath "
                           "zoom %d; max off centre %.3f / %.3f, now %.3f / %.3f, max view scale %.3f, "
                           "max scope size change %.3f, zoom FOV now %.2f deg",
                           drawn().followAim ? 1u : 0u, drawn().followModel,
                           drawn().followDistance, drawn().holdBreathZoom,
                           m_logPlace.x, m_logPlace.y, m_lensX, m_lensY, m_logPlace.viewScale,
                           m_logPlace.modelScale, drawn().zoomFov * 180.0f / kPi);
    // [TEMP] the world outside the lens over the same window.
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] main interval %d: world drawn %u times, shown again %u "
                           "times, drawn early %u by a turn and %u by a move%s; outer dark %.2f, "
                           "suppression setting %.2f, highest level %.2f",
                           drawn().mainInterval, m_logWorldDrawn, m_logWorldHeld,
                           m_logWorldTurned, m_logWorldMoved, m_worldFailed ? " (failed)" : "",
                           drawn().outerDark, drawn().suppression, m_logSuppression);
    // [TEMP] tree cells rebuilt (openbf2.renderer.pipScopeTreeDetail), per lens frame.
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] trees: tree detail %d, cells rebuilt per frame %.2f in the "
                           "main view, %.2f in the lens, most in one frame %u",
                           drawn().treeDetail, static_cast<double>(m_logTreeMain) / m_timeCount,
                           static_cast<double>(m_logTreeLens) / m_timeCount, m_logTreeMax);
    // [TEMP] the lens filter over the same window.
    if (m_timeCount != 0 && drawn().log)
        ::renddx9abi::logf("[TEMP pipScope] lens filter preset %d: transmission %.2f, haze %.2f, "
                           "saturation %.2f, contrast %.2f, tint %.2f %.2f %.2f, fringe %.2f, vignette "
                           "%.2f, dusk %.2f; %u of %u frames filtered, magnification %.2f%s",
                           g_filter.preset, g_filter.transmission, g_filter.haze,
                           g_filter.saturation, g_filter.contrast, g_filter.tint[0],
                           g_filter.tint[1], g_filter.tint[2], g_filter.fringe, g_filter.vignette,
                           g_filter.dusk, m_logFiltered, m_timeCount, m_magnification,
                           m_filterFailed ? " (shader failed)" : "");
    m_logFiltered = 0;
    m_logTreeMain = 0;
    m_logTreeLens = 0;
    m_logTreeMax = 0;
    m_logWorldDrawn = 0;
    m_logWorldHeld = 0;
    m_logWorldTurned = 0;
    m_logWorldMoved = 0;
    m_logSuppression = 0.0f;
    m_logPlace = PipScopePlace();
    m_logReused = 0;
    m_logTurned = 0;
    m_shadowLogMax = 0.0f;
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

// The numbers of a lens picture for a screen of `height` pixels; `lensTan` is the tangent at the rim.
void measureLens(const PipScopeSettings& settings, float referenceFov, float viewScale, unsigned int height,
                 PipScopeFrame& frame, float& lensTan)
{
    const float radius = settings.lensRadius > 0.0f ? clampRadius(settings.lensRadius) : settings.radius;
    const float margin = settings.interval > 1 ? kReuseMargin : 1.0f;
    unsigned int size = static_cast<unsigned int>(2.0f * radius * margin * static_cast<float>(height) + 0.5f);
    if (size > static_cast<unsigned int>(settings.maxSize))
        size = static_cast<unsigned int>(settings.maxSize);
    if (size < 16u)
        size = 16u;
    const float zoomTan = std::tan(0.5f * settings.zoomFov);
    lensTan = zoomTan * 2.0f * radius * viewScale;
    frame.targetSize = size;
    frame.zoomFov = settings.zoomFov;
    frame.lensRadius = radius;
    frame.scopeFov = 2.0f * std::atan(lensTan * margin);
    // The zoom RenderView::setFov would give the vanilla zoomed view: cot(zoom/2) / cot(ref/2).
    frame.lodZoom = (referenceFov > 0.0f && zoomTan > 0.0f) ? std::tan(0.5f * referenceFov) / zoomTan : 0.0f;
    frame.reuse = false;
}

// The rotation from the camera axes of `viewMatrix` to those a picture was drawn with.
void turnToPicture(const float* imageAxes, const float* viewMatrix, float* m)
{
    for (int to = 0; to < 3; ++to)
        for (int from = 0; from < 3; ++from)
            m[to * 3 + from] = imageAxes[to * 3] * viewMatrix[from * 4]
                + imageAxes[to * 3 + 1] * viewMatrix[from * 4 + 1]
                + imageAxes[to * 3 + 2] * viewMatrix[from * 4 + 2];
}

// Where the lens point (x right, y up, -1..1 at the rim) is in the picture. False when it lies
// behind the picture's camera or outside its border.
bool lensPointInPicture(const float* m, float lensTan, float imageTan, float x, float y, float& u, float& v)
{
    const float rx = x * lensTan;
    const float ry = y * lensTan;
    const float depth = m[6] * rx + m[7] * ry + m[8];
    if (!(depth > 0.01f))
    {
        u = 0.5f;
        v = 0.5f;
        return false;
    }
    u = 0.5f + 0.5f * (m[0] * rx + m[1] * ry + m[2]) / (depth * imageTan);
    v = 0.5f - 0.5f * (m[3] * rx + m[4] * ry + m[5]) / (depth * imageTan);
    return u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f;
}

bool pictureCovers(const float* m, float lensTan, float imageTan)
{
    for (int i = 0; i < 16; ++i)
    {
        const float angle = 2.0f * kPi * static_cast<float>(i) / 16.0f;
        float u;
        float v;
        if (!lensPointInPicture(m, lensTan, imageTan, std::cos(angle), std::sin(angle), u, v))
            return false;
    }
    return true;
}

void PipScopePass::skip()
{
    m_active = false;
    m_reuse = false;
    m_haveLastView = false;
    m_haveImage = false;
    m_shadowX = 0.0f;
    m_shadowY = 0.0f;
    m_walkSpeed = 0.0f;
    logTransition(false, 0);
}

bool PipScopePass::begin(PipScopeFrame& frame, float referenceFov, const float* viewMatrix,
                         const PipScopePlace& place, const PipScopeFrame* planned)
{
    registerListeners();
    m_active = false;
    m_reuse = false;
    frame.reuse = false;
    const float zoomFov = drawn().zoomFov;
    if (!drawn().enabled || !(zoomFov > 0.0f) || !(zoomFov < kPi))
    {
        skip();
        publishNoTagLens();
        return false;
    }

    IDirect3DDevice9* const dev = device();
    if (!dev)
        return false;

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

    float lensTan = 0.0f;
    measureLens(drawn(), referenceFov, place.viewScale, desc.Height, frame, lensTan);
    if (planned)
        frame.targetSize = planned->targetSize;
    const unsigned int size = frame.targetSize;
    const float radius = frame.lensRadius;
    // The target keeps the size of the lens at rest, so that a growing lens does not make a new
    // target every frame; the disc is drawn larger instead.
    m_lensRadius = radius * place.viewScale * place.modelScale;
    m_lensX = place.x;
    m_lensY = place.y;
    // [TEMP] for the placement log line.
    if (std::fabs(place.x) > m_logPlace.x) m_logPlace.x = std::fabs(place.x);
    if (std::fabs(place.y) > m_logPlace.y) m_logPlace.y = std::fabs(place.y);
    if (place.viewScale > m_logPlace.viewScale) m_logPlace.viewScale = place.viewScale;
    if (std::fabs(place.modelScale - 1.0f) > m_logPlace.modelScale)
        m_logPlace.modelScale = std::fabs(place.modelScale - 1.0f);
    const float margin = drawn().interval > 1 ? kReuseMargin : 1.0f;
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

    m_lensTan = lensTan;
    for (int row = 0; row < 4; ++row)
        for (int i = 0; i < 3; ++i)
            g_tagPendingAxes[row * 3 + i] = viewMatrix[row * 4 + i];
    m_magnification = frame.lodZoom > 1.0f ? frame.lodZoom : 1.0f;

    updateShadow(viewMatrix);
    if (g_suppressionListener.shown > m_logSuppression)   // [TEMP]
        m_logSuppression = g_suppressionListener.shown;

    // Keep the last picture when it is young enough, shows the same zoom and still covers the whole
    // lens after the camera's turn.
    const bool reuse = planned ? planned->reuse
        : m_imageAge + 1 < drawn().interval && m_imageZoomFov == zoomFov && m_imageRadius == radius;
    if (reuse && m_haveImage)
    {
        aimPicture(viewMatrix);
        if (planned || pictureCoversLens())
        {
            ++m_imageAge;
            ++m_logReused;   // [TEMP]
            m_reuse = true;
            frame.reuse = true;
            return true;
        }
        ++m_logTurned;   // [TEMP]
    }
    else if (planned && planned->reuse)
    {
        g_pictureMissing.store(true);       // nothing was queued for this lens: the next one is drawn
        releaseSaved();
        return false;
    }
    m_imageAge = 0;
    m_imageZoomFov = zoomFov;
    m_imageRadius = radius;
    m_imageTan = m_lensTan * margin;
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < 3; ++i)
            m_imageAxes[axis * 3 + i] = viewMatrix[axis * 4 + i];
    aimPicture(viewMatrix);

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

// Sets the rotation from this frame's camera axes to those the picture was drawn with.
void PipScopePass::aimPicture(const float* viewMatrix)
{
    turnToPicture(m_imageAxes, viewMatrix, m_lensToImage);
}

// Where the lens point (x right, y up, -1..1 at the rim) is in the picture. False when it lies
// behind the picture's camera or outside its border.
bool PipScopePass::lensToPicture(float x, float y, float& u, float& v) const
{
    return lensPointInPicture(m_lensToImage, m_lensTan, m_imageTan, x, y, u, v);
}

bool PipScopePass::pictureCoversLens() const
{
    return pictureCovers(m_lensToImage, m_lensTan, m_imageTan);
}

void PipScopePass::releaseWorld()
{
    safeRelease(m_world.surface);
    safeRelease(m_world.texture);
    m_world.width = 0;
    m_world.height = 0;
    m_worldFormat = D3DFMT_UNKNOWN;
    m_haveWorld = false;
}

// Decides whether the last world picture can stand in for this frame's world, and where its parts go.
bool PipScopePass::holdsWorld(const float* viewMatrix, const float* projection)
{
    const bool wanted = drawn().enabled && drawn().mainInterval > 1
        && drawn().zoomFov > 0.0f && drawn().zoomFov < kPi;
    if (!wanted)
    {
        m_haveWorld = false;
        return false;
    }
    std::memcpy(m_frameView, viewMatrix, sizeof(m_frameView));
    const float projX = projection[0];
    const float projY = projection[5];
    const bool sameLens = m_worldProjX == projX && m_worldProjY == projY;
    m_worldProjX = projX;
    m_worldProjY = projY;
    if (!m_haveWorld || !sameLens || !m_stateBlock || m_worldAge + 1 >= drawn().mainInterval)
        return false;

    const float moveX = viewMatrix[12] - m_worldView[12];
    const float moveY = viewMatrix[13] - m_worldView[13];
    const float moveZ = viewMatrix[14] - m_worldView[14];
    if (moveX * moveX + moveY * moveY + moveZ * moveZ > kWorldMove * kWorldMove)
    {
        ++m_logWorldMoved;   // [TEMP]
        return false;
    }

    // The screen corners, clockwise from the upper left, as rays of the picture's camera.
    static const float kCorners[4][2] = { { -1.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, -1.0f }, { -1.0f, -1.0f } };
    for (int corner = 0; corner < 4; ++corner)
    {
        const float ray[3] = { kCorners[corner][0] / projX, kCorners[corner][1] / projY, 1.0f };
        float seen[3] = { 0.0f, 0.0f, 0.0f };
        for (int axis = 0; axis < 3; ++axis)
            for (int i = 0; i < 3; ++i)
            {
                const float world = ray[0] * viewMatrix[i] + ray[1] * viewMatrix[4 + i]
                                  + ray[2] * viewMatrix[8 + i];
                seen[axis] += world * m_worldView[axis * 4 + i];
            }
        if (!(seen[2] > 0.1f))
            return false;
        WorldCorner& c = m_worldCorner[corner];
        c.u = 0.5f + 0.5f * projX * seen[0] / seen[2];
        c.v = 0.5f - 0.5f * projY * seen[1] / seen[2];
        c.depth = seen[2];
        if (!(c.u >= -kWorldEdge && c.u <= 1.0f + kWorldEdge && c.v >= -kWorldEdge
              && c.v <= 1.0f + kWorldEdge))
        {
            ++m_logWorldTurned;   // [TEMP]
            return false;
        }
    }
    return true;
}

// The world of this frame is finished: draw the held picture into the main target, or copy the
// target. The copy also resolves multisampling, as the first copy of the outer blur.
void PipScopePass::worldPicture(bool held)
{
    const bool wanted = drawn().enabled && drawn().mainInterval > 1
        && drawn().zoomFov > 0.0f && drawn().zoomFov < kPi;
    IDirect3DDevice9* const dev = device();
    if (!dev || (!held && (!wanted || m_worldFailed)))
        return;
    flushRenderTargetsSeam();
    if (held)
    {
        ++m_worldAge;
        ++m_logWorldHeld;   // [TEMP]
        const float right = static_cast<float>(m_world.width) - 0.5f;
        const float bottom = static_cast<float>(m_world.height) - 0.5f;
        const float x[4] = { -0.5f, right, right, -0.5f };
        const float y[4] = { -0.5f, -0.5f, bottom, bottom };
        DiscVertex quad[4];
        for (int i = 0; i < 4; ++i)
        {
            // With the depth as rhw the rasterizer's perspective correction gives the exact turn.
            quad[i].x = x[i];
            quad[i].y = y[i];
            quad[i].z = 0.0f;
            quad[i].rhw = m_worldCorner[i].depth;
            quad[i].u = m_worldCorner[i].u;
            quad[i].v = m_worldCorner[i].v;
        }
        m_stateBlock->Capture();
        m_screenWidth = m_world.width;
        m_screenHeight = m_world.height;
        setOverlayStates(dev, m_world.texture);
        dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x07);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, quad, sizeof(DiscVertex));
        m_stateBlock->Apply();
        return;
    }

    m_haveWorld = false;
    IDirect3DSurface9* target = 0;
    D3DSURFACE_DESC desc;
    bool ok = SUCCEEDED(dev->GetRenderTarget(0, &target)) && target && SUCCEEDED(target->GetDesc(&desc));
    if (ok && (!m_world.texture || m_world.width != desc.Width || m_world.height != desc.Height
               || m_worldFormat != desc.Format))
    {
        releaseWorld();
        ok = SUCCEEDED(dev->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format,
                                          D3DPOOL_DEFAULT, &m_world.texture, 0))
          && SUCCEEDED(m_world.texture->GetSurfaceLevel(0, &m_world.surface));
        m_world.width = desc.Width;
        m_world.height = desc.Height;
        m_worldFormat = desc.Format;
    }
    ok = ok && SUCCEEDED(dev->StretchRect(target, 0, m_world.surface, 0, D3DTEXF_NONE));
    safeRelease(target);
    if (!ok)
    {
        ::renddx9abi::logf("pipScope: copying the world outside the lens failed; it is drawn every "
                           "frame until the device is reset");
        releaseWorld();
        m_worldFailed = true;
        return;
    }
    std::memcpy(m_worldView, m_frameView, sizeof(m_worldView));
    m_worldAge = 0;
    ++m_logWorldDrawn;   // [TEMP]
    m_haveWorld = true;
}

// Plain textured screen-space drawing over the whole target. Inside a state-block bracket only.
void PipScopePass::setOverlayStates(IDirect3DDevice9* dev, IDirect3DTexture9* texture)
{
    dev->SetVertexShader(0);
    dev->SetPixelShader(0);
    dev->SetFVF(kDiscFvf);
    dev->SetTexture(0, texture);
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
}

void PipScopePass::releaseBlur()
{
    for (int i = 0; i <= kBlurSteps; ++i)
    {
        safeRelease(m_blurDown[i].surface);
        safeRelease(m_blurDown[i].texture);
        m_blurDown[i].width = 0;
        m_blurDown[i].height = 0;
    }
    safeRelease(m_blurUp.surface);
    safeRelease(m_blurUp.texture);
    m_blurSteps = 0;
    m_blurFormat = D3DFMT_UNKNOWN;
}

bool PipScopePass::ensureBlur(IDirect3DDevice9* dev, const D3DSURFACE_DESC& desc, int steps)
{
    if (m_blurSteps == steps && m_blurFormat == desc.Format && m_blurDown[0].width == desc.Width
        && m_blurDown[0].height == desc.Height)
        return true;
    releaseBlur();

    bool ok = true;
    for (int i = 0; ok && i <= steps + 1; ++i)
    {
        // The last round makes m_blurUp, the size of the second smallest step.
        BlurLevel& level = i <= steps ? m_blurDown[i] : m_blurUp;
        const int halvings = i <= steps ? i : steps - 1;
        level.width = desc.Width >> halvings;
        level.height = desc.Height >> halvings;
        if (level.width == 0)
            level.width = 1;
        if (level.height == 0)
            level.height = 1;
        ok = SUCCEEDED(dev->CreateTexture(level.width, level.height, 1, D3DUSAGE_RENDERTARGET,
                                          desc.Format, D3DPOOL_DEFAULT, &level.texture, 0))
          && SUCCEEDED(level.texture->GetSurfaceLevel(0, &level.surface));
    }
    if (!ok)
    {
        releaseBlur();
        return false;
    }
    m_blurSteps = steps;
    m_blurFormat = desc.Format;
    return true;
}

// Blurs everything drawn so far; the lens and the first-person weapon are drawn over it later.
// The main target must be bound and committed.
void PipScopePass::drawOuterBlur(IDirect3DDevice9* dev)
{
    if (!(drawn().outerBlur > 0.0f) || m_blurFailed || !m_savedTarget || !m_stateBlock)
        return;
    D3DSURFACE_DESC desc;
    if (FAILED(m_savedTarget->GetDesc(&desc)))
        return;

    const int steps = drawn().outerBlurSize + 1;
    bool ok = ensureBlur(dev, desc, steps);
    // The first copy keeps the size, because a multisampled surface is resolved that way.
    ok = ok && SUCCEEDED(dev->StretchRect(m_savedTarget, 0, m_blurDown[0].surface, 0, D3DTEXF_NONE));
    for (int i = 1; ok && i <= steps; ++i)
        ok = SUCCEEDED(dev->StretchRect(m_blurDown[i - 1].surface, 0, m_blurDown[i].surface, 0,
                                        D3DTEXF_LINEAR));
    ok = ok && SUCCEEDED(dev->StretchRect(m_blurDown[steps].surface, 0, m_blurUp.surface, 0,
                                          D3DTEXF_LINEAR));
    if (!ok)
    {
        ::renddx9abi::logf("pipScope: the blur outside the lens failed at %ux%u; it stays off until "
                           "the device is reset", desc.Width, desc.Height);
        releaseBlur();
        m_blurFailed = true;
        return;
    }

    const float left = -0.5f;
    const float top = -0.5f;
    const float right = static_cast<float>(desc.Width) - 0.5f;
    const float bottom = static_cast<float>(desc.Height) - 0.5f;
    const DiscVertex quad[4] =
    {
        { left,  top,    0.0f, 1.0f, 0.0f, 0.0f },
        { right, top,    0.0f, 1.0f, 1.0f, 0.0f },
        { right, bottom, 0.0f, 1.0f, 1.0f, 1.0f },
        { left,  bottom, 0.0f, 1.0f, 0.0f, 1.0f },
    };
    const float share = drawn().outerBlur + (1.0f - drawn().outerBlur) * suppressionShare();
    const unsigned int alpha = static_cast<unsigned int>(share * 255.0f + 0.5f);

    m_stateBlock->Capture();
    setOverlayStates(dev, m_blurUp.texture);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);
    dev->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(alpha, 255, 255, 255));
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x07);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, quad, sizeof(DiscVertex));
    m_stateBlock->Apply();
}

// Darkens everything drawn so far, as drawOuterBlur: the setting and suppression each take their
// share of the light that is left. The main target must be bound and committed.
void PipScopePass::drawOuterDark(IDirect3DDevice9* dev)
{
    const float light = (1.0f - drawn().outerDark) * (1.0f - kSuppressedDark * suppressionShare());
    const unsigned int alpha = static_cast<unsigned int>((1.0f - light) * 255.0f + 0.5f);
    if (alpha == 0 || !m_stateBlock)
        return;
    const float right = static_cast<float>(m_screenWidth) - 0.5f;
    const float bottom = static_cast<float>(m_screenHeight) - 0.5f;
    const D3DCOLOR colour = D3DCOLOR_ARGB(alpha, 0, 0, 0);
    const ShadeVertex quad[4] =
    {
        { -0.5f, -0.5f,  0.0f, 1.0f, colour },
        { right, -0.5f,  0.0f, 1.0f, colour },
        { right, bottom, 0.0f, 1.0f, colour },
        { -0.5f, bottom, 0.0f, 1.0f, colour },
    };
    m_stateBlock->Capture();
    setOverlayStates(dev, 0);
    setShadeStates(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, quad, sizeof(ShadeVertex));
    m_stateBlock->Apply();
}

void PipScopePass::drawDisc(IDirect3DDevice9* dev)
{
    const float cx = 0.5f * (1.0f + m_lensX) * static_cast<float>(m_screenWidth) - 0.5f;
    const float cy = 0.5f * (1.0f - m_lensY) * static_cast<float>(m_screenHeight) - 0.5f;
    const float r = m_lensRadius * static_cast<float>(m_screenHeight);

    DiscVertex fan[kDiscSegments + 2];
    fan[0].x = cx;
    fan[0].y = cy;
    fan[0].z = 0.0f;
    fan[0].rhw = 1.0f;
    lensToPicture(0.0f, 0.0f, fan[0].u, fan[0].v);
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
        lensToPicture(c, -s, v.u, v.v);
    }

    m_stateBlock->Capture();

    setOverlayStates(dev, m_target);

    const bool filtered = bindLensFilter(dev, fan);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, kDiscSegments, fan, sizeof(DiscVertex));
    if (filtered)
        dev->SetPixelShader(0);
    if (drawn().shadow || suppressionShare() > 0.0f)
        drawShadow(dev, cx, cy, r);

    m_stateBlock->Apply();
}

// [CHOSEN, not recovered] Binds the lens filter for the lens fan when any of its switches is on.
// `fan` is drawDisc's fan: [0] the centre, [1] the rim at angle 0, [1 + N/4] the rim at 90 degrees.
bool PipScopePass::bindLensFilter(IDirect3DDevice9* dev, const DiscVertex* fan)
{
    if (!lensFilterActive() || m_filterFailed)
        return false;
    if (!m_filterShader)
    {
        ID3DXBuffer* code = 0;
        ID3DXBuffer* errors = 0;
        const HRESULT assembled = D3DXAssembleShader(kLensFilterShader,
            static_cast<UINT>(std::strlen(kLensFilterShader)), 0, 0, 0, &code, &errors);
        if (SUCCEEDED(assembled) && code)
            dev->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()),
                                   &m_filterShader);
        safeRelease(code);
        safeRelease(errors);
        if (!m_filterShader)
        {
            m_filterFailed = true;
            return false;
        }
    }

    const float du0 = fan[1].u - fan[0].u;
    const float dv0 = fan[1].v - fan[0].v;
    const DiscVertex& quarter = fan[1 + kDiscSegments / 4];
    const float du1 = quarter.u - fan[0].u;
    const float dv1 = quarter.v - fan[0].v;
    const float radius = 0.5f * (std::sqrt(du0 * du0 + dv0 * dv0) + std::sqrt(du1 * du1 + dv1 * dv1));
    if (!(radius > 0.0f))
        return false;

    float dusk = (m_magnification - 1.0f) / (kDuskFullMagnification - 1.0f);
    dusk = dusk < 0.0f ? 0.0f : (dusk > 1.0f ? 1.0f : dusk);
    const float light = g_filter.transmission * (1.0f - kDuskDarkest * g_filter.dusk * dusk);
    const float constants[16] =
    {
        g_filter.tint[0] * light, g_filter.tint[1] * light, g_filter.tint[2] * light, 1.0f,
        kHazeColour[0], kHazeColour[1], kHazeColour[2], g_filter.haze,
        g_filter.saturation, g_filter.contrast, g_filter.vignette, g_filter.fringe * kFringeUv,
        fan[0].u, fan[0].v, 1.0f / radius, 1.0f / radius,
    };
    dev->SetPixelShader(m_filterShader);
    dev->SetPixelShaderConstantF(0, constants, 4);
    ++m_logFiltered;   // [TEMP]
    return true;
}

// The scope shadow follows the eye's lag behind a turning weapon: the camera's turn rate, from the
// change of its forward axis since the last lens frame, shifts the dark band against the turn,
// smoothed over kShadowSmoothSeconds. Camera sway that moves the view (gun sway on look input)
// moves it the same way. Walking adds a swing driven by the distance the camera moves along the
// ground, because walking alone does not turn the camera. `viewMatrix` is the main view's camera
// matrix (rows right, up, forward, position), as the view setter takes it.
void PipScopePass::updateShadow(const float* viewMatrix)
{
    LARGE_INTEGER now;
    LARGE_INTEGER frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const float forward[3] = { viewMatrix[8], viewMatrix[9], viewMatrix[10] };

    float targetX = 0.0f;
    float targetY = 0.0f;
    float dt = 0.0f;
    if (m_haveLastView && frequency.QuadPart > 0)
    {
        dt = static_cast<float>(static_cast<double>(now.QuadPart - m_lastViewTime)
                                / static_cast<double>(frequency.QuadPart));
        if (dt > 0.0001f)
        {
            const float clampedDt = dt > 0.1f ? 0.1f : dt;
            const float dx = forward[0] - m_lastForward[0];
            const float dy = forward[1] - m_lastForward[1];
            const float dz = forward[2] - m_lastForward[2];
            // Turn rates about the up axis (yaw, positive to the right) and the right axis (pitch,
            // positive up), radians per second for small angles.
            const float yawRate =
                (dx * viewMatrix[0] + dy * viewMatrix[1] + dz * viewMatrix[2]) / clampedDt;
            const float pitchRate =
                (dx * viewMatrix[4] + dy * viewMatrix[5] + dz * viewMatrix[6]) / clampedDt;
            targetX = -yawRate * drawn().shadowSway;
            targetY = -pitchRate * drawn().shadowSway;

            const float moveX = viewMatrix[12] - m_lastPosition[0];
            const float moveZ = viewMatrix[14] - m_lastPosition[2];
            const float distance = std::sqrt(moveX * moveX + moveZ * moveZ);
            float speed = distance / dt;
            if (speed > kWalkMaxSpeed)
                speed = 0.0f;
            m_walkSpeed += (speed - m_walkSpeed) * (1.0f - std::exp(-dt / kShadowSmoothSeconds));
            if (speed > 0.0f)
            {
                m_walkPhase += 2.0f * kPi * distance / kWalkCycleMetres;
                m_walkPhase = std::fmod(m_walkPhase, 2.0f * kPi);
            }
            const float share = m_walkSpeed < kWalkFullSpeed ? m_walkSpeed / kWalkFullSpeed : 1.0f;
            targetX += std::sin(m_walkPhase) * share * drawn().shadowWalk;
            targetY += 0.5f * std::sin(2.0f * m_walkPhase) * share * drawn().shadowWalk;
            const float length = std::sqrt(targetX * targetX + targetY * targetY);
            if (length > kShadowMaxOffset)
            {
                targetX *= kShadowMaxOffset / length;
                targetY *= kShadowMaxOffset / length;
            }
        }
    }

    const float blend = dt > 0.0f ? 1.0f - std::exp(-dt / kShadowSmoothSeconds) : 1.0f;
    m_shadowX += (targetX - m_shadowX) * blend;
    m_shadowY += (targetY - m_shadowY) * blend;
    // [TEMP] for the shadow log line.
    const float shift = std::sqrt(m_shadowX * m_shadowX + m_shadowY * m_shadowY);
    if (shift > m_shadowLogMax)
        m_shadowLogMax = shift;

    m_lastForward[0] = forward[0];
    m_lastForward[1] = forward[1];
    m_lastForward[2] = forward[2];
    m_lastPosition[0] = viewMatrix[12];
    m_lastPosition[1] = viewMatrix[13];
    m_lastPosition[2] = viewMatrix[14];
    m_lastViewTime = now.QuadPart;
    m_haveLastView = true;
}

// Darkens the lens towards its rim around the shifted centre: clear inside (1 - shadowSize) of
// the radius, then a ramp to shadowStrength that shadowHardness shortens, and shadowStrength from
// there to the lens rim. Suppression widens the band; without pipScopeShadow it also fades it in.
// Called inside drawDisc's state-block bracket, after the lens itself.
void PipScopePass::drawShadow(IDirect3DDevice9* dev, float cx, float cy, float radius)
{
    const float suppressed = suppressionShare();
    const float strength = drawn().shadowStrength * (drawn().shadow ? 1.0f : suppressed);
    float size = drawn().shadowSize;
    if (size < kSuppressedBand)
        size += (kSuppressedBand - size) * suppressed;
    if (!(strength > 0.0f) || !(radius > 1.0f))
        return;
    const float sx = cx + m_shadowX * radius;
    const float sy = cy + m_shadowY * radius;
    const float wx = sx - cx;
    const float wy = sy - cy;
    const float inner = radius * (1.0f - size);
    // At least a pixel of ramp, so a hard edge stays a valid division below.
    float ramp = radius * size * (1.0f - drawn().shadowHardness);
    if (ramp < 1.0f)
        ramp = 1.0f;
    const float outer = inner + ramp;

    struct RayPoint
    {
        float x0, y0, a0;   // band start
        float x1, y1, a1;   // band end
        float x2, y2;       // lens rim
    };
    RayPoint rays[kShadowSegments + 1];
    for (unsigned int i = 0; i <= kShadowSegments; ++i)
    {
        const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kShadowSegments);
        const float dx = std::cos(angle);
        const float dy = std::sin(angle);
        // Distance from the shifted centre to the lens rim along this direction.
        const float b = wx * dx + wy * dy;
        const float c = wx * wx + wy * wy - radius * radius;
        float disc = b * b - c;
        if (disc < 0.0f)
            disc = 0.0f;
        const float rim = -b + std::sqrt(disc);
        const float t0 = inner < rim ? inner : rim;
        const float t1 = outer < rim ? outer : rim;
        RayPoint& p = rays[i];
        p.x0 = sx + dx * t0;
        p.y0 = sy + dy * t0;
        p.a0 = (t0 - inner) / (outer - inner);
        p.x1 = sx + dx * t1;
        p.y1 = sy + dy * t1;
        p.a1 = (t1 - inner) / (outer - inner);
        p.x2 = sx + dx * rim;
        p.y2 = sy + dy * rim;
        if (p.a0 < 0.0f) p.a0 = 0.0f;
        if (p.a1 > 1.0f) p.a1 = 1.0f;
    }

    static ShadeVertex vertices[kShadowSegments * 12];
    unsigned int count = 0;
    const float full = strength > 1.0f ? 1.0f : strength;
    struct Corner { float x, y, a; };
    for (unsigned int i = 0; i < kShadowSegments; ++i)
    {
        const RayPoint& p = rays[i];
        const RayPoint& q = rays[i + 1];
        const Corner band[4] = { { p.x0, p.y0, p.a0 }, { p.x1, p.y1, p.a1 },
                                 { q.x1, q.y1, q.a1 }, { q.x0, q.y0, q.a0 } };
        const Corner edge[4] = { { p.x1, p.y1, 1.0f }, { p.x2, p.y2, 1.0f },
                                 { q.x2, q.y2, 1.0f }, { q.x1, q.y1, 1.0f } };
        const Corner* quads[2] = { band, edge };
        for (unsigned int k = 0; k < 2; ++k)
        {
            const Corner* const quad = quads[k];
            const unsigned int order[6] = { 0, 1, 2, 0, 2, 3 };
            for (unsigned int j = 0; j < 6; ++j)
            {
                const Corner& corner = quad[order[j]];
                ShadeVertex& v = vertices[count++];
                v.x = corner.x;
                v.y = corner.y;
                v.z = 0.0f;
                v.rhw = 1.0f;
                const unsigned int alpha = static_cast<unsigned int>(corner.a * full * 255.0f + 0.5f);
                v.colour = D3DCOLOR_ARGB(alpha > 255u ? 255u : alpha, 0, 0, 0);
            }
        }
    }

    setShadeStates(dev);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, count / 3, vertices, sizeof(ShadeVertex));
}

// Untextured, alpha-blended vertex colours. After setOverlayStates, inside its state-block bracket.
void PipScopePass::setShadeStates(IDirect3DDevice9* dev)
{
    dev->SetFVF(kShadeFvf);
    dev->SetTexture(0, 0);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
}

void PipScopePass::endAndComposite()
{
    if (!m_active && !m_reuse)
        return;

    IDirect3DDevice9* const dev = device();
    if (m_active)
    {
        static_cast<RendDX9Base*>(g_rendererBase)->tempBackBuffer = m_savedTempBackBuffer;
        m_savedTempBackBuffer = 0;
        stateManagerSetRenderTarget(0, m_savedTarget);
        stateManagerSetDepthStencilSurface(m_savedDepth);
        m_haveImage = true;
    }
    m_active = false;
    m_reuse = false;
    flushRenderTargetsSeam();
    if (dev)
    {
        drawOuterBlur(dev);
        drawOuterDark(dev);
    }
    {
        // [CHOSEN, not recovered] the lens for the nametags (pipScopeMapTag).
        TagLens lens;
        lens.shown = true;
        for (int i = 0; i < 12; ++i)
            lens.axes[i] = g_tagPendingAxes[i];
        lens.tan = m_lensTan;
        lens.width = static_cast<float>(m_screenWidth);
        lens.height = static_cast<float>(m_screenHeight);
        lens.centreX = 0.5f * (1.0f + m_lensX) * lens.width;
        lens.centreY = 0.5f * (1.0f + m_lensY) * lens.height;
        lens.radius = m_lensRadius * lens.height;
        lens.tick = GetTickCount();
        publishTagLens(lens);
    }
    if (drawn().overWeapon)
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
bool  getShadow()               { return g_settings.shadow; }
void  setShadow(bool v)         { g_settings.shadow = v; }
float getShadowStrength()       { return g_settings.shadowStrength; }
void  setShadowStrength(float v) { g_settings.shadowStrength = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float getShadowSway()           { return g_settings.shadowSway; }
void  setShadowSway(float v)    { g_settings.shadowSway = v < 0.0f ? 0.0f : (v > 2.0f ? 2.0f : v); }
float getShadowSize()           { return g_settings.shadowSize; }
void  setShadowSize(float v)    { g_settings.shadowSize = v < 0.05f ? 0.05f : (v > 1.0f ? 1.0f : v); }
float getShadowHardness()       { return g_settings.shadowHardness; }
void  setShadowHardness(float v) { g_settings.shadowHardness = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float getShadowWalk()           { return g_settings.shadowWalk; }
void  setShadowWalk(float v)    { g_settings.shadowWalk = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
bool  getOverWeapon()           { return g_settings.overWeapon; }
void  setOverWeapon(bool v)     { g_settings.overWeapon = v; }
bool  getLog()                  { return g_settings.log; }
void  setLog(bool v)            { g_settings.log = v; }
int   getInterval()             { return g_settings.interval; }
void  setInterval(int v)        { g_settings.interval = v < 1 ? 1 : (v > 4 ? 4 : v); }
int   getMainInterval()         { return g_settings.mainInterval; }
void  setMainInterval(int v)    { g_settings.mainInterval = v < 1 ? 1 : (v > 4 ? 4 : v); }
bool  getCheapMain()            { return g_settings.cheapMain; }
void  setCheapMain(bool v)      { g_settings.cheapMain = v; }
float getCheapDetail()          { return g_settings.cheapDetail; }
void  setCheapDetail(float v)   { g_settings.cheapDetail = v < 0.25f ? 0.25f : (v > 1.0f ? 1.0f : v); }
bool  getCheapGrass()           { return g_settings.cheapGrass; }
void  setCheapGrass(bool v)     { g_settings.cheapGrass = v; }
float getOuterBlur()            { return g_settings.outerBlur; }
void  setOuterBlur(float v)     { g_settings.outerBlur = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
int   getOuterBlurSize()        { return g_settings.outerBlurSize; }
void  setOuterBlurSize(int v)   { g_settings.outerBlurSize = v < 1 ? 1 : (v > 3 ? 3 : v); }
float getOuterDark()            { return g_settings.outerDark; }
void  setOuterDark(float v)     { g_settings.outerDark = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float getSuppression()          { return g_settings.suppression; }
void  setSuppression(float v)   { g_settings.suppression = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
bool  getFollowAim()            { return g_settings.followAim; }
void  setFollowAim(bool v)      { g_settings.followAim = v; }
int   getFollowModel()          { return g_settings.followModel; }
void  setFollowModel(int v)     { g_settings.followModel = v != 0 ? 1 : 0; }
float getFollowDistance()       { return g_settings.followDistance; }
void  setFollowDistance(float v) { g_settings.followDistance = v < 0.03f ? 0.03f : (v > 0.5f ? 0.5f : v); }
int   getHoldBreathZoom()       { return g_settings.holdBreathZoom; }
void  setHoldBreathZoom(int v)  { g_settings.holdBreathZoom = v < 0 ? 0 : (v > 2 ? 2 : v); }
std::string getWeapons()        { return g_weapons; }
void  setWeapons(const std::string& v) { g_weapons = v; }
float getZoomFov()              { return g_settings.zoomFov; }
void  setZoomFov(float v)       { g_settings.zoomFov = v > 0.0f ? v : 0.0f; }
float clampFilter(float v, float low, float high) { return v < low ? low : (v > high ? high : v); }
float getTransmission()         { return g_filter.transmission; }
void  setTransmission(float v)  { g_filter.transmission = clampFilter(v, 0.5f, 1.0f); }
float getHaze()                 { return g_filter.haze; }
void  setHaze(float v)          { g_filter.haze = clampFilter(v, 0.0f, 0.5f); }
float getSaturation()           { return g_filter.saturation; }
void  setSaturation(float v)    { g_filter.saturation = clampFilter(v, 0.0f, 1.0f); }
float getContrast()             { return g_filter.contrast; }
void  setContrast(float v)      { g_filter.contrast = clampFilter(v, 0.5f, 1.0f); }
std::string getTint()
{
    char text[64];
    std::sprintf(text, "%.3f %.3f %.3f", g_filter.tint[0], g_filter.tint[1], g_filter.tint[2]);
    return text;
}
void  setTint(const std::string& v)
{
    float r = 1.0f, g = 1.0f, b = 1.0f;
    if (std::sscanf(v.c_str(), "%f %f %f", &r, &g, &b) != 3)
        return;
    g_filter.tint[0] = clampFilter(r, 0.5f, 1.0f);
    g_filter.tint[1] = clampFilter(g, 0.5f, 1.0f);
    g_filter.tint[2] = clampFilter(b, 0.5f, 1.0f);
}
float getFringe()               { return g_filter.fringe; }
void  setFringe(float v)        { g_filter.fringe = clampFilter(v, 0.0f, 3.0f); }
float getVignette()             { return g_filter.vignette; }
void  setVignette(float v)      { g_filter.vignette = clampFilter(v, 0.0f, 1.0f); }
float getDusk()                 { return g_filter.dusk; }
void  setDusk(float v)          { g_filter.dusk = clampFilter(v, 0.0f, 1.0f); }
// [CHOSEN, not recovered] openbf2.renderer.pipScopeLensPreset: combinations of the eight lens
// filter switches. Each row: transmission, haze, saturation, contrast, tint r g b, fringe, vignette,
// dusk. Setting a preset writes all eight; a single switch set afterwards overrides its value.
const float kLensPresets[5][10] =
{
    { 1.00f, 0.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f, 0.0f, 0.00f, 0.0f },  // 0 off
    { 0.95f, 0.03f, 0.92f, 0.97f, 1.00f, 1.00f, 0.98f, 0.3f, 0.15f, 0.2f },  // 1 clean modern optic
    { 0.85f, 0.08f, 0.80f, 0.90f, 1.00f, 0.97f, 0.88f, 1.0f, 0.35f, 0.5f },  // 2 budget or old optic
    { 0.80f, 0.15f, 0.75f, 0.85f, 0.95f, 0.97f, 1.00f, 0.5f, 0.30f, 0.8f },  // 3 hazy or dusk
    { 0.70f, 0.25f, 0.50f, 0.75f, 1.00f, 0.90f, 0.75f, 2.0f, 0.60f, 1.0f },  // 4 strong, for testing
};
int   getLensPreset()           { return g_filter.preset; }
void  setLensPreset(int v)
{
    const int preset = v < 0 ? 0 : (v > 4 ? 4 : v);
    const float* const row = kLensPresets[preset];
    g_filter.transmission = row[0];
    g_filter.haze = row[1];
    g_filter.saturation = row[2];
    g_filter.contrast = row[3];
    g_filter.tint[0] = row[4];
    g_filter.tint[1] = row[5];
    g_filter.tint[2] = row[6];
    g_filter.fringe = row[7];
    g_filter.vignette = row[8];
    g_filter.dusk = row[9];
    g_filter.preset = preset;
}
int   getTreeDetail()           { return g_settings.treeDetail; }
int   getTags()                 { return g_tags; }
void  setTags(int v)            { g_tags = v < 0 ? 0 : (v > 3 ? 3 : v); }
void  setTreeDetail(int v)      { g_settings.treeDetail = v != 0 ? 1 : 0; }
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
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadow", bool, true, getShadow(), setShadow,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadowStrength", float, true, getShadowStrength(),
                              setShadowStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadowSway", float, true, getShadowSway(),
                              setShadowSway, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadowSize", float, true, getShadowSize(),
                              setShadowSize, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadowHardness", float, true, getShadowHardness(),
                              setShadowHardness, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeShadowWalk", float, true, getShadowWalk(),
                              setShadowWalk, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeInterval", int, true, getInterval(), setInterval,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeMainInterval", int, true, getMainInterval(),
                              setMainInterval, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeCheapMain", bool, true, getCheapMain(),
                              setCheapMain, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeCheapMainDetail", float, true, getCheapDetail(),
                              setCheapDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeCheapMainGrass", bool, true, getCheapGrass(),
                              setCheapGrass, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeOuterBlur", float, true, getOuterBlur(),
                              setOuterBlur, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeOuterBlurSize", int, true, getOuterBlurSize(),
                              setOuterBlurSize, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeOuterDark", float, true, getOuterDark(),
                              setOuterDark, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeSuppression", float, true, getSuppression(),
                              setSuppression, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeFollowAim", bool, true, getFollowAim(),
                              setFollowAim, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeFollowModel", int, true, getFollowModel(),
                              setFollowModel, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeFollowDistance", float, true, getFollowDistance(),
                              setFollowDistance, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeHoldBreathZoom", int, true, getHoldBreathZoom(),
                              setHoldBreathZoom, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeOverWeapon", bool, true, getOverWeapon(),
                              setOverWeapon, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeTransmission", float, true, getTransmission(),
                              setTransmission, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeHaze", float, true, getHaze(), setHaze,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeSaturation", float, true, getSaturation(),
                              setSaturation, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeContrast", float, true, getContrast(),
                              setContrast, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeTint", std::string, true, getTint(), setTint,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeFringe", float, true, getFringe(), setFringe,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeVignette", float, true, getVignette(),
                              setVignette, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeDusk", float, true, getDusk(), setDusk,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeLensPreset", int, true, getLensPreset(),
                              setLensPreset, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeTreeDetail", int, true, getTreeDetail(),
                              setTreeDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeTags", int, true, getTags(), setTags,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeLog", bool, true, getLog(), setLog,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeZoomFov", float, true, getZoomFov(), setZoomFov,
                              kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.pipScopeLensRadius", float, true, getLensRadius(),
                              setLensRadius, kRendererConsoleTag)

} // anonymous namespace

bool pipScopeBegin(PipScopeFrame& frame, float referenceFov, const float* aimMatrix,
                   const PipScopePlace& place, const PipScopeFrame* planned)
{
    return g_pass.begin(frame, referenceFov, aimMatrix, place, planned);
}

bool pipScopeRingOk() { return g_settings.mainInterval <= 1 && !g_settings.cheapMain; }

void pipScopeKeepSettings(unsigned int side) { g_frameSettings[side & 1u] = g_settings; }

void pipScopeUseSettings(int side) { t_drawnSettings = side < 0 ? 0 : &g_frameSettings[side & 1]; }

void pipScopeSkip() { g_pass.skip(); }

bool pipScopePlan(PipScopeFrame& frame, float referenceFov, const float* aimMatrix, const PipScopePlace& place,
                  unsigned int screenHeight)
{
    // The last picture that was ordered, as PipScopePass keeps the last one drawn.
    static struct { bool have; int age; float zoomFov, radius, tangent; float axes[9]; } s_last = { false };
    if (!g_settings.enabled || !(g_settings.zoomFov > 0.0f) || !(g_settings.zoomFov < kPi) || screenHeight == 0)
    {
        s_last.have = false;
        return false;
    }
    float lensTan = 0.0f;
    measureLens(g_settings, referenceFov, place.viewScale, screenHeight, frame, lensTan);
    if (g_pictureMissing.exchange(false))
        s_last.have = false;
    if (s_last.have && s_last.age + 1 < g_settings.interval && s_last.zoomFov == frame.zoomFov
        && s_last.radius == frame.lensRadius)
    {
        float turn[9];
        turnToPicture(s_last.axes, aimMatrix, turn);
        if (pictureCovers(turn, lensTan, s_last.tangent))
        {
            ++s_last.age;
            frame.reuse = true;
            return true;
        }
    }
    s_last.have = true;
    s_last.age = 0;
    s_last.zoomFov = frame.zoomFov;
    s_last.radius = frame.lensRadius;
    s_last.tangent = lensTan * (g_settings.interval > 1 ? kReuseMargin : 1.0f);
    for (int axis = 0; axis < 3; ++axis)
        for (int i = 0; i < 3; ++i)
            s_last.axes[axis * 3 + i] = aimMatrix[axis * 4 + i];
    return true;
}

bool pipScopeGetFollowAim()
{
    return g_settings.followAim;
}

bool pipScopeGetTreeDetail()
{
    return g_settings.treeDetail != 0;
}

int pipScopeGetTagsMode()
{
    return g_tags;
}

bool pipScopeGetLens(PipScopeLens& lens)
{
    return readTagLens(lens);
}

bool pipScopeMapTag(bool soldier, const float* world, float& x, float& y)
{
    if (g_tags == 0 || g_tags == 3 || (g_tags == 1 && !soldier))
        return true;
    TagLens lens;
    if (!readTagLens(lens))
        return true;

    // Outside the disc the main view shows the tag's place: nothing changes.
    const float px = 0.5f * (x + 1.0f) * lens.width;
    const float py = 0.5f * (y + 1.0f) * lens.height;
    const float dx = px - lens.centreX;
    const float dy = py - lens.centreY;
    if (dx * dx + dy * dy > lens.radius * lens.radius)
        return true;

    // Over the disc the lens covers the main view: the tag goes where the lens shows its point, or
    // is hidden when that point is outside the lens.
    const float* const a = lens.axes;
    const float ox = world[0] - a[9];
    const float oy = world[1] - a[10];
    const float oz = world[2] - a[11];
    const float depth = ox * a[6] + oy * a[7] + oz * a[8];
    if (!(depth > 0.01f))
        return false;
    const float lx = (ox * a[0] + oy * a[1] + oz * a[2]) / (depth * lens.tan);
    const float ly = (ox * a[3] + oy * a[4] + oz * a[5]) / (depth * lens.tan);
    if (lx * lx + ly * ly > 1.0f)
        return false;
    // To the pixel grid as NametagManager::projectOntoView does.
    const float qx = static_cast<float>(std::floor(lens.centreX + lx * lens.radius)) - 0.5f;
    const float qy = static_cast<float>(std::floor(lens.centreY + ly * lens.radius)) - 0.5f;
    x = 2.0f * qx / lens.width - 1.0f;
    y = 2.0f * qy / lens.height - 1.0f;
    return true;
}

bool pipScopeHoldsWorld(const float* viewMatrix, const float* projection)
{
    return g_pass.holdsWorld(viewMatrix, projection);
}

void pipScopeWorldPicture(bool held)
{
    g_pass.worldPicture(held);
}

void pipScopeEndAndComposite()
{
    g_pass.endAndComposite();
}

bool pipScopeGetCheapMain(float& detail, bool& grass)
{
    detail = g_settings.cheapDetail;
    grass = g_settings.cheapGrass;
    return g_settings.enabled && g_settings.cheapMain && g_settings.zoomFov > 0.0f
        && g_settings.zoomFov < kPi;
}

IDirect3DSurface9* pipScopeActiveTarget()
{
    return g_pass.activeTarget();
}

void pipScopeCompositeOverWeapon()
{
    g_pass.compositeOverWeapon();
}

void pipScopeReportPassTime(double milliseconds)
{
    g_pass.reportPassTime(milliseconds);
}

void pipScopeReportTreeRebuilds(int mainView, int lens)
{
    g_pass.reportTreeRebuilds(mainView, lens);
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_PLUGIN_ABI_NATIVE
#endif // BF2_IMAGE_RENDDX9
