// [CHOSEN, not recovered] See EnhancedDepthEffects.h.
#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/Frontier.h"                 // logf
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/EngineFile.h"               // EngineStream: the FSR files in the shader zip
#include "EnhancedDepthEffects.h"
#include "EnhancedTiming.h"
#include "PostProductionFrameWork.h"
#include "RendDX9Base.h"
#include "ShaderParameter.h"
#include "Texture.h"
#include "../Core/EnhancedFxEvents.h"                 // sightTick
#include "../Geom/XpLightManager.h"
#include "../Geom/Terrain.h"                         // terrain(): the texture with the light of the ground
#include "../Geom/BarrelSmoke.h"
#include "../Geom/HeatHazeSources.h"
#include "../Geom/BulletWakes.h"
#include "../Geom/MapHeat.h"
#include "../Geom/EnhancedObjectLight.h"
#include "../Geom/EnhancedRealLight.h"
#include "../Geom/EnhancedVehicleShade.h"
#include "../Geom/EnhancedSmokeShade.h"
#include "../Geom/EnhancedSunMap.h"
#include "../Geom/EnhancedShaderRedirect.h"          // enhancedTierRealism
#include "../Geom/EnhancedTextures.h"                // enhancedTexturesAirPattern
#include "../Geom/EnhancedLens.h"
#include "../Geom/EnhancedLampShadow.h"              // lightManagerOwnSeat
#include "../Game/Objects/Visual/LightSource.h"
#include "../GeomMisc/FSQuadDrawer.h"
#include "../Platform/Gfx11/EnhancedCompute.h"
#include "../Platform/Gfx11/EnhancedJitter.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/d9/D9Upscale.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace dice { namespace hfe {

namespace geom {
extern LightManager* g_LightManager;                                                                // ModuleGeom.cpp
void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture);      // XpLightManager.cpp
}

namespace dx9rend {

extern void* g_shaderManager;                  // ShaderManager.cpp
extern void* g_raShaderConstants;              // RenderQueues.cpp

namespace {

EngineTexture*     g_texture = 0;              // the readable depth buffer (INTZ), 0 = not in use
IDirect3DSurface9* g_ownDepth = 0;             // the renderer's own reference, kept while the renderer uses g_texture
IDirect3DSurface9* g_ourDepth = 0;             // the reference of g_texture, kept while the renderer uses its own one again (temporalScale: after the world)
EngineTexture*     g_occlusion = 0;            // contact shadow, target of its first draw
EngineTexture*     g_noGrass = 0;              // contact shadow and bounce light: the depth of the world before the grass was drawn (R32F)
bool               g_noGrassNow = false;       // ... it belongs to the world that is drawn now
bool               g_noGrassUsable = false;    // ... our shader files can fill it
EngineTexture*     g_fog[3] = { 0, 0, 0 };     // volumetric fog, half size: distance of the background, light of the fog, the same smoothed
EngineTexture*     g_fogNumbers = 0;           // 64 x 64 numbers for the clouds and the mist in the fog, see makeFogNumbers
EngineTexture*     g_bounce[4] = { 0, 0, 0, 0 };  // bounce light: directions of the surfaces and light (half size), sun (full size), smoothed light (half size)
// What calm water, windows and roads mirror, half size: colour, distance along the view. Two pictures that change places: water is drawn after the world, so it reads the one of this frame. A window is a
// part of the world, so it reads the one of the frame before, with the camera of that frame.
struct MirrorPicture
{
    EngineTexture* texture = 0;
    float          rows[12];                   // rows x, y, w of the view-projection it was drawn with, for column vectors
    unsigned int   stage = 0;                  // the draw stage that filled it (g_stage), 0 = never
};
MirrorPicture      g_mirror[2];
MirrorPicture      g_ground;                   // colour and distance of the world before the grass was drawn, half size (rows are not used)
unsigned int       g_mirrorNow = 0;            // the one of this frame
EngineTexture*     g_hand = 0;                 // distances of the first person weapon, for the next frame
unsigned int       g_handStage = 0;            // ... the draw stage that filled it (g_stage), 0 = never
float              g_handView[2] = { 1.0f, 1.0f };     // ... tangent of half its field of view
// ... and where camera and seat were. A weapon hangs on the camera, a cockpit does not: when the head turns or the vehicle shakes, each place of the cockpit is looked up where it was in the picture.
struct HandPose { float camera[16]; float seat[16]; const void* sitsIn; };
HandPose           g_handNow = {}, g_handThen = {};    // sitsIn 0 = on foot
std::atomic<unsigned int> g_stage{ 1 };        // counts the draw stages
std::atomic<unsigned int> g_ownViewStage{ 0 }; // the last one in which a mesh had a field of view of its own
EngineTexture*     g_temporal[2] = { 0, 0 };   // temporal anti-aliasing: the picture so far and the one before it
EngineTexture*     g_steady[2] = { 0, 0 };     // ... the brightness of the last 8 frames, one colour channel each. Only for a full-size scene, made in the first still view
EngineTexture*     g_worldDepth = 0;           // ... the depth of the world, kept while the first person weapon uses the depth buffer
EngineTexture*     g_fsrStep = 0;              // ... for FSR: the way of each pixel since the last frame
EngineTexture*     g_fsrDepth = 0;             // ... and the depth of world and weapon together
EngineTexture*     g_fsrDoubt = 0;             // ... and how little the older frames say here (R16F, 0..1)
bool               g_fsrUsed = false;          // FSR has pictures of its own on the card
EngineTexture*     g_movement = 0;             // ... and how far things moved by themselves, one pixel for each 8 x 8
unsigned int       g_failedWidth = 0, g_failedHeight = 0;       // do not ask again each frame
unsigned int       g_deviceGeneration = 0;     // raised by enhancedSceneDepthRelease (device reset, render path change): what failed before may work now
struct FailedWidth                             // a screen width for which a target could not be made, remembered until the next release
{
    unsigned int width = 0, generation = 0;
    bool is(unsigned int w) const { return width == w && generation == g_deviceGeneration; }
    void set(unsigned int w) { width = w; generation = g_deviceGeneration; }
};

bool switchedOn(const std::atomic<int>& value) { return value.load(std::memory_order_relaxed) != 0; }

// A world that is drawn smaller than the screen (openbf2.gfx.enhanced.fsrMode with FSR on, or openbf2.gfx.enhanced.temporalScale). The renderer gets a smaller scene target, a smaller depth buffer and a smaller texture for the light of
// the ground (its "hemi scratch"). The device sets the viewport to the size of the target that is selected, so the world fits without another change. enhancedDrawTemporal makes the
// full-size picture; the passes after it, the nametags and the HUD never see the smaller one.
struct WorldSize
{
    // The light of the ground is drawn against the depth buffer of the frame, so both have one size in every frame, also in the lists that another thread records. Those of the next frame are
    // recorded after this one is drawn. So enhancedSmallSceneBegin only decides, and enhancedSmallSceneEnd changes the texture for the next frame: Entering is a last frame of full size, Leaving a last small one.
    enum Step { Off, Entering, On, Leaving, Stopping };
    Step           step = Off;
    unsigned int   wait = 0;                   // frames left in Stopping: the card may still read the textures
    unsigned int   width = 0, height = 0;
    unsigned int   failedWidth = 0;            // no targets for a screen of this width
    float          stretch = 1.0f;             // width of the screen / width of the world picture
    EngineTexture* scene = 0;
    EngineTexture* ground = 0;                 // ours, in the renderer in On and Leaving
    EngineTexture* ownGround = 0;              // the renderer's own one, kept meanwhile
    bool           prepared = false;           // postProductionPrepare selected `scene` for the next draw stage
    bool           now = false;                // between that and the full-size picture
    bool           main = false;               // this draw stage is the picture of the game, not a capture with textures of its own
};
WorldSize g_world;
constexpr unsigned int kSizeWait = 6;          // more frames than the renderer has under way

// The lens of a picture in picture scope: a second, smaller view of the world inside the draw stage of the main view, drawn after its world and before the first person weapon. The passes work with the globals above. Between enhancedLensBegin
// and enhancedLensEnd those hold the textures of the lens, and this one holds those of the main view.
struct Lens
{
    bool           now = false;                // between the two calls
    EngineTexture* scene = 0;                  // the target of the lens, borrowed from the caller
    EngineTexture* depth = 0;                  // ... meanwhile g_texture of the main view
    bool           world = false;              // ... g_world.now
    bool           shifted = false;            // ... the shift of temporal anti-aliasing was on
    EngineTexture* occlusion = 0;
    EngineTexture* noGrass = 0;
    bool           noGrassNow = false, noGrassUsable = false;
    EngineTexture* fog[3] = { 0, 0, 0 };
    EngineTexture* bounce[4] = { 0, 0, 0, 0 };
    MirrorPicture  mirror;                     // only the picture of this frame, for water. Windows and roads in the lens use the older one of the main view, which has rows of its own
    std::chrono::steady_clock::time_point used;
    unsigned int   discStage = 0;              // the draw stage that has a disc (g_stage), 0 = none
    float          disc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };       // its middle in parts of the picture, then 1 / radius in such parts. z below 0: it covers the weapon too
};
Lens g_lens;
constexpr double kLensKept = 10.0;             // seconds without a lens until its textures go
float g_detailBias = 0.0f;                     // sharpness of the textures of the main view
bool discShown();

// The scene target before openbf2.gfx.enhanced.floatScene changed, kept until no frame under way can use it.
EngineTexture*     g_oldScene = 0;
unsigned int       g_oldSceneWait = 0;
unsigned int       g_failedSceneFormat = 0;    // there was no memory for a target of this format

// Every change of the target that holds the light of the ground goes through here. The terrain gives that texture to its effect only when it is told that something changed (Terrain::applyFrameConstants).
// Without this it went on reading the old target: the shadows of one old frame stayed on the screen, with a bright hole where the weapon had been. The texture first, then the flag.
void selectGround(EngineTexture* ground)
{
    rendererSetHemiScratchTexture(ground);
    if (geom::Terrain* const terrain = geom::terrain())
        terrain->m_lightingDirty = 1;
}

void worldGiveGroundBack()
{
    if (!g_world.ownGround)
        return;
    selectGround(g_world.ownGround);
    g_world.ownGround = 0;
}

void releaseWorldTargets()
{
    worldGiveGroundBack();
    if (g_world.scene)
        textureReleaseRef(g_world.scene);
    if (g_world.ground)
        textureReleaseRef(g_world.ground);
    g_world.step = WorldSize::Off;
    g_world.now = g_world.prepared = g_world.main = false;
}

// Gives the renderer its own reference back. Between frames (`betweenFrames`) it is selected through the state manager. On a render path change or a lost device
// it goes straight to the device: the renderer asks the device for its depth buffer next, and at shutdown the state manager may be gone already.
void handBack(bool betweenFrames)
{
    if (!g_texture)
        return;
    if (g_ourDepth)                            // the renderer has its own one already
    {
        g_ourDepth->Release();
        g_ourDepth = 0;
        textureReleaseRef(g_texture);
        return;
    }
    IDirect3DSurface9* const ours = rendererExchangeDepthStencilSurface(g_ownDepth);
    if (betweenFrames)
        stateManagerSetDepthStencilSurface(g_ownDepth);
    else if (IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice()))
        device->SetDepthStencilSurface(g_ownDepth);
    if (ours)
        ours->Release();
    g_ownDepth = 0;
    textureReleaseRef(g_texture);              // nulls the slot
}

// The renderer changes between our depth buffer and its own one while both stay alive.
void selectOwnDepth()
{
    if (!g_texture || g_ourDepth)
        return;
    g_ourDepth = rendererExchangeDepthStencilSurface(g_ownDepth);
    g_ownDepth = 0;
    stateManagerSetDepthStencilSurface(rendererDepthStencilSurface());
}
void selectOurDepth()
{
    if (!g_texture || !g_ourDepth)
        return;
    g_ownDepth = rendererExchangeDepthStencilSurface(g_ourDepth);
    g_ourDepth = 0;
    stateManagerSetDepthStencilSurface(rendererDepthStencilSurface());
}

EngineTexture* createTarget(unsigned int width, unsigned int height, unsigned int format, unsigned int usage)
{
    const int oldManaged = textureManagerSwapManaged(0);
    EngineTexture* const texture = static_cast<EngineTexture*>(textureManagerCreateEmpty(width, height, format, 1, usage, 0));
    textureManagerSwapManaged(oldManaged);
    return texture;
}

// An effect of the tier zip, looked up once. 0 when the tier does not ship it.
struct OptionalEffect
{
    Effect* effect = 0;
    bool    tried = false;
    unsigned int generation = 0;
    Effect* get(const char* file, const char* name)
    {
        if (!effect && generation != g_deviceGeneration)       // a file that was missing is looked for again after a release, not in each frame
            tried = false;
        if (!tried)
        {
            tried = true;
            generation = g_deviceGeneration;
            if (effectSourceExists(file))      // a missing file would open the retail "not found" retry dialog
                effect = static_cast<Effect*>(shaderManagerGetEffect(g_shaderManager, name));
        }
        return effect;
    }
};

OptionalEffect g_contactFile, g_bounceFile, g_sourceFile;

void setValue(Effect* effect, const char* semantic, const void* data)
{
    effectGetShaderParameterBorrowedTyped(effect, std::string(semantic))->setValue(data, 0);
}

void drawPass(Effect* effect, const char* technique)
{
    effectSetTechniqueByName(effect, std::string(technique));
    effectBegin(effect);
    effectBeginPass(effect, 0);
    geom::fsQuadDrawerDrawCurrentEffect(0u);
    effectEnd(effect);
}

// The view values that both effects need. False for a view without perspective.
struct ViewValues
{
    unsigned int width, height;                // of the picture that the world is drawn into
    float        params[4];                    // 1/width, 1/height, tan(half fov x), tan(half fov y)
    float        m22, m32;                     // view z = m32 / (depth - m22)
};
bool readView(ViewValues& out)
{
    IRenderView* const view = rendererGetRenderView();
    const float* const viewport = view->getViewport();
    const float* const p = view->getProjectionMatrixPtr()->m;
    out.width = g_texture->width;
    out.height = g_texture->height;
    const EngineTexture* const whole = g_world.now ? rendererPostFullSceneTexture() : g_texture;           // the view has the size of the screen, also for a smaller world
    if (!whole || static_cast<unsigned int>(viewport[2]) != whole->width || static_cast<unsigned int>(viewport[3]) != whole->height)
        return false;                          // the passes compare the scene with the depth pixel by pixel
    if (!(p[0] > 0.0f) || !(p[5] > 0.0f) || !(p[11] > 0.5f))
        return false;
    out.params[0] = 1.0f / static_cast<float>(out.width);
    out.params[1] = 1.0f / static_cast<float>(out.height);
    out.params[2] = 1.0f / p[0];
    out.params[3] = 1.0f / p[5];
    out.m22 = p[10];
    out.m32 = p[14];
    return true;
}

