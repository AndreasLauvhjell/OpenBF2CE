// [CHOSEN, not recovered] See EnhancedTextures.h (threading rule at the top).
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedTextures.h"
#include "EnhancedLens.h"
#include "EnhancedSkyPicture.h"
#include "EnhancedWake.h"
#include "EnhancedLightTiles.h"
#include "EnhancedShaderRedirect.h"
#include "WaterWind.h"
#include "EnhancedObjectBreak.h"
#include "EnhancedRealLight.h"
#include "EnhancedLampShadow.h"
#include "EnhancedAirFlow.h"
#include "EnhancedSunMap.h"
#include "EnhancedHillShade.h"
#include "EnhancedMirrors.h"
#include "EnhancedDepthLift.h"
#include "EnhancedNight.h"
#include "EnhancedHeightMaps.h"
#include "EffectFlashLights.h"   // effectPlantPushes
#include "../RendDX9/RendDX9Base.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"   // logf
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/FastParams.h"
#include "../Platform/Gfx11/d9/D9LightList.h"
#include "XpLightManager.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../RendDX9/Texture.h"
#include "../RendDX9/EnhancedDepthEffects.h"
#include "../RendMisc/IRenderer.h"
#include "../Game/Main/IVideoOptions.h"
#include "../RendMisc/IRenderView.h"
#include "../RendMisc/EnvMapSystem/EnvMapManager.h"   // the reflection map that the vehicles use now
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { extern IBase* g_Renderer; }     // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;   // ModuleGeom.cpp (same declaration as TerrainDraw.cpp)

