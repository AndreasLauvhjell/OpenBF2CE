// Client renderer lifecycle, frame, and display-mode wrappers. Console screen-mode
// commands and Alt+Enter use this class; video-options apply goes through VideoSettings.

#include "../../Core/BuildConfig.h"
#include <string>

#if !DEDICATED

#include "BF2ClientSeams.h"
#include "../../Core/Mt/MtSwitches.h"    // render 4: waitForDraw
#include "BF2Engine.h"
#include "BF2Window.h"
#include "IVideoOptions.h"

#include "../../Core/ClassManager.h"
#include "../../Core/Debug.h"                    // setDisplayMode's "ScreenMode out of range" (line 460)
#include "../../Core/EventManager.h"             // eventManager - the two ECRenderer posts
#include "../../Core/IBase.h"
#include "../../Core/IProfilerClient.h"
#include "../../Core/PluginDll.h"
#include "../../Core/SettingsRepostitory.h"
#include "../Utility/BuildNrUtil.h"
#include "../IGameLogic.h"
#include "../../../RendDX9Abi/DisplayModeAbi.h"
#if defined(__APPLE__)
#include "../../Platform/macOS/FullscreenMode.h"
#endif

// render's own collaborators.
#include "../../Math/Mat4.h"
#include "../../RendMisc/IRenderer.h"
#include "../../RendMisc/IRenderView.h"          // the view `render` configures every frame
#include "../../Scene/Object/PlayerManager.h"    // world::playerManager (ds:0xA08F60)
#include "../DemoRecorder/DemoConfig.h"          // getFOV / getAspect on the embedded config
#include "../DemoRecorder/DemoRecorder.h"
#include "../Objects/ICameraObject.h"            // getTransformation(float) at +0x10
#include "../Objects/IPlayer.h"                  // getCamera (+0x17C) and getFov (+0x8C)
#include "../../Physics/LatencyCompensation.h"   // the two frame-telemetry words render publishes
#include "../../Physics/CollisionManager.h"

#include "../../Physics/WaterTime.h"          // [CHOSEN, not recovered] shared-tick wind gusts
#include "../../Physics/WaterWaves.h"         // [CHOSEN, not recovered] wave constants for the water shader
#include "../../Physics/HeightmapCluster.h"
#include "../../Core/ClassManager.h"
#include "WaterRenderLink.h"                   // [CHOSEN, not recovered] water values to RendDX9
#include <algorithm>                              // std::find - listScreenModes' discarded search
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cmath>     // [TEMP] selftest camera
#include <cstring>
#include <sstream>
#include <string>
#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>                               // [CHOSEN, not recovered] getpid for the title
#endif