// The world axes of the camera, the sun and the fog, as openbf2_sunhaze.fx and openbf2_fogvolume.fx read them. False when the level has no sun (menu).
struct FogValues
{
    float right[4], up[4], forward[4], sun[4], range[4], color[4];
};
bool readFog(const ViewValues& view, FogValues& out)
{
    world::LightSource* const sky = geom::g_LightManager ? geom::g_LightManager->getSkyLight() : 0;     // none in the menu: getSunDirection would read a null pointer
    if (!sky)
        return false;
    const Vec3 d = sky->getDirection();                                       // from the sun to the scene, world space
    const float* const c = rendererGetRenderView()->getViewMatrixPtr()->m;    // camera to world: rows right, up, forward, position
    // The ray of a pixel in world space is x * right + y * up + forward, x and y from -1 to 1. w carries the values that are left.
    for (int i = 0; i < 3; ++i)
    {
        out.right[i] = c[i] * view.params[2];
        out.up[i] = c[4 + i] * view.params[3];
        out.forward[i] = c[8 + i];
    }
    out.right[3] = view.m22;
    out.up[3] = view.m32;
    out.forward[3] = ::bf2gfx11::enhanced::radialFogNow();
    out.sun[0] = -d.x; out.sun[1] = -d.y; out.sun[2] = -d.z; out.sun[3] = 0.0f;
    raShaderConstantsGetFog(out.range, out.color);
    return true;
}
void setFog(Effect* effect, const FogValues& fog)
{
    setValue(effect, "HAZERIGHT", fog.right);
    setValue(effect, "HAZEUP", fog.up);
    setValue(effect, "HAZEFORWARD", fog.forward);
    setValue(effect, "HAZESUN", fog.sun);
    setValue(effect, "HAZEFOG", fog.range);
    setValue(effect, "HAZEFOGCOLOR", fog.color);
}

// Smoke and dust as soft clouds (Geom/EnhancedSmokeShade.h) for OpenBF2_SmokeShade.hlsli. The dark rays in the air take only the clouds that matter most: each costs an answer in every pixel of the fog.
const unsigned int kSmokeRays = 32;
struct SmokeBalls { float place[geom::kSmokeShades * 4]; unsigned int count; };
void setSmoke(Effect* effect, const float* camera, float strength, unsigned int most, SmokeBalls* copy = 0)
{
    float balls[geom::kSmokeShades * 4], through[geom::kSmokeShades];
    const unsigned int clouds = strength > 0.0f ? geom::enhancedSmokeShades({ camera[0], camera[1], camera[2] }, balls, through, most) : 0;
    const float smoke[4] = { static_cast<float>(clouds), (std::min)(strength, 1.0f), strength > 1.5f ? 1.0f : 0.0f, 0.0f };      // z: smokeShade 2
    setValue(effect, "SMOKECOUNT", smoke);
    if (copy)
        copy->count = clouds;
    if (!clouds)
        return;
    if (copy)
        std::copy(balls, balls + clouds * 4u, copy->place);
    setValue(effect, "SMOKEBALLS", balls);
    setValue(effect, "SMOKETHICK", through);
}

void releaseFogTargets()
{
    for (EngineTexture*& target : g_fog)
        if (target)
            textureReleaseRef(target);
    if (g_fogNumbers)
        textureReleaseRef(g_fogNumbers);
}

// The numbers of the grid points of the noise in OpenBF2_CloudShade.hlsli, x = 0..1, y = 1. openbf2_fogvolume.fx reads them up to 80 times for each pixel; working them out there cost more than all the rest.
bool makeFogNumbers()
{
    const unsigned int size = 64;                                              // the noise repeats after 64 cells
    g_fogNumbers = createTarget(size, size, D3DFMT_G16R16, D3DUSAGE_DYNAMIC);
    IDirect3DTexture9* const target = g_fogNumbers ? static_cast<IDirect3DTexture9*>(g_fogNumbers->baseTexture) : 0;
    D3DLOCKED_RECT rect;
    if (!target || FAILED(target->LockRect(0, &rect, 0, D3DLOCK_DISCARD)))
        return false;
    for (unsigned int y = 0; y < size; ++y)
    {
        std::uint16_t* out = reinterpret_cast<std::uint16_t*>(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(y) * rect.Pitch);
        for (unsigned int x = 0; x < size; ++x)
        {
            std::uint32_t h = x * 374761393u + y * 668265263u;                 // obf2CloudPoints
            h = (h ^ (h >> 13)) * 1274126177u;
            *out++ = static_cast<std::uint16_t>((h ^ (h >> 16)) & 0xFFFFu);
            *out++ = 0xFFFFu;
        }
    }
    target->UnlockRect(0);
    return true;
}

void releaseBounceTargets()
{
    for (EngineTexture*& target : g_bounce)
        if (target)
            textureReleaseRef(target);
}

// Temporal anti-aliasing: what the next frame must know about this one.
struct TemporalState
{
    unsigned long long stage = 0;              // counts all draw stages, also those of camera screens and other small pictures
    unsigned long long frame = 0;              // counts the main pictures that are drawn with a shift
    unsigned long long last = 0;               // the frame that filled g_temporal[newest]
    unsigned long long lastStage = 0;          // ... and its stage
    unsigned int       newest = 0;
    bool               shifted = false;        // the world of this frame is drawn with `shift`
    bool               kept = false;           // g_worldDepth holds the depth of this frame
    bool               drawn = false;          // this frame went through the last draw
    unsigned int       failedWidth = 0;        // no targets for a picture of this width: then no shift, or the picture shakes
    float              shift[2] = { 0.0f, 0.0f };
    float              axes[16] = {};          // the camera of `last`: rows right, up, forward, position
    float              tangent[2] = { 1.0f, 1.0f };
    unsigned int       still = 0;              // so many frames in a row, up to `last`, have the same camera and are in g_steady
    bool               failedSteady = false;   // no memory for g_steady: thin things flicker as before
    bool               byFsr = false;          // `last` was made by FSR. The two keep different pictures, so a change starts again
    std::chrono::steady_clock::time_point when;      // of `last`
};
TemporalState g_temporalState;
const unsigned int kShiftPlaces = 8u;           // so many places inside the pixel, for a full-size scene. openbf2_taa.fx keeps this many frames

void releaseFsrInput()
{
    for (EngineTexture** const target : { &g_fsrStep, &g_fsrDepth, &g_fsrDoubt })
        if (*target)
            textureReleaseRef(*target);
}

// Not for another size of the picture: then releaseFsrInput() is enough, and FSR itself makes new pictures.
void releaseFsrTargets()
{
    releaseFsrInput();
    if (g_fsrUsed)
        ::bf2gfx11::upscaleRelease(false);
    g_fsrUsed = false;
}

void releaseTemporalTargets(bool otherSize = false)
{
    for (EngineTexture*& target : g_temporal)
        if (target)
            textureReleaseRef(target);
    for (EngineTexture*& target : g_steady)
        if (target)
            textureReleaseRef(target);
    if (g_movement)
        textureReleaseRef(g_movement);
    if (otherSize)
        releaseFsrInput();
    else
        releaseFsrTargets();
    if (g_worldDepth)
        textureReleaseRef(g_worldDepth);
    g_temporalState.last = 0;
    g_temporalState.failedWidth = 0;
    g_temporalState.still = 0;
    g_temporalState.failedSteady = false;
}

Effect* temporalEffect()
{
    static OptionalEffect file;
    return file.get("shaders/openbf2_taa.fx", "shaders/openbf2_taa");
}

Effect* fsrEffect()
{
    static OptionalEffect file;
    Effect* const effect = file.get("shaders/openbf2_fsrinput.fx", "shaders/openbf2_fsrinput");
    return effect && effectHasTechnique(effect, "OpenBF2FsrInput3") ? effect : 0;                     // else the zip is older than the program
}

// Reads the shader files of FSR from the zip, once. The layer compiles them on a thread of its own.
bool giveFsrFiles()
{
    static bool missing = false;
    if (missing)
        return false;
    if (!::bf2gfx11::upscalerWantsFiles())
        return true;
    unsigned int count = 0;
    const char* const* const names = ::bf2gfx11::upscalerFiles(count);
    std::map<std::string, std::string> files;
    for (unsigned int i = 0; i < count; ++i)
    {
        ::renddx9abi::EngineStream stream;
        const std::string path = std::string("shaders/") + names[i];
        const int size = stream.open(path.c_str(), 2, 0, 0) ? stream.getSize() : 0;
        std::string& text = files[names[i]];
        text.resize(static_cast<std::size_t>((std::max)(size, 0)));
        if (size <= 0 || stream.read(&text[0], static_cast<unsigned int>(size)) != static_cast<unsigned int>(size))
        {
            ::renddx9abi::logf("[enhanced depth] FSR: cannot read %s", path.c_str());
            missing = true;
            return false;
        }
    }
    ::bf2gfx11::upscalerGiveFiles(std::move(files));
    return true;
}

// Asked in each frame while openbf2.gfx.enhanced.fsr is on. The layer writes its own reasons into the log.
bool fsrReady()
{
    const bool samples = rendererPostMultisampleActive();
    if (!samples && fsrEffect() && giveFsrFiles())
        return ::bf2gfx11::upscalerAvailable(static_cast<IDirect3DDevice9*>(renderDevice()));
    static bool told = false;
    if (!told)
        ::renddx9abi::logf("[enhanced depth] openbf2.gfx.enhanced.fsr does nothing: %s", samples ? "multisampling is on" : "the shader zip has not all files for it (openbf2_fsrinput.fx, ffx_*)");
    told = true;
    return false;
}

// The two numbers belong to the DX11/DX12 layer. A real Direct3D 9 device never sees them: the readable depth, which Begin asks for, exists only in the layer.
void setJitter(float x, float y)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    if (!device)
        return;
    device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(::bf2gfx11::enhanced::kJitterSizeState), ::bf2gfx11::enhanced::packHalves(g_texture ? g_texture->width : 0u, g_texture ? g_texture->height : 0u));
    device->SetRenderState(static_cast<D3DRENDERSTATETYPE>(::bf2gfx11::enhanced::kJitterState), ::bf2gfx11::enhanced::packJitter(x, y));
}

float halton(unsigned int index, unsigned int base)
{
    float result = 0.0f, part = 1.0f;
    for (; index; index /= base)
    {
        part /= static_cast<float>(base);
        result += part * static_cast<float>(index % base);
    }
    return result;
}

// Where a pass reads between the places of its fixed pattern (0..1, two numbers), and 1 when temporal anti-aliasing puts this frame together with the ones before it.
// The numbers of a run of frames lie evenly (R2 sequence, Roberts 2018), so together they see more places than one frame can. Alone, a frame stays in the middle: nothing flickers.
void framePattern(float values[4])
{
    const bool together = g_temporalState.shifted;
    const double step = static_cast<double>(g_temporalState.frame % (g_temporalState.still ? kShiftPlaces : 1024u));       // still view: it repeats with the shift, so that openbf2_taa.fx knows a still thing again
    values[0] = together ? static_cast<float>(std::fmod(0.5 + step * 0.7548776662466927, 1.0)) : 0.5f;
    values[1] = together ? static_cast<float>(std::fmod(0.5 + step * 0.5698402909980532, 1.0)) : 0.5f;
    values[2] = together ? 1.0f : 0.0f;
    values[3] = 0.0f;
}

// fogDetail, bounceDetail, mirrorDetail: 0 (cheapest) to 3
unsigned int detailOf(const std::atomic<int>& value) { return static_cast<unsigned int>((std::min)((std::max)(value.load(std::memory_order_relaxed), 0), 3)); }

// "2026 realistic" with the real light of sun and sky: the shader needs their values.
bool bounceWanted(float (&light)[geom::kRealSurfaceFloats])
{
    return g_texture && switchedOn(::bf2gfx11::enhanced::get().bounceLight) && geom::enhancedTierRealism() != 0 && geom::enhancedRealSurfaces(light);
}

// The scene copy falls back to a quarter-size target when its texture cannot be made. That is good enough for a haze, but here it would blur the picture.
bool isFullSize(const EngineTexture* scene, const ViewValues& view)
{
    return scene && scene->width == view.width && scene->height == view.height;
}

// For the next frame: enhancedKeepDepthBeforeGrass must not make a texture or load a file, because draw lists are recorded on other threads at that time.
void prepareNoGrass(Effect* effect, const ViewValues& view)
{
    static FailedWidth failedWidth;
    g_noGrassUsable = ::bf2gfx11::enhanced::get().grassShade.load(std::memory_order_relaxed) < 2 && effectHasTechnique(effect, "OpenBF2KeepDepth");      // false: the zip is older than the program
    if (g_noGrass && (!g_noGrassUsable || g_noGrass->width != view.width || g_noGrass->height != view.height))
    {
        g_noGrassNow = false;
        textureReleaseRef(g_noGrass);
    }
    if (g_noGrass || !g_noGrassUsable || failedWidth.is(view.width))
        return;
    g_noGrass = createTarget(view.width, view.height, D3DFMT_R32F, D3DUSAGE_RENDERTARGET);
    failedWidth.set(g_noGrass ? 0u : view.width);
    ::renddx9abi::logf("[enhanced depth] depth without grass %ux%u %s", view.width, view.height, g_noGrass ? "created" : "FAILED, the grass darkens the ground");
}
EngineTexture* depthWithoutGrass() { return g_noGrassNow && g_noGrass ? g_noGrass : g_texture; }
bool sightWanted() { return ::bf2gfx11::enhanced::get().sightBlur.load(std::memory_order_relaxed) > 0.0f && geom::enhancedTierYear() >= 2020; }
bool glassWanted() { const auto& on = ::bf2gfx11::enhanced::get(); return (on.redDotGlass.load(std::memory_order_relaxed) > 0.0f || on.scopeGlass.load(std::memory_order_relaxed) > 0.0f) && geom::enhancedTierYear() >= 2020; }
EngineTexture* g_sight[2] = {};                // 1 x 1: 1 / distance of the front sight that the eye looks at, of this frame and of the one before
EngineTexture* g_sightWorld = 0;               // the scene before a flat picture of a sight was drawn
bool g_sightFailed = false;                    // the targets of the sight blur could not be made: asked again after a release, not in each frame
void releaseSight()
{
    g_sightFailed = false;
    textureReleaseRef(g_sightWorld);
    for (EngineTexture*& t : g_sight)
        textureReleaseRef(t);
}
// openbf2.gfx.enhanced.redDotGlass and scopeGlass, see EnhancedSightGlass.inl
EngineTexture* g_glassWorld = 0;               // the scene before the glass of the weapon, alpha = where the solid weapon is
EngineTexture* g_glassEdge[2] = {};            // 64 x 1: how far the frame of the glass is, as found and without narrow things
EngineTexture* g_glassFound[2] = {};           // 1 x 1: the dot and the radius of the scope, of this frame and of the one before
bool g_glassFailed = false;                    // asked again after a release, not in each frame