namespace {

enum Slot { SlotLights = 0, SlotLampShadowMap = 1, SlotSun = 2, SlotParams = 3, SlotClipToWorld = 4, SlotMirrorParams = 5, SlotMirrorCube = 6, SlotSoftParams = 7, SlotSceneDepth = 8, SlotCloud = 9, SlotWind = 10, SlotSurface = 11, SlotWindPush = 12, SlotWindPushState = 13, SlotParallax = 14, SlotSoftShadow = 15, SlotWaterSource = 16, SlotWaterMirror = 17, SlotRealLight = 18, SlotFogLight = 19, SlotSwitchState = 20, SlotBounceAtlas = 21, SlotBouncePlace = 22, SlotGroundSky = 23, SlotGroundShadowMap = 24, SlotGroundShadow = 25, SlotSunMapTexture = 26, SlotSunMap = 27, SlotDepthLift = 28, SlotHandDepth = 29, SlotHandShade = 30, SlotStreetSource = 31, SlotStreetMirror = 32, SlotCloseDetail = 33, SlotWaterFoamMap = 34, SlotWaterFoam = 35, SlotGrass = 36, SlotGrassGround = 37, SlotGroundLook = 38, SlotHillMap = 39, SlotHill = 40, SlotLampShadow = 41, SlotMirrorAtlas = 42, SlotLocalMirror = 43, SlotAirMachines = 44, SlotWake = 45, SlotFarShadeMap = 46, SlotFarShade = 47, SlotSkyPicture = 48, SlotSkyPictureParams = 49, SlotCloudNumbers = 50, SlotSmokeSwitch = 51, SlotNight = 52, SlotSteepColour = 53, SlotCount };   // 0, 1, 6, 8, 16, 21, 24, 26, 29, 31, 34, 37, 39, 42, 46, 48 and 50 are textures, the rest constants
// SlotSoftParams = float4, SlotSceneDepth = the scene depth (OpenBF2_SoftSmoke.hlsli)
// SlotCloud = float4 (OpenBF2_CloudShade.hlsli), SlotWind = float4 (OpenBF2_Wind.hlsli), SlotSurface = float4 (OpenBF2_Surface.hlsli), SlotWindPush = float4[4], SlotWindPushState = float4
// SlotMirrorParams = float4 (x on flag), SlotMirrorCube = a cube texture (OpenBF2_Mirror.hlsli)
// SlotParams = float4 (x on flag, y/z view size); SlotClipToWorld = float4[3], see clipToWorldRows; both stay zero when many lights are off (the rows are also set for the cloud shadows)
const char* const kNames[SlotCount] = { "OBF2LightsTexture", "OBF2LampShadowMap", "OBF2SunDirection", "OBF2ManyLightsParams", "OBF2ClipToWorld", "OBF2MirrorParams", "OBF2MirrorCube", "OBF2SoftParams", "OBF2SceneDepth", "OBF2CloudParams", "OBF2WindParams", "OBF2SurfaceParams", "OBF2WindPush", "OBF2WindPushState", "OBF2ParallaxParams", "OBF2SoftShadowParams", "OBF2WaterSource", "OBF2WaterMirror", "OBF2RealLight", "OBF2FogLight", "OBF2SwitchState", "OBF2BounceAtlas", "OBF2BouncePlace", "OBF2GroundSky", "OBF2GroundShadowMap", "OBF2GroundShadow", "OBF2SunMapTexture", "OBF2SunMap", "OBF2DepthLift", "OBF2HandDepth", "OBF2HandShade", "OBF2StreetSource", "OBF2StreetMirror", "OBF2CloseDetail", "OBF2WaterFoamMap", "OBF2WaterFoam", "OBF2GrassParams", "OBF2GrassGround", "OBF2GroundLook", "OBF2HillShadeMap", "OBF2HillShade", "OBF2LampShadowParams", "OBF2MirrorAtlas", "OBF2LocalMirror", "OBF2AirMachines", "OBF2Wake", "OBF2FarShadeMap", "OBF2FarShade", "OBF2SkyPicture", "OBF2SkyPictureParams", "OBF2CloudNumbers", "OBF2SmokeSwitch", "OBF2Night", "OBF2SteepColour" };
constexpr int kViews = 4;   // same as the producer store (D9LightList keeps up to 4 view sizes)

// What the enhanced shaders read in the current view. `serial` changes only when a value changes, so an effect that already holds these values is left alone.
struct Values
{
    float sun[4] = { 0.0f, -1.0f, 0.0f, 0.0f };
    float params[4] = { 0, 0, 0, 0 };           // all zero = many lights off
    float rows[12] = {};
    IDirect3DBaseTexture9* lights = 0;          // borrowed from g_view, like all textures here; g_kept holds a reference on each
    float lampShadow[4] = { 0, 0, 0, 0 };       // all zero = lamps shine through walls (OpenBF2_LampShadow.hlsli)
    IDirect3DBaseTexture9* lampShadowMap = 0;   // borrowed from EnhancedLampShadow.cpp, which lets it go only in fillValues
    float mirror[4] = { 0, 0, 0, 0 };           // all zero = switch off or no map
    IDirect3DBaseTexture9* mirrorCube = 0;      // the level can free its map between two views; 0 = switch off or no map
    float soft[4] = { 0, 0, 0, 0 };             // all zero = switch off or no readable depth
    IDirect3DBaseTexture9* depth = 0;           // borrowed from EnhancedDepthEffects.cpp, which makes or frees it only just before BeginView
    float cloud[4] = { 0, 0, 0, 0 };            // all zero = no cloud shadows
    float wind[4] = { 0, 0, 0, 0 };             // all zero = the plants move as in the original game
    float push[16] = {};                        // explosions and helicopters that push the plants; reach 0 = not used
    float pushState[4] = { 0, 0, 0, 0 };
    float air[kAirFloats] = {};                 // rotors and jets near the camera (OpenBF2_Wind.hlsli); radius 0 = not used
    float surface[4] = { 0, 0, 0, 0 };          // first three zero = the highlight as without the switch `surface`, fourth = realGloss (OpenBF2_RealGloss.hlsli)
    float parallax[4] = { 0, 0, 0, 0 };         // all zero = flat walls
    float depthLift[4] = { 0, 0, 0, 0 };        // all zero = parts that lie on a wall keep the depth of the original game
    float softShadow[4] = { 0, 0, 0, 0 };       // all zero = shadow edges as in the original game
    float realLight[kRealSurfaceFloats] = {};                   // all zero = sun and sky as in the original game
    float fogLight[16] = {};                    // all zero = the water has the fog colour of the map
    float switches[4] = { 0, 0, 0, 0 };         // "2026 realistic": x = 1 the contact shadow draws the corners, y = 1 the volumetric fog draws the glow round the sun, z = 1 fire may be brighter than white
    float water[16] = {};                       // all zero = the water mirrors only the sky map
    IDirect3DBaseTexture9* waterSource = 0;     // borrowed from EnhancedDepthEffects.cpp, like the depth
    float groundSky[4] = { 0, 0, 0, 0 };        // light of the sky on open ground in the original game, for the road objects (obf2_bf2_RaShaderRoad*.fx)
    float bounce[kBouncePlaceFloats] = {};                      // all zero = no light worked out beforehand (OpenBF2_BounceMap.hlsli)
    IDirect3DBaseTexture9* bounceAtlas = 0;     // borrowed from EnhancedRealLight.cpp, which changes it only here, in fillValues
    float groundShadow[8] = {};                 // all zero = the ground has the baked shadows of the game (OpenBF2_GroundShadow.hlsli)
    IDirect3DBaseTexture9* groundShadowMap = 0; // borrowed like bounceAtlas
    float sunMap[kSunMapFloats] = {};           // all zero = no picture of the still world seen from the sun (OpenBF2_SunMap.hlsli)
    IDirect3DBaseTexture9* sunMapTexture = 0;   // borrowed from EnhancedSunMap.cpp, which lets it go only in fillValues
    float hand[4] = { 0, 0, 0, 0 };             // all zero = the weapon in your hands throws no shadow on itself (OpenBF2_HandShade.hlsli)
    IDirect3DBaseTexture9* handDepth = 0;       // borrowed from EnhancedDepthEffects.cpp, like the depth
    float street[28] = {};                      // all zero = windows, roads and metal mirror only the sky (OpenBF2_StreetMirror.hlsli)
    IDirect3DBaseTexture9* streetSource = 0;    // borrowed from EnhancedDepthEffects.cpp, like the depth
    float closeDetail[4] = { 0, 0, 0, 0 };      // all zero = near walls and the sky are as sharp as their textures (OpenBF2_CloseDetail.hlsli)
    float waterFoam[16] = {};                   // all zero = no waves on the shore (OpenBF2_WaterFoam.hlsli)
    IDirect3DBaseTexture9* waterFoamMap = 0;    // borrowed from EnhancedRealLight.cpp, like bounceAtlas
    float grass[4] = { 0, 0, 0, 0 };            // all zero = the foot of the grass keeps its own colour (obf2_bf2_Undergrowth.fx)
    IDirect3DBaseTexture9* grassGround = 0;     // borrowed from EnhancedDepthEffects.cpp, like the depth
    float groundLook[4] = { 0, 0, 0, 0 };       // all zero = the ground repeats its textures and its rock is smooth, as before (OpenBF2_GroundPattern.hlsli)
    float hill[8] = {};                         // all zero = no shade of mountains on things without a light map (OpenBF2_HillShade.hlsli)
    IDirect3DBaseTexture9* hillMap = 0;         // borrowed from EnhancedHillShade.cpp, which changes it only in fillValues
    float localMirror[kMirrorFloats] = {};      // all zero = one reflection map for the whole level (OpenBF2_LocalMirror.hlsli)
    IDirect3DBaseTexture9* mirrorAtlas = 0;     // borrowed from EnhancedMirrors.cpp, which changes it only in fillValues
    float wake[kWakeFloats] = {};               // all zero = boats leave no wake of ours (OpenBF2_WaterWake.hlsli)
    float farShade[12] = {};                    // all zero = no shade of hills and houses on plants far away (OpenBF2_FarShade.hlsli)
    IDirect3DBaseTexture9* farShadeMap = 0;     // borrowed from EnhancedRealLight.cpp, like bounceAtlas
    float skyPictureOn[4] = { 0, 0, 0, 0 };     // all zero = no picture of the sky to mirror (OpenBF2_SkyMirror.hlsli)
    IDirect3DBaseTexture9* skyPicture = 0;      // borrowed from EnhancedSkyPicture.cpp, which makes it before the world is drawn
    IDirect3DBaseTexture9* cloudNumbers = 0;    // 0 = smoke and dust without billows (OpenBF2_WheelDust.hlsli)
    float night[kNightFloats] = {};                       // all zero = day (OpenBF2_Night.hlsli)
    float steepColour[4] = { 0, 0, 0, 0 };      // all zero = the colour map of steep ground is read as on flat ground (OpenBF2_SteepColour.hlsli)
    float smokeSwitch[4] = { 0, 0, 0, 0 };      // all zero = nothing of the smoke is turned off (OpenBF2_SmokeSwitch.hlsli)
    unsigned serial = 1;
    unsigned changed[SlotCount] = {};           // the serial at which this slot got its present value (publish)
};

// Where the value of each slot lies in Values. count = number of floats, 0 = a texture.
struct Field { Slot slot; std::size_t offset; UINT count; };
#define OBF2_FLOATS(slot, member) { slot, offsetof(Values, member), static_cast<UINT>(sizeof(Values::member) / sizeof(float)) }
#define OBF2_MAP(slot, member) { slot, offsetof(Values, member), 0u }
const Field kFields[] = {
    OBF2_FLOATS(SlotSun, sun), OBF2_FLOATS(SlotParams, params), OBF2_FLOATS(SlotClipToWorld, rows), OBF2_MAP(SlotLights, lights), OBF2_MAP(SlotLampShadowMap, lampShadowMap), OBF2_FLOATS(SlotLampShadow, lampShadow),
    OBF2_FLOATS(SlotMirrorParams, mirror), OBF2_MAP(SlotMirrorCube, mirrorCube), OBF2_FLOATS(SlotSoftParams, soft), OBF2_MAP(SlotSceneDepth, depth), OBF2_FLOATS(SlotCloud, cloud),
    OBF2_FLOATS(SlotWind, wind), OBF2_FLOATS(SlotWindPush, push), OBF2_FLOATS(SlotWindPushState, pushState), OBF2_FLOATS(SlotSurface, surface), OBF2_FLOATS(SlotParallax, parallax),
    OBF2_FLOATS(SlotSoftShadow, softShadow), OBF2_FLOATS(SlotRealLight, realLight), OBF2_FLOATS(SlotFogLight, fogLight), OBF2_FLOATS(SlotSwitchState, switches), OBF2_FLOATS(SlotWaterMirror, water),
    OBF2_MAP(SlotWaterSource, waterSource), OBF2_FLOATS(SlotGroundSky, groundSky), OBF2_FLOATS(SlotBouncePlace, bounce), OBF2_MAP(SlotBounceAtlas, bounceAtlas),
    OBF2_FLOATS(SlotGroundShadow, groundShadow), OBF2_MAP(SlotGroundShadowMap, groundShadowMap),
    OBF2_MAP(SlotSunMapTexture, sunMapTexture), OBF2_FLOATS(SlotSunMap, sunMap), OBF2_FLOATS(SlotDepthLift, depthLift), OBF2_MAP(SlotHandDepth, handDepth), OBF2_FLOATS(SlotHandShade, hand),
    OBF2_MAP(SlotStreetSource, streetSource), OBF2_FLOATS(SlotStreetMirror, street), OBF2_FLOATS(SlotCloseDetail, closeDetail),
    OBF2_MAP(SlotWaterFoamMap, waterFoamMap), OBF2_FLOATS(SlotWaterFoam, waterFoam), OBF2_FLOATS(SlotGrass, grass), OBF2_MAP(SlotGrassGround, grassGround),
    OBF2_FLOATS(SlotGroundLook, groundLook), OBF2_MAP(SlotHillMap, hillMap), OBF2_FLOATS(SlotHill, hill), OBF2_MAP(SlotMirrorAtlas, mirrorAtlas), OBF2_FLOATS(SlotLocalMirror, localMirror), OBF2_FLOATS(SlotAirMachines, air), OBF2_FLOATS(SlotWake, wake),
    OBF2_MAP(SlotFarShadeMap, farShadeMap), OBF2_FLOATS(SlotFarShade, farShade), OBF2_MAP(SlotSkyPicture, skyPicture), OBF2_FLOATS(SlotSkyPictureParams, skyPictureOn),
    OBF2_MAP(SlotCloudNumbers, cloudNumbers), OBF2_FLOATS(SlotSmokeSwitch, smokeSwitch), OBF2_FLOATS(SlotNight, night), OBF2_FLOATS(SlotSteepColour, steepColour) };
#undef OBF2_FLOATS
#undef OBF2_MAP
static_assert(sizeof(kFields) / sizeof(kFields[0]) == SlotCount, "each slot has one value");
const unsigned char* valueOf(const Values& v, const Field& field) { return reinterpret_cast<const unsigned char*>(&v) + field.offset; }

struct Attached { ID3DXEffect* effect; D3DXHANDLE handle[SlotCount]; unsigned serial; UINT floats[SlotCount]; D3DXHANDLE airPattern; bf2fastparams::Api* api; bool ground; };     // floats = how many the shader file declares
struct ViewSet {            // draw thread only
    unsigned width = 0, height = 0;
    IDirect3DTexture9* lights[2] = { 0, 0 };   // of this frame and of the one before, which a drawing context can still read
    unsigned newest = 0;
    unsigned long long frameNumber = 0;
    unsigned liveSerial = 0;
    unsigned long long used = 0;   // BeginView counter, for replacing the oldest
};

std::mutex g_mutex;                       // guards g_attached (shader reload may attach/detach from another thread)
std::vector<Attached> g_attached;       // ShaderManager effects (Effect::bind), set in BeginView
// Ra effects (houses, vehicles, soldiers, leaves; made by Ra::EffectManager, hundreds of permutations): set when a queue begins with the effect, so an
// effect that is loaded but not drawn costs nothing. Entries without any of our names are kept too, so the names are looked up once per effect.
std::unordered_map<ID3DXEffect*, Attached> g_ra;
bool g_raWanted = false;                // at least one Ra effect declares one of our names
Values g_values;                        // written by the draw thread in BeginView
std::atomic<unsigned> g_serial{ 1 };    // = g_values.serial, to be read without g_mutex

// g_values as they were published, with a reference on each texture. The draw thread lets the old ones go, so a texture that its maker has freed lives as long as somebody can still set it.
struct Kept
{
    Values values;
    explicit Kept(const Values& v) : values(v) { eachMap([](IDirect3DBaseTexture9* map) { map->AddRef(); }); }
    ~Kept() { eachMap([](IDirect3DBaseTexture9* map) { map->Release(); }); }
private:
    Kept(const Kept&);
    Kept& operator=(const Kept&);
    template <class Do> void eachMap(Do what)
    {
        for (const Field& field : kFields)
            if (!field.count)
                if (IDirect3DBaseTexture9* const map = *reinterpret_cast<IDirect3DBaseTexture9* const*>(valueOf(values, field))) what(map);
    }
};
std::shared_ptr<const Kept>& g_kept = *new std::shared_ptr<const Kept>;     // of g_values, under g_mutex. Never destroyed: at the end of the process the device is gone before
std::shared_ptr<const Kept>& g_keptMain = *new std::shared_ptr<const Kept>;     // while the lens of a scope is drawn: g_kept of the main view, under g_mutex. 0 = no lens now
thread_local const Values* t_values = 0;    // a list that plays on a worker: the values of its frame (enhancedTexturesUseValues). 0 = g_values
std::atomic<unsigned> g_raAge{ 1 };     // grows when the Ra effects are released: a new effect can get the address of an old one
ViewSet g_view[kViews];
unsigned long long g_tick = 0;
::bf2gfx11::lights::Frame g_frame;      // draw thread only: the lights of the view that BeginView began. Keeps its memory
ViewSet* g_frameSet = 0;                // where they were sent to, 0 = the view has none

bool wantedLocked() { return !g_attached.empty() || g_raWanted; }     // g_attached holds only effects that declare at least one name

// Looks the names up. True when the effect declares at least one.
bool findHandles(ID3DXEffect* effect, Attached& a)
{
    a.effect = effect;
    a.serial = 0;                       // never a value of Values::serial: the first use sets everything
    bool any = false;
    for (int i = 0; i < SlotCount; ++i)
    {
        D3DXPARAMETER_DESC desc = {};
        a.handle[i] = effect->GetParameterByName(0, kNames[i]);
        a.floats[i] = a.handle[i] && SUCCEEDED(effect->GetParameterDesc(a.handle[i], &desc)) ? desc.Bytes / static_cast<UINT>(sizeof(float)) : 0u;
        any = any || a.handle[i] != 0;
    }
    a.api = 0;
    void* api = 0;
    if (SUCCEEDED(effect->QueryInterface(*reinterpret_cast<const IID*>(bf2fastparams::kIid), &api)) && api)
    {
        effect->Release();              // it lives as long as the effect
        a.api = static_cast<bf2fastparams::Api*>(api);
    }
    a.ground = effect->GetParameterByName(0, "vFarTexTiling") != 0;          // the terrain, see enhancedNightThings
    a.airPattern = effect->GetParameterByName(0, "OBF2AirPattern");          // not a slot: it changes in each frame, and then every effect would look at every slot again
    return any;
}

// Gives the effect the values that changed since it was used last. The effect sends them with its next BeginPass.
void setValues(Attached& a, const Values& v)
{
    if (a.serial == v.serial) return;
    if (a.serial > v.serial) a.serial = 0;      // it holds the values of a later frame, and `changed` does not say what was different before: everything
    for (const Field& field : kFields)
    {
        if (!a.handle[field.slot] || (a.serial != 0 && v.changed[field.slot] <= a.serial)) continue;       // serial 0 = the first use: it gets everything
        const unsigned char* const value = valueOf(v, field);
        if (field.slot == SlotNight && !a.ground)
        {
            float night[kNightFloats];
            std::memcpy(night, value, sizeof(night));
            enhancedNightThings(night);
            a.effect->SetFloatArray(a.handle[field.slot], night, (std::min)(field.count, a.floats[field.slot]));
            continue;
        }
        if (field.count)            // the effect refuses more values than its file declares. Then the shader zip is older than the program: it gets the ones that it knows
        {
            a.effect->SetFloatArray(a.handle[field.slot], reinterpret_cast<const float*>(value), (std::min)(field.count, a.floats[field.slot]));
            continue;
        }
        IDirect3DBaseTexture9* const map = *reinterpret_cast<IDirect3DBaseTexture9* const*>(value);
        if (map || field.slot != SlotLights) a.effect->SetTexture(a.handle[field.slot], map);      // also 0: the map of the last level must go
    }
    a.serial = v.serial;
}

// The rows the shaders use to get a pixel's position back from its clip position (OpenBF2_ManyLightsApply.hlsli). `m` = viewProj, row-major, column vectors.
// Only clip.x, clip.y and clip.w are used: at the camera all three are 0, so (x, y, w) = M3 * (world - camera) with M3 = rows 0, 1, 3 of `m`. Hence
//   world - camera = inverse(M3) * (x, y, w)      row i = { inverse(M3) row i, camera[i] }
// Not the full inverse(viewProj): with the near plane of 0.041 m its terms cancel at about 1e7 times the result, so 32 bit floats give a position noise as large
// as the distance between two pixels, and the normal from the screen derivatives is wrong by about 20 degrees (measured offline, note 15). This form has no such
// term, and it does not depend on the near and far plane, so it also holds for the first person weapon, which draws with planes of its own.
// False for a degenerate matrix.
bool clipToWorldRows(const float* m, float* out)
{
    const double x[3] = { m[0], m[1], m[2] }, y[3] = { m[4], m[5], m[6] }, w[3] = { m[12], m[13], m[14] };
    const auto cross = [](const double* a, const double* b, double* r) {
        r[0] = a[1] * b[2] - a[2] * b[1]; r[1] = a[2] * b[0] - a[0] * b[2]; r[2] = a[0] * b[1] - a[1] * b[0];
    };
    double yw[3], wx[3], xy[3];                 // the columns of inverse(M3), times det
    cross(y, w, yw); cross(w, x, wx); cross(x, y, xy);
    const double det = x[0] * yw[0] + x[1] * yw[1] + x[2] * yw[2];
    if (det > -1e-12 && det < 1e-12) return false;
    for (int i = 0; i < 3; ++i)
    {
        out[i * 4 + 0] = static_cast<float>(yw[i] / det);
        out[i * 4 + 1] = static_cast<float>(wx[i] / det);
        out[i * 4 + 2] = static_cast<float>(xy[i] / det);
        out[i * 4 + 3] = static_cast<float>(-(yw[i] * m[3] + wx[i] * m[7] + xy[i] * m[15]) / det);      // the camera
    }
    return true;
}

// RGBA32F, dynamic, DEFAULT pool (the DX layer has no device loss). Only the rows that hold something are sent; the shaders read no others.
bool upload(IDirect3DTexture9*& texture, const ::bf2gfx11::lights::TextureData& data)
{
    namespace L = ::bf2gfx11::lights;
    if (!texture)
    {
        IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
        if (!device || FAILED(device->CreateTexture(L::kTexWidth, L::kTexRows, 1, D3DUSAGE_DYNAMIC, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &texture, 0)))
        {
            texture = 0;
            return false;
        }
    }
    D3DLOCKED_RECT rect;
    const RECT used = { 0, 0, static_cast<LONG>(L::kTexWidth), static_cast<LONG>(data.rows) };
    if (FAILED(texture->LockRect(0, &rect, &used, D3DLOCK_DISCARD))) return false;
    for (unsigned row = 0; row < data.rows; ++row)
        std::memcpy(static_cast<unsigned char*>(rect.pBits) + size_t(row) * rect.Pitch, data.texels.data() + size_t(row) * L::kTexWidth * 4, size_t(L::kTexWidth) * 16);
    texture->UnlockRect(0);
    return true;
}

// Draw thread: the numbers for the billows in smoke and dust (OpenBF2_WheelDust.hlsli), 64 x 64, made once. x = the number of this place, y = that of the place 37 to the right and 17 down. Never 0.
IDirect3DBaseTexture9* cloudNumbers()
{
    static IDirect3DTexture9* texture = 0;
    static bool tried = false;
    if (tried) return texture;
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    if (!device) return 0;
    tried = true;
    const unsigned size = 64;
    D3DLOCKED_RECT rect;
    if (FAILED(device->CreateTexture(size, size, 1, D3DUSAGE_DYNAMIC, D3DFMT_G16R16, D3DPOOL_DEFAULT, &texture, 0)))
        texture = 0;
    else if (FAILED(texture->LockRect(0, &rect, 0, D3DLOCK_DISCARD)))
    {
        texture->Release();
        texture = 0;
    }
    if (!texture)
    {
        ::renddx9abi::logf("[enhanced] numbers for the billows in smoke: FAILED");
        return 0;
    }
    // Each of 4096 even steps once, mixed: the mean is exactly one half, so smoke hides as much as without billows (tools/gfx11/enhanced-shaders/test-cloud-cover.py).
    std::vector<std::uint16_t> steps(size * size);
    for (unsigned i = 0; i < size * size; ++i) steps[i] = static_cast<std::uint16_t>(i * 16u + 8u);
    std::uint32_t mix = 1u;
    for (unsigned i = size * size - 1u; i > 0u; --i)
    {
        mix = mix * 1664525u + 1013904223u;
        std::swap(steps[i], steps[(mix >> 16) % (i + 1u)]);
    }
    const auto number = [&steps](unsigned x, unsigned y) { return steps[(y & 63u) * 64u + (x & 63u)]; };
    for (unsigned y = 0; y < size; ++y)
    {
        std::uint16_t* out = reinterpret_cast<std::uint16_t*>(static_cast<unsigned char*>(rect.pBits) + static_cast<std::ptrdiff_t>(y) * rect.Pitch);
        for (unsigned x = 0; x < size; ++x)
        {
            *out++ = number(x, y);
            *out++ = number(x + 37u, y + 17u);
        }
    }
    texture->UnlockRect(0);
    return texture;
}

ViewSet& slotFor(unsigned width, unsigned height)
{
    ViewSet* oldest = &g_view[0];
    for (ViewSet& v : g_view)
    {
        if (v.width == width && v.height == height) return v;
        if (v.used < oldest->used) oldest = &v;
    }
    for (IDirect3DTexture9*& lights : oldest->lights)
        if (lights) { lights->Release(); lights = 0; }
    oldest->width = width; oldest->height = height; oldest->frameNumber = 0;
    return *oldest;
}

}