namespace dice {
namespace hfe {

extern ClassManager*        classManager;
extern SettingsRepostitory* settings;
extern BF2Engine*           bf2Engine;      // Shared engine owner.
extern IProfilerClient*     profilerClient; // ds:0x9A5C6C, published by Core Module::init (PE 0x68CC5F)

// Frame telemetry is owned by LatencyCompensation and written only by rendering.
// Its product supplies the clamped render-ahead latency.

#if defined(_WIN32)
namespace {
// [CHOSEN, not recovered] Windows: RendDX9.dll and TextureAtlasBuilder.dll delay-load d3dx9_25.dll
// (Code/Build/renddx9.cmd, textureatlasbuilder.cmd), so a missing or wrong-bitness D3DX runtime no
// longer stops the loader with a system error before the game can say anything. This loads it the
// way the delay-load helper will (the same name and search order) and keeps it loaded, so the
// plugins bind this module. Without it the renderer cannot start: one message box, then the process
// ends with code 1.
// [CHOSEN, not recovered] OpenBF2 mod: RendDX9.dll delay-loads d3dx9_43.dll instead, and compiles
// effects the June 2010 compiler rejects through d3dx9_31.dll; d3dcompiler_43.dll is the compiler
// d3dx9_43.dll itself loads. TextureAtlasBuilder.dll keeps d3dx9_25.dll. All four ship with the
// DirectX End-User Runtime.
void requireD3dxRuntime()
{
    static const char* const kRuntimeDlls[] = {
        "d3dx9_43.dll", "d3dcompiler_43.dll", "d3dx9_31.dll", "d3dx9_25.dll"
    };
    // [CHOSEN, not recovered] BF2_DX9_LEGACY31=0 (the start bat of a pure d3dx9_43 run, D3dxCompile.h): d3dx9_31
    // is not needed, so a machine without it still starts. The console switch openbf2.dx9.legacy31 cannot
    // change this check, which runs before the console exists.
    const char* const legacy31Env = ::getenv("BF2_DX9_LEGACY31");
    const bool needLegacy31 = !(legacy31Env && legacy31Env[0] == '0');
    for (unsigned int i = 0; i < sizeof(kRuntimeDlls) / sizeof(kRuntimeDlls[0]); ++i)
    {
        if (!needLegacy31 && ::strcmp(kRuntimeDlls[i], "d3dx9_31.dll") == 0)
            continue;
        if (::LoadLibraryA(kRuntimeDlls[i]))
            continue;
        char text[256];
        ::wsprintfA(text,
#if defined(_WIN64)
                    "The DirectX 9 runtime (%s, 64-bit) is missing; run the OpenBF2 installer "
#else
                    "The DirectX 9 runtime (%s, 32-bit) is missing; run the OpenBF2 installer "
#endif
                    "or the Microsoft DirectX End-User Runtime.",
                    kRuntimeDlls[i]);
        ::MessageBoxA(0, text, "OpenBF2", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
        ::ExitProcess(1);
    }
}
} // namespace
#endif

BF2Render* g_bf2Render               = 0; // ds:0x9A5580
IBase*     g_geometryTemplateManager = 0; // ds:0x9A5578

namespace {

float g_waterGustPublished = 1.0f;    // [CHOSEN, not recovered] last gust factor handed to RendDX9

// [CHOSEN, not recovered] Hands the shared-tick wind gust factor (water_time::gustFactor, 1 when
// openbf2.wind.gusts is off) to openbf2.water.windGustFactor. Only changes are published.
void publishWaterWindGust()
{
    const float gust = world::water_time::gustFactor();
    if (gust == g_waterGustPublished)
        return;
    water_link::writeFloat("water.windGustFactor", gust);
    g_waterGustPublished = gust;
}

// [CHOSEN, not recovered] Hands the shared time (world tick) to openbf2.gfx.enhanced.windTime, for the wind in grass and trees. Seconds, starts again after 512.
// Once per tick, not per frame. The renderer uses it only while openbf2.gfx.enhanced.wind is 1.
unsigned int g_windTickPublished = 0xFFFFFFFFu;
void publishPlantWindTime()
{
    const unsigned int tick = world::water_time::tick();
    if (tick == g_windTickPublished)
        return;
    g_windTickPublished = tick;
    water_link::writeFloat("gfx.enhanced.windTime", static_cast<float>(std::fmod(world::water_time::now(), 512.0)));
}

// [CHOSEN, not recovered] openbf2.water.waves with openbf2.water.shader: hands the wave constants of the physics
// wave set (shore fade taken at the camera, smoothed) to openbf2.water.shaderWaveData as one text line per frame.
// One final all-zero line is sent when the waves are switched off.
bool        g_waterWavesActive = false;
float       g_waterFade = 1.0f;
std::string g_waterWaveText;
void publishWaterWaves(const float* cameraPosition)
{
    const bool on = world::water_waves::enabled();
    if (!on && !g_waterWavesActive)
        return;
    world::water_waves::ShaderData data;
    data.count = 0;
    for (int i = 0; i < world::water_waves::kMaxWaves; ++i)
    {
        data.a[i][0] = data.a[i][1] = data.a[i][2] = data.a[i][3] = 0.0f;
        data.b[i][0] = data.b[i][1] = 0.0f;
    }
    if (on)
    {
        world::IHeightmapCluster* const cluster =
            static_cast<world::IHeightmapCluster*>(classManager->getSingleton(std::string("HeightmapCluster")));
        world::water_waves::shaderData(cluster, cameraPosition[0], cameraPosition[2], data);
        if (data.fade >= 0.0f)
            g_waterFade += (data.fade - g_waterFade) * 0.05f;   // [CHOSEN] smooth: the camera crosses shores
    }
    char text[768];
    int n = std::sprintf(text, "%d", data.count);
    for (int i = 0; i < world::water_waves::kMaxWaves; ++i)
    {
        n += std::sprintf(text + n, " %.9g %.9g %.9g %.9g", data.a[i][0], data.a[i][1], data.a[i][2], data.a[i][3]);
        n += std::sprintf(text + n, " %.9g %.9g", data.b[i][0], data.b[i][1]);
    }
    // After the four waves: the fade (camera point, smoothed), the open-water share of it and 1/shoreDepth.
    n += std::sprintf(text + n, " %.9g %.9g %.9g", g_waterFade, data.open, data.shoreInv);
    g_waterWavesActive = on;
    if (g_waterWaveText == text)
        return;
    g_waterWaveText = text;
    water_link::writeText("water.shaderWaveData", text);
}

// Pauses or resumes VTune around repeated demo-frame rendering: ds:0x9A5C6C (profilerClient, set
// from the "Profiler" singleton by Core Module::init, PE 0x68CC5F) +0x2C, dereferenced unguarded as
// in BF2.exe 0x45342B / 0x4534DC.
void profilerSetSuspended(bool suspended)
{
    profilerClient->pauseVTune(suspended);
}

// Releases collision debug geometry before the renderer module is unloaded.
void notifyCollisionManagerRendererShutdown(IBase* manager)
{
    static_cast<world::ICollisionManager*>(manager)->destroyDebugCollisionMeshes();
}

// The attested __FILE__ setDisplayMode's Debug() site carries (BF2.exe ds:0x89C538) - the same
// literal this file's Path line cites.
const char kSourcePath[] =
    "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Game\\Main\\BF2Render.cpp";

// RendDX9's plugin-owned display modes: the std::vector of display-mode records Renderer +0x3C
// returns (DisplayModeAbi.h; retail: a VC7.1 vector of 40-byte records). Both images share the STL
// (issue #7). The retail display-mode carrier embeds one record at offset 4.
typedef renddx9abi::DisplayModeRecord              RendererDisplayMode;
typedef std::vector<renddx9abi::DisplayModeRecord> RendererDisplayModes;

// size(). Retail open-codes it with VC7.1's arithmetic (0 while _First is null, else a signed
// pointer difference over 40 - the imul / sar / shr-add sequence at 0x453849 and 0x454970).
int rendererModeCount(const RendererDisplayModes& modes)
{
    return static_cast<int>(modes.size());
}

const RendererDisplayMode& rendererModeAt(const RendererDisplayModes& modes, unsigned int index)
{
    return modes[index];
}

// Requests modes with all three filter flags enabled. Renderer caching means
// an earlier VideoOptions query can already have populated the list with its filter.
const RendererDisplayModes& rendererDisplayModes(dx9rend::IRenderer* renderer)
{
    dx9rend::DisplayModeFilter filter;
    filter.aspect4by3                = true;                  // [ebp-4]
    filter.crossCheckDisplaySettings = true;                  // [ebp-3]
    filter.minimumResolution         = true;                  // [ebp-2]
    return *static_cast<const RendererDisplayModes*>(renderer->slot_0x3C(&filter));
}

// Requires a nonempty depth-format list; init and setDisplayMode retain one entry.
// Returns a borrowed reference.
const unsigned int& carrierDepthFront(const renddx9abi::HostDisplayMode& carrier)
{
    return *renddx9abi::hostDepthFirst(carrier);
}

} // anonymous namespace

// BF2.exe 0x00453060.
BF2Render::BF2Render(BF2Engine* engine)
    : m_engine(engine)
    , m_window(0)
    , m_rendererDll(0)
    , m_renderer(0)
    , m_postProductionFrameWork(0)
    , m_displayModeCarrier(0)
    , m_displayModeIndex(-1)
{
    // : the constructor publishes itself and the shipped destructor does not clear it.
    g_bf2Render = this;
}

// BF2.exe 0x004548B0.
BF2Render::~BF2Render()
{
    shutdown();
}

// BF2.exe 0x004530A0.
void BF2Render::beforeFrame()
{
    // Retail checks the DLL handle but does not check the renderer pointer here.
    if (m_rendererDll && (!gameLogic || gameLogic->isLevelLoaded()))
        m_renderer->beginFrame();
}

// BF2.exe 0x004530D0.
void BF2Render::update(double frameTime)
{
    if (m_rendererDll && m_renderer && (!gameLogic || gameLogic->isLevelLoaded()))
        m_renderer->update(frameTime);
}

int BF2Render::getDisplayModeIndex() const { return m_displayModeIndex; }
IBase* BF2Render::getPostProductionFrameWork() { return m_postProductionFrameWork; }
// BF2.exe 0x00453110.
bool BF2Render::rendererSlot0x14() // unguarded tail dispatch
{ return m_renderer->slot_0x14(); }
bool BF2Render::rendererSlot0x18() // unguarded tail dispatch
{ return m_renderer->slot_0x18(); }

// BF2.exe 0x004531B0.
IBase* BF2Render::getRenderView()
{
    return m_renderer->getRenderView();
}

// BF2.exe 0x00454370.
bool BF2Render::init()
{
#if defined(_WIN32)
    requireD3dxRuntime();   // [CHOSEN, not recovered] before the window exists; see above
#endif
    m_window = m_engine->getWindow();
    assert(m_window && "create a window");              // BF2Render.cpp:166

    // [CHOSEN, not recovered] The "-LC" branding stays in the window title. It used to be part
    // of BuildNrUtil::getBuildNrString, which is protocol - the GameSpy buildNr key and the
    // gamever filter clause - so a branded stamp cut the rebuilt client off from every real server.
    // A window title reaches nothing but the taskbar.
    std::ostringstream title;
    title << "BF2 (v" << BuildNrUtil::getBuildNrString() << "-LC"
#if defined(_WIN32)
          << ", pid: " << ::GetCurrentProcessId() << ")";
#else
          << ", pid: " << static_cast<unsigned long>(::getpid()) << ")";
#endif

    const bool fullscreen = settings->boolGet("GSFullScreen", false);
    const int width        = settings->intGet("GSWindowSizeX", 800);
    const int height       = settings->intGet("GSWindowSizeY", 600);

    if (!m_window->isCreated()
        && !m_window->open(title.str(), width, height,
                                         fullscreen, fullscreen, -1))
        return false;

    assert(m_window->getHwnd() && "window not created"); // BF2Render.cpp:188

    m_displayModeCarrier = new renddx9abi::HostDisplayMode();
    m_displayModeCarrier->fullscreen = fullscreen ? 1 : 0;
    m_displayModeCarrier->mode.width       = static_cast<unsigned short>(width);
    m_displayModeCarrier->mode.height      = static_cast<unsigned short>(height);
    m_displayModeCarrier->mode.refresh   = static_cast<unsigned short>(
        settings->intGet("GSRefresh", 85));
    m_displayModeCarrier->mode.bpp         = 32;
    m_displayModeCarrier->vsync       = 0;

    m_displayModeCarrier->mode.depthFormats.push_back(75u); // D3DFMT_D24S8
    m_displayModeCarrier->windows.push_back(
        reinterpret_cast<void*>(m_window->getHwnd()));

    if (fullscreen)
        m_window->toggleFullscreenStyle();

    SingletonRegInfo temporaryWindow;
    temporaryWindow.name     = "hWndBf2TempSlt";
    temporaryWindow.instance = reinterpret_cast<IBase**>(&m_displayModeCarrier);
    temporaryWindow.iid      = 0;
    temporaryWindow.classId  = 0;
    temporaryWindow.flags    = 4;
    classManager->registerSingleton(temporaryWindow);

    m_rendererDll = LoadLibraryBf("RendDX9.dll");
    if (!m_rendererDll)
    {
        // Shipped behavior: failure returns without unregistering the temporary singleton. The
        // carrier is likewise only destroyed when a renderer DLL handle exists in shutdown().
        return false;
    }

    g_geometryTemplateManager = classManager->getSingleton("GeometryTemplateManager");
    m_renderer = static_cast<dx9rend::IRenderer*>(classManager->getSingleton("Renderer"));
    g_renderer                = m_renderer;

    // Unchecked in BF2.exe: a successfully initialized plugin is required to publish Renderer.
    m_renderer->initialize();

    m_postProductionFrameWork = classManager->getSingleton("PostProductionFrameWork");
    classManager->unregisterSingleton("hWndBf2TempSlt");

    // Two result-discarded virtual calls at 0x4547BD/0x4547C2, preserved in order.
    (void)m_window->getHasFocus();
    (void)m_window->isCreated();
    return true;
}

void BF2Render::shutdown()
{
    IBase* collisionManager = classManager->getSingleton("CollisionManager");
    if (collisionManager)
        notifyCollisionManagerRendererShutdown(collisionManager);

    if (m_rendererDll)
    {
        if (m_displayModeCarrier)
        {
            delete m_displayModeCarrier;
        }

        FreeLibraryBf(m_rendererDll, "Renderer");
    }
}

// Configures the frame's camera and view distance, then drives renderer output.
// A renderer module must be loaded. Active paths require player manager, render view,
// video options and profiler services; those dependencies are not null-checked.
// [TEMP] [CHOSEN, not recovered] the last playback camera matrix, for BF2_PLAY_TRACE's demo arm.
Mat4 g_demoTraceCameraMatrix;
bool g_demoTraceCameraValid = false;

// BF2.exe 0x00453270.
bool BF2Render::render(double frameTime, DemoRecorder* recorder)
{
    // : the module handle decides, not the renderer pointer.
    if (!m_rendererDll)
        return false;

    // : nothing is drawn until the level is in - and that counts as a rendered frame.
    if (gameLogic && !gameLogic->isLevelLoaded())
        return true;

    // render 4: the overlapped draw of the previous frame reads the shared render view (view matrix, fov, far plane).
    // The settings below are written before renderFrame, so wait here until that draw has left the view; the tick has overlapped it.
    // render 6 (frame ring): the draw reads its own copy of the view, so the game thread writes the live view without waiting; renderFrame
    // waits for the draw before it touches anything else the draw reads.
    if (::dice::hfe::mt::value(::dice::hfe::mt::Render) < 6)
        ::dice::hfe::mt::waitForDraw();

    if (recorder && recorder->isOpenForPlayback())
    {
        // BF2.exe 0x4532BB: the identity Mat4 constructor (0x440B20), then
        // DemoRecorder::getPlaybackMatrixAndFOV (0x54BC20) with no FOV out-parameter.
        Mat4 transform = Mat4::getIdentity();
        recorder->getPlaybackMatrixAndFOV(&transform, 0);
        g_demoTraceCameraMatrix = transform;     // [TEMP] BF2_PLAY_TRACE's demo arm (BF2Engine.cpp)
        g_demoTraceCameraValid = true;
        const float fov    = recorder->demoConfig.getFOV();
        const float aspect = recorder->demoConfig.getAspect();
        m_renderer->getRenderView()->setFov(fov);                  // +0x1C
        m_renderer->getRenderView()->setViewMatrix(transform.m);   // +0x60
        m_renderer->getRenderView()->setAspect(aspect);            // +0x40
    }
    else if (world::playerManager->getLocalHumanPlayer())
    {
        // : retail asks the manager again here and a third time below, and asks the player
        // for its camera twice. Both repeats are preserved.
        world::IPlayer* player = world::playerManager->getLocalHumanPlayer();
        if (player->getCamera())
        {
            Mat4 transform(world::playerManager->getLocalHumanPlayer()->getCamera()
                               ->getTransformation(static_cast<float>(frameTime)));
            const float fov = player->getFov();                          // +0x8C
            m_renderer->getRenderView()->setAdjustedFov(fov);       // +0x18
            // [TEMP] BF2_SELFTEST_CAM=<height>, test branch only: a fixed camera above the spawn point that looks at the map centre.
            static const char* const testCamera = std::getenv("BF2_SELFTEST_CAM");
            if (testCamera && player->getIsAlive())
            {
                static float fixed[16];
                static bool ready = false;
                if (!ready)
                {
                    ready = true;
                    const float* const from = reinterpret_cast<float*>(&transform);
                    float px = from[12], py = from[13] + static_cast<float>(std::atof(testCamera)), pz = from[14], tx = 0, ty = 60.0f, tz = 0;
                    if (std::sscanf(testCamera, "%f,%f,%f,%f,%f,%f", &px, &py, &pz, &tx, &ty, &tz) < 6)     // or x,y,z and the point to look at
                    {   // a height only: above the spawn point (a sscanf of one number must not move x)
                        px = from[12]; py = from[13] + static_cast<float>(std::atof(testCamera)); pz = from[14]; tx = 0; ty = 60.0f; tz = 0;
                    }
                    float fx = tx - px, fy = ty - py, fz = tz - pz;
                    const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
                    fx /= fl; fy /= fl; fz /= fl;
                    const float rl = std::sqrt(fx * fx + fz * fz);
                    const float rx = fz / rl, rz = -fx / rl;                // up (0,1,0) x forward
                    const float ux = fy * rz, uy = fz * rx - fx * rz, uz = -fy * rx;
                    const float all[16] = { rx, 0, rz, 0, ux, uy, uz, 0, fx, fy, fz, 0, px, py, pz, 1 };
                    std::memcpy(fixed, all, sizeof(fixed));
                    std::fprintf(stderr, "[selftest] camera at %.1f %.1f %.1f\n", px, py, pz);
                }
                std::memcpy(reinterpret_cast<float*>(&transform), fixed, sizeof(fixed));
            }
            m_renderer->getRenderView()->setViewMatrix(transform.m);// +0x60
        }
    }

    publishWaterWindGust();
    publishPlantWindTime();
    if (world::water_waves::enabled() || g_waterWavesActive)
        publishWaterWaves(m_renderer->getRenderView()->getViewMatrixPtr()->m + 12);   // camera position: row 3 of the camera-to-world matrix

    // : the far plane, reached on every path - including the two that set no view at all.
    const int         viewDistanceDefault = 500;                    // 0x1F4
    const std::string viewDistanceName("GSViewDistance");
    IVideoOptions* videoOptions = m_renderer->getVideoOptions();    // +0x74, before the settings read
    const int& viewDistance = settings->intGet(viewDistanceName, viewDistanceDefault);
    const float farPlane = videoOptions->getViewDistanceScale() * viewDistance;
    m_renderer->getRenderView()->setFarPlane(farPlane);             // +0x38

    // : ordinarily one pass. A demo carrying the VTune flag suspends the profiler around
    // the loop and repeats the same frame vtuneRepeatCount times. The `config` null test retail
    // emits is dead - the pointer is the address of an embedded member - but it is what the
    // instructions do, so it stays.
    const DemoConfig* config = 0;
    if (recorder)
        config = &recorder->demoConfig;

    int passes = 1;
    if (recorder && recorder->byte84)
    {
        profilerSetSuspended(false);
        passes = config ? config->vtuneRepeatCount : 1;
    }

    // : the first pass gets the real frame time and every repeat gets 0.0 (ds:0x880F08), so
    // the scene is redrawn without advancing. `result` starts true, so a zero count answers true.
    double passFrameTime = frameTime;
    bool result = true;
    while (passes-- != 0)
    {
        // Pass the clamped main-loop delta to rendering and HUD animation.
        result = m_renderer->renderFrame(passFrameTime, bf2Engine->mainLoopDeltaTime); // +0x28
        passFrameTime = 0.0;
        if (!result)
            break;
    }

    // : the telemetry pair, published only when the value is strictly positive. Retail
    // fetches +0xA0 twice - once to test it, once to divide - and that is kept.
    if (m_renderer->getFrameRate() > 0.0)                           // ds:0x93C850 is 0.0
    {
        rendererInverseFrameTime = static_cast<float>(1.0 / m_renderer->getFrameRate());
        rendererFrameCount = static_cast<int>(m_renderer->getRenderAheadLimit());
    }

    if (recorder && recorder->byte84)
        profilerSetSuspended(true);

    return result;
}

// Intentionally empty virtual slot; its original name remains [UNRESOLVED].
void BF2Render::slot0x10()
{
}

// Toggles window style and renderer fullscreen state, updates settings, then posts the event.
// Requires window, carrier, renderer, settings and event manager. Renderer refusal is ignored.
// The event payload contains height alone; consumers expecting packed dimensions observe width zero.
// [UNRESOLVED] The source return type is unknown; the declared unsigned result preserves postEvent's value.
// BF2.exe 0x453130: the carrier is reused and only event 1 is posted (height alone).
unsigned int BF2Render::toggleFullscreen()
{
    m_window->toggleFullscreenStyle();                                          // +0x48
    m_displayModeCarrier->fullscreen = (m_displayModeCarrier->fullscreen == 0);
#if defined(__APPLE__)
    // [CHOSEN, not recovered] Cocoa never changes the display mode. The startup carrier can
    // predate profile application; use the renderer's applied mode and AA, then resize the
    // host before Reset so its drawable, pointer mapping and restored window agree.
    dx9rend::prepareMacFullscreenMode(m_renderer, *m_displayModeCarrier);
    m_window->resize(m_displayModeCarrier->mode.width, m_displayModeCarrier->mode.height);
    eventManager->postEvent(static_cast<EventCategory>(11), 3, 0, 0.0f);
#endif
    m_renderer->setDisplayMode(*m_displayModeCarrier);                          // +0x10
#if defined(__APPLE__)
    // [CHOSEN, not recovered] As on video-options apply, notify menu layout after Reset.
    // The retail toggle event below does not reach BF2Engine's resolution handler.
    unsigned int packedSize = (static_cast<unsigned int>(m_displayModeCarrier->mode.width) << 16)
                              | m_displayModeCarrier->mode.height;
    eventManager->postEvent(static_cast<EventCategory>(11), 2, &packedSize, 0.0f);
#endif

    settings->boolSet(std::string("GSFullScreen"),                              // +0x54
                      reinterpret_cast<const bool&>(m_displayModeCarrier->fullscreen));

    long long payload = static_cast<int>(m_displayModeCarrier->mode.height);         // movzx / cdq
    return eventManager->postEvent(static_cast<EventCategory>(11), 1,          // ECRenderer,
                                   &payload, 0.0f);                             //   REToggleFullscreen
}

// Ensures display modes are collected and checks their depth formats. Produces no
// listing because the original print path is absent. [INFERRED] Method spelling.
// BF2.exe 0x00453810.
void BF2Render::listScreenModes()
{
    const RendererDisplayModes& modes = rendererDisplayModes(m_renderer);       // +0x3C
    for (unsigned int i = 0; i < static_cast<unsigned int>(rendererModeCount(modes)); ++i)
    {
        const RendererDisplayMode& mode = rendererModeAt(modes, i);
        (void)std::find(mode.depthFormats.begin(), mode.depthFormats.end(),
                        carrierDepthFront(*m_displayModeCarrier));              // discarded
    }
}

// Selects a display mode; an out-of-range index is a fatal error.
// Preserves the current depth format, clears multisampling, resizes the window and
// posts REChangeResolution after applying the mode. No pre-change event is posted.
// Requires the renderer, mode carrier, window and event manager; renderer refusal is ignored.
// [PLATFORM] Native vector operations retain their own allocation semantics.
// BF2.exe 0x00454930.
void BF2Render::setDisplayMode(int index)
{
    const RendererDisplayModes& modes = rendererDisplayModes(m_renderer);       // +0x3C
    if (index < 0 || index >= rendererModeCount(modes))
    {
        Debug(DebugTypeError, kSourcePath, 460, "") << "ScreenMode out of range";
        return;
    }

    const unsigned int depthFormat = carrierDepthFront(*m_displayModeCarrier);
    m_displayModeCarrier->mode = rendererModeAt(modes, index);
    m_displayModeCarrier->mode.depthFormats.clear();
    m_displayModeCarrier->mode.depthFormats.push_back(depthFormat);
    m_displayModeCarrier->mode.multiSample.clear();

    m_window->resize(m_displayModeCarrier->mode.width,                         // +0x44
                           m_displayModeCarrier->mode.height);
    m_renderer->setDisplayMode(*m_displayModeCarrier);                          // +0x10
    m_displayModeIndex = index;

    // `shl ecx, 10h / add ecx, edx` (0x454A27..0x454A2A). Unsigned here only so a width above
    // 0x7FFF cannot overflow a signed shift; the dword is bit-identical.
    unsigned int packed = (static_cast<unsigned int>(m_displayModeCarrier->mode.width) << 16)
                        + m_displayModeCarrier->mode.height;
    eventManager->postEvent(static_cast<EventCategory>(11), 2, &packed, 0.0f); // ECRenderer,
}                                                                               //   REChangeResolution

} // namespace hfe
} // namespace dice

#endif // !dedicated