float glassStrength(const std::atomic<float>& value) { return (std::min)((std::max)(value.load(std::memory_order_relaxed), 0.0f), 1.0f); }
void releaseGlass()
{
    g_glassFailed = false;
    textureReleaseRef(g_glassWorld);
    for (EngineTexture*& t : g_glassEdge)
        textureReleaseRef(t);
    for (EngineTexture*& t : g_glassFound)
        textureReleaseRef(t);
}
void releaseHand()
{
    g_handStage = 0;
    textureReleaseRef(g_hand);
}
void releaseGround()
{
    g_ground.stage = 0;
    textureReleaseRef(g_ground.texture);
}
void releaseMirror()
{
    for (MirrorPicture& picture : g_mirror)
    {
        picture.stage = 0;
        textureReleaseRef(picture.texture);
    }
}
// What lies under the water: for the mirror (openbf2.gfx.enhanced.waterMirror) and for the colour by depth (openbf2.gfx.enhanced.waterDepthColor).
bool waterPictureWanted()
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    return switchedOn(on.waterMirror) || (switchedOn(on.water) && switchedOn(on.waterDepthColor));
}
bool wetWanted() { return ::bf2gfx11::enhanced::get().wetGround.load(std::memory_order_relaxed) > 0.0f && geom::enhancedTierYear() >= 2020; }      // puddles mirror the same picture (OpenBF2_WetGround.hlsli)
bool thingsMirror()                            // the mirror picture replaces a part of the sky that shows in things, so it needs that
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    return on.streetMirror.load(std::memory_order_relaxed) > 0.0f && on.skyShine.load(std::memory_order_relaxed) > 0.0f && switchedOn(on.realLight) && geom::enhancedTierRealism() != 0;
}
bool contactWanted()                           // the short shadows of lamps go through the same picture (OpenBF2_LampContact.hlsli)
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    return on.lampContact.load(std::memory_order_relaxed) > 0.0f && switchedOn(on.manyLights) && geom::enhancedTierYear() >= 2026;
}
bool streetWanted() { return thingsMirror() || wetWanted() || contactWanted(); }
bool groundWanted() { return ::bf2gfx11::enhanced::get().grassBlend.load(std::memory_order_relaxed) > 0.0f && geom::enhancedTierYear() >= 2020; }
bool barrelWanted() { return ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::barrelSmoke) > 0.0f && geom::enhancedTierYear() >= 2026; }
bool glowWanted() { return ::bf2gfx11::enhanced::get().barrelGlow.load(std::memory_order_relaxed) > 0.0f && geom::enhancedTierYear() >= 2026; }
bool shockWanted() { return switchedOn(::bf2gfx11::enhanced::get().shockwave) && geom::enhancedTierYear() >= 2020; }
bool bentWanted()
{
    const auto& on = ::bf2gfx11::enhanced::get();
    return (on.bulletWake.load(std::memory_order_relaxed) > 0.0f || on.groundHeat.load(std::memory_order_relaxed) > 0.0f || on.heatMirage.load(std::memory_order_relaxed) > 0.0f) && geom::enhancedTierYear() >= 2020;
}
bool airWanted() { return switchedOn(::bf2gfx11::enhanced::get().heatHaze) && geom::enhancedTierYear() >= 2020; }
bool handWanted() { return ::bf2gfx11::enhanced::get().handShade.load(std::memory_order_relaxed) > 0.0f && geom::enhancedTierRealism() != 0; }
// Each side of a pixel of that texture, in pixels of the depth buffer.
unsigned int handStep(unsigned int height) { return height > 1200u ? 2u : 1u; }
void releaseNoGrass()
{
    g_noGrassNow = false;
    textureReleaseRef(g_noGrass);
}

void lensSwap()
{
    std::swap(g_occlusion, g_lens.occlusion);
    std::swap(g_noGrass, g_lens.noGrass);
    std::swap(g_noGrassNow, g_lens.noGrassNow);
    std::swap(g_noGrassUsable, g_lens.noGrassUsable);
    std::swap(g_fog, g_lens.fog);
    std::swap(g_bounce, g_lens.bounce);
    std::swap(g_mirror[g_mirrorNow], g_lens.mirror);
}
// Not between Begin and End.
void releaseLens()
{
    textureReleaseRef(g_lens.occlusion);
    textureReleaseRef(g_lens.noGrass);
    g_lens.noGrassNow = false;
    for (EngineTexture*& target : g_lens.fog)
        textureReleaseRef(target);
    for (EngineTexture*& target : g_lens.bounce)
        textureReleaseRef(target);
    g_lens.mirror.stage = 0;
    textureReleaseRef(g_lens.mirror.texture);
}
#include "EnhancedCompute.inl"

bool discShown() { return g_lens.discStage != 0 && g_lens.discStage == g_stage.load(std::memory_order_relaxed); }

// Around our passes. The depth buffer must be away while its texture is read (the layer gives zero otherwise), and the scene goes on afterwards with the target,
// the depth buffer and the viewport that it had.
struct SceneBracket
{
    IDirect3DDevice9*  device;
    IDirect3DSurface9* target;
    D3DVIEWPORT9       viewport;

    SceneBracket() : device(static_cast<IDirect3DDevice9*>(renderDevice())), target(stateManagerGetRenderTarget(0))
    {
        flushRenderTargetsSeam();
        device->GetViewport(&viewport);
        if (target)
            target->AddRef();
        stateManagerPush();
    }
    ~SceneBracket()
    {
        stateManagerPop();
        stateManagerSetRenderTarget(0, target);
        stateManagerSetDepthStencilSurface(rendererDepthStencilSurface());
        flushRenderTargetsSeam();              // selecting a target sets the viewport to its full size
        device->SetViewport(&viewport);
        if (target)
            target->Release();
    }
    SceneBracket(const SceneBracket&) = delete;
    SceneBracket& operator=(const SceneBracket&) = delete;
};

} // anonymous namespace

namespace {
// Makes the scene target anew when it has not the format that floatScene asks for now. The renderer makes it at start-up, before the settings file of the mod is read.
void matchSceneFormat()
{
    if (g_oldScene && --g_oldSceneWait == 0)
        textureReleaseRef(g_oldScene);         // nulls the slot
    const EngineTexture* const scene = rendererPostFullSceneTexture();
    const unsigned int wanted = enhancedSceneFormat();
    if (!scene || scene->format == wanted || g_oldScene || g_failedSceneFormat == wanted)
        return;
    EngineTexture* const other = createTarget(scene->width, scene->height, wanted, D3DUSAGE_RENDERTARGET);
    ::renddx9abi::logf("[enhanced post] the scene target %ux%u with %s %s", scene->width, scene->height, wanted == D3DFMT_A16B16G16R16F ? "half floats" : "8 bits", other ? "created" : "FAILED");
    g_failedSceneFormat = other && other->format == wanted ? 0u : wanted;      // not again in each frame
    if (!other)
        return;
    g_oldScene = rendererPostReplaceFullSceneTexture(other);
    g_oldSceneWait = kSizeWait;
}
}

EngineTexture* enhancedSmallScene()
{
    return g_lens.now ? g_lens.scene : g_world.now ? g_world.scene : 0;
}

bool enhancedLensBegin(EngineTexture* colour, EngineTexture* depth)
{
    IRenderView* const view = rendererGetRenderView();
    if (g_lens.now || !::bf2gfx11::active() || !colour || !view)
        return false;
    const float* const viewport = view->getViewport();
    if (static_cast<unsigned int>(viewport[2]) != colour->width || static_cast<unsigned int>(viewport[3]) != colour->height)
        return false;                          // the passes go pixel by pixel
    if (depth && (depth->width != colour->width || depth->height != colour->height))
        depth = 0;
    g_lens.shifted = g_temporalState.shifted;
    enhancedJitterPause();
    g_temporalState.shifted = false;           // the noise of the fog and of the bounce light stands still too: nothing mixes the frames of the lens
    g_lens.now = true;
    g_lens.scene = colour;
    g_lens.world = g_world.now;
    g_world.now = false;
    g_lens.depth = g_texture;
    g_texture = g_texture ? depth : 0;         // without a readable depth in the main view no effect asks for one
    lensSwap();
    MirrorPicture& water = g_mirror[g_mirrorNow];
    if (water.texture && (!g_texture || !waterPictureWanted() || water.texture->width != (colour->width + 1u) / 2u || water.texture->height != (colour->height + 1u) / 2u))
        textureReleaseRef(water.texture);      // before the shaders of this view get it
    g_noGrassNow = false;
    stateManagerSetDetailBias(0.0f);
    geom::enhancedTexturesLensBegin(colour->width, colour->height);
    geom::enhancedTexturesAirPattern(0.5f, 0.5f, colour->width, colour->height);
    return true;
}

void enhancedLensEnd()
{
    if (!g_lens.now)
        return;
    enhancedDrawWorldEnd();                    // the picture must be in the target of the caller
    lensSwap();
    g_texture = g_lens.depth;
    g_world.now = g_lens.world;
    g_temporalState.shifted = g_lens.shifted;
    g_lens.now = false;
    g_lens.scene = g_lens.depth = 0;
    g_lens.used = std::chrono::steady_clock::now();
    stateManagerSetDetailBias(g_detailBias);
    geom::enhancedTexturesLensEnd();
    float pattern[4];
    framePattern(pattern);
    const float* const viewport = rendererGetRenderView()->getViewport();
    const bool ours = g_temporalState.shifted && g_texture;                    // as enhancedJitterBegin has set it, else as the view began
    geom::enhancedTexturesAirPattern(pattern[0], pattern[1], ours ? g_texture->width : static_cast<unsigned int>(viewport[2]), ours ? g_texture->height : static_cast<unsigned int>(viewport[3]));
    enhancedJitterResume();
}

void enhancedLensDiscShift()
{
    if (::bf2gfx11::enhanced::fsrOn())
        enhancedJitterResume();
    else
        enhancedJitterPause();
}

void enhancedLensDisc(float x, float y, float radius, bool overWeapon)
{
    const EngineTexture* const scene = rendererPostSceneTexture();
    g_lens.discStage = 0;
    if (g_lens.now || !scene || !scene->width || !scene->height || !(radius > 0.0f))
        return;
    const float width = static_cast<float>(scene->width), height = static_cast<float>(scene->height);
    g_lens.disc[0] = x / width;
    g_lens.disc[1] = y / height;
    g_lens.disc[2] = (overWeapon ? -width : width) / radius;
    g_lens.disc[3] = height / radius;
    g_lens.discStage = g_stage.load(std::memory_order_relaxed);
}