void enhancedTexturesAttach(ID3DXEffect* effect)
{
    if (!effect || !::bf2gfx11::active()) return;
    enhancedNoteEffect(effect, "shader manager");         // proof line: was this effect compiled from an override?
    Attached a;
    if (!findHandles(effect, a)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_attached.push_back(a);   // the values are set by the next BeginView (before any draw of the frame)
}

void enhancedTexturesDetach(ID3DXEffect* effect)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_attached.erase(std::remove_if(g_attached.begin(), g_attached.end(), [effect](const Attached& a) { return a.effect == effect; }), g_attached.end());
}

void enhancedTexturesApplyRa(ID3DXEffect* effect)
{
    if (!effect || !enhancedRaOverridesMounted()) return;     // stock shaders (also D3D9 and the 2005 zip): one atomic read
    // Most calls find an effect that this thread has already seen with these values. They take no lock: several threads can draw at the same time.
    struct Seen { ID3DXEffect* effect; unsigned serial, age; bf2fastparams::Api* api; };
    static thread_local Seen s_seen[128];
    Seen& seen = s_seen[(reinterpret_cast<std::uintptr_t>(effect) >> 4) * 2654435761u >> 9 & 127u];
    // BF2_DX_CTXEFFECT=1 (several threads draw, each with its own copy of the effect): what one copy holds says nothing about the others, so each copy knows itself which values it has (valueMark). A copy
    // that does not know it gets every value.
    static const bool s_copies = std::getenv("BF2_DX_CTXEFFECT") && std::getenv("BF2_DX_CTXEFFECT")[0] == '1';
    const unsigned age = g_raAge.load(std::memory_order_acquire);
    if (seen.effect == effect && seen.age == age && (s_copies ? (seen.api ? seen.api->valueMark() : 0u) : seen.serial) == (t_values ? t_values->serial : g_serial.load(std::memory_order_acquire))) return;
    bool firstUse = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const Values& values = t_values ? *t_values : g_values;
        std::unordered_map<ID3DXEffect*, Attached>::iterator it = g_ra.find(effect);
        if (it == g_ra.end())
        {
            Attached a;
            if (findHandles(effect, a)) g_raWanted = true;
            it = g_ra.emplace(effect, a).first;
            firstUse = true;
        }
        bf2fastparams::Api* const api = it->second.api;
        if (s_copies) it->second.serial = api ? api->valueMark() : 0;
        setValues(it->second, values);                      // compares one number when nothing is new; without our names it only stores that number
        if (s_copies && api) api->setValueMark(values.serial);
        seen.api = api;
        seen.effect = effect;
        seen.serial = values.serial;
        seen.age = age;
    }
    if (firstUse) enhancedNoteEffect(effect, "Ra");           // has a lock of its own and may read the tier file: not under g_mutex
}

std::shared_ptr<const void> enhancedTexturesValuesNow()
{
    static const bool on = [] { const char* const e = std::getenv("BF2_DX_FRAMEVALUES"); return !e || e[0] != '0'; }();
    if (!on || !enhancedRaOverridesMounted()) return std::shared_ptr<const void>();
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_keptMain && !enhancedLensThread()) return std::shared_ptr<const void>(g_keptMain, &g_keptMain->values);
    return g_kept ? std::shared_ptr<const void>(g_kept, &g_kept->values) : std::shared_ptr<const void>();
}

const void* enhancedTexturesUseValues(const void* values)
{
    const void* const before = t_values;
    t_values = static_cast<const Values*>(values);
    return before;
}

void enhancedTexturesForgetRa()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_raAge.fetch_add(1, std::memory_order_acq_rel);
    g_ra.clear();                                           // the effects are about to be released; a new effect can get the same address
    g_raWanted = false;
}

namespace {

void fillLights(Values& v, unsigned width, unsigned height);

// Seconds that the clouds have moved. Client only and only a picture: no server value is read or sent.
double cloudSeconds()
{
    static const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

constexpr float kCalmAir = 0.12f;      // strength of the wind on a map without one, 0..1. Not 0: that would mean "switch off"

// The camera rows of this view when many lights are off (they set the rows themselves). False = there are none.
bool viewRows(Values& v)
{
    if (v.params[0] != 0.0f) return true;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Mat4* const vp = view ? view->getViewProjectionMatrixPtr() : 0;
    if (!vp) return false;
    float m[16];
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) m[r * 4 + c] = vp->m[c * 4 + r];           // row vectors to column vectors, as ManyLightsFeed.cpp
    if (clipToWorldRows(m, v.rows)) return true;
    std::memset(v.rows, 0, sizeof(v.rows));
    return false;
}

// Slow shadows of clouds. The value is the same for everything that is drawn in this view, so ground, houses and soldiers at one place get the same shade.
// Not on night maps (isExpansionPack; they use the shaders of the expansion): vehicles, soldiers and trees have no enhanced version there and would not follow the ground.
void fillClouds(Values& v)
{
    if (!::bf2gfx11::enhanced::get().cloudShade.load(std::memory_order_relaxed)) return;
    if (!dx9rend::g_Renderer || static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isNightMap()) return;
    // Terrain quality Low uses a ground shader without the clouds: soldiers would change their light and the ground would not.
    IVideoOptions* const options = static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->getVideoOptions();
    if (!options || options->getQuality(0) < 2) return;
    if (!(v.sun[1] < -0.05f)) return;                       // no sun object, or a sun on the horizon
    if (!viewRows(v)) return;
    // Wind in noise cells per second (a cell is OBF2_CLOUD_SIZE metres): about 5 m/s. The noise repeats after 64 cells, so the value stays small and never jumps.
    const double seconds = cloudSeconds();
    v.cloud[0] = 1.0f + static_cast<float>(std::fmod(seconds * 0.032, 64.0));  // 1 or more = on
    v.cloud[1] = static_cast<float>(std::fmod(seconds * 0.016, 64.0));
    const float down = (std::min)(v.sun[1], -0.25f);                           // a low sun does not pull the shadows apart without end
    v.cloud[2] = v.sun[0] / down;                                              // metres that the shadow moves per metre of height
    v.cloud[3] = v.sun[2] / down;
}

// Wind for the plants: only a picture, nothing is read from or sent to the server here. The time comes from the shared world tick (windTime), so all players see
// nearly the same gusts. It arrives 30 times a second or less; between two values this clock runs on by itself and is pulled softly to the shared one.
void fillWind(Values& v)
{
    if (!::bf2gfx11::enhanced::get().wind.load(std::memory_order_relaxed)) return;
    typedef std::chrono::steady_clock Clock;
    static Clock::time_point last = Clock::now();           // draw thread only
    static double seconds = 0.0;
    const double period = 512.0;                            // OBF2_WIND_TURN in OpenBF2_Wind.hlsli: every wave starts again after 512 s
    const Clock::time_point now = Clock::now();
    const double step = std::chrono::duration<double>(now - last).count();
    last = now;
    seconds = std::fmod(seconds + step, period);
    const float shared = ::bf2gfx11::enhanced::get().windTime.load(std::memory_order_relaxed);
    if (shared >= 0.0f)                                     // below 0: an older game program that does not send the time
    {
        const double error = std::remainder(shared - seconds, period);
        seconds += std::fabs(error) > 1.0 ? error : error * (std::min)(1.0, step * 2.0);     // a new round or a long stop: jump
        seconds = std::fmod(seconds + period, period);
    }
    // The maps of the game have no wind: there the air stands nearly still, and only machines and explosions move it. With a wind on the map plants follow its direction, and the gusts of openbf2.wind.gusts are in its speed.
    float x = 0.0f, z = 0.0f;
    waterWindVector(x, z);
    const float speed = std::sqrt(x * x + z * z);
    v.wind[0] = speed > 0.1f ? (std::min)(1.0f, 0.4f + speed / 12.0f) : kCalmAir;
    v.wind[1] = static_cast<float>(seconds);
    v.wind[2] = speed > 0.1f ? x / speed : 0.6f;
    v.wind[3] = speed > 0.1f ? z / speed : 0.8f;
    if (dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView())
        if (const Mat4* const camera = view->getViewMatrixPtr())
        {
            effectPlantPushes(&camera->m[12], v.push, v.pushState);
            enhancedAirFlow(&camera->m[12], v.air);
        }
}

// OBF2Wake (OpenBF2_WaterWake.hlsli)
void fillWake(Values& v)
{
    float camera[3] = { 0.0f, 0.0f, 0.0f };
    if (dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView())
        if (const Mat4* const place = view->getViewMatrixPtr()) std::memcpy(camera, &place->m[12], sizeof(camera));
    enhancedWake(camera, v.wake);
}

// Fills `v` for a view of this size. Constant values stay constant, so a view with many lights and cloud shadows off changes nothing after the first one.
void fillValues(Values& v, unsigned width, unsigned height)
{
    // Sun direction (from the sun to the scene, as the engine's SunDirection); level data, read on the draw thread like TerrainDraw does.
    // The sky light is the sun object (LightSource::setAsSkyLight at the start of a level). In the menu and while a level loads there is none, and
    // LightManager::getSunDirection would read a null pointer; the value of before then stays.
    v.sun[0] = g_values.sun[0]; v.sun[1] = g_values.sun[1]; v.sun[2] = g_values.sun[2];     // written only by this thread
    if (g_LightManager)
        if (world::LightSource* const sky = g_LightManager->getSkyLight()) { const Vec3 d = sky->getDirection(); v.sun[0] = d.x; v.sun[1] = d.y; v.sun[2] = d.z; }
    if (::bf2gfx11::enhanced::get().mirror.load(std::memory_order_relaxed))
    {
        if (Rend::g_EnvMapManager)                          // level data, chosen by the camera position once per frame
            if (const dx9rend::EngineTexture* const map = static_cast<Rend::EnvMapManager*>(Rend::g_EnvMapManager)->m_currentTexture) v.mirrorCube = map->baseTexture;
        if (v.mirrorCube) v.mirror[0] = 1.0f;               // the flag says that the map is there: an unset texture is not black, the stage keeps its last one
    }
    if (::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::softParticles)) v.depth = dx9rend::enhancedSceneDepthSource(v.soft);
    fillLights(v, width, height);
    if (const dx9rend::EngineTexture* const map = enhancedLampShadow(v.lampShadow)) v.lampShadowMap = map->baseTexture;            // OpenBF2_LampShadow.hlsli
    fillClouds(v);
    fillWind(v);
    if (enhancedRealSurfaces(v.realLight))                     // OpenBF2_RealLight.hlsli
    {
        enhancedGroundSky(v.groundSky);
        if (viewRows(v))                                     // the rows give the direction of a wall and the place in the bounce light of the level
        {
            if (const dx9rend::EngineTexture* const map = enhancedBounceMap(v.bounce)) v.bounceAtlas = map->baseTexture;
            if (const dx9rend::EngineTexture* const map = enhancedMirrors(v.realLight, v.localMirror)) v.mirrorAtlas = map->baseTexture;      // OpenBF2_LocalMirror.hlsli
        }
    }
    if (const dx9rend::EngineTexture* const map = enhancedSkyPicture(v.skyPictureOn)) v.skyPicture = map->baseTexture;                // OpenBF2_SkyMirror.hlsli
    dx9rend::EngineTexture* const groundShadow = enhancedGroundShadow(v.groundShadow);                                             // OpenBF2_GroundShadow.hlsli
    enhancedBreakUpdate(groundShadow, enhancedGroundShadowSerial(), enhancedGroundShadowSkip());                                                               // the light round destroyed objects
    if (const dx9rend::EngineTexture* const map = groundShadow)
    {
        v.groundShadowMap = map->baseTexture;
        if (!viewRows(v)) v.groundShadow[7] = 1.0f;          // no place for things that stand on the ground (OpenBF2_ThingShade.hlsli)
    }
    if (const dx9rend::EngineTexture* const map = enhancedSunMap(v.sunMap))                                                        // OpenBF2_SunMap.hlsli
    {
        if (viewRows(v)) v.sunMapTexture = map->baseTexture;
        else std::memset(v.sunMap, 0, sizeof(v.sunMap));     // no place for a pixel: no shadow from the picture
    }
    if (const dx9rend::EngineTexture* const map = enhancedHillShade(v.hill))                                                      // OpenBF2_HillShade.hlsli
    {
        if (viewRows(v)) v.hillMap = map->baseTexture;
        else std::memset(v.hill, 0, sizeof(v.hill));
    }
    if (const dx9rend::EngineTexture* const map = enhancedFarShade(v.farShade))                                                   // OpenBF2_FarShade.hlsli
    {
        if (viewRows(v)) v.farShadeMap = map->baseTexture;
        else std::memset(v.farShade, 0, sizeof(v.farShade));
    }
    const bool fogPass = dx9rend::enhancedFogDrawsView();
    if (fogPass && enhancedRealFog(v.fogLight))                // water, smoke and debris: only when the fog pass draws too, or they and the land get different fog
        viewRows(v);                                         // the direction of a place (OpenBF2_LateFog.hlsli)
    v.switches[0] = dx9rend::enhancedContactOwnsCorners() ? 1.0f : 0.0f;
    v.switches[1] = fogPass || (enhancedTierRealism() == 0 && dx9rend::enhancedFogOwnsGlow()) ? 1.0f : 0.0f;
    v.switches[2] = dx9rend::enhancedGlareDrawsView() ? 1.0f : 0.0f;
    const float radialFog = ::bf2gfx11::enhanced::radialFogNow();
    v.switches[3] = radialFog > 0.0f && viewRows(v) ? radialFog : 0.0f;            // OpenBF2_RadialFog.hlsli
    // OBF2ParallaxParams (OpenBF2_Parallax.hlsli). The height map itself belongs to a material: EnhancedHeightMaps.cpp.
    if (::bf2gfx11::enhanced::get().parallax.load(std::memory_order_relaxed))
    {
        v.parallax[0] = ::bf2gfx11::enhanced::get().parallaxStrength.load(std::memory_order_relaxed);
        v.parallax[1] = ::bf2gfx11::enhanced::get().parallaxShadow.load(std::memory_order_relaxed);        // read by "2026 realistic" only
        if (v.parallax[0] > 0.0f) viewRows(v);                // the direction of the view at vehicles and roads (OBF2_ParallaxAxes)
    }
    if (IDirect3DBaseTexture9* const map = dx9rend::enhancedHandDepth(v.hand))                                                     // OpenBF2_HandShade.hlsli
    {
        if (viewRows(v)) v.handDepth = map;
        else std::memset(v.hand, 0, sizeof(v.hand));         // no direction of the sun in the space of the camera
    }
    if (IDirect3DBaseTexture9* const map = dx9rend::enhancedStreetSource(v.street))                                                // OpenBF2_StreetMirror.hlsli
    {
        if (viewRows(v)) v.streetSource = map;
        else std::memset(v.street, 0, sizeof(v.street));
    }
    v.closeDetail[0] = ::bf2gfx11::enhanced::get().closeDetail.load(std::memory_order_relaxed);                                    // OpenBF2_CloseDetail.hlsli
    v.closeDetail[2] = ::bf2gfx11::enhanced::get().groundRelief.load(std::memory_order_relaxed);                                   // ... OBF2_GroundRelief
    v.closeDetail[1] = ::bf2gfx11::enhanced::get().skyDetail.load(std::memory_order_relaxed);                                      // obf2_bf2_SkyDome.fx
    v.grassGround = dx9rend::enhancedGrassGround(v.grass);     // obf2_bf2_Undergrowth.fx
    v.groundLook[0] = ::bf2gfx11::enhanced::get().groundTiling.load(std::memory_order_relaxed) ? 1.0f : 0.0f;                       // OpenBF2_GroundPattern.hlsli
    v.groundLook[1] = ::bf2gfx11::enhanced::get().rockRelief.load(std::memory_order_relaxed);
    v.groundLook[3] = ::bf2gfx11::enhanced::get().wetGround.load(std::memory_order_relaxed);                                       // OpenBF2_WetGround.hlsli
    v.groundLook[2] = v.groundLook[0] > 0.0f && enhancedFarMapMoves() ? 1.0f : 0.0f;
    // OpenBF2_FarRelief.hlsli shares this number: 2 * the whole number of 1/64 of its strength. The ground shader of the expansion hands no normal over for rock.
    if (dx9rend::g_Renderer && !static_cast<dx9rend::IRenderer*>(dx9rend::g_Renderer)->isExpansionPack())
    {
        v.groundLook[2] += 2.0f * std::floor(::bf2gfx11::enhanced::get().farRelief.load(std::memory_order_relaxed) * 64.0f + 0.5f);
        v.steepColour[0] = ::bf2gfx11::enhanced::get().steepColour.load(std::memory_order_relaxed);                                // OpenBF2_SteepColour.hlsli
    }
    enhancedDepthLift(v.depthLift);                            // OpenBF2_DepthLift.hlsli
    if (v.depthLift[0] != 0.0f) viewRows(v);                   // the place of the eye, for marks (OBF2_FlatLift)
    v.waterSource = dx9rend::enhancedWaterSource(v.water);     // OpenBF2_WaterMirror.hlsli, OpenBF2_WaterDepth.hlsli; 0 while both are off
    if (const dx9rend::EngineTexture* const map = enhancedWaterFoam(v.waterFoam)) v.waterFoamMap = map->baseTexture;               // OpenBF2_WaterFoam.hlsli
    if (enhancedTierRealism() != 0 && (::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeShape) > 0.0f || ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::wheelDust) > 0.0f))
        v.cloudNumbers = cloudNumbers();                      // OpenBF2_WheelDust.hlsli
    v.smokeSwitch[0] = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeLight) ? 0.0f : 1.0f;      // OpenBF2_SmokeSwitch.hlsli
    v.smokeSwitch[1] = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeLamps) ? 0.0f : 1.0f;
    v.smokeSwitch[2] = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::smokeBlown) ? 0.0f : 1.0f;
    if (!enhancedNightValues(v.night))                        // OpenBF2_Night.hlsli; by day only the number that the water reads (OBF2_WaterRoof in OpenBF2_BounceMap.hlsli)
        v.night[20] = v.bounceAtlas && v.realLight[3] > 0.0f ? 1.0f - (std::min)((std::max)(::bf2gfx11::enhanced::get().backgroundLight.load(std::memory_order_relaxed), 0.0f), 1.0f) : 0.0f;
    else if (v.night[11] > 0.0f || v.night[20] > 0.0f)
    {
        const dx9rend::EngineTexture* const map = viewRows(v) ? enhancedBounceMap(v.bounce) : 0;
        if (map) v.bounceAtlas = map->baseTexture;
        else v.night[11] = v.night[20] = 0.0f;               // no file, or no place for a pixel
    }
    fillWake(v);
    // OBF2SoftShadowParams (OpenBF2_SoftShadow.hlsli)
    if (::bf2gfx11::enhanced::get().softShadows.load(std::memory_order_relaxed) && g_LightManager && g_LightManager->getShadowMapSize() > 0)
    {
        v.softShadow[0] = ::bf2gfx11::enhanced::get().softShadowsStrength.load(std::memory_order_relaxed);
        v.softShadow[1] = 1.0f / static_cast<float>(g_LightManager->getShadowMapSize());
        v.softShadow[2] = static_cast<float>(width);
        v.softShadow[3] = static_cast<float>(height);
    }
    else if (::bf2gfx11::enhanced::get().lodFade.load(std::memory_order_relaxed))      // the size of the view alone, for OpenBF2_LodFade.hlsli; [0] = 0 keeps the shadow edges as they are
    {
        v.softShadow[2] = static_cast<float>(width);
        v.softShadow[3] = static_cast<float>(height);
    }
    if (::bf2gfx11::enhanced::get().surface.load(std::memory_order_relaxed))
    {
        v.surface[0] = 1.0f;
        v.surface[1] = ::bf2gfx11::enhanced::get().surfaceRoughness.load(std::memory_order_relaxed);
        v.surface[2] = ::bf2gfx11::enhanced::get().surfaceMetal.load(std::memory_order_relaxed);      // for tests; the values of each material come from its own block (EnhancedSurface.h)
    }
    v.surface[0] += 0.25f * ::bf2gfx11::enhanced::get().specularAA.load(std::memory_order_relaxed);   // OpenBF2_SpecularAA.hlsli: a quarter of its strength, so the shaders still compare x with 0.5 for `surface`
    v.surface[3] = ::bf2gfx11::enhanced::get().realGloss.load(std::memory_order_relaxed);             // OpenBF2_RealGloss.hlsli, also without `surface`: then the roughness comes from the gloss
}