void enhancedSmallSceneBegin(bool mainPicture)
{
    WorldSize& world = g_world;
    world.now = world.prepared = world.main = false;
    if (!mainPicture || !::bf2gfx11::active())
        return;
    matchSceneFormat();
    const EngineTexture* const whole = rendererPostFullSceneTexture();
    const float* const viewport = rendererGetRenderView()->getViewport();
    if (!whole || static_cast<unsigned int>(viewport[2]) != whole->width || static_cast<unsigned int>(viewport[3]) != whole->height)
        return;                                // a capture or the fixed 512 x 512 targets of an old card: drawn as always
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    const float scale = ::bf2gfx11::enhanced::fsrOn() ? 1.0f / ::bf2gfx11::enhanced::fsrStretch() : switchedOn(on.temporalAA) ? (std::max)(on.temporalScale.load(std::memory_order_relaxed), 0.5f) : 1.0f;
    if (world.step == WorldSize::On && world.failedWidth != whole->width && (g_temporalState.failedWidth == world.width || (g_failedWidth == world.width && g_failedHeight == world.height)))
    {
        world.failedWidth = whole->width;      // for good, else the two sizes would follow each other without end
        ::renddx9abi::logf("[enhanced depth] the passes cannot work with a world picture of %ux%u: the world keeps full size", world.width, world.height);
    }
    unsigned int width = 0, height = 0;
    if (scale < 0.999f && !rendererPostMultisampleActive() && g_raShaderConstants
        && world.failedWidth != whole->width && temporalEffect())
    {
        width = static_cast<unsigned int>(static_cast<float>(whole->width) * scale + 0.5f) & ~1u;       // even, because some passes work in half size
        height = static_cast<unsigned int>(static_cast<float>(whole->height) * scale + 0.5f) & ~1u;
    }
    switch (world.step)
    {
    case WorldSize::Off:
        if (!width || !rendererGetHemiScratchTexture())
            break;
        world.scene = createTarget(width, height, whole->format, D3DUSAGE_RENDERTARGET);
        world.ground = createTarget(width, height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        ::renddx9abi::logf("[enhanced depth] world picture %ux%u for a screen of %ux%u %s", width, height, whole->width, whole->height,
                           world.scene && world.ground ? "created" : "FAILED, the world keeps full size");
        if (!world.scene || !world.ground)
        {
            releaseWorldTargets();
            world.failedWidth = whole->width;
            break;
        }
        world.width = width;
        world.height = height;
        world.stretch = static_cast<float>(whole->width) / static_cast<float>(width);
        world.step = WorldSize::Entering;
        break;
    case WorldSize::On:
        if (width != world.width || height != world.height || world.scene->format != whole->format)
            world.step = WorldSize::Leaving;
        break;
    case WorldSize::Entering:
    case WorldSize::Leaving:
        break;                                 // the draw stage before this one has not come to its end
    case WorldSize::Stopping:
        if (--world.wait == 0)
            releaseWorldTargets();
        break;
    }
    world.main = true;
    world.now = world.prepared = world.ground && rendererGetHemiScratchTexture() == world.ground;
}

void enhancedSmallSceneEnd()
{
    WorldSize& world = g_world;
    const bool main = world.main;
    world.main = false;
    if (!main)
    {
        // The picture of the game without postProductionPrepare: post-processing was turned off meanwhile. A capture has another texture here, a camera screen another viewport.
        if (world.step != WorldSize::On || rendererGetHemiScratchTexture() != world.ground)
            return;
        const EngineTexture* const whole = rendererPostFullSceneTexture();
        const float* const viewport = rendererGetRenderView()->getViewport();
        if (!whole || static_cast<unsigned int>(viewport[2]) != whole->width || static_cast<unsigned int>(viewport[3]) != whole->height)
            return;
        world.step = WorldSize::Leaving;
    }
    if (world.step == WorldSize::Entering)
    {
        world.ownGround = rendererGetHemiScratchTexture();
        selectGround(world.ground);
        world.step = WorldSize::On;
    }
    else if (world.step == WorldSize::Leaving)
    {
        worldGiveGroundBack();
        world.step = WorldSize::Stopping;
        world.wait = kSizeWait;
    }
}

void enhancedSceneDepthBeginFrame()
{
    g_world.now = g_world.prepared;            // a draw stage without postProductionPrepare is drawn as always
    g_world.prepared = false;
    if (::bf2gfx11::active())
    {
        const float extra = ::bf2gfx11::enhanced::fsrOn() ? ::bf2gfx11::enhanced::get().fsrTextureDetail.load(std::memory_order_relaxed) : 0.0f;
        g_detailBias = g_world.now ? -std::log2(g_world.stretch) - extra : 0.0f;                  // as fine as at full size, or finer
        stateManagerSetDetailBias(g_detailBias);
    }
    bool want = false;
    g_stage.fetch_add(1u, std::memory_order_relaxed);
    if (::bf2gfx11::active())
    {
        const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
        ::bf2gfx11::enhanced::upscalerReady().store(switchedOn(on.fsr) && fsrReady(), std::memory_order_relaxed);
        std::string news;
        while (::bf2gfx11::upscalerNews(news))
            ::renddx9abi::logf("[upscale] %s", news.c_str());
        want = g_world.now || switchedOn(on.ssao) || switchedOn(on.dof) || ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::softParticles) != 0 || switchedOn(on.sunHaze) || switchedOn(on.volumetricFog) || waterPictureWanted() || groundWanted() || switchedOn(on.bounceLight) || ::bf2gfx11::enhanced::temporalOn() || sightWanted() || glassWanted() || handWanted() || streetWanted() || barrelWanted() || glowWanted() || shockWanted() || airWanted() || bentWanted();
        ++g_temporalState.stage;
        if (!::bf2gfx11::enhanced::temporalOn())
            releaseTemporalTargets();
        else if (!::bf2gfx11::enhanced::fsrOn())
            releaseFsrTargets();
        if (!waterPictureWanted() && !streetWanted())
            releaseMirror();
        if (!groundWanted())
            releaseGround();
        if (streetWanted() && g_mirror[g_mirrorNow].stage)
        {
            g_mirrorNow ^= 1u;                 // the picture of the last frame is the old one now, and the other one will be filled
            g_mirror[g_mirrorNow].stage = 0;
        }
        if (!handWanted())
            releaseHand();
        if (!sightWanted())
            releaseSight();
        if (!glassWanted())
            releaseGlass();
        if (!switchedOn(on.bounceLight))
            releaseBounceTargets();
        if (!switchedOn(on.bounceLight) && !switchedOn(on.ssao))
            releaseNoGrass();
        g_noGrassNow = false;
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - g_lens.used).count() > kLensKept)
            releaseLens();
    }
    if (!want)
    {
        handBack(true);
        textureReleaseRef(g_occlusion);
        releaseHand();
        releaseSight();
        releaseGlass();
        releaseNoGrass();
        releaseFogTargets();
        releaseBounceTargets();
        releaseTemporalTargets();
        releaseMirror();
        releaseGround();
        releaseLens();
        g_failedWidth = g_failedHeight = 0;
        return;
    }
    IDirect3DSurface9* const own = g_ownDepth ? g_ownDepth : rendererDepthStencilSurface();
    D3DSURFACE_DESC desc;
    if (!own || FAILED(own->GetDesc(&desc)))
        return;
    // A window that does not fit on the screen gets a smaller depth buffer (3840x2141 on a 3840x2160 screen), but the scene keeps the size of the setting. The passes need one size for both,
    // so ours has the size of the scene. With equal sizes nothing changes.
    if (const EngineTexture* const whole = rendererPostFullSceneTexture())
    {
        desc.Width = (std::max)(static_cast<unsigned int>(desc.Width), whole->width);
        desc.Height = (std::max)(static_cast<unsigned int>(desc.Height), whole->height);
    }
    if (rendererPostMultisampleActive() || desc.MultiSampleType != D3DMULTISAMPLE_NONE)
    {
        static bool told = false;
        if (!told)
            ::renddx9abi::logf("[enhanced depth] multisampling is on: contact shadow, depth of field, soft smoke, warm haze, volumetric fog, bounce light, temporal anti-aliasing, the short shadows of lamps, the shadows of the weapon on itself and the water mirror are not drawn");
        told = true;
        handBack(true);
        return;
    }
    if (g_world.now)
    {
        desc.Width = g_world.width;
        desc.Height = g_world.height;
    }
    else if (g_world.step == WorldSize::On && g_texture && g_texture->width == g_world.width)
    {
        // A camera screen between two pictures of the world: our depth buffer is large enough and stays, else it would be made again in each frame.
        const float* const viewport = rendererGetRenderView()->getViewport();
        if (static_cast<unsigned int>(viewport[2]) <= g_texture->width && static_cast<unsigned int>(viewport[3]) <= g_texture->height)
        {
            selectOurDepth();
            return;
        }
    }
    const unsigned int step = handStep(desc.Height);
    if (g_hand && (g_hand->width != (desc.Width + step - 1u) / step || g_hand->height != (desc.Height + step - 1u) / step))
        releaseHand();
    for (const MirrorPicture& picture : g_mirror)
        if (picture.texture && (picture.texture->width != (desc.Width + 1u) / 2u || picture.texture->height != (desc.Height + 1u) / 2u))
        {
            releaseMirror();
            break;
        }
    if (g_ground.texture && (g_ground.texture->width != (desc.Width + 1u) / 2u || g_ground.texture->height != (desc.Height + 1u) / 2u))
        releaseGround();
    if (g_texture && g_texture->width == desc.Width && g_texture->height == desc.Height)
    {
        selectOurDepth();
        return;
    }
    handBack(true);
    if (desc.Width == g_failedWidth && desc.Height == g_failedHeight)
        return;
    EngineTexture* texture = createTarget(desc.Width, desc.Height, MAKEFOURCC('I', 'N', 'T', 'Z'), D3DUSAGE_DEPTHSTENCIL);
    IDirect3DSurface9* const surface = texture ? textureGetLevelSurface(texture, 0, 0x7FFFFFFFu) : 0;
    ::renddx9abi::logf("[enhanced depth] readable scene depth %ux%u %s", desc.Width, desc.Height, surface ? "created" : "FAILED, the effects are not drawn");
    if (!surface)
    {
        if (texture)
            textureReleaseRef(texture);
        g_failedWidth = desc.Width;
        g_failedHeight = desc.Height;
        return;
    }
    g_texture = texture;
    g_ownDepth = rendererExchangeDepthStencilSurface(surface);     // the reference of `surface` goes to the renderer
    stateManagerSetDepthStencilSurface(surface);
}

void enhancedSceneDepthRelease()
{
    ++g_deviceGeneration;
    if (::bf2gfx11::active())
        ::bf2gfx11::upscaleRelease(true);
    releaseWorldTargets();                     // first: the renderer frees its textures next and must have its own ones
    g_world.failedWidth = 0;
    if (g_oldScene)
        textureReleaseRef(g_oldScene);
    g_failedSceneFormat = 0;
    handBack(false);
    textureReleaseRef(g_occlusion);
    releaseHand();
    releaseSight();
    releaseGlass();
    releaseNoGrass();
    releaseFogTargets();
    releaseBounceTargets();
    releaseTiles();
    releaseTemporalTargets();
    releaseMirror();
    releaseGround();
    releaseLens();
    g_failedWidth = g_failedHeight = 0;
}

bool enhancedSceneDepthReady()
{
    return g_texture != 0;
}

bool enhancedFogOwnsGlow() { return g_texture && switchedOn(::bf2gfx11::enhanced::get().volumetricFog); }
bool enhancedGlareDrawsView()
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    const EngineTexture* const scene = rendererPostFullSceneTexture();
    IRenderView* const view = rendererGetRenderView();
    if (!switchedOn(on.glare) || !(on.glareStrength.load(std::memory_order_relaxed) > 0.0f) || geom::enhancedTierRealism() == 0 || !scene || scene->format != D3DFMT_A16B16G16R16F || !view)
        return false;
    if (g_lens.now)                            // its picture lies in the main one before the glare is drawn
        return g_lens.scene->format == D3DFMT_A16B16G16R16F;
    const float* const viewport = view->getViewport();
    return static_cast<unsigned int>(viewport[2]) == scene->width && static_cast<unsigned int>(viewport[3]) == scene->height;
}

bool enhancedFogDrawsView()
{
    ViewValues view;
    return enhancedFogOwnsGlow() && geom::enhancedTierRealism() != 0 && rendererGetRenderView() && readView(view);
}
bool enhancedContactOwnsCorners()
{
    float light[geom::kRealSurfaceFloats];
    return g_texture && (switchedOn(::bf2gfx11::enhanced::get().ssao) || bounceWanted(light));
}

IDirect3DBaseTexture9* enhancedSceneDepthSource(float params[4])
{
    ViewValues view;
    if (!g_texture || !readView(view))
        return 0;
    params[0] = view.m22;
    params[1] = view.m32;
    params[2] = static_cast<float>(view.width);
    params[3] = static_cast<float>(view.height);
    return g_texture->baseTexture;
}