// Packs g_frame for its view and sends it, when it or the pictures of the things that move are new.
bool sendLights(ViewSet& set)
{
    namespace L = ::bf2gfx11::lights;
    const unsigned live = enhancedLampShadowLiveSerial();
    if (g_frame.number == set.frameNumber && live == set.liveSerial) return true;
    L::View view;
    std::memcpy(view.viewProj, g_frame.viewProj, sizeof(view.viewProj));
    view.width = g_frame.viewWidth; view.height = g_frame.viewHeight; view.nearPlane = g_frame.nearPlane;
    L::TextureData data;
    if (!L::packTextureData(g_frame, view, data)) return false;
    enhancedLightTiles(g_frame, data);
    const unsigned to = g_frame.number != set.frameNumber ? set.newest ^ 1u : set.newest;     // the same frame again (enhancedTexturesLampsDrawn): the same texture
    for (unsigned i = 0; i < data.lightCount; ++i)
        enhancedLampShadowLive(reinterpret_cast<float (&)[4]>(*data.shadow(i)), reinterpret_cast<float (&)[4]>(*data.shadow(L::kTexMaxLights + i)));
    if (!upload(set.lights[to], data)) return false;
    set.newest = to;
    set.frameNumber = g_frame.number;
    set.liveSerial = live;
    return true;
}

// The lamps in g_frame, sent for its view, and the constants with which the shaders read them.
void useLights(Values& v)
{
    namespace L = ::bf2gfx11::lights;
    L::Frame& frame = g_frame;
    ViewSet& set = slotFor(frame.viewWidth, frame.viewHeight);
    set.used = ++g_tick;
    if (!sendLights(set)) return;
    if (!set.lights[set.newest] || !clipToWorldRows(frame.viewProj, v.rows)) { std::memset(v.rows, 0, sizeof(v.rows)); return; }
    v.lights = set.lights[set.newest];
    g_frameSet = &set;
    v.params[0] = ::bf2gfx11::enhanced::get().lampFog.load(std::memory_order_relaxed) && dx9rend::enhancedFogDrawsView() ? 2.0f : 1.0f;      // 2 = the fog and the water show the lights in the air too
    v.params[1] = static_cast<float>(frame.viewWidth);
    v.params[2] = static_cast<float>(frame.viewHeight);
    v.params[3] = ::bf2gfx11::enhanced::get().lightFalloff.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
}

void fillLights(Values& v, unsigned width, unsigned height)
{
    namespace L = ::bf2gfx11::lights;
    g_frameSet = 0;
    if (!::bf2gfx11::enhanced::get().manyLights.load(std::memory_order_relaxed)) return;
    // Every early return below leaves the many-lights constants at zero: the shaders then add no lights, never the lights of another view.
    L::Frame& frame = g_frame;
    if (!L::latestFor(width, height, frame) || frame.viewWidth == 0 || frame.viewHeight == 0) return;       // not a view the feed published
    useLights(v);
}