namespace {
// The scene as it is now and its distances, at half size (openbf2_watersource.fx).
void drawSource(Effect* effect, EngineTexture* scene, EngineTexture* target, const ViewValues& view)
{
    const float size[4] = { view.params[0], view.params[1], view.m22, view.m32 };
    const SceneBracket bracket;
    stateManagerSetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, target);
    setValue(effect, "WATERSIZE", size);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    drawPass(effect, "OpenBF2WaterSource");
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

// For the next frame, as prepareNoGrass.
void prepareGround()
{
    static FailedWidth failedWidth;
    ViewValues view;
    if (g_lens.now || !g_texture || g_ground.texture || !groundWanted() || !g_sourceFile.get("shaders/openbf2_watersource.fx", "shaders/openbf2_watersource") || !readView(view) || !isFullSize(rendererPostSceneTexture(), view))
        return;
    const unsigned int width = (view.width + 1u) / 2u, height = (view.height + 1u) / 2u;
    if (failedWidth.is(width))
        return;
    g_ground.texture = createTarget(width, height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
    failedWidth.set(g_ground.texture ? 0u : width);
    ::renddx9abi::logf("[enhanced depth] ground for the foot of the grass %ux%u %s", width, height, g_ground.texture ? "created" : "FAILED, grassBlend does nothing");
}

void drawGround()
{
    EngineTexture* const scene = rendererPostSceneTexture();
    ViewValues view;
    if (g_lens.now || !g_texture || !g_ground.texture || !groundWanted() || !g_sourceFile.effect || !readView(view) || !isFullSize(scene, view) || g_ground.texture->width != (view.width + 1u) / 2u || g_ground.texture->height != (view.height + 1u) / 2u)
        return;
    const EnhancedTimed timed(PassGrassGround);
    drawSource(g_sourceFile.effect, scene, g_ground.texture, view);
    g_ground.stage = g_stage.load(std::memory_order_relaxed);
}
}

bool enhancedGrassAfterGround() { return !g_lens.now && g_ground.texture && groundWanted(); }

IDirect3DBaseTexture9* enhancedGrassGround(float params[4])
{
    ViewValues view;
    // drawn in this frame too, just before the grass: it is on when the frame before had it
    if (!g_texture || !g_ground.texture || !g_ground.stage || !groundWanted() || g_stage.load(std::memory_order_relaxed) - g_ground.stage > 4u || !readView(view) || g_ground.texture->width != (view.width + 1u) / 2u || g_ground.texture->height != (view.height + 1u) / 2u)
        return 0;
    params[0] = (std::min)(::bf2gfx11::enhanced::get().grassBlend.load(std::memory_order_relaxed), 1.0f);
    params[1] = static_cast<float>(g_ground.texture->width);
    params[2] = static_cast<float>(g_ground.texture->height);
    params[3] = 0.0f;
    return g_ground.texture->baseTexture;
}

void enhancedKeepDepthBeforeGrass(bool grassFollows)
{
    if (grassFollows)
        drawGround();
    g_noGrassNow = false;
    float light[geom::kRealSurfaceFloats];
    if (!grassFollows || !g_noGrass || !g_noGrassUsable)
        return;
    const bool bounce = bounceWanted(light);
    if (!bounce && !switchedOn(::bf2gfx11::enhanced::get().ssao))
        return;
    Effect* const effect = bounce && g_bounceFile.effect ? g_bounceFile.effect : g_contactFile.effect;
    ViewValues view;
    if (!effect || !readView(view) || g_noGrass->width != view.width || g_noGrass->height != view.height)
        return;
    const EnhancedTimed timed(PassDepthWithoutGrass);
    const SceneBracket bracket;
    stateManagerSetDepthStencilSurface(0);
    setValue(effect, "TEXLAYER0", g_texture);
    geom::lightManagerSetRenderTargetTexture(0, g_noGrass);
    drawPass(effect, "OpenBF2KeepDepth");
    setValue(effect, "TEXLAYER0", 0);
    g_noGrassNow = true;
}

void enhancedDrawContactShadow()
{
    static FailedWidth failedWidth;
    if (!g_texture || !g_raShaderConstants || !switchedOn(::bf2gfx11::enhanced::get().ssao))
        return;
    Effect* const effect = g_contactFile.get("shaders/openbf2_gtao.fx", "shaders/openbf2_gtao");
    ViewValues view;
    if (!effect || !readView(view))
        return;
    prepareNoGrass(effect, view);
    const bool full = effectHasTechnique(effect, "OpenBF2GtaoFull");           // tier 2026; tier 2020 works at half size
    const unsigned int width = full ? view.width : (view.width + 1u) / 2u;
    const unsigned int height = full ? view.height : (view.height + 1u) / 2u;
    if (g_occlusion && (g_occlusion->width != width || g_occlusion->height != height))
        textureReleaseRef(g_occlusion);
    if (!g_occlusion)
    {
        if (failedWidth.is(width))
            return;
        g_occlusion = createTarget(width, height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        failedWidth.set(g_occlusion ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] contact shadow target %ux%u %s", width, height, g_occlusion ? "created" : "FAILED");
        if (!g_occlusion)
            return;
    }

    const float depth[4] = { view.m22, view.m32, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height) };
    float sun[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    const float* const axes = rendererGetRenderView()->getViewMatrixPtr()->m;                     // camera to world: rows right, up, forward, position
    const float up[4] = { axes[1], axes[5], axes[9], ::bf2gfx11::enhanced::radialFogNow() };                                      // the world's up direction in view space
    world::LightSource* const sky = geom::g_LightManager ? geom::g_LightManager->getSkyLight() : 0;     // none in the menu: getSunDirection would read a null pointer
    if (sky)
    {
        const Vec3 d = sky->getDirection();                                                       // from the sun to the scene, world space
        for (int i = 0; i < 3; ++i)
            sun[i] = -(d.x * axes[4 * i] + d.y * axes[4 * i + 1] + d.z * axes[4 * i + 2]);
    }
    float fogRange[4], fogColor[4];
    raShaderConstantsGetFog(fogRange, fogColor);
    sun[3] = fogColor[3];

    const EnhancedTimed timed(PassContactShadow);
    const SceneBracket bracket;
    setValue(effect, "GTAOPARAMS", view.params);
    setValue(effect, "GTAODEPTH", depth);
    setValue(effect, "GTAOSUN", sun);
    setValue(effect, "GTAOFOG", fogRange);
    setValue(effect, "GTAOUP", up);
    setValue(effect, "TEXLAYER0", depthWithoutGrass());

    stateManagerSetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, g_occlusion);
    drawPass(effect, full ? "OpenBF2GtaoFull" : "OpenBF2GtaoHalf");

    EngineTexture* const scene = postProductionPassSource();
    if (isFullSize(scene, view))
    {
        setValue(effect, "TEXLAYER1", scene);
        setValue(effect, "TEXLAYER2", g_occlusion);
        setValue(effect, "TEXLAYER3", g_texture);
        drawPass(effect, "OpenBF2GtaoApply");
        postProductionPassDone();
    }
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3" })
        setValue(effect, texture, 0);                                         // the effect keeps no reference, so the textures can be freed
}

bool enhancedDrawBounceLight()
{
    static FailedWidth failedWidth;
    float real[geom::kRealSurfaceFloats];
    if (!g_raShaderConstants || !bounceWanted(real))
        return false;
    Effect* const effect = g_bounceFile.get("shaders/openbf2_bounce.fx", "shaders/openbf2_bounce");
    ViewValues view;
    FogValues fog;
    if (!effect || !readView(view) || !readFog(view, fog))
        return false;
    prepareNoGrass(effect, view);
    const unsigned int width = (view.width + 1u) / 2u, height = (view.height + 1u) / 2u;
    if (g_bounce[0] && (g_bounce[0]->width != width || g_bounce[0]->height != height))
        releaseBounceTargets();
    if (!g_bounce[0])
    {
        if (failedWidth.is(width))
            return false;
        g_bounce[0] = createTarget(width, height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        g_bounce[1] = createTarget(width, height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        g_bounce[2] = createTarget(view.width, view.height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        g_bounce[3] = createTarget(width, height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        const bool made = g_bounce[0] && g_bounce[1] && g_bounce[2] && g_bounce[3];
        failedWidth.set(made ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] bounce light targets %ux%u %s", width, height, made ? "created" : "FAILED, the contact shadow is drawn instead");
        if (!made)
        {
            releaseBounceTargets();
            return false;
        }
    }
    const float size[4] = { view.params[0], view.params[1], 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height) };
    const float sky[4] = { real[4], real[5], real[6], real[3] * (std::min)((std::max)(::bf2gfx11::enhanced::get().bounceLightStrength.load(std::memory_order_relaxed), 0.0f), 1.0f) };

    const EnhancedTimed timed(PassBounceLight);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return false;
    setFog(effect, fog);
    setValue(effect, "FOGVSIZE", size);
    setValue(effect, "BOUNCESKY", sky);
    const float sunLight[4] = { real[0], real[1], real[2], 1.0f };             // on a surface that looks at it: the shadow of smoke takes a part of it
    setValue(effect, "BOUNCESUN", sunLight);
    float map[geom::kBouncePlaceFloats];
    const bool walls = switchedOn(::bf2gfx11::enhanced::get().objectLight) && geom::enhancedObjectBounce() > 0.0f;
    const bool file = geom::enhancedBounceMap(map) != 0;
    // x: the shaders of the world have that light already, y: contrast / 2.2 (realLightContrast), z: the light maps of the walls have the near light too, w: draw 4 gets the depth without the grass in TEXLAYER6
    const float known[4] = { file ? 1.0f : 0.0f, real[9], walls && file ? 1.0f : 0.0f, 1.0f };
    setValue(effect, "BOUNCEKNOWN", known);
    // The vehicles near the camera, for the shade on the ground under them, and how clear the sky is.
    const float* const camera = rendererGetRenderView()->getViewMatrixPtr()->m + 12;
    float vehicles[geom::kVehicleShadeFloats], parts[geom::kVehiclePartFloats];
    const unsigned int many = geom::enhancedVehicleShades({ camera[0], camera[1], camera[2] }, vehicles, parts);
    const float count[4] = { static_cast<float>(many), (std::min)((std::max)(::bf2gfx11::enhanced::get().vehicleShade.load(std::memory_order_relaxed), 0.0f), 1.0f), real[27], real[15] };
    setValue(effect, "VEHICLESHADE", vehicles);
    setValue(effect, "VEHICLEPARTS", parts);
    setValue(effect, "VEHICLECOUNT", count);
    SmokeBalls balls;
    setSmoke(effect, camera, ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeShade), geom::kSmokeShades, &balls);      // smoke and dust between the ground and the sun
    float pattern[4];
    framePattern(pattern);
    pattern[3] = geom::enhancedSunMapWhole() ? 1.0f : 0.0f;       // sunMap and thingShadows draw the shadows of all solid things
    setValue(effect, "BOUNCETIME", pattern);
    const unsigned int detail = detailOf(::bf2gfx11::enhanced::get().bounceDetail);
    static const float kPlaces[4] = { 3.0f, 5.0f, 8.0f, 12.0f };                // to each side of the pixel
    const float places[4] = { kPlaces[detail], detail > 2u ? 1.0f : 0.0f, 0.0f, 0.0f };
    setValue(effect, "BOUNCEDETAIL", places);
    EngineTexture* const ground = depthWithoutGrass();
    EngineTexture* const forSun = ::bf2gfx11::enhanced::get().grassShade.load(std::memory_order_relaxed) > 0 ? g_texture : ground;
    setValue(effect, "TEXLAYER0", ground);
    setValue(effect, "TEXLAYER1", scene);
    geom::lightManagerSetRenderTargetTexture(0, g_bounce[0]);
    drawPass(effect, "OpenBF2BouncePrepare");
    setValue(effect, "TEXLAYER2", g_bounce[0]);
    geom::lightManagerSetRenderTargetTexture(0, g_bounce[1]);
    { const EnhancedTimed part(PassBounceFind); drawPass(effect, "OpenBF2BounceLight"); }
    setValue(effect, "TEXLAYER3", g_bounce[1]);
    geom::lightManagerSetRenderTargetTexture(0, g_bounce[3]);
    { const EnhancedTimed part(PassBounceSmooth); drawPass(effect, "OpenBF2BounceSmooth"); }
    setValue(effect, "TEXLAYER3", g_bounce[3]);
    setValue(effect, "TEXLAYER0", forSun);
    setValue(effect, "TEXLAYER6", ground);
    // With the pictures of the sun this draw looks for grass only: what one depth has and the other one has not. The same depth twice = the sun is free everywhere (streets without grass, or grassShade 0).
    // bounceDetail 0: grass has no shade here either.
    const bool sunDrawn = pattern[3] < 0.5f || (forSun != ground && detail > 0u) || !effectHasTechnique(effect, "OpenBF2BounceApplyOpen");      // no such technique: the zip is older than the program
    // Which vehicles, clouds and blades of grass can matter in each square of the picture (switch compute). Without the answer the two draws below ask all of them, for the same picture.
    EngineTexture* tiles;
    {
        const EnhancedTimed part(PassBounceTiles);
        tiles = findTiles(view, fog, ground, { vehicles, many, balls.place, balls.count, sunDrawn && pattern[3] > 0.5f && forSun == g_texture });
    }
    const float tileSize[4] = { tiles ? 1.0f / static_cast<float>(tiles->width) : 0.0f, tiles ? 1.0f / static_cast<float>(tiles->height) : 0.0f, 0.0f, 0.0f };
    setValue(effect, "BOUNCETILES", tileSize);
    setValue(effect, "TEXLAYER7", tiles);
    if (sunDrawn)
    {
        const EnhancedTimed part(PassBounceSun);
        geom::lightManagerSetRenderTargetTexture(0, g_bounce[2]);
        drawPass(effect, "OpenBF2BounceSun");
    }
    setValue(effect, "TEXLAYER0", ground);
    setValue(effect, "TEXLAYER4", g_bounce[2]);
    setValue(effect, "TEXLAYER5", g_texture);
    setValue(effect, "TEXLAYER6", forSun);
    postProductionPassSelect();
    { const EnhancedTimed part(PassBounceApply); drawPass(effect, sunDrawn ? "OpenBF2BounceApply" : "OpenBF2BounceApplyOpen"); }
    postProductionPassDone();
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3", "TEXLAYER4", "TEXLAYER5", "TEXLAYER6", "TEXLAYER7" })
        setValue(effect, texture, 0);                                         // the effect keeps no reference, so the textures can be freed
    return true;
}

void enhancedDrawSunHaze()
{
    static OptionalEffect file;
    if (!g_texture || !g_raShaderConstants || !switchedOn(::bf2gfx11::enhanced::get().sunHaze) || enhancedFogOwnsGlow())
        return;
    Effect* const effect = file.get("shaders/openbf2_sunhaze.fx", "shaders/openbf2_sunhaze");
    ViewValues view;
    FogValues fog;
    if (!effect || !readView(view) || !readFog(view, fog))
        return;

    const EnhancedTimed timed(PassSunHaze);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    setFog(effect, fog);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    drawPass(effect, "OpenBF2SunHaze");
    postProductionPassDone();
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

void enhancedDrawVolumetricFog()
{
    static OptionalEffect file;
    static FailedWidth failedWidth;
    if (!g_texture || !g_raShaderConstants || !switchedOn(::bf2gfx11::enhanced::get().volumetricFog))
        return;
    Effect* const effect = file.get("shaders/openbf2_fogvolume.fx", "shaders/openbf2_fogvolume");
    ViewValues view;
    FogValues fog;
    if (!effect || !readView(view) || !readFog(view, fog))
        return;
    const unsigned int width = (view.width + 1u) / 2u, height = (view.height + 1u) / 2u;
    if (g_fog[0] && (g_fog[0]->width != width || g_fog[0]->height != height))
        releaseFogTargets();
    if (!g_fog[0])
    {
        if (failedWidth.is(width))
            return;
        g_fog[0] = createTarget(width, height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        g_fog[1] = createTarget(width, height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        g_fog[2] = createTarget(width, height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        const bool made = g_fog[0] && g_fog[1] && g_fog[2] && makeFogNumbers();
        failedWidth.set(made ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] volumetric fog targets %ux%u %s", width, height, made ? "created" : "FAILED");
        if (!made)
        {
            releaseFogTargets();
            return;
        }
    }
    const float size[4] = { view.params[0], view.params[1], 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height) };
    // Seconds that the beams have wandered. Client only and only a picture. Starts again after 64000 s: at the speeds in the shader that is a whole number of noise periods, so nothing jumps.
    static const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const float* const c = rendererGetRenderView()->getViewMatrixPtr()->m;
    const float camera[4] = { c[12], c[13], c[14], static_cast<float>(std::fmod(seconds, 64000.0)) };

    const EnhancedTimed timed(PassFog);
    const SceneBracket bracket;
    setFog(effect, fog);
    setValue(effect, "FOGVSIZE", size);
    setValue(effect, "FOGVCAMERA", camera);
    // Read by the version for "2026 realistic" only: the light of the fog on this map (OpenBF2_FogLight.hlsli), and where the sun reaches the ground.
    float light[16], extent = 0.0f;
    geom::enhancedRealFog(light);
    EngineTexture* const shade = geom::enhancedTierRealism() != 0 ? geom::enhancedGroundShade(extent) : 0;
    float pattern[4];
    framePattern(pattern);
    const float rays = switchedOn(::bf2gfx11::enhanced::get().godRays) ? 2.0f : 0.0f;
    const float ground[4] = { shade ? 0.5f / extent : 0.0f, shade ? 1.0f : 0.0f, pattern[0], pattern[2] + rays };       // metres to a part of the map, 1 = there is a map, then where this frame reads
    setValue(effect, "FOGVSUN", light);
    setValue(effect, "FOGVREST0", light + 4);
    setValue(effect, "FOGVREST5", light + 8);
    setValue(effect, "FOGVREST20", light + 12);
    setValue(effect, "FOGVGROUND", ground);
    static const float kSteps[4] = { 0.4f, 0.65f, 1.0f, 2.0f };                  // share of the usual steps
    const float steps[4] = { kSteps[detailOf(::bf2gfx11::enhanced::get().fogDetail)], 0.0f, 0.0f, 0.0f };
    setValue(effect, "FOGVDETAIL", steps);
    // Under clouds there is no sun to stop, as for the shadow on the ground.
    float real[geom::kRealSurfaceFloats];
    const float clearSky = geom::enhancedRealSurfaces(real) && real[15] > 0.5f ? real[27] : 1.0f;
    setSmoke(effect, camera, ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeAir) * clearSky, kSmokeRays);
    setValue(effect, "TEXLAYER4", shade);
    float map[8];
    EngineTexture* const sunShade = geom::enhancedSunShade(map);                // ray traced shade of this level, when there is a file
    setValue(effect, "SUNSHADEPLACE", map);
    setValue(effect, "SUNSHADESIZE", map + 4);
    setValue(effect, "TEXLAYER5", sunShade);
    setValue(effect, "TEXLAYER6", g_fogNumbers);
    setValue(effect, "TEXLAYER0", g_texture);
    stateManagerSetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, g_fog[0]);
    { const EnhancedTimed part(PassFogFind); drawPass(effect, "OpenBF2FogDepth"); }
    setValue(effect, "TEXLAYER2", g_fog[0]);
    geom::lightManagerSetRenderTargetTexture(0, g_fog[1]);
    { const EnhancedTimed part(PassFogLight); drawPass(effect, "OpenBF2FogLight"); }
    setValue(effect, "TEXLAYER3", g_fog[1]);
    geom::lightManagerSetRenderTargetTexture(0, g_fog[2]);
    { const EnhancedTimed part(PassFogSmooth); drawPass(effect, "OpenBF2FogSmooth"); }

    EngineTexture* const scene = postProductionPassSource();
    if (isFullSize(scene, view))
    {
        setValue(effect, "TEXLAYER1", scene);
        setValue(effect, "TEXLAYER3", g_fog[2]);
        { const EnhancedTimed part(PassFogApply); drawPass(effect, "OpenBF2FogApply"); }
        postProductionPassDone();
    }
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3", "TEXLAYER4", "TEXLAYER5", "TEXLAYER6" })
        setValue(effect, texture, 0);                                         // the effect keeps no reference, so the textures can be freed
}

void enhancedDrawWorldEnd()
{
    if (!postProductionPictureElsewhere())
        return;
    const EnhancedTimed timed(PassCopy);
    const SceneBracket bracket;
    postProductionPictureSettle();
}

namespace {
void mirrorRows(float out[12])
{
    const float* const m = rendererGetRenderView()->getViewProjectionMatrixPtr()->m;       // row vectors: the rows for column vectors are its columns
    const int rows[3] = { 0, 1, 3 };
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c)
            out[4 * r + c] = m[4 * c + rows[r]];
}
}

void enhancedDrawWaterSource()
{
    static FailedWidth failedWidth;
    prepareGround();
    if (!g_texture || (!waterPictureWanted() && (g_lens.now || !streetWanted())))
        return;
    MirrorPicture& picture = g_mirror[g_mirrorNow];
    Effect* const effect = g_sourceFile.get("shaders/openbf2_watersource.fx", "shaders/openbf2_watersource");
    EngineTexture* const scene = rendererPostSceneTexture();
    ViewValues view;
    if (!effect || !readView(view) || !isFullSize(scene, view))
        return;
    const unsigned int width = (view.width + 1u) / 2u, height = (view.height + 1u) / 2u;
    if (picture.texture && (picture.texture->width != width || picture.texture->height != height))
        return;                                // the shaders of this view may hold it: enhancedSceneDepthBeginFrame frees it
    if (!picture.texture)
    {
        if (failedWidth.is(width))
            return;
        picture.texture = createTarget(width, height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        failedWidth.set(picture.texture ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] picture for mirrors %ux%u %s", width, height, picture.texture ? "created" : "FAILED");
        if (!picture.texture)
            return;
    }
    const EnhancedTimed timed(PassWaterSource);
    drawSource(effect, scene, picture.texture, view);
    mirrorRows(picture.rows);
    picture.stage = g_stage.load(std::memory_order_relaxed);
}

IDirect3DBaseTexture9* enhancedWaterSource(float values[16])
{
    ViewValues view;
    const EngineTexture* const map = g_mirror[g_mirrorNow].texture;
    if (!g_texture || !map || !waterPictureWanted() || !readView(view) || map->width != (view.width + 1u) / 2u || map->height != (view.height + 1u) / 2u)
        return 0;
    mirrorRows(values);
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    values[12] = switchedOn(on.waterMirror) ? on.waterMirrorStrength.load(std::memory_order_relaxed) : 0.0f;
    values[13] = static_cast<float>(map->width);
    values[14] = static_cast<float>(map->height);
    values[15] = switchedOn(on.waterDepthColor) ? 1.0f : 0.0f;
    return map->baseTexture;
}

IDirect3DBaseTexture9* enhancedStreetSource(float (&values)[28])
{
    const MirrorPicture& picture = g_mirror[g_mirrorNow ^ 1u];
    ViewValues view;
    // A small picture (camera screen, spawn map) between two frames is normal. After a longer stop the picture is old.
    if (!g_texture || !picture.texture || !picture.stage || !streetWanted() || g_stage.load(std::memory_order_relaxed) - picture.stage > 4u || !readView(view))
        return 0;
    FogValues fog;
    if (!readFog(view, fog)) return 0;
    std::copy(picture.rows, picture.rows + 12, values);
    std::copy(fog.range, fog.range + 4, values + 16);        // the picture holds the fog of the map
    std::copy(fog.color, fog.color + 4, values + 20);
    values[12] = thingsMirror() ? (std::min)(::bf2gfx11::enhanced::get().streetMirror.load(std::memory_order_relaxed), 1.0f) : 0.0f;
    values[13] = static_cast<float>(picture.texture->width);
    values[14] = static_cast<float>(picture.texture->height);
    values[24] = 2.0f - static_cast<float>(detailOf(::bf2gfx11::enhanced::get().mirrorDetail));      // below 0 = finer
    values[15] = contactWanted() ? (std::min)(::bf2gfx11::enhanced::get().lampContact.load(std::memory_order_relaxed), 1.0f) : 0.0f;
    return picture.texture->baseTexture;
}

void enhancedNoteOwnView()
{
    const unsigned int stage = g_stage.load(std::memory_order_relaxed);
    if (g_ownViewStage.load(std::memory_order_relaxed) != stage)
        g_ownViewStage.store(stage, std::memory_order_relaxed);
}

void enhancedKeepHandDepth()
{
    static OptionalEffect file;
    static FailedWidth failedWidth;
    if (g_lens.now || !g_texture || !handWanted())
        return;
    // A weapon has a view of its own, a cockpit has that of the world. The mesh may be handed over a few stages before it is drawn here.
    const unsigned int stage = g_stage.load(std::memory_order_relaxed);
    IRenderView* const own = stage - g_ownViewStage.load(std::memory_order_relaxed) <= 4u ? rendererGetRenderView2() : 0;
    ViewValues view;
    Effect* const effect = file.get("shaders/openbf2_handdepth.fx", "shaders/openbf2_handdepth");
    if (!effect || !readView(view))
        return;
    const float* const p = (own ? own : rendererGetRenderView())->getProjectionMatrixPtr()->m;
    if (!(p[0] > 0.0f) || !(p[5] > 0.0f) || !(p[11] > 0.5f))
        return;
    const unsigned int step = handStep(view.height), width = (view.width + step - 1u) / step, height = (view.height + step - 1u) / step;
    if (g_hand && (g_hand->width != width || g_hand->height != height))
        return;                                // the shaders of this view may hold it: enhancedSceneDepthBeginFrame frees it
    if (!g_hand)
    {
        if (failedWidth.is(width))
            return;
        g_hand = createTarget(width, height, D3DFMT_R32F, D3DUSAGE_RENDERTARGET);
        failedWidth.set(g_hand ? 0u : width);
        ::renddx9abi::logf("[enhanced depth] distances of the weapon %ux%u %s", width, height, g_hand ? "created" : "FAILED");
        if (!g_hand)
            return;
    }
    const float values[4] = { p[10], p[14], step > 1u ? view.params[0] : 0.0f, step > 1u ? view.params[1] : 0.0f };

    const EnhancedTimed timed(PassHandDepth);
    const SceneBracket bracket;
    stateManagerSetDepthStencilSurface(0);
    geom::lightManagerSetRenderTargetTexture(0, g_hand);
    setValue(effect, "HANDSIZE", values);
    setValue(effect, "TEXLAYER0", g_texture);
    drawPass(effect, "OpenBF2HandDepth");
    setValue(effect, "TEXLAYER0", 0);
    g_handView[0] = 1.0f / p[0];
    g_handView[1] = 1.0f / p[5];
    g_handStage = stage;
    g_handThen = g_handNow;                    // of the camera that this frame was drawn with
}

namespace {

// Of two places with three axes of length 1 (rows: right, up, forward, place): out = the first one as seen from the second one.
void seenFrom(const double (&a)[16], const double (&b)[16], double (&out)[16])
{
    for (int row = 0; row < 4; ++row)
    {
        double way[3];
        for (int i = 0; i < 3; ++i) way[i] = a[row * 4 + i] - (row == 3 ? b[12 + i] : 0.0);
        for (int axis = 0; axis < 3; ++axis) out[row * 4 + axis] = way[0] * b[axis * 4] + way[1] * b[axis * 4 + 1] + way[2] * b[axis * 4 + 2];
        out[row * 4 + 3] = row == 3 ? 1.0 : 0.0;
    }
}

// Rows that take a place in front of the camera of now to its place in front of the camera of the picture: from the camera to the seat, and back with camera and seat of then.
void handWay(const HandPose& now, const HandPose& then, float* rows)
{
    double cameraNow[16], seatNow[16], cameraThen[16], seatThen[16], local[16], old[16];
    std::copy(now.camera, now.camera + 16, cameraNow);
    std::copy(now.seat, now.seat + 16, seatNow);
    std::copy(then.camera, then.camera + 16, cameraThen);
    std::copy(then.seat, then.seat + 16, seatThen);
    seenFrom(cameraNow, seatNow, local);       // the camera of now in the seat
    seenFrom(cameraThen, seatThen, old);       // the camera of then in the seat
    double way[16];
    seenFrom(local, old, way);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) rows[i * 4 + j] = static_cast<float>(way[j * 4 + i]);
}

} // namespace

void enhancedDrawSightBlur(bool afterGlass)
{
    static OptionalEffect file;
    static std::chrono::steady_clock::time_point last, noted;
    static unsigned int lastTick = 0, keptStage = 0;
    static float level = 0.0f, follow = 1.0f;  // level 0..1: how far the weapon is up at the eye
    if (g_lens.now || !g_texture || !sightWanted())
        return;
    const unsigned int stage = g_stage.load(std::memory_order_relaxed);
    if (afterGlass && keptStage != stage)
        return;
    if (!afterGlass)
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        const float seconds = std::chrono::duration<float>(now - last).count();
        last = now;
        const unsigned int tick = enhancedfx::sightTick();     // the game counts on while the player aims
        if (tick != lastTick)
            noted = now;
        lastTick = tick;
        const bool aims = std::chrono::duration<float>(now - noted).count() < 0.1f;
        follow = level > 0.0f ? 1.0f - std::exp(-seconds / 0.08f) : 1.0f;       // the first frame has nothing older
        level = seconds > 0.5f ? 0.0f : aims ? (std::min)(level + seconds * 6.0f, 1.0f) : (std::max)(level - seconds * 8.0f, 0.0f);
    }
    const bool flat = afterGlass || enhancedfx::sightFlat();
    if (!(level > 0.0f) || g_sightFailed)
        return;
    IRenderView* const own = stage - g_ownViewStage.load(std::memory_order_relaxed) <= 4u ? rendererGetRenderView2() : 0;
    ViewValues view;
    Effect* const effect = file.get("shaders/openbf2_sightblur.fx", "shaders/openbf2_sightblur");
    if (!effect || !readView(view))
        return;
    if (flat && view.params[3] < 0.417f)       // the picture of a scope that magnifies: its lines must stay sharp (the same limit as in enhancedDrawDepthOfField)
        return;
    const float* const p = (own ? own : rendererGetRenderView())->getProjectionMatrixPtr()->m;
    if (!(p[5] > 0.0f) || !(p[11] > 0.5f))
        return;
    // The pupil of an eye by day is 2 to 4 mm wide. A point at 1/z has a spot of pupil * |1/z - 1/focus| (tangent of the angle), and p[5] / 2 * height turns that into pixels.
    const float height = static_cast<float>(view.height), strength = (std::min)(::bf2gfx11::enhanced::get().sightBlur.load(std::memory_order_relaxed), 2.0f);
    const float pupil = 0.004f, most = 16.0f * strength * height / 1080.0f;
    const float values[4] = { flat ? 0.0f : p[10], flat ? 0.0f : p[14], 0.5f * pupil * 0.5f * p[5] * height * strength * level, most };
    const float size[4] = { view.params[0], view.params[1], static_cast<float>(view.width) / height, follow };

    const EnhancedTimed timed(PassDepthOfField);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionEnhancedSceneCopy();             // leaves the scene target selected
    if (!isFullSize(scene, view))
        return;
    if (g_sightWorld && (!flat || g_sightWorld->width != view.width || g_sightWorld->height != view.height || g_sightWorld->format != scene->format))
        textureReleaseRef(g_sightWorld);
    if (flat ? !g_sightWorld : !g_sight[0] || !g_sight[1])
    {
        if (flat)
            g_sightWorld = createTarget(view.width, view.height, static_cast<D3DFORMAT>(scene->format), D3DUSAGE_RENDERTARGET);
        else
            for (EngineTexture*& t : g_sight)
                if (!t) t = createTarget(1, 1, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        g_sightFailed = flat ? !g_sightWorld : !g_sight[0] || !g_sight[1];
        ::renddx9abi::logf("[enhanced depth] %s of the sight %s", flat ? "picture without the flat view" : "focus", g_sightFailed ? "FAILED" : "created");
        if (g_sightFailed)
            return;
    }
    IDirect3DSurface9* const target = stateManagerGetRenderTarget(0);
    target->AddRef();
    stateManagerSetDepthStencilSurface(0);
    setValue(effect, "SIGHTVIEW", values);
    setValue(effect, "SIGHTSIZE", size);
    setValue(effect, "TEXLAYER1", scene);
    if (!flat)
    {
        setValue(effect, "TEXLAYER0", g_texture);
        setValue(effect, "TEXLAYER2", g_sight[0]);
        geom::lightManagerSetRenderTargetTexture(0, g_sight[1]);
        drawPass(effect, "OpenBF2SightFocus");
        std::swap(g_sight[0], g_sight[1]);
        setValue(effect, "TEXLAYER2", g_sight[0]);
    }
    else if (!afterGlass)
    {
        geom::lightManagerSetRenderTargetTexture(0, g_sightWorld);
        drawPass(effect, "OpenBF2SightKeep");
        keptStage = stage;
    }
    else
        setValue(effect, "TEXLAYER0", g_sightWorld);
    stateManagerSetRenderTarget(0, target);
    target->Release();
    if (!flat || afterGlass)
        drawPass(effect, "OpenBF2SightBlur");
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2" })
        setValue(effect, texture, 0);
}

#include "EnhancedSightGlass.inl"
#include "EnhancedAir.inl"

IDirect3DBaseTexture9* enhancedHandDepth(float values[16])
{
    if (handWanted())
    {
        const float* const camera = rendererGetRenderView()->getViewMatrixPtr()->m;
        std::copy(camera, camera + 16, g_handNow.camera);
        if (!geom::lightManagerOwnSeat(g_handNow.seat, g_handNow.sitsIn))
            g_handNow.sitsIn = 0;
    }
    // A small picture (camera screen, spawn map) between two frames is normal. After a longer stop the picture is old.
    if (!g_hand || !g_handStage || !handWanted() || g_stage.load(std::memory_order_relaxed) - g_handStage > 4u)
        return 0;
    values[0] = g_handView[0];
    values[1] = g_handView[1];
    values[2] = (std::min)(::bf2gfx11::enhanced::get().handShade.load(std::memory_order_relaxed), 1.0f);
    values[3] = 1.0f / static_cast<float>(g_hand->height);
    std::fill(values + 4, values + 16, 0.0f);
    values[4] = values[9] = values[14] = 1.0f;
    if (g_handNow.sitsIn && g_handNow.sitsIn == g_handThen.sitsIn)
        handWay(g_handNow, g_handThen, values + 4);
    return g_hand->baseTexture;
}

void enhancedJitterBegin()
{
    TemporalState& state = g_temporalState;
    if (g_lens.now)
        return;
    state.shifted = state.kept = state.drawn = false;
    ViewValues view;
    if (!g_texture || !g_raShaderConstants || !::bf2gfx11::enhanced::temporalOn() || !temporalEffect() || !readView(view) || state.failedWidth == view.width)
        return;
    ++state.frame;                                                                      // not before: a camera screen in between is no frame of this picture
    // Eight places inside the pixel, spread evenly. A smaller world needs more, so that each pixel of the screen gets its own: 18 for two thirds of the width.
    const unsigned int places = static_cast<unsigned int>(static_cast<float>(kShiftPlaces) * (g_world.now ? g_world.stretch * g_world.stretch : 1.0f) + 0.5f);
    const unsigned int step = static_cast<unsigned int>(state.frame % places) + 1u;
    state.shift[0] = halton(step, 2u) - 0.5f;
    state.shift[1] = halton(step, 3u) - 0.5f;
    state.shifted = true;
    setJitter(state.shift[0], state.shift[1]);
    float pattern[4];
    framePattern(pattern);
    geom::enhancedTexturesAirPattern(pattern[0], pattern[1], view.width, view.height);
}

void enhancedJitterPause()
{
    if (g_temporalState.shifted)
        setJitter(0.0f, 0.0f);
}

void enhancedJitterResume()
{
    if (g_temporalState.shifted)
        setJitter(g_temporalState.shift[0], g_temporalState.shift[1]);
}

void enhancedJitterEnd()
{
    enhancedJitterPause();
}

bool enhancedTemporalDrawn()
{
    return g_temporalState.drawn;
}

void enhancedKeepWorldDepth()
{
    TemporalState& state = g_temporalState;
    Effect* const effect = state.shifted && !g_lens.now ? temporalEffect() : 0;
    ViewValues view;
    if (!effect || !g_texture || !readView(view))
        return;
    if (g_worldDepth && (g_worldDepth->width != view.width || g_worldDepth->height != view.height))
        releaseTemporalTargets(true);                                         // all of them: enhancedDrawTemporal counts on one size
    if (!g_worldDepth)
    {
        g_worldDepth = createTarget(view.width, view.height, D3DFMT_R32F, D3DUSAGE_RENDERTARGET);
        ::renddx9abi::logf("[enhanced depth] kept world depth %ux%u %s", view.width, view.height, g_worldDepth ? "created" : "FAILED, the edges stay as they are");
        if (!g_worldDepth)
        {
            state.failedWidth = view.width;
            return;
        }
    }
    const SceneBracket bracket;
    stateManagerSetDepthStencilSurface(0);
    setValue(effect, "TEXLAYER0", g_texture);
    geom::lightManagerSetRenderTargetTexture(0, g_worldDepth);
    drawPass(effect, "OpenBF2TaaKeepDepth");
    setValue(effect, "TEXLAYER0", 0);
    state.kept = true;
}

namespace {

// The weapon in the hands may have a field of view of its own (as in enhancedKeepHandDepth). 0 = it has that of the world.
IRenderView* handView()
{
    return g_stage.load(std::memory_order_relaxed) - g_ownViewStage.load(std::memory_order_relaxed) <= 4u ? rendererGetRenderView2() : 0;
}

// openbf2.gfx.enhanced.fsr: FSR makes `fresh` from the scene and from `old`, which g_movement was found with. The caller has filled the constants of openbf2_taa.fx; `values` are the same ones for our own
// file. False: nothing was drawn. Inside the SceneBracket of drawTemporal.
struct FsrValue { const char* semantic; const float* data; };
bool drawFsr(const ViewValues& view, EngineTexture* scene, EngineTexture* old, EngineTexture* fresh, EngineTexture* whole, const FsrValue* values, unsigned int count, bool usable)
{
    Effect* const effect = fsrEffect();
    if (!effect)
        return false;
    if (g_fsrStep && (g_fsrStep->width != view.width || g_fsrStep->height != view.height))
        releaseFsrInput();
    if (!g_fsrStep)
    {
        g_fsrStep = createTarget(view.width, view.height, D3DFMT_G16R16F, D3DUSAGE_RENDERTARGET);
        g_fsrDepth = createTarget(view.width, view.height, D3DFMT_R32F, D3DUSAGE_RENDERTARGET);
        g_fsrDoubt = createTarget(view.width, view.height, D3DFMT_R16F, D3DUSAGE_RENDERTARGET);
        const bool made = g_fsrStep && g_fsrDepth && g_fsrDoubt;
        ::renddx9abi::logf("[enhanced depth] FSR input %ux%u %s", view.width, view.height, made ? "created" : "FAILED");
        if (!made)
        {
            releaseFsrTargets();
            g_temporalState.failedWidth = view.width;          // do not ask again each frame
            return false;
        }
    }
    IRenderView* const hand = handView();
    const float* const p = (hand ? hand : rendererGetRenderView())->getProjectionMatrixPtr()->m;
    const float weapon[4] = { p[10], p[14], 0.0f, 0.0f };
    for (unsigned int i = 0; i < count; ++i)
        setValue(effect, values[i].semantic, values[i].data);
    setValue(effect, "FSRWEAPON", weapon);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    setValue(effect, "TEXLAYER2", old);
    setValue(effect, "TEXLAYER3", g_movement);
    setValue(effect, "TEXLAYER4", g_worldDepth);
    geom::lightManagerSetRenderTargetTexture(0, g_fsrStep);
    // The state manager of the game has room for target 0 only: another number would write over its other fields. So the device gets these two itself.
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(renderDevice());
    flushRenderTargetsSeam();
    bool selected = true;
    EngineTexture* const more[2] = { g_fsrDepth, g_fsrDoubt };
    for (unsigned int i = 0; i < 2; ++i)
    {
        IDirect3DSurface9* surface = 0;
        selected = selected && SUCCEEDED(static_cast<IDirect3DTexture9*>(more[i]->baseTexture)->GetSurfaceLevel(0, &surface)) && SUCCEEDED(device->SetRenderTarget(i + 1, surface));
        if (surface)
            surface->Release();
    }
    if (selected)
        drawPass(effect, "OpenBF2FsrInput3");
    device->SetRenderTarget(1, 0);
    device->SetRenderTarget(2, 0);
    flushRenderTargetsSeam();

    TemporalState& state = g_temporalState;
    ::bf2gfx11::UpscaleInput input;
    input.color = scene->baseTexture;
    input.depth = g_fsrDepth->baseTexture;
    input.motion = g_fsrStep->baseTexture;
    input.mask = g_fsrDoubt->baseTexture;
    input.output = fresh->baseTexture;
    input.jitter[0] = state.shift[0];
    input.jitter[1] = state.shift[1];
    input.nearPlane = -view.m32 / view.m22;
    input.farPlane = view.m32 / (1.0f - view.m22);
    input.tangentY = view.params[3];
    input.milliseconds = usable ? std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - state.when).count() : 16.0f;
    input.sharpness = ::bf2gfx11::enhanced::get().fsrSharpness.load(std::memory_order_relaxed);
    input.builtIn = ::bf2gfx11::enhanced::get().fsr.load(std::memory_order_relaxed) == 2;
    input.reset = !usable;
    input.hdr = scene->format == D3DFMT_A16B16G16R16F;
    g_fsrUsed = true;
    const bool done = selected && ::bf2gfx11::upscale(device, input);
    if (done)
    {
        setValue(effect, "TEXLAYER2", fresh);
        geom::lightManagerSetRenderTargetTexture(0, whole);
        drawPass(effect, "OpenBF2FsrCopy");
    }
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3", "TEXLAYER4" })
        setValue(effect, texture, 0);
    return done;
}

// Puts the frames together into `whole`, the scene of full size.
void drawTemporal(EngineTexture* whole)
{
    TemporalState& state = g_temporalState;
    Effect* const effect = temporalEffect();
    ViewValues view;
    if (!g_texture || !effect || !state.kept || !g_worldDepth || !readView(view))
        return;
    const unsigned int tilesX = (view.width + 7u) / 8u, tilesY = (view.height + 7u) / 8u;
    static bool writable = false;              // g_temporal was made for a compute shader too (switch compute)
    const bool byCompute = whole->width == view.width && whole->height == view.height && computeWanted();
    if (g_temporal[0] && (writable != byCompute || g_temporal[0]->width != whole->width || g_temporal[0]->height != whole->height || g_movement->width != tilesX || g_movement->height != tilesY))
    {
        for (EngineTexture*& target : g_temporal)
            textureReleaseRef(target);
        for (EngineTexture*& target : g_steady)
            if (target)
                textureReleaseRef(target);
        textureReleaseRef(g_movement);
        state.last = 0;
        state.still = 0;
        state.failedSteady = false;
    }
    if (!g_temporal[0])
    {
        g_movement = createTarget(tilesX, tilesY, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET);
        for (EngineTexture*& target : g_temporal)
            target = createTarget(whole->width, whole->height, D3DFMT_A16B16G16R16F, D3DUSAGE_RENDERTARGET | (byCompute ? ::bf2gfx11::kUsageComputeWrite : 0u));
        writable = byCompute;
        const bool made = g_movement && g_temporal[0] && g_temporal[1];
        ::renddx9abi::logf("[enhanced depth] temporal anti-aliasing targets %ux%u %s", whole->width, whole->height, made ? "created" : "FAILED, the edges stay as they are");
        if (!made)
        {
            releaseTemporalTargets();
            state.failedWidth = view.width;
            return;
        }
    }

    // The old place of a point: from the ray of its pixel now, the step of the camera, and the axes of the camera then.
    const float* const now = rendererGetRenderView()->getViewMatrixPtr()->m;              // camera to world: rows right, up, forward, position
    const float* const then = state.axes;
    const float scale[3] = { view.params[2], view.params[3], 1.0f };
    const float shrink[3] = { 1.0f / state.tangent[0], 1.0f / state.tangent[1], 1.0f };
    float place[3][4];
    const float step[3] = { now[12] - then[12], now[13] - then[13], now[14] - then[14] };
    for (int row = 0; row < 3; ++row)
    {
        const float* const axis = then + 4 * row;
        for (int column = 0; column < 3; ++column)
            place[row][column] = scale[column] * shrink[row] * (now[4 * column] * axis[0] + now[4 * column + 1] * axis[1] + now[4 * column + 2] * axis[2]);
        place[row][3] = shrink[row] * (step[0] * axis[0] + step[1] * axis[1] + step[2] * axis[2]);
    }
    // A jump of the camera (new life, other vehicle, other seat) starts again.
    // So does a pause (menu, loading): then many stages lie between. A few small pictures between two frames are normal.
    const bool fsr = ::bf2gfx11::enhanced::fsrOn();
    const bool usable = state.last != 0 && state.byFsr == fsr && state.last + 1 == state.frame && state.stage - state.lastStage <= 8 && step[0] * step[0] + step[1] * step[1] + step[2] * step[2] < 100.0f;
    const float viewValues[4] = { view.m22, view.m32, state.shift[0], state.shift[1] };
    const float size[4] = { view.params[0], view.params[1], static_cast<float>(view.width), static_cast<float>(view.height) };
    const float finished[4] = { 1.0f / static_cast<float>(whole->width), 1.0f / static_cast<float>(whole->height), static_cast<float>(whole->width), static_cast<float>(whole->height) };
    // Still = no point of the picture moved by a twentieth of a pixel, and the camera by less than a tenth of a millimetre.
    float turned = 0.0f;
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            turned += std::fabs(place[row][column] - (row == column ? 1.0f : 0.0f));
    const bool byShader = !fsr && switchedOn(::bf2gfx11::enhanced::get().temporalAA);
    const bool still = usable && byShader && whole->width == view.width && whole->height == view.height && turned * 0.5f * static_cast<float>(view.width) < 0.05f
                    && step[0] * step[0] + step[1] * step[1] + step[2] * step[2] < 1.0e-8f && effectHasTechnique(effect, "OpenBF2TaaKeep0");      // no technique: the zip is older than the program
    if (!still)
        state.still = 0;
    else if (!g_steady[0] && !state.failedSteady)
    {
        for (EngineTexture*& target : g_steady)
            target = createTarget(view.width, view.height, D3DFMT_A8R8G8B8, D3DUSAGE_RENDERTARGET);
        state.failedSteady = !g_steady[0] || !g_steady[1];
        ::renddx9abi::logf("[enhanced depth] steady thin things %ux%u %s", view.width, view.height, state.failedSteady ? "FAILED, they flicker in a still view" : "created");
        if (state.failedSteady)
            for (EngineTexture*& target : g_steady)
                if (target)
                    textureReleaseRef(target);
    }
    const bool steady = still && !state.failedSteady;
    const unsigned int turn = static_cast<unsigned int>(state.frame % kShiftPlaces);
    const float use[4] = { usable ? 1.0f : 0.0f, steady && state.still >= kShiftPlaces ? 1.0f : 0.0f, static_cast<float>(turn), 0.0f };
    const float tiles[4] = { 1.0f / static_cast<float>(tilesX), 1.0f / static_cast<float>(tilesY), static_cast<float>(tilesX), static_cast<float>(tilesY) };
    float fogRange[4], fogColor[4];
    raShaderConstantsGetFog(fogRange, fogColor);

    const EnhancedTimed timed(PassTemporal);
    const SceneBracket bracket;
    EngineTexture* const scene = rendererPostSceneTexture();                  // nothing is drawn into it before the last draw, which reads only the finished picture
    if (!isFullSize(scene, view))
    {
        state.failedWidth = view.width;
        return;
    }
    stateManagerSetDepthStencilSurface(0);
    EngineTexture* const old = g_temporal[state.newest];
    EngineTexture* const fresh = g_temporal[state.newest ^ 1u];
    setValue(effect, "TAAX", place[0]);
    setValue(effect, "TAAY", place[1]);
    setValue(effect, "TAAZ", place[2]);
    setValue(effect, "TAAVIEW", viewValues);
    setValue(effect, "TAASIZE", size);
    setValue(effect, "TAAOUT", finished);
    setValue(effect, "TAAUSE", use);
    setValue(effect, "TAATILES", tiles);
    static const float kNoDisc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const float* const disc = discShown() ? g_lens.disc : kNoDisc;
    setValue(effect, "TAADISC", disc);
    setValue(effect, "HAZEFOG", fogRange);
    setValue(effect, "HAZEFOGCOLOR", fogColor);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    setValue(effect, "TEXLAYER2", old);
    setValue(effect, "TEXLAYER4", g_worldDepth);
    geom::lightManagerSetRenderTargetTexture(0, g_movement);
    drawPass(effect, "OpenBF2TaaMotion");
    const FsrValue same[] = { { "TAAX", place[0] }, { "TAAY", place[1] }, { "TAAZ", place[2] }, { "TAAVIEW", viewValues }, { "TAASIZE", size }, { "TAAUSE", use }, { "TAATILES", tiles }, { "TAADISC", disc },
                              { "HAZEFOG", fogRange }, { "HAZEFOGCOLOR", fogColor } };
    const bool byFsr = fsr && drawFsr(view, scene, old, fresh, whole, same, sizeof same / sizeof same[0], usable);
    const bool drawn = !byFsr && switchedOn(::bf2gfx11::enhanced::get().temporalAA);
    if (drawn)
    {
        setValue(effect, "TEXLAYER3", g_movement);
        setValue(effect, "TEXLAYER5", steady ? g_steady[0] : 0);
        setValue(effect, "TEXLAYER6", steady ? g_steady[1] : 0);
        EngineTexture* const read[7] = { g_texture, scene, old, g_movement, g_worldDepth, steady ? g_steady[0] : 0, steady ? g_steady[1] : 0 };
        const float* const values[10] = { place[0], place[1], place[2], viewValues, size, use, tiles, disc, fogRange, fogColor };
        if (!byCompute || !computeResolve(view, read, values, fresh))
        {
            geom::lightManagerSetRenderTargetTexture(0, fresh);
            drawPass(effect, "OpenBF2TaaResolve");
        }
        setValue(effect, "TEXLAYER2", 0);
        setValue(effect, "TEXLAYER5", 0);
        setValue(effect, "TEXLAYER6", 0);
        if (steady)                                                           // before Apply, which draws into the scene when both have one size
        {
            static const char* const kKeep[4] = { "OpenBF2TaaKeep0", "OpenBF2TaaKeep1", "OpenBF2TaaKeep2", "OpenBF2TaaKeep3" };
            geom::lightManagerSetRenderTargetTexture(0, g_steady[turn / 4u]);
            drawPass(effect, kKeep[turn % 4u]);
            ++state.still;
        }
        geom::lightManagerSetRenderTargetTexture(0, whole);
        setValue(effect, "TEXLAYER2", fresh);
        drawPass(effect, "OpenBF2TaaApply");
    }
    for (const char* const texture : { "TEXLAYER0", "TEXLAYER1", "TEXLAYER2", "TEXLAYER3", "TEXLAYER4" })
        setValue(effect, texture, 0);                                         // the effect keeps no reference, so the textures can be freed

    if (!byFsr && !drawn)                                                  // FSR gave up and temporalAA is off: this frame keeps its shift, the next one has none
    {
        ::bf2gfx11::enhanced::upscalerReady().store(false, std::memory_order_relaxed);
        state.last = 0;
        return;
    }
    state.newest ^= 1u;
    state.last = state.frame;
    state.byFsr = byFsr;
    state.when = std::chrono::steady_clock::now();
    state.lastStage = state.stage;
    state.drawn = true;
    std::copy(now, now + 16, state.axes);
    state.tangent[0] = view.params[2];
    state.tangent[1] = view.params[3];
}

} // anonymous namespace

void enhancedDrawTemporal()
{
    if (g_lens.now)
        return;
    EngineTexture* const whole = rendererPostFullSceneTexture();
    if (whole && g_temporalState.shifted)
        drawTemporal(whole);
    g_temporalState.shifted = false;
    if (!g_world.now)
        return;
    // From here on everything has full size again: the scene target, the depth buffer and the sharpness of textures.
    EngineTexture* const smaller = g_world.scene;
    g_world.now = false;
    stateManagerSetDetailBias(0.0f);
    rendererPostSetTarget(whole);
    selectOwnDepth();
    flushRenderTargetsSeam();
    static_cast<IDirect3DDevice9*>(renderDevice())->Clear(0, 0, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
    if (!g_temporalState.drawn)
        geom::fsQuadDrawerTexturePass(0, smaller, whole, false, 0);           // no picture over time in this frame: the smaller one, stretched
}

namespace {
OptionalEffect g_hazeFile;
Effect* hazeEffect()
{
    Effect* const effect = g_hazeFile.get("shaders/openbf2_heathaze.fx", "shaders/openbf2_heathaze");
    return effect && effectHasTechnique(effect, "OpenBF2HeatHazeDepth") ? effect : 0;                 // else the zip is older than the program
}
}

bool enhancedHeatHazeHasDepth()
{
    return g_texture && airWanted() && hazeEffect();
}

bool enhancedHeatHazeValues(Effect* effect, float aspect, float seconds)
{
    static geom::HazeGpu air;                  // draw thread only
    IRenderView* const hand = handView();
    const Mat4* const handMatrix = hand ? hand->getViewProjectionMatrixPtr() : 0;
    if (geom::heatHazeConstants(air, handMatrix ? handMatrix->m : 0, handMatrix ? hand->getProjectionMatrixPtr()->m[5] : 0.0f) <= 0)
        return false;
    const float params[4] = { seconds, ::bf2gfx11::enhanced::get().heatHazeStrength.load(std::memory_order_relaxed), 0.0f, aspect };
    setValue(effect, "HAZEPARAMS", params);
    setValue(effect, "HAZEFROM", air.from);
    setValue(effect, "HAZETO", air.to);
    setValue(effect, "HAZEPOWER", air.power);
    return true;
}

void enhancedDrawHeatHaze()
{
    geom::barrelSmokePump();
    if (!enhancedHeatHazeHasDepth() || !geom::heatHazeActive())
        return;
    Effect* const effect = hazeEffect();
    ViewValues view;
    if (!readView(view))
        return;
    typedef std::chrono::steady_clock Clock;
    static const Clock::time_point start = Clock::now();
    const float seconds = static_cast<float>(std::fmod(std::chrono::duration<double>(Clock::now() - start).count(), 6.283185307179586 * 100.0));    // the waves of the shader repeat after 2 pi
    if (!enhancedHeatHazeValues(effect, static_cast<float>(view.width) / static_cast<float>(view.height), seconds))
        return;
    const float values[4] = { view.m22, view.m32, view.params[3], 0.0f };

    const EnhancedTimed timed(PassHeatHaze);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    setValue(effect, "HAZEVIEW", values);
    setValue(effect, "TEXLAYER0", scene);
    setValue(effect, "TEXLAYER1", g_texture);
    drawPass(effect, "OpenBF2HeatHazeDepth");
    postProductionPassDone();
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

namespace {
OptionalEffect g_shockFile;
Effect* shockEffect()
{
    Effect* const effect = g_shockFile.get("shaders/openbf2_shockwave.fx", "shaders/openbf2_shockwave");
    return effect && effectHasTechnique(effect, "OpenBF2ShockwaveDepth") ? effect : 0;                // else the zip is older than the program
}
bool shockValues(Effect* effect)
{
    static geom::ShockGpu waves;               // draw thread only
    if (geom::shockwaveConstants(waves) <= 0)
        return false;
    setValue(effect, "SHOCKBALL", waves.ball);
    setValue(effect, "SHOCKWAVE", waves.wave);
    setValue(effect, "SHOCKRIGHT", waves.right);
    setValue(effect, "SHOCKUP", waves.up);
    return true;
}
}

bool enhancedShockwaveHasDepth()
{
    return g_texture && shockWanted() && shockEffect();
}

bool enhancedDrawShockwaveFlat(EngineTexture* picture)
{
    Effect* const effect = shockEffect();
    const float* const p = rendererGetRenderView()->getProjectionMatrixPtr()->m;
    if (!effect || !(p[0] > 0.0f) || !(p[5] > 0.0f) || !shockValues(effect))
        return false;
    const float values[4] = { 0.0f, 0.0f, 1.0f / p[0], 1.0f / p[5] };
    const float size[4] = { 0.0f, 0.0f, ::bf2gfx11::enhanced::get().shockwaveStrength.load(std::memory_order_relaxed), 0.0f };      // this technique reads the third one only
    setValue(effect, "SHOCKVIEW", values);
    setValue(effect, "SHOCKSIZE", size);
    setValue(effect, "TEXLAYER0", picture);
    drawPass(effect, "OpenBF2Shockwave");
    setValue(effect, "TEXLAYER0", 0);
    return true;
}

void enhancedDrawShockwave()
{
    if (!enhancedShockwaveHasDepth() || !geom::shockwaveActive())
        return;
    Effect* const effect = shockEffect();
    ViewValues view;
    if (!readView(view) || !shockValues(effect))
        return;
    const float values[4] = { view.m22, view.m32, view.params[2], view.params[3] };
    const float size[4] = { view.params[0], view.params[1], ::bf2gfx11::enhanced::get().shockwaveStrength.load(std::memory_order_relaxed), 0.0f };

    const EnhancedTimed timed(PassShockwave);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    setValue(effect, "SHOCKVIEW", values);
    setValue(effect, "SHOCKSIZE", size);
    setValue(effect, "TEXLAYER0", scene);
    setValue(effect, "TEXLAYER1", g_texture);
    drawPass(effect, "OpenBF2ShockwaveDepth");
    postProductionPassDone();
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

void enhancedDrawBarrelGlow(bool own)
{
    static OptionalEffect file;
    static geom::BarrelGlowGpu metal;          // draw thread only
    if (!g_texture || !glowWanted())
        return;
    ViewValues view;
    if (!readView(view))
        return;
    IRenderView* const hand = own ? handView() : 0;
    IRenderView* const from = hand ? hand : rendererGetRenderView();
    const Mat4* const matrix = from->getViewProjectionMatrixPtr();
    const float* const p = from->getProjectionMatrixPtr()->m;
    if (!matrix || !(p[0] > 0.0f) || !(p[5] > 0.0f) || !(p[11] > 0.5f) || !geom::barrelGlowConstants(own, matrix->m, p, metal))
        return;
    Effect* const effect = file.get("shaders/openbf2_barrelglow.fx", "shaders/openbf2_barrelglow");
    if (!effect)
        return;
    const float values[4] = { p[10], p[14], 1.0f / p[0], 1.0f / p[5] };
    const float strength[4] = { ::bf2gfx11::enhanced::get().barrelGlow.load(std::memory_order_relaxed), 0.0f, 0.0f, 0.0f };

    const EnhancedTimed timed(PassHeatHaze);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    setValue(effect, "GLOWVIEW", values);
    setValue(effect, "GLOWPARAMS", strength);
    setValue(effect, "GLOWMUZZLE", metal.muzzle);
    setValue(effect, "GLOWBACK", metal.back);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    drawPass(effect, "OpenBF2BarrelGlow");
    postProductionPassDone();
    if (own)
        postProductionPictureSettle();         // the glass of the weapon is drawn into the scene target next
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

void enhancedDrawBarrelSmoke()
{
    static OptionalEffect file;
    static geom::BarrelSmokeGpu lines;         // draw thread only
    if (!g_texture || !barrelWanted())
        return;
    ViewValues view;
    if (!readView(view))
        return;
    // The weapon in the hands may have a field of view of its own (as in enhancedKeepHandDepth), and its smoke must start where its barrel is in the picture.
    const bool ownView = g_stage.load(std::memory_order_relaxed) - g_ownViewStage.load(std::memory_order_relaxed) <= 4u;
    IRenderView* const world = rendererGetRenderView();
    IRenderView* const hand = ownView ? rendererGetRenderView2() : 0;
    const Mat4* const worldMatrix = world->getViewProjectionMatrixPtr();
    const Mat4* const handMatrix = hand ? hand->getViewProjectionMatrixPtr() : 0;
    const float handScale = hand ? hand->getProjectionMatrixPtr()->m[5] : 0.0f;
    if (!worldMatrix || !geom::barrelSmokeConstants(worldMatrix->m, handMatrix && handScale > 0.0f ? handMatrix->m : 0, view.params[3], handScale > 0.0f ? 1.0f / handScale : view.params[3], lines))
        return;
    Effect* const effect = file.get("shaders/openbf2_barrelsmoke.fx", "shaders/openbf2_barrelsmoke");
    if (!effect)
        return;
    const float values[4] = { view.m22, view.m32, static_cast<float>(view.width) / static_cast<float>(view.height), ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::barrelSmoke) };
    float sun[4] = {}, shade[4] = {};
    geom::enhancedFoamLight(sun, shade);

    const EnhancedTimed timed(PassHeatHaze);   // both are drawn only for a hot barrel or a fire; no counter of its own
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionPassSource();
    if (!isFullSize(scene, view))
        return;
    setValue(effect, "BARRELVIEW", values);
    setValue(effect, "BARRELSUN", sun);
    setValue(effect, "BARRELSHADE", shade);
    setValue(effect, "BARRELPOINTS", lines.points);
    setValue(effect, "BARRELSTRENGTH", lines.strength);
    setValue(effect, "BARRELBOUNDS", lines.bounds);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    drawPass(effect, "OpenBF2BarrelSmoke");
    postProductionPassDone();
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

void enhancedDrawDepthOfField()
{
    static OptionalEffect file;
    if (g_lens.now || !g_texture || !switchedOn(::bf2gfx11::enhanced::get().dof))
        return;
    Effect* const effect = file.get("shaders/openbf2_dof.fx", "shaders/openbf2_dof");
    ViewValues view;
    if (!effect || !readView(view))
        return;
    // Not through a scope or binoculars: the player looks at far things there. [CHOSEN] tan(half the vertical field of view) under 0.417 = less than 45 degrees; on foot it is about 57.
    if (view.params[3] < 0.417f)
        return;
    const float params[4] = { view.params[0], view.params[1], view.m22, view.m32 };

    const EnhancedTimed timed(PassDepthOfField);
    const SceneBracket bracket;
    EngineTexture* const scene = postProductionEnhancedSceneCopy();             // leaves the scene target selected
    if (!isFullSize(scene, view))
        return;
    stateManagerSetDepthStencilSurface(0);
    setValue(effect, "DOFPARAMS", params);
    setValue(effect, "TEXLAYER0", g_texture);
    setValue(effect, "TEXLAYER1", scene);
    drawPass(effect, "OpenBF2Dof");
    setValue(effect, "TEXLAYER0", 0);
    setValue(effect, "TEXLAYER1", 0);
}

} } }
#endif