// Makes `now` the values of this view. Under g_mutex. False when nothing is new. `old` gets the values of before: let it go after g_mutex, that can free textures.
bool publish(Values& now, std::shared_ptr<const Kept>& old)
{
    bool any = false;
    now.serial = g_values.serial + 1;
    for (const Field& field : kFields)
    {
        const bool same = std::memcmp(valueOf(now, field), valueOf(g_values, field), field.count ? field.count * sizeof(float) : sizeof(IDirect3DBaseTexture9*)) == 0;
        now.changed[field.slot] = same ? g_values.changed[field.slot] : now.serial;
        any = any || !same;
    }
    if (!any) return false;
    old = std::make_shared<const Kept>(now);
    old.swap(g_kept);
    g_values = now;
    g_serial.store(now.serial, std::memory_order_release);
    return true;
}

}

void enhancedTexturesBeginView(unsigned width, unsigned height)
{
    if (!::bf2gfx11::active()) return;
    enhancedSummaryTick();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!wantedLocked()) return;
    }
    Values now;
    fillValues(now, width, height);                         // creates and fills textures: not under g_mutex (it uses only draw thread data)
    std::shared_ptr<const Kept> old;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        publish(now, old);
        for (Attached& a : g_attached) setValues(a, g_values);
    }
    old.reset();                                            // can free a texture: not under g_mutex
    enhancedTexturesAirPattern(0.5f, 0.5f, width, height);
}

namespace {
::bf2gfx11::lights::Frame g_frameMain;       // while the lens is drawn: g_frame and g_frameSet of the main view
ViewSet* g_frameSetMain = 0;

// The lamps of the main view, sorted anew into the tiles of the lens. Not the list of the feed (latestFor): the lens is the last part of the world in a frame, and by then the game thread may have
// published the lamps of the next one, with another camera and other places in the shadow pictures.
void fillLensLights(Values& v, unsigned width, unsigned height)
{
    namespace L = ::bf2gfx11::lights;
    g_frameSet = 0;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Mat4* const vp = view ? view->getViewProjectionMatrixPtr() : 0;
    if (!vp || !g_frameSetMain || !g_frameMain.viewWidth) return;                // the main view has none
    g_frame = g_frameMain;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            g_frame.viewProj[r * 4 + c] = vp->m[c * 4 + r];                      // as in manyLightsFrame
    g_frame.viewWidth = width;
    g_frame.viewHeight = height;
    g_frame.nearPlane = view->getNearPlane();
    useLights(v);
}

// The values of the main view, with those changed that belong to one picture. Not fillValues: that also takes finished sun pictures and new maps into use, and the first person weapon, which is drawn
// after the lens with the values of the main view, would read them at their old places for one frame.
void fillLens(Values& v, unsigned width, unsigned height)
{
    const bool rows = v.rows[3] != 0.0f || v.rows[7] != 0.0f || v.rows[11] != 0.0f || v.rows[0] != 0.0f;
    std::memset(v.params, 0, sizeof(v.params));
    std::memset(v.rows, 0, sizeof(v.rows));
    v.lights = 0;
    fillLensLights(v, width, height);
    if (rows) viewRows(v);
    std::memset(v.soft, 0, sizeof(v.soft));
    v.depth = ::bf2gfx11::enhanced::smokeNow(&::bf2gfx11::enhanced::Switches::softParticles) ? dx9rend::enhancedSceneDepthSource(v.soft) : 0;
    std::memset(v.water, 0, sizeof(v.water));
    v.waterSource = dx9rend::enhancedWaterSource(v.water);
    std::memset(v.hand, 0, sizeof(v.hand));                 // no weapon in the lens
    v.handDepth = 0;
    std::memset(v.grass, 0, sizeof(v.grass));               // the lens draws the grass before the colours of the ground
    v.grassGround = 0;
    if (v.softShadow[2] > 0.0f) { v.softShadow[2] = static_cast<float>(width); v.softShadow[3] = static_cast<float>(height); }
    if (!dx9rend::enhancedSceneDepthReady())                // no pass for corners and fog in the lens: the shaders do it as without these passes
    {
        v.switches[0] = v.switches[1] = 0.0f;
        std::memset(v.fogLight, 0, sizeof(v.fogLight));
    }
}
}

void enhancedTexturesLensBegin(unsigned width, unsigned height)
{
    if (!::bf2gfx11::active()) return;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!g_kept || !wantedLocked()) return;
        g_keptMain = g_kept;
    }
    std::swap(g_frame, g_frameMain);
    g_frameSetMain = g_frameSet;
    Values now = g_values;                                  // written only by this thread
    fillLens(now, width, height);
    std::shared_ptr<const Kept> old;                        // goes after the lock
    std::lock_guard<std::mutex> lock(g_mutex);
    if (publish(now, old))
        for (Attached& a : g_attached) setValues(a, g_values);
}

void enhancedTexturesLensEnd()
{
    std::shared_ptr<const Kept> main, old;                  // both go after the lock: that can free textures
    std::lock_guard<std::mutex> lock(g_mutex);
    main.swap(g_keptMain);
    if (!main) return;                                      // Begin has changed nothing
    std::swap(g_frame, g_frameMain);
    g_frameSet = g_frameSetMain;
    Values back = main->values;
    if (!publish(back, old)) return;
    for (Attached& a : g_attached) setValues(a, g_values);
}

void enhancedTexturesLampsDrawn()
{
    if (!::bf2gfx11::active()) return;
    if (g_frameSet) sendLights(*g_frameSet);                // the texture stays the same one, only what is in it is new
    Values now = g_values;                                  // written only by this thread
    std::memset(now.lampShadow, 0, sizeof(now.lampShadow));
    const dx9rend::EngineTexture* const map = enhancedLampShadow(now.lampShadow);
    now.lampShadowMap = map ? map->baseTexture : 0;
    std::shared_ptr<const Kept> old;                        // goes after the lock
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!wantedLocked() || !publish(now, old)) return;      // new only when the pictures got more room
    for (Attached& a : g_attached) setValues(a, g_values);
}

void enhancedTexturesAirPattern(float x, float y, unsigned width, unsigned height)
{
    const float values[4] = { x, y, static_cast<float>(width), static_cast<float>(height) };
    std::lock_guard<std::mutex> lock(g_mutex);
    for (Attached& a : g_attached)
        if (a.airPattern) a.effect->SetFloatArray(a.airPattern, values, 4);
}

} } }
#endif
