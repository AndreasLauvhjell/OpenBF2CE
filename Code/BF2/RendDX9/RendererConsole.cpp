
// Retail renderer console bindings and native field/dispatch adapters.
// [INFERRED] companion source placement. Availability follows the owning renderer or
// post-processing singleton; only the bindings declared below are published.

#ifdef BF2_IMAGE_RENDDX9
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/EnhancedQuality.h"         // openbf2.gfx.enhanced.quality [CHOSEN, not recovered]
#include "../../RendDX9Abi/PluginAbi.h"
#include "../Core/ConsoleObjectMacro.h"
#include "../Core/ConsoleObjects.h"
#include "../../RendDX9Abi/HfeAbi.h"
#include "../../RendDX9Abi/Frontier.h"     // logf
#include "../../RendDX9Abi/PluginEntry.h"
#include "../../RendDX9Abi/ThunkAbi.h"
#include "../Core/IBase.h"
#include "../Core/StringUtil.h"         // stringToFloat (RendDX9.dll copy 0x1007B290)
#include "../Core/Types.h"
#include "../Math/Vec3.h"
#include "../RendMisc/IRenderer.h"
#include "RendDX9Base.h"
#include "QueryManager.h"
#include "PostProductionFrameWork.h"
#include "../Geom/Terrain.h"              // the water properties' target, geom::terrain() (dword_1024B930)
#include "../Geom/BundledMeshStateManager.h"
#include "../GeomMisc/FSQuadDrawer.h"
#include "D3dxCompile.h"   // openbf2.dx9.* switches [CHOSEN, not recovered]
#include "ShaderSet.h"      // openbf2.gfx.useModShaders [CHOSEN, not recovered]
#include "../Platform/Gfx11/d9/D9CoarseShading.h"      // openbf2.gfx.coarseShading [CHOSEN, not recovered]
#include "../Platform/Gfx11/d9/D9HdrOutput.h"          // openbf2.gfx.hdr [CHOSEN, not recovered]
#include "../Platform/Gfx11/rhi/RhiDepthFirstSwitch.h"  // openbf2.gfx.depthFirst [CHOSEN, not recovered]
#include "../Platform/Gfx11/rhi/RhiBindlessSwitch.h"    // openbf2.gfx.bindless [CHOSEN, not recovered]
#include "../Platform/Gfx11/rhi/RhiDrawLater.h"         // openbf2.gfx.drawLater [CHOSEN, not recovered]
#include "../Platform/Gfx11/rhi/RhiSteadySwitch.h"      // openbf2.gfx.steadyShaders [CHOSEN, not recovered]
#include "../Geom/MeshDetail.h"                        // openbf2.gfx.autoLod [CHOSEN, not recovered]
#include "../Core/Mt/LateStart.h"                         // openbf2.gfx.lowLatency [CHOSEN, not recovered]
#include "../Geom/EnhancedNight.h"                     // isNightMap with the shaders of the day [CHOSEN, not recovered]
#include "../Geom/HeightMaps.h"                        // openbf2.gfx.heightMaps [CHOSEN, not recovered]
#include "../Geom/MapHeat.h"                           // openbf2.gfx.enhanced.mapTemperature, mapMirageMaterials [CHOSEN, not recovered]
#include "../Geom/LodSteady.h"                         // openbf2.gfx.lodSteady [CHOSEN, not recovered]
#include "../Geom/HiddenObjects.h"                     // openbf2.gfx.hideCovered [CHOSEN, not recovered]
#include "TextureFit.h"
#include "ModernTextures.h"   // openbf2.gfx.dx12Textures [CHOSEN, not recovered]
#include "../Geom/ParticleSystem/ParticleSwitches.h"     // openbf2.gfx.particleRoom, particleFast [CHOSEN, not recovered]
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace dice {
namespace hfe {
namespace geom {
extern IBase* g_StaticMeshRenderer;          // PE 0x1024B8F8, ModuleGeom::getSingletonList
extern IBase* g_SkinnedMeshRenderer;         // PE 0x1024B8FC
extern IBase* g_RoadCompiledRenderer;        // PE 0x1024B90C
unsigned char& roadCompiledRendererConsoleDisableFade(void* receiver);
float& roadCompiledRendererConsoleDepthBias(void* receiver);
float& roadCompiledRendererConsoleSlopeScaleDepthBias(void* receiver);
float& roadCompiledRendererConsoleLodDistanceModifier(void* receiver);
void readRendererConsoleVector(std::istream& in, Vec3& value);
void readRendererConsoleVector(std::istream& in, Vec4& value);
}
namespace dx9rend {

extern IBase* g_PostProductionFrameWorkOwner;     // BF2Render.cpp - ds:0x1023F7C0
void* postProductionFrameWorkInterface(void* owner);
extern void*  g_rendererBase;                     // RendDX9Init.cpp - dword_1023B970
extern IBase* g_Renderer;                         // BF2Render.cpp - dword_1023D098
extern void*  g_textureManager;                    // TextureManager.cpp - dword_1023B974
extern void*  g_renderTargetSystem;                // RenderQueues.cpp - mode selector 0x1023F3D8

// TextureManager.cpp - the customTextureSuffix arms (TextureManager::customTextureSuffix) over the
// manager's +0xBC suffix string and its +0xD8 pending-refresh byte.
const std::string& textureManagerGetCustomTextureSuffix();
void textureManagerSetCustomTextureSuffix(const std::string& suffix);

// BF2Render.cpp - Renderer::makeTopWorldScreen (0x1002C5F0) and the two forced-lod
// setters (0x1002D480 / 0x1002D4A0) with the renderer dwords their GET arms read (+0x7DC / +0x7E0).
void rendererMakeTopWorldScreen(unsigned int resolution, renddx9abi::HostString name,
                                Vec3 position, float orthoExtent);
void rendererSetSkinnedMeshLod(int lod);
void rendererSetBundledMeshLod(int lod);
int  rendererGetSkinnedMeshLod();
int  rendererGetBundledMeshLod();
// RendDX9Draw.cpp - the screenshot directory accessors (0x10004FB0 / 0x10004FA0) and the
// screenshot request (0x10004F70) over the base strings +0x3B0 / +0x3CC.
const std::string& rendererGetScreenDumpPath(void* renderer);
void rendererSetScreenDumpPath(void* renderer, const std::string& path);
void rendererRequestScreenDump(void* renderer, const std::string& name);
// BF2Render.cpp - drawHud's arms (0x1005CCC0) over the renderer byte +0x6B1.
bool rendererGetDrawHud();
void rendererSetDrawHud(bool on);
int rendererGetDrawFps();
// BF2Render.cpp - the draw* switch bytes, by retail renderer offset.
bool rendererGetRenderSwitch(unsigned int retailOffset);
void rendererSetRenderSwitch(unsigned int retailOffset, bool on);
// ShaderManager.cpp - the shadermanager console object's arms over g_shaderManager.
extern void* g_shaderManager;                     // ShaderManager.cpp - dword_1023B97C
void shaderManagerReloadAllEffects(void* shaderManager);
void shaderManagerConsoleReloadEffect(const std::string& name);
void shaderManagerListEffects();
bool shaderManagerGetConsoleSwitch(int which);
void shaderManagerSetConsoleSwitch(int which, bool on);
// BF2Render.cpp - the three global mesh LOD distance scales (+0x8B0 / +0x8B4 / +0x8B8;
// which = 0 static, 1 bundled, 2 skinned).
float rendererGetGlobalLodDistanceScale(int which);
void  rendererSetGlobalLodDistanceScale(int which, float value);
void rendererSetDrawFps(int value);

// A void command taking zero or one argument (the generated shape of 0x100531D0 / 0x100532B0):
// both arms clear the return flag; the zero-argument arm passes argZeroExpr. The receiver is the
// renderer base. Core/ConsoleObjectMacro.h has no void 0..1 form.
#define BF2_RENDERER_CONSOLE_METHOD_0_1_VOID(fnName, target, activeExpr, A0, argZeroExpr, listTag)  \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD(fnName, 0, 0, 1, "void", false)                                                    \
            m_argTypes[0] = #A0;                                                                   \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return (activeExpr); }                                   \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount == 0)                                                                       \
        {                                                                                          \
            m_hasReturnValue = false;                                                              \
            target(g_rendererBase, (argZeroExpr));                                                 \
        }                                                                                          \
        else if (m_argCount == 1)                                                                  \
        {                                                                                          \
            m_hasReturnValue = false;                                                              \
            target(g_rendererBase, BF2_CC_ARG(A0, 0));                                             \
        }                                                                                          \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(A0, 1)                                                                      \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

// PE 0x10056070 / 0x10056F10: type 3, exactly one string argument, and a constructed string
// return slot even though the executor only has a SET arm.
#define BF2_RENDERER_WRITEONLY(fnName, target)                                                      \
namespace {                                                                                       \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                       \
{                                                                                                 \
    BF2_CC_HEAD(fnName, 3, 1, 1, "std::string", true)                                               \
        m_argTypes[0] = "std::string";                                                             \
    BF2_CC_TAIL(1, kRendererConsoleTag)                                                             \
    virtual bool isObjectActive() const { return g_renderTargetSystem != 0; }                      \
    virtual void executeObjectMethod()                                                            \
    {                                                                                             \
        if (m_argCount == 1)                                                                       \
        {                                                                                         \
            m_hasReturnValue = false;                                                             \
            target(BF2_CC_ARG(std::string, 0));                                                    \
        }                                                                                         \
    }                                                                                             \
    virtual void setArgFromString(int index, const std::string& value)                            \
    {                                                                                             \
        BF2_CC_CONVERT(std::string, 1)                                                             \
    }                                                                                             \
    BF2_CC_RETURN_AS_STRING                                                                       \
    BF2_CC_COMMON_HOOKS                                                                           \
private:                                                                                          \
    std::string m_returnValue;                                                                    \
};                                                                                                \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

namespace {

// Stands in for the original's file-scope list (the static at 0x10241668).
const char kRendererConsoleTag[] = "dx9rend.renderer";


// Boolean presentation properties: zero arguments reads, one writes.
// Require an active renderer; changing vsync resets its device.

bool getVSync()                     { return rendererGetVSync(g_rendererBase); }
void setVSync(bool value)           { rendererSetVSync(g_rendererBase, value); }
bool getPresentAsync()              { return rendererGetPresentAsync(g_rendererBase); }
void setPresentAsync(bool value)    { rendererSetPresentAsync(g_rendererBase, value); }
bool getPresentSpinIfBusy()         { return rendererGetPresentSpinIfBusy(g_rendererBase); }
void setPresentSpinIfBusy(bool value) { rendererSetPresentSpinIfBusy(g_rendererBase, value); }
void setScreenDumpPath(const std::string& value) { rendererSetScreenDumpPath(g_rendererBase, value); }

// fogColor - ctor 0x100586B0 (type "Vec3"). Read arm 0x100588D0 -> the stored,
// normalised colour times 255. Write arm 0x10058930 -> divided by 255 on the way in.
Vec3 getFogColor()
{
    Vec3 v;
    postProductionGetFogColor255(&v.x);
    return v;
}

void setFogColor(const Vec3& v)
{
    postProductionSetFogColor255(&v.x);
}

// waterFogColor - ctor 0x10058950 (type "Vec3"). Read arm 0x10058AF1 -> 0x1004F700, write arm
// 0x10058B3D -> 0x1004F690, which stores the one colour into both water-fog colour slots.
Vec3 getWaterFogColor()
{
    Vec3 v;
    postProductionGetWaterFogColor255(&v.x);
    return v;
}

void setWaterFogColor(const Vec3& v)
{
    postProductionSetWaterFogColor255(&v.x);
}

// waterFogStartEndAndBase - ctor 0x10058B50 (type "Vec4"), active with the post-production owner
// (0x10057370). Read arm 0x10058D50 -> 0x1004F730 (range B as stored), write arm -> 0x1004FD50
// (both ranges, then the terrain's lighting-dirty byte).
Vec4 getWaterFogStartEndAndBase()
{
    Vec4 v;
    postProductionGetWaterFogStartEndAndBase(&v.x);
    return v;
}

void setWaterFogStartEndAndBase(const Vec4& v)
{
    postProductionSetWaterFogStartEndAndBase(&v.x);
}

float getGlobalStaticMeshLodDistanceScale()  { return rendererGetGlobalLodDistanceScale(0); }
void  setGlobalStaticMeshLodDistanceScale(float v)  { rendererSetGlobalLodDistanceScale(0, v); }
float getGlobalBundleMeshLodDistanceScale()  { return rendererGetGlobalLodDistanceScale(1); }
void  setGlobalBundleMeshLodDistanceScale(float v)  { rendererSetGlobalLodDistanceScale(1, v); }
float getGlobalSkinnedMeshLodDistanceScale() { return rendererGetGlobalLodDistanceScale(2); }
void  setGlobalSkinnedMeshLodDistanceScale(float v) { rendererSetGlobalLodDistanceScale(2, v); }

Vec3 getTVColor()
{
    Vec3 value;
    postProductionGetTVColor(&value.x);
    return value;
}

void setTVColor(const Vec3& value) { postProductionSetTVColor(&value.x); }

// PE 0x10056380 / 0x10056550; the post-production interface reads the same renderer fields.
float getNightVisionMaxPower() { return rendererTailFloat(0x73C); }
void setNightVisionMaxPower(float value) { rendererTailFloat(0x73C) = value; }
float getNightVisionRegenRPS() { return rendererTailFloat(0x740); }
void setNightVisionRegenRPS(float value) { rendererTailFloat(0x740) = value; }

// PE 0x1005AAE0, Renderer +0xA8/+0xA4 (the setter caps the fence-ring length at five).
typedef unsigned int uint;
uint getRenderAheadLimit() { return static_cast<IRenderer*>(static_cast<void*>(g_Renderer))->getRenderAheadLimit(); }
void setRenderAheadLimit(uint value) { static_cast<IRenderer*>(static_cast<void*>(g_Renderer))->setRenderAheadLimit(value); }
// PE 0x1005AC80, the shader-LOD byte read by the mesh draw paths.
bool getQualityLodEnabled() { return rendererTailByte(0x708) != 0; }
void setQualityLodEnabled(bool value) { rendererTailByte(0x708) = value; }

#define BF2_RENDERER_FLOAT_ACCESSORS(name, offset) \
    float get_##name() { return rendererTailFloat(offset); } \
    void set_##name(float value) { rendererTailFloat(offset) = value; }
// PE 0x10058F30 / 0x100590D0, the first two culling constants.
BF2_RENDERER_FLOAT_ACCESSORS(distanceCullConst, 0x6C0)
BF2_RENDERER_FLOAT_ACCESSORS(distanceCullConstPCO, 0x6C4)
// PE 0x10059AA0 / 0x10059C40 / 0x10059DE0 / 0x10059F80.
BF2_RENDERER_FLOAT_ACCESSORS(tweakNearPlane, 0x590)
BF2_RENDERER_FLOAT_ACCESSORS(tweakNearPlane1p, 0x594)
BF2_RENDERER_FLOAT_ACCESSORS(tweakFarPlane1p, 0x598)
BF2_RENDERER_FLOAT_ACCESSORS(coronaFadeSpeed, 0x59C)
// PE 0x1005A2C0.
BF2_RENDERER_FLOAT_ACCESSORS(divAccum, 0x58C)
#undef BF2_RENDERER_FLOAT_ACCESSORS

// PE 0x10059270: retain Renderer +0x7C/+0x78 dispatch for the third culling constant.
float getMinCullDistance() { return static_cast<IRenderer*>(static_cast<void*>(g_Renderer))->slot_0x7C(); }
void setMinCullDistance(float value) { static_cast<IRenderer*>(static_cast<void*>(g_Renderer))->slot_0x78(value); }
// PE 0x10059760: a negative request leaves the previous skip count unchanged.
int getForceStaticMeshSkipLod() { return rendererTailInt(0x7E4); }
void setForceStaticMeshSkipLod(int value)
{
    if (value >= 0)
        rendererTailInt(0x7E4) = value;
}
// PE 0x10059900: ignore requests outside the inclusive 0..100 interval.
int getForceStaticMeshMaxPolyPercentage() { return rendererTailInt(0x7E8); }
void setForceStaticMeshMaxPolyPercentage(int value)
{
    if (value >= 0 && value <= 100)
        rendererTailInt(0x7E8) = value;
}
// PE 0x1005A120 / 0x1005A460.
bool getAllowOnDemandPostProcessing() { return rendererTailByte(0x5A1) != 0; }
void setAllowOnDemandPostProcessing(bool value) { rendererTailByte(0x5A1) = value; }
bool getAmbientSun() { return rendererRenderSwitch(0x69C) != 0; }
void setAmbientSun(bool value) { rendererRenderSwitch(0x69C) = value; }

// PE 0x1005AEA0/0x1005B030, 0x1005B250/0x1005B3E0, 0x1005B620/0x1005B7B0.
// Invalid indices read as zero and leave a write unchanged; distances are unrestricted.
float getQualityLodDistance(unsigned int table, int index)
{
    return index >= 0 && index <= 3 ? rendererTailFloat(table + 4u * index) : 0.0f;
}
void setQualityLodDistance(unsigned int table, int index, float value)
{
    if (index >= 0 && index <= 3)
        rendererTailFloat(table + 4u * index) = value;
}
float getQualityLodDistanceSTM(int index) { return getQualityLodDistance(0x70C, index); }
void setQualityLodDistanceSTM(int index, float value) { setQualityLodDistance(0x70C, index, value); }
float getQualityLodDistanceSKM(int index) { return getQualityLodDistance(0x71C, index); }
void setQualityLodDistanceSKM(int index, float value) { setQualityLodDistance(0x71C, index, value); }
float getQualityLodDistanceBM(int index) { return getQualityLodDistance(0x72C, index); }
void setQualityLodDistanceBM(int index, float value) { setQualityLodDistance(0x72C, index, value); }
// PE 0x1005B9E0: store static, skinned, then bundled, retaining the same bounds.
void setQualityLodDistanceALL(int index, float value)
{
    if (index >= 0 && index <= 3)
    {
        rendererTailFloat(0x70C + 4u * index) = value;
        rendererTailFloat(0x71C + 4u * index) = value;
        rendererTailFloat(0x72C + 4u * index) = value;
    }
}

// PE 0x1005BB80, GET via +0xAC; SET inlines 0x10028310, without mounting another shader archive.
// [CHOSEN, not recovered] isNightMap: also a night level that has the shaders of the day (openbf2.gfx.enhanced.nightShaders).
bool getIsNightMap() { return static_cast<IRenderer*>(static_cast<void*>(g_Renderer))->isNightMap(); }
void setIsNightMap(bool value)
{
    // A night level that has the shaders of the day must stay out of the expansion mode when its settings turn this on: the paths of that mode lead to the
    // shaders of the night, which are not mounted.
    if (value && ::dice::hfe::geom::enhancedNightOn())
    {
        ::renddx9abi::logf("[enhanced shaders] renderer.isNightMap 1: this night level has the shaders of the day already");
        return;
    }
    unsigned char& field = rendererTailByte(0x764);
    if (field != static_cast<unsigned char>(value))
        field = value;
}
// PE 0x1005D1F0 / 0x1005D580 / 0x1005D800.
bool getDrawWatermark() { return rendererTailByte(0x6DD) != 0; }
void setDrawWatermark(bool value) { rendererTailByte(0x6DD) = value; }
float getWatermarkScale() { return rendererTailFloat(0x6FC); }
void setWatermarkScale(float value) { rendererTailFloat(0x6FC) = value; }
Vec2 getWatermarkPos()
{
    Vec2 value;
    value.x = rendererTailFloat(0x700);
    value.y = rendererTailFloat(0x704);
    return value;
}
void setWatermarkPos(const Vec2& value)
{
    rendererTailFloat(0x700) = value.x;
    rendererTailFloat(0x704) = value.y;
}

// PE 0x1007B260: _gcvt(float promoted to double, 12, shared buffer at 0x10247C0C).
std::string consoleFloatToString(float value)
{
    static char buffer[20]; // [INFERRED] extent up to the console-default globals at 0x10247C20.
#if defined(_MSC_VER)
    return std::string(::_gcvt(static_cast<double>(value), 12, buffer));
#else
    // [CHOSEN, not recovered] The native CRT spells the same conversion gcvt.
    return std::string(::gcvt(static_cast<double>(value), 12, buffer));
#endif
}
// PE 0x1004E320, called by 0x1004E040/0x1004E0A0 after copying the drawer settings.
std::string getFakeHDRWeights(unsigned int first)
{
    const geom::FSQuadDrawerSettings settings = geom::fsQuadDrawerGetSettings();
    const std::string separator(",");
    std::string result;
    for (unsigned int i = 0; i < 9; ++i)
    {
        if (i != 0)
            result += separator;
        result += consoleFloatToString(settings.weights[first + i]);
    }
    return result;
}
// PE 0x1004E710: split on commas, convert each token with atof, and omit a trailing empty token.
std::vector<float> parseFakeHDRWeights(const std::string& value, const std::string& separator)
{
    std::vector<float> result;
    std::string remaining(value);
    while (!remaining.empty())
    {
        const std::string::size_type position = remaining.find(separator.c_str(), 0, separator.size());
        {
            const std::string token = remaining.substr(0, position);
            // The string-to-number helper (Core/StringUtil.cpp, RendDX9.dll copy 0x1007B290).
            result.push_back(::dice::hfe::stringToFloat(token));
        }
        if (position == std::string::npos)
            break;
        remaining = remaining.substr(position + 1, std::string::npos);
    }
    return result;
}
// PE 0x1004E180/0x1004E230: only nine parsed weights replace the selected half; rebuild all taps.
void setFakeHDRWeightsHalf(const std::string& value, unsigned int first)
{
    geom::FSQuadDrawerSettings settings = geom::fsQuadDrawerGetSettings();
    const std::vector<float> weights = parseFakeHDRWeights(value, std::string(","));
    if (weights.size() == 9)
    {
        std::copy(weights.begin(), weights.end(), settings.weights + first);
        geom::fsQuadDrawerSetSettings(settings);
    }
}
// PE 0x1004E040 (the executors, cited at the bindings, copy their string argument before forwarding)
std::string getFakeHDRHorizWeights() { return getFakeHDRWeights(0); }
void setFakeHDRHorizWeights(std::string value) { setFakeHDRWeightsHalf(value, 0); }
// PE 0x1004E0A0
std::string getFakeHDRVertWeights() { return getFakeHDRWeights(9); }
void setFakeHDRVertWeights(std::string value) { setFakeHDRWeightsHalf(value, 9); }
// PE 0x1004E2E0 (the fakeHDRWeights executor forwards to it): two independent parses/settings
// copies/cache rebuilds, in order.
void setFakeHDRWeights(std::string value)
{
    setFakeHDRWeightsHalf(value, 0);
    setFakeHDRWeightsHalf(value, 9);
}
// PE 0x10057220 -> 0x1004E010/0x1004DFD0, the drawer's settings +0x48 high-pass gate.
// PE 0x1004E010
float getFakeHDRPassGate() { return geom::fsQuadDrawerGetSettings().highPassGate; }
// PE 0x1004DFD0
void setFakeHDRPassGate(float value)
{
    geom::FSQuadDrawerSettings settings = geom::fsQuadDrawerGetSettings();
    settings.highPassGate = value;
    geom::fsQuadDrawerSetSettings(settings);
}
// PE 0x10056160 -> 0x1004E020: one argument copy and the preset's guarded gradient update.
void setNightVisionGradient(std::string value) { postProductionSetNightVisionGradient(value); }

struct ConsoleClearColorValue { int x, y, z; };
static_assert(sizeof(ConsoleClearColorValue) == 12, "clearColor contains three 32-bit integers");
// PE 0x10009E70/0x10009E90: the last twelve bytes of the named, pointer-free statistics window.
unsigned char* consoleClearColorBytes()
{
    return static_cast<RendDX9Base*>(g_rendererBase)->renderStats + (0x390 - 0x108);
}
ConsoleClearColorValue getConsoleClearColor()
{
    ConsoleClearColorValue value;
    std::memcpy(&value, consoleClearColorBytes(), sizeof value);
    return value;
}
void setConsoleClearColor(const ConsoleClearColorValue& value)
{
    std::memcpy(consoleClearColorBytes(), &value, sizeof value);
}
// PE 0x10009F50, 0x10009F60: shared field-read implementation (mov eax, [ecx + 0x518]).
int getXpPerfFlags()
{
    int value;
    std::memcpy(&value, &static_cast<RendDX9Base*>(g_rendererBase)->performanceFlags, sizeof value);
    return value;
}
// PE 0x10009F10: stores the argument at +0x518.
void setXpPerfFlags(int value)
{
    static_cast<RendDX9Base*>(g_rendererBase)->performanceFlags = static_cast<unsigned int>(value);
}
// PE 0x10009F20.
void setXpPerfFlags2(int value)
{
    RendDX9Base* const base = static_cast<RendDX9Base*>(g_rendererBase);
    if (value == -1)
        base->performanceFlags = 0;
    else
    {
#if defined(_M_IX86)
        base->performanceFlags = 1u << value;
#else
        // [CHOSEN, not recovered] Reproduce the x86 SHL's five-bit count mask without C++ UB.
        base->performanceFlags = 1u << (static_cast<unsigned int>(value) & 31u);
#endif
    }
}
// PE 0x10053500
int getOcclusionTerrainMaxFrames()
{
    return static_cast<RendDX9Base*>(g_rendererBase)->occlusionTerrainMaxFrames;
}
// PE 0x10053500: upper-only signed cap; negative ages are retained.
void setOcclusionTerrainMaxFrames(int value)
{
    static_cast<RendDX9Base*>(g_rendererBase)->occlusionTerrainMaxFrames = value > 10 ? 10 : value;
}
// PE 0x100536A0
int getOcclusionObjectsMaxFrames()
{
    return static_cast<RendDX9Base*>(g_rendererBase)->occlusionObjectsMaxFrames;
}
// PE 0x100536A0: the same upper-only signed cap.
void setOcclusionObjectsMaxFrames(int value)
{
    static_cast<RendDX9Base*>(g_rendererBase)->occlusionObjectsMaxFrames = value > 10 ? 10 : value;
}
// PE 0x10053850 -> 0x10004250
void setEnableHWOcclusion(bool value) { queryManagerSetHWOcclusion(g_queryManager, value); }

// PE 0x10053A00: direct access to the alpha-to-coverage byte, including writes on unsupported HW.
bool getAllowA2M() { return static_cast<RendDX9Base*>(g_rendererBase)->hasAlphaToCoverage != 0; }
void setAllowA2M(bool value) { static_cast<RendDX9Base*>(g_rendererBase)->hasAlphaToCoverage = value; }
// PE 0x10053AE0: Renderer +0x68, without an argument or return value.
void consoleStopRenderMovie() { static_cast<IRenderer*>(g_rendererBase)->slot_0x68(); }
// PE 0x10054140: activity follows Renderer, while the manager is deliberately unguarded.
bool getDraw1pZOnly() { return geom::g_bundledMeshStateManager->m_enabled9 != 0; }
void setDraw1pZOnly(bool value) { geom::g_bundledMeshStateManager->m_enabled9 = value; }

// PE 0x10058630, Vec4 copied through the published post-production interface.
Vec4 getAmbientIlluminationRange()
{
    Vec4 value;
    postProductionGetAmbientIlluminationRange(&value.x);
    return value;
}
void setAmbientIlluminationRange(const Vec4& value)
{
    postProductionSetAmbientIlluminationRange(&value.x);
}



// The six water properties (ctors 0x1005BBE0, 0x1005BF40, 0x1005C110, 0x1005C440, 0x1005C710,
// 0x1005C9A0; vtables 0x101E6328, 0x101E63B8, 0x101E6450, 0x101E64E8, 0x101E6580, 0x101E6610), all
// active while the renderer exists (0x1005B930). Each arm forwards to the Terrain singleton
// (dword_1024B930) when there is one: a read without a terrain answers zero (the empty string for
// waterNormalMap), a write without one does nothing. Water.con sets them when a level loads; the
// water shaders read the values through updateWaterConstants and the terrain material block.

// waterScroll ("Vec2") - executor 0x1005BE40: get 0x1005BEB0 (Terrain slot +0x88), set
// 0x1005BF10 (slot +0x8C).
// PE 0x1005BEB0.
Vec2 getWaterScroll()
{
    Vec2 v;
    if (geom::Terrain* const t = geom::terrain())
        return *t->getWaterScroll(&v);
    v.x = 0.0f; v.y = 0.0f;
    return v;
}
// PE 0x1005BF10.
void setWaterScroll(Vec2 v)
{
    if (geom::Terrain* const t = geom::terrain())
        t->setWaterScroll(v.x, v.y);
}

// waterAnimSpeed ("float") - executor 0x1005C090, both arms inline: slot +0x90 / +0x94, the read
// without a terrain answers flt_101DDE64 (0.0f).
float getWaterAnimSpeed()
{
    geom::Terrain* const t = geom::terrain();
    return t ? t->getWaterAnimSpeed() : 0.0f;
}
void setWaterAnimSpeed(float v)
{
    if (geom::Terrain* const t = geom::terrain())
        t->setWaterAnimSpeed(v);
}

// waterNormalMap ("std::string") - executor 0x1005C200: get 0x1005C290 (slot +0x98, else
// std::string("") from 0x101DC333), set 0x1005C310 (slot +0x9C, the name by value; the terrain
// reruns setupWater).
// PE 0x1005C290.
std::string getWaterNormalMap()
{
    geom::Terrain* const t = geom::terrain();
    return t ? t->getWaterNormalMap() : std::string("");
}
// PE 0x1005C310.
void setWaterNormalMap(std::string name)
{
    if (geom::terrain())
        geom::terrain()->setWaterNormalMap(name);
}

// waterSpecularColor ("Vec4") - executor 0x1005C5D0: get 0x1005C670 (slot +0xA0), set
// 0x1005C6D0 (slot +0xA4); the colour's alpha is the specular strength the water shaders use.
// PE 0x1005C670.
Vec4 getWaterSpecularColor()
{
    Vec4 v;
    if (geom::Terrain* const t = geom::terrain())
        return *t->getWaterSpecularColor(&v);
    v.x = 0.0f; v.y = 0.0f; v.z = 0.0f; v.w = 0.0f;
    return v;
}
// PE 0x1005C6D0.
void setWaterSpecularColor(Vec4 v)
{
    if (geom::Terrain* const t = geom::terrain())
        t->setWaterSpecularColor(v.x, v.y, v.z, v.w);
}

// waterColor ("Vec3") - executor 0x1005C890: get 0x1005C910, set 0x1005C960, which call the
// non-virtual Terrain::getWaterColor / setWaterColor (0x100DB980 / 0x100DB9A0).
// PE 0x1005C910.
Vec3 getWaterColor()
{
    if (geom::Terrain* const t = geom::terrain())
        return t->getWaterColor();
    Vec3 v;
    v.x = 0.0f; v.y = 0.0f; v.z = 0.0f;
    return v;
}
// PE 0x1005C960.
void setWaterColor(Vec3 v)
{
    if (geom::Terrain* const t = geom::terrain())
        t->setWaterColor(v);
}

// waterSpecularPower ("float") - executor 0x1005CAF0, both arms inline: slot +0xA8 / +0xAC, the
// read without a terrain answers 0.0f.
float getWaterSpecularPower()
{
    geom::Terrain* const t = geom::terrain();
    return t ? t->getWaterSpecularPower() : 0.0f;
}
void setWaterSpecularPower(float v)
{
    if (geom::Terrain* const t = geom::terrain())
        t->setWaterSpecularPower(v);
}

// Native capture adapter. The renderer's compatibility path captures at a fixed 2048 square.

void consoleMakeTopWorldScreen(U32 resolution, const std::string& name, const Vec3& position,
                               float orthoExtent)
{
    rendererMakeTopWorldScreen(resolution, renddx9abi::HostString(name), position, orthoExtent);
}

// The explicit manager tables have no compiler-declared setter interface. Preserve their
// dispatch after the renderer byte store. PE StaticMeshRenderer 0x1021C6CC +0x18 and
// RoadCompiledRenderer 0x1021DAD4 +0x18 -> 0x10121A00; SkinnedMeshRenderer 0x1021C928 +0x10
// -> 0x101240A0. The native signatures match the existing RD9_THUNK table entries.
template<class Arg> void consoleCallSetter(void* manager, unsigned int slot, Arg value)
{
    typedef void (RD9_THUNK* Fn)(void* RD9_THUNK_EDX, Arg);
    const void* const* const table = *static_cast<const void* const* const*>(manager);
    reinterpret_cast<Fn>(const_cast<void*>(table[slot / 4]))(manager RD9_THUNK_ARG, value);
}

// PE 0x10057C10: the post-production interface's +0x08/+0x04 pair, rather than direct fields.
float getTVInterference()
{
    void* const self = postProductionFrameWorkInterface(g_PostProductionFrameWorkOwner);
    const void* const* const table = *static_cast<const void* const* const*>(self);
    typedef float (RD9_THUNK* Fn)(void* RD9_THUNK_EDX);
    return reinterpret_cast<Fn>(const_cast<void*>(table[0x08 / 4]))(self RD9_THUNK_ARG);
}
void setTVInterference(float value)
{
    void* const self = postProductionFrameWorkInterface(g_PostProductionFrameWorkOwner);
#if defined(_M_IX86)
    unsigned int bits;
    std::memcpy(&bits, &value, sizeof bits);
    consoleCallSetter<unsigned int>(self, 0x04, bits);
#else
    // [CHOSEN, not recovered] The native table's FloatArg is float (passed in an FP register).
    consoleCallSetter<float>(self, 0x04, value);
#endif
}

// PE 0x10053F90: Renderer +0x6A1, then BundledMeshStateManager +0x10, unguarded.
bool get_drawBundledMeshes() { return rendererGetRenderSwitch(0x6A1); }
void set_drawBundledMeshes(bool value)
{
    rendererSetRenderSwitch(0x6A1, value);
    geom::g_bundledMeshStateManager->setEnabled(value);
}
// PE 0x10054610: Renderer +0x6A2, then StaticMeshRenderer +0x18, unguarded.
bool get_drawStaticMeshes() { return rendererGetRenderSwitch(0x6A2); }
void set_drawStaticMeshes(bool value)
{
    rendererSetRenderSwitch(0x6A2, value);
    consoleCallSetter<int>(geom::g_StaticMeshRenderer, 0x18, value);
}
// PE 0x100547C0: Renderer +0x6A3, then SkinnedMeshRenderer +0x10, unguarded.
bool get_drawSkinnedMeshes() { return rendererGetRenderSwitch(0x6A3); }
void set_drawSkinnedMeshes(bool value)
{
    rendererSetRenderSwitch(0x6A3, value);
    consoleCallSetter<unsigned char>(geom::g_SkinnedMeshRenderer, 0x10, value);
}
// PE 0x10054D20: Renderer +0x6A4, then RoadCompiledRenderer +0x18, unguarded.
bool get_drawRoads() { return rendererGetRenderSwitch(0x6A4); }
void set_drawRoads(bool value)
{
    rendererSetRenderSwitch(0x6A4, value);
    consoleCallSetter<int>(geom::g_RoadCompiledRenderer, 0x18, value);
}

// The other draw* switches only read/store their renderer byte (activity 0x1005B930).
#define BF2_RENDERER_SWITCH_ACCESSORS(name, offset)                                                 \
    bool get_##name() { return rendererGetRenderSwitch(offset); }                                   \
    void set_##name(bool on) { rendererSetRenderSwitch(offset, on); }
BF2_RENDERER_SWITCH_ACCESSORS(drawObjects, 0x69Du)
BF2_RENDERER_SWITCH_ACCESSORS(drawDeferred, 0x69Eu)
BF2_RENDERER_SWITCH_ACCESSORS(draw1pMeshes, 0x5A0u)
BF2_RENDERER_SWITCH_ACCESSORS(drawParticles, 0x69Fu)
BF2_RENDERER_SWITCH_ACCESSORS(drawSkyDome, 0x6B2u)
BF2_RENDERER_SWITCH_ACCESSORS(drawSunFlare, 0x6B3u)
BF2_RENDERER_SWITCH_ACCESSORS(drawTerrain, 0x6A5u)
BF2_RENDERER_SWITCH_ACCESSORS(drawUndergrowth, 0x6A6u)
BF2_RENDERER_SWITCH_ACCESSORS(drawOvergrowth, 0x6A7u)
BF2_RENDERER_SWITCH_ACCESSORS(drawNametags, 0x6A8u)
BF2_RENDERER_SWITCH_ACCESSORS(drawTrees, 0x6A9u)
BF2_RENDERER_SWITCH_ACCESSORS(drawPostProduction, 0x6B5u)
BF2_RENDERER_SWITCH_ACCESSORS(drawGraphs, 0x6B0u)
BF2_RENDERER_SWITCH_ACCESSORS(drawConsole, 0x6B4u)
#undef BF2_RENDERER_SWITCH_ACCESSORS
#define BF2_RENDERER_SWITCH(name)                                                                   \
    BF2_CONSOLE_PROPERTY_FN(name, bool, g_Renderer != 0, get_##name(), set_##name, kRendererConsoleTag)

template<class T> void readRendererProperty(std::istream& in, T& value) { in >> value; }
void readRendererProperty(std::istream& in, Vec3& value) { geom::readRendererConsoleVector(in, value); }
void readRendererProperty(std::istream& in, Vec4& value) { geom::readRendererConsoleVector(in, value); }
// PE 0x1005BDF0, source-level vector extraction with a reused component temporary.
void readRendererProperty(std::istream& in, Vec2& value)
{
    float component;
    char separator;
    in >> component >> separator;
    value.x = component;
    in >> component;
    value.y = component;
}

// PE 0x10051900. The shared helper the shipped property constructors call for m_argNeedsConversion
// (the type name arrives as a by-value std::string): 0 for "std::string", else -1.
int rendererArgNeedsConversion(const std::string& typeName)
{
    return typeName == "std::string" ? 0 : -1;
}

// [CHOSEN, not recovered] Local generator spelling; retail registration precedes
// argument metadata, and extraction writes persistent storage even after a failed read.
#define BF2_RENDERER_PROPERTY(name, T, initClause, activeExpr, getExpr, setCall)          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                        \
{                                                                                      \
public:                                                                                \
    BF2_CC_NAME() initClause                                                            \
    {                                                                                  \
        m_objectName = consoleDefaultName();                                            \
        m_functionName = #name;                                                         \
        m_isDynamic = true;                                                             \
        m_type = 1;                                                                    \
        m_access = consoleDefaultAccess();                                              \
        m_category = consoleDefaultCategory();                                          \
        m_minNoArgs = 0;                                                                \
        m_maxNoArgs = 1;                                                                \
        m_returnType = #T;                                                              \
        m_hasReturnValue = false;                                                       \
        consoleBindingList(kRendererConsoleTag).push_back(this);                        \
        m_argTypes[0] = #T;                                                             \
        m_argNeedsConversion[0] = rendererArgNeedsConversion(std::string(#T));          \
    }                                                                                  \
    virtual bool isObjectActive() const { return (activeExpr); }                        \
    virtual void executeObjectMethod()                                                 \
    {                                                                                  \
        if (m_argCount == 0)                                                            \
        {                                                                              \
            m_hasReturnValue = true;                                                   \
            m_returnValue = (getExpr);                                                 \
        }                                                                              \
        else if (m_argCount == 1)                                                       \
        {                                                                              \
            const T value = BF2_CC_ARG(T, 0);                                           \
            m_hasReturnValue = false;                                                  \
            setCall(value);                                                            \
        }                                                                              \
    }                                                                                  \
    virtual void setArgFromString(int index, const std::string& value)                  \
    {                                                                                  \
        if (index == 1)                                                                 \
        {                                                                              \
            static T stored;                                                           \
            std::istringstream in(value);                                              \
            readRendererProperty(in, stored);                                          \
            m_args[0] = reinterpret_cast<std::string*>(&stored);                        \
        }                                                                              \
    }                                                                                  \
    BF2_CC_RETURN_AS_STRING                                                             \
    BF2_CC_COMMON_HOOKS                                                                 \
private:                                                                               \
    T m_returnValue;                                                                    \
};                                                                                     \
static BF2_CC_NAME BF2_CC_INSTANCE;

BF2_CONSOLE_OBJECT("renderer", 2, 0)

// in the shipped static-initialiser order, ahead of fogColor.
// PE 0x10052400, 0x10052500, 0x10052560: vsync constructor, converter, executor.
// PE 0x10051AA0: the constructors' push onto this TU's console list (0x10241668), which every
// constructor inlines (consoleBindingList(kRendererConsoleTag).push_back(this)); the outlined
// copy is unreachable in 1.50: no code or data references.
BF2_CONSOLE_PROPERTY_FN(vsync, bool, g_rendererBase != 0,
                        getVSync(), setVSync, kRendererConsoleTag)
// PE 0x100525E0, 0x100526D0, 0x10052730: presentAsync constructor, converter, executor.
BF2_CONSOLE_PROPERTY_FN(presentAsync, bool, g_rendererBase != 0,
                        getPresentAsync(), setPresentAsync, kRendererConsoleTag)
// PE 0x10052790, 0x10052880, 0x100528E0: presentSpinIfBusy constructor, converter, executor.
BF2_CONSOLE_PROPERTY_FN(presentSpinIfBusy, bool, g_rendererBase != 0,
                        getPresentSpinIfBusy(), setPresentSpinIfBusy, kRendererConsoleTag)

class RendererClearColorBinding : public ConsoleObjectBaseImpl
{
public:
    // PE 0x10052940: constructor (type 1, dynamic, 0..1 "BaseVector3<int>" argument).
    RendererClearColorBinding()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "clearColor";
        m_type = 1;
        m_minNoArgs = 0;
        m_maxNoArgs = 1;
        m_returnType = "BaseVector3<int>";
        m_hasReturnValue = false;
        m_isDynamic = true;
        m_argTypes[0] = "BaseVector3<int>";
        m_argNeedsConversion[0] = -1;
        consoleBindingList(kRendererConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return g_rendererBase != 0; }
    // PE 0x10052A30: executor.
    virtual void executeObjectMethod()
    {
        if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = getConsoleClearColor();
        }
        else if (m_argCount == 1)
        {
            const ConsoleClearColorValue value = BF2_CC_ARG(ConsoleClearColorValue, 0);
            m_hasReturnValue = false;
            setConsoleClearColor(value);
        }
    }
    // PE 0x10052B70, 0x10052BD0: converter (guarded static parse target) and the integer-vector extraction.
    virtual void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static ConsoleClearColorValue parsed;
            std::istringstream in(value);
            int component;
            char separator;
            in >> component >> separator;
            parsed.x = component;
            in >> component >> separator;
            parsed.y = component;
            in >> component;
            parsed.z = component;
            m_args[0] = reinterpret_cast<std::string*>(&parsed);
        }
    }
    // PE 0x10052AB0, 0x10052B20: return formatter and the integer-vector insertion ('/' separators).
    virtual std::string getReturnValueAsString() const
    {
        if (!m_hasReturnValue)
            return std::string();
        std::ostringstream out;
        out << m_returnValue.x << '/' << m_returnValue.y << '/' << m_returnValue.z;
        return out.str();
    }
    BF2_CC_COMMON_HOOKS
private:
    ConsoleClearColorValue m_returnValue;
};
static RendererClearColorBinding s_clearColor;

// PE 0x10052C40, 0x10052D30: xpPerfFlags constructor, converter.
BF2_CONSOLE_PROPERTY_FN(xpPerfFlags, int, g_rendererBase != 0,
                        getXpPerfFlags(), setXpPerfFlags, kRendererConsoleTag)
// PE 0x10052DE0, 0x10052ED0, 0x10052F40: xpPerfFlags2 constructor, return formatter, converter.
BF2_CONSOLE_PROPERTY_FN(xpPerfFlags2, int, g_rendererBase != 0,
                        getXpPerfFlags(), setXpPerfFlags2, kRendererConsoleTag)

// screenDumpPath - ctor 0x10052FF0 (type "std::string", dynamic). Read arm 0x100530F0 -> the
// directory getter 0x10004FB0, write arm 0x1005311D -> its setter 0x10004FA0.
// PE 0x100530E0, 0x10053150: screenDumpPath executor, converter.
BF2_CONSOLE_PROPERTY_FN(screenDumpPath, std::string, g_rendererBase != 0,
                        rendererGetScreenDumpPath(g_rendererBase), setScreenDumpPath, kRendererConsoleTag)

// dumpScreen - ctor 0x100531D0 (method, "void", 0..1 "std::string" arguments, not dynamic),
// active while the renderer exists (0x100524F0). execute 0x100532B0: no argument requests an
// automatically numbered capture with the empty name, one argument the named capture.
// PE 0x100532B0, 0x10053330: dumpScreen executor, converter.
BF2_RENDERER_CONSOLE_METHOD_0_1_VOID(dumpScreen, rendererRequestScreenDump, g_rendererBase != 0,
                                     std::string, std::string(""), kRendererConsoleTag)

// PE 0x100533B0, 0x100534A0: occlusionTerrainMaxFrames constructor, converter.
BF2_CONSOLE_PROPERTY_FN(occlusionTerrainMaxFrames, int, g_rendererBase != 0,
                        getOcclusionTerrainMaxFrames(), setOcclusionTerrainMaxFrames, kRendererConsoleTag)
// PE 0x10053550, 0x10053640: occlusionObjectsMaxFrames constructor, converter.
BF2_CONSOLE_PROPERTY_FN(occlusionObjectsMaxFrames, int, g_rendererBase != 0,
                        getOcclusionObjectsMaxFrames(), setOcclusionObjectsMaxFrames, kRendererConsoleTag)
// PE 0x100536F0, 0x100537F0: enableHWOcclusion constructor, converter.
BF2_CONSOLE_PROPERTY_FN(enableHWOcclusion, bool, g_queryManager != 0,
                        queryManagerGetHWOcclusion(g_queryManager), setEnableHWOcclusion, kRendererConsoleTag)

// PE 0x100538B0, 0x100539A0: allowA2M constructor, converter.
BF2_CONSOLE_PROPERTY_FN(allowA2M, bool, g_rendererBase != 0,
                        getAllowA2M(), setAllowA2M, kRendererConsoleTag)
// PE 0x10053A50: stopRenderMovie constructor.
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(stopRenderMovie, consoleStopRenderMovie,
                                   g_rendererBase != 0, kRendererConsoleTag)

// The draw* switches, ctors 0x10053B00..0x10055740 (between stopRenderMovie and makeTopWorldScreen in the
// shipped initialiser), including the BundledMeshStateManager's +0x09 draw1pZOnly byte.
// PE 0x10053B00 (constructor) / 0x10053BF0 (converter).
// PE 0x10053BF0: drawObjects converter.
BF2_RENDERER_SWITCH(drawObjects)
// PE 0x10053CA0 (constructor) / 0x10053D90 (converter).
// PE 0x10053D90: drawDeferred converter.
BF2_RENDERER_SWITCH(drawDeferred)
// PE 0x10053E40, 0x10053F30: drawBundledMeshes constructor, converter.
BF2_RENDERER_SWITCH(drawBundledMeshes)
// PE 0x10053FF0, 0x100540E0: draw1pZOnly constructor, converter.
BF2_CONSOLE_PROPERTY_FN(draw1pZOnly, bool, g_Renderer != 0,
                        getDraw1pZOnly(), setDraw1pZOnly, kRendererConsoleTag)
// PE 0x10054180 (constructor) / 0x10054270 (converter).
// PE 0x10054270: draw1pMeshes converter.
BF2_RENDERER_SWITCH(draw1pMeshes)
// PE 0x10054320 (constructor) / 0x10054410 (converter).
// PE 0x10054410: drawParticles converter.
BF2_RENDERER_SWITCH(drawParticles)
// PE 0x100544C0, 0x100545B0: drawStaticMeshes constructor, converter.
BF2_RENDERER_SWITCH(drawStaticMeshes)
// PE 0x10054670, 0x10054760: drawSkinnedMeshes constructor, converter.
BF2_RENDERER_SWITCH(drawSkinnedMeshes)
// PE 0x10054820 (constructor) / 0x10054910 (converter).
// PE 0x10054910: drawSkyDome converter.
BF2_RENDERER_SWITCH(drawSkyDome)
// PE 0x100549C0 (constructor).
// PE 0x10054B20 (converter: `>> bool` straight into the persistent static, no state test).
// PE 0x10054AB0, 0x10054B20: drawSunFlare return formatter, converter.
BF2_RENDERER_SWITCH(drawSunFlare)
// PE 0x10054BD0, 0x10054CC0: drawRoads constructor, converter.
BF2_RENDERER_SWITCH(drawRoads)
// PE 0x10054D80 (constructor) / 0x10054E70 (converter).
// PE 0x10054E70: drawTerrain converter.
BF2_RENDERER_SWITCH(drawTerrain)
// PE 0x10054F20 (constructor) / 0x10055010 (converter).
// PE 0x10055010: drawUndergrowth converter.
BF2_RENDERER_SWITCH(drawUndergrowth)
// PE 0x100550C0 (constructor) / 0x100551B0 (converter).
// PE 0x100551B0: drawOvergrowth converter.
BF2_RENDERER_SWITCH(drawOvergrowth)
// PE 0x10055260 (constructor).
// PE 0x10055350 (converter: `>> bool` straight into the persistent static, no state test).
// PE 0x10055350: drawNametags converter.
BF2_RENDERER_SWITCH(drawNametags)
// PE 0x10055400 (constructor) / 0x100554F0 (converter).
// PE 0x100554F0: drawTrees converter.
BF2_RENDERER_SWITCH(drawTrees)
// PE 0x100555A0 (constructor) / 0x10055690 (converter).
// PE 0x10055690: drawPostProduction converter.
BF2_RENDERER_SWITCH(drawPostProduction)
// PE 0x10055740 (constructor) / 0x10055830 (converter).
// PE 0x10055830: drawGraphs converter.
BF2_RENDERER_SWITCH(drawGraphs)

// PE 0x100558E0, 0x10055A90, 0x10055B20: makeTopWorldScreen constructor, executor, converter.
BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(makeTopWorldScreen, consoleMakeTopWorldScreen, g_Renderer != 0,
                                   U32, std::string, Vec3, float, kRendererConsoleTag)

// PE 0x10055E60 / 0x10056010.
// PE 0x10055D10, 0x10055E00: nightMode constructor, converter.
// PE 0x100821D0
BF2_CONSOLE_PROPERTY_FN(nightMode, uint, g_Renderer != 0,
                        rendererGetNightMode(), rendererSetNightMode, kRendererConsoleTag)
// PE 0x10055EB0, 0x10055FB0: nightVisionEnabled constructor, converter.
BF2_CONSOLE_PROPERTY_FN(nightVisionEnabled, bool, g_renderTargetSystem != 0,
                        postProductionGetNightVisionEnabled(), postProductionSetNightVisionEnabled,
                        kRendererConsoleTag)

// PE 0x10056070, 0x100561B0: nightVisionGradient constructor, converter.
BF2_RENDERER_WRITEONLY(nightVisionGradient, setNightVisionGradient)
// PE 0x10056230, 0x10056320: nightVisionMaxPower constructor, converter.
BF2_CONSOLE_PROPERTY_FN(nightVisionMaxPower, float, g_Renderer != 0,
                        getNightVisionMaxPower(), setNightVisionMaxPower, kRendererConsoleTag)
// PE 0x10056400, 0x100564F0: nightVisionRegenRPS constructor, converter.
BF2_CONSOLE_PROPERTY_FN(nightVisionRegenRPS, float, g_Renderer != 0,
                        getNightVisionRegenRPS(), setNightVisionRegenRPS, kRendererConsoleTag)
// PE 0x100566F0 / 0x10056900 / 0x10056AA0; writes also reset the timer mark.
// PE 0x100565A0, 0x10056690: fakeHDRBlendingTimeLight constructor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRBlendingTimeLight, double, g_Renderer != 0,
                        rendererTailDouble(0x8C0), rendererSetFakeHDRBlendingTimeLight, kRendererConsoleTag)
// PE 0x10056740, 0x10056830, 0x100568A0: fakeHDRBlendingTimeDark constructor, return formatter, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRBlendingTimeDark, double, g_Renderer != 0,
                        rendererTailDouble(0x8C8), rendererSetFakeHDRBlendingTimeDark, kRendererConsoleTag)
// PE 0x10056950, 0x10056A40: fakeHDRBlendingFactor constructor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRBlendingFactor, float, g_Renderer != 0,
                        rendererTailFloat(0x8BC), rendererSetFakeHDRBlendingFactor, kRendererConsoleTag)
// PE 0x10056B00, 0x10056BF0, 0x10056C70: fakeHDRHorizWeights constructor, executor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRHorizWeights, std::string, g_renderTargetSystem != 0,
                        getFakeHDRHorizWeights(), setFakeHDRHorizWeights, kRendererConsoleTag)
// PE 0x10056CF0, 0x10056DE0, 0x10056E90: fakeHDRVertWeights constructor, executor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRVertWeights, std::string, g_renderTargetSystem != 0,
                        getFakeHDRVertWeights(), setFakeHDRVertWeights, kRendererConsoleTag)
// PE 0x10056F10, 0x10057000, 0x10057050: fakeHDRWeights constructor, executor (one argument:
// clears the has-return flag +0xA0, copies the string, calls setFakeHDRWeights), converter.
BF2_RENDERER_WRITEONLY(fakeHDRWeights, setFakeHDRWeights)
// PE 0x100570D0, 0x100571C0: fakeHDRPassGate constructor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDRPassGate, float, g_renderTargetSystem != 0,
                        getFakeHDRPassGate(), setFakeHDRPassGate, kRendererConsoleTag)
// PE 0x100573E0 / 0x10057570 / 0x10057710 / 0x100578B0 / 0x10057A60.
// PE 0x10057280, 0x10057380: glowEnabled constructor, converter.
BF2_CONSOLE_PROPERTY_FN(glowEnabled, bool, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetGlowEnabled(), postProductionSetConsoleGlowEnabled,
                        kRendererConsoleTag)
// PE 0x10057420, 0x10057510: glowStrength constructor, converter.
BF2_CONSOLE_PROPERTY_FN(glowStrength, float, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetGlowStrength(), postProductionSetGlowStrength,
                        kRendererConsoleTag)
// PE 0x100575C0, 0x100576B0: fakeHDREnabled constructor, converter.
BF2_CONSOLE_PROPERTY_FN(fakeHDREnabled, bool, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetFakeHDREnabled(), postProductionSetFakeHDREnabled,
                        kRendererConsoleTag)
// PE 0x10057760, 0x10057850: lightBlurStrength constructor, converter.
BF2_CONSOLE_PROPERTY_FN(lightBlurStrength, float, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetLightBlurStrength(), postProductionSetLightBlurStrength,
                        kRendererConsoleTag)
// PE 0x10057910, 0x10057A00: tearGasStrength constructor, converter.
BF2_CONSOLE_PROPERTY_FN(tearGasStrength, float, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetTearGasStrength(), postProductionSetTearGasStrength,
                        kRendererConsoleTag)
// PE 0x10057AC0, 0x10057BB0: tvInterference constructor, converter.
BF2_CONSOLE_PROPERTY_FN(tvInterference, float, g_PostProductionFrameWorkOwner != 0,
                        getTVInterference(), setTVInterference,
                        kRendererConsoleTag)
// PE 0x10057C70, 0x10057D60: tvGranularity constructor, converter.
BF2_CONSOLE_PROPERTY_FN(tvGranularity, float, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetTVGranularity(), postProductionSetTVGranularity,
                        kRendererConsoleTag)
// PE 0x10057E10, 0x10057F00: tvAmbient constructor, converter.
BF2_CONSOLE_PROPERTY_FN(tvAmbient, float, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetTVAmbient(), postProductionSetTVAmbient,
                        kRendererConsoleTag)
// PE 0x10057FB0, 0x100580B0, 0x10058120: tvColor constructor, return formatter, converter.
BF2_CONSOLE_PROPERTY_FN(tvColor, Vec3, g_PostProductionFrameWorkOwner != 0,
                        getTVColor(), setTVColor, kRendererConsoleTag)
// PE 0x10058220, 0x10058310: tvEnabled constructor, converter.
BF2_CONSOLE_PROPERTY_FN(tvEnabled, bool, g_PostProductionFrameWorkOwner != 0,
                        postProductionGetTVEnabled(), postProductionSetTVEnabled,
                        kRendererConsoleTag)

// PE 0x100583B0, 0x10058510: ambientIlluminationRange constructor, converter.
BF2_CONSOLE_PROPERTY_FN(ambientIlluminationRange, Vec4, g_PostProductionFrameWorkOwner != 0,
                        getAmbientIlluminationRange(), setAmbientIlluminationRange,
                        kRendererConsoleTag)
// PE 0x10058850 converter / 0x100588D0 executor.
// PE 0x100587B0, 0x100588D0: fogColor return formatter, executor.
BF2_RENDERER_PROPERTY(fogColor, Vec3, : m_returnValue(), g_PostProductionFrameWorkOwner != 0,
                      getFogColor(), setFogColor)
// PE 0x10058A50, 0x10058AD0: waterFogColor converter, executor.
BF2_CONSOLE_PROPERTY_FN(waterFogColor, Vec3, g_PostProductionFrameWorkOwner != 0,
                        getWaterFogColor(), setWaterFogColor, kRendererConsoleTag)
// PE 0x10058C50, 0x10058CC0, 0x10058D50: waterFogStartEndAndBase return formatter, converter, executor.
BF2_CONSOLE_PROPERTY_FN(waterFogStartEndAndBase, Vec4, g_PostProductionFrameWorkOwner != 0,
                        getWaterFogStartEndAndBase(), setWaterFogStartEndAndBase, kRendererConsoleTag)

// PE 0x10058DE0 (constructor) / 0x10058ED0 (converter).
// PE 0x10058ED0: distanceCullConst converter.
BF2_CONSOLE_PROPERTY_FN(distanceCullConst, float, g_Renderer != 0,
                        get_distanceCullConst(), set_distanceCullConst, kRendererConsoleTag)
// PE 0x10058F80 (constructor) / 0x10059070 (converter).
// PE 0x10059070: distanceCullConstPCO converter.
BF2_CONSOLE_PROPERTY_FN(distanceCullConstPCO, float, g_Renderer != 0,
                        get_distanceCullConstPCO(), set_distanceCullConstPCO, kRendererConsoleTag)
// PE 0x10059120, 0x10059210: minCullDistance constructor, converter.
BF2_CONSOLE_PROPERTY_FN(minCullDistance, float, g_Renderer != 0,
                        getMinCullDistance(), setMinCullDistance, kRendererConsoleTag)
// PE 0x100592D0, 0x100593C0: forceSkinnedMeshLod constructor, converter.
BF2_CONSOLE_PROPERTY_FN(forceSkinnedMeshLod, int, g_Renderer != 0,
                        rendererGetSkinnedMeshLod(), rendererSetSkinnedMeshLod, kRendererConsoleTag)
// PE 0x10059470, 0x10059560: forceBundledMeshLod constructor, converter.
BF2_CONSOLE_PROPERTY_FN(forceBundledMeshLod, int, g_Renderer != 0,
                        rendererGetBundledMeshLod(), rendererSetBundledMeshLod, kRendererConsoleTag)

// PE 0x10059610, 0x10059700: forceStaticMeshSkipLod constructor, converter.
BF2_CONSOLE_PROPERTY_FN(forceStaticMeshSkipLod, int, g_Renderer != 0,
                        getForceStaticMeshSkipLod(), setForceStaticMeshSkipLod, kRendererConsoleTag)
// PE 0x100597B0, 0x100598A0: forceStaticMeshMaxPolyPercentage constructor, converter.
BF2_CONSOLE_PROPERTY_FN(forceStaticMeshMaxPolyPercentage, int, g_Renderer != 0,
                        getForceStaticMeshMaxPolyPercentage(), setForceStaticMeshMaxPolyPercentage,
                        kRendererConsoleTag)
// PE 0x10059950 (constructor) / 0x10059A40 (converter).
// PE 0x10059A40: tweakNearPlane converter.
BF2_CONSOLE_PROPERTY_FN(tweakNearPlane, float, g_Renderer != 0,
                        get_tweakNearPlane(), set_tweakNearPlane, kRendererConsoleTag)
// PE 0x10059AF0 (constructor) / 0x10059BE0 (converter).
// PE 0x10059BE0: tweakNearPlane1p converter.
BF2_CONSOLE_PROPERTY_FN(tweakNearPlane1p, float, g_Renderer != 0,
                        get_tweakNearPlane1p(), set_tweakNearPlane1p, kRendererConsoleTag)
// PE 0x10059C90 (constructor) / 0x10059D80 (converter).
// PE 0x10059D80: tweakFarPlane1p converter.
BF2_CONSOLE_PROPERTY_FN(tweakFarPlane1p, float, g_Renderer != 0,
                        get_tweakFarPlane1p(), set_tweakFarPlane1p, kRendererConsoleTag)
// PE 0x10059E30 (constructor) / 0x10059F20 (converter).
// PE 0x10059F20: coronaFadeSpeed converter.
BF2_CONSOLE_PROPERTY_FN(coronaFadeSpeed, float, g_Renderer != 0,
                        get_coronaFadeSpeed(), set_coronaFadeSpeed, kRendererConsoleTag)
// PE 0x10059FD0, 0x1005A0C0: allowOnDemandPostProcessing constructor, converter.
BF2_CONSOLE_PROPERTY_FN(allowOnDemandPostProcessing, bool, g_Renderer != 0,
                        getAllowOnDemandPostProcessing(), setAllowOnDemandPostProcessing,
                        kRendererConsoleTag)
// PE 0x1005A170 (constructor) / 0x1005A260 (converter).
// PE 0x1005A260: divAccum converter.
BF2_CONSOLE_PROPERTY_FN(divAccum, float, g_Renderer != 0,
                        get_divAccum(), set_divAccum, kRendererConsoleTag)
// PE 0x1005A310, 0x1005A400: ambientSun constructor, converter.
BF2_CONSOLE_PROPERTY_FN(ambientSun, bool, g_Renderer != 0,
                        getAmbientSun(), setAmbientSun, kRendererConsoleTag)

// The three global mesh LOD distance scales (ctors 0x1005A4B0 / 0x1005A650 / 0x1005A7F0, type
// "float"), active while g_Renderer exists (0x1005B930). Every level's Init.con sets them.
// PE 0x1005A5A0: globalStaticMeshLodDistanceScale converter.
BF2_CONSOLE_PROPERTY_FN(globalStaticMeshLodDistanceScale, float, g_Renderer != 0,
                        getGlobalStaticMeshLodDistanceScale(), setGlobalStaticMeshLodDistanceScale,
                        kRendererConsoleTag)
// PE 0x1005A650, 0x1005A740: globalBundleMeshLodDistanceScale constructor, converter.
BF2_CONSOLE_PROPERTY_FN(globalBundleMeshLodDistanceScale, float, g_Renderer != 0,
                        getGlobalBundleMeshLodDistanceScale(), setGlobalBundleMeshLodDistanceScale,
                        kRendererConsoleTag)
// PE 0x1005A7F0, 0x1005A8E0: globalSkinnedMeshLodDistanceScale constructor, converter.
BF2_CONSOLE_PROPERTY_FN(globalSkinnedMeshLodDistanceScale, float, g_Renderer != 0,
                        getGlobalSkinnedMeshLodDistanceScale(), setGlobalSkinnedMeshLodDistanceScale,
                        kRendererConsoleTag)

// PE 0x1005A990, 0x1005AA80: renderAheadLimit constructor, converter.
BF2_CONSOLE_PROPERTY_FN(renderAheadLimit, uint, g_Renderer != 0,
                        getRenderAheadLimit(), setRenderAheadLimit, kRendererConsoleTag)
// PE 0x1005AB30, 0x1005AC20, 0x1005D050
BF2_CONSOLE_PROPERTY_FN(qualityLodEnabled, bool, g_Renderer != 0,
                        getQualityLodEnabled(), setQualityLodEnabled, kRendererConsoleTag)

// PE 0x1005ACD0, 0x1005B560, 0x1005AE00
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setQualityLodDistanceSTM, setQualityLodDistanceSTM,
                                   g_Renderer != 0, int, float, kRendererConsoleTag)
// PE 0x1005AEE0, 0x10081F00, 0x1005AFD0
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getQualityLodDistanceSTM, getQualityLodDistanceSTM,
                               float, g_Renderer != 0, int, kRendererConsoleTag)
// PE 0x1005B080, 0x1005B1B0
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setQualityLodDistanceSKM, setQualityLodDistanceSKM,
                                   g_Renderer != 0, int, float, kRendererConsoleTag)
// PE 0x1005B290, 0x1005B380
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getQualityLodDistanceSKM, getQualityLodDistanceSKM,
                               float, g_Renderer != 0, int, kRendererConsoleTag)
// PE 0x1005B430, 0x1005B580
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setQualityLodDistanceBM, setQualityLodDistanceBM,
                                   g_Renderer != 0, int, float, kRendererConsoleTag)
// PE 0x1005B660, 0x1005B750
BF2_CONSOLE_METHOD_1_RET_ACTIVE(getQualityLodDistanceBM, getQualityLodDistanceBM,
                               float, g_Renderer != 0, int, kRendererConsoleTag)
// PE 0x1005B800, 0x1005B940
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(setQualityLodDistanceALL, setQualityLodDistanceALL,
                                   g_Renderer != 0, int, float, kRendererConsoleTag)
// PE 0x1005BA30, 0x1005BB20
BF2_CONSOLE_PROPERTY_FN(isNightMap, bool, g_Renderer != 0,
                        getIsNightMap(), setIsNightMap, kRendererConsoleTag)

// The water properties, in their constructors' order (0x1005BBE0..0x1005C9A0), just ahead of
// drawHud (0x1005CB70).
// PE 0x1005BBE0 constructor; return formatter 0x1005BCD0 (components through 0x1005BD40).
// PE 0x1005BD70 converter: guarded zeroed static Vec2, readRendererProperty into it, pointer stored.
// PE 0x1005BD70
// PE 0x1005BCD0
BF2_RENDERER_PROPERTY(waterScroll, Vec2, : m_returnValue(), g_Renderer != 0,
                      getWaterScroll(), setWaterScroll)
// PE 0x1005BF40 constructor / 0x1005C030 converter.
// PE 0x1005C030
BF2_RENDERER_PROPERTY(waterAnimSpeed, float, , g_Renderer != 0,
                      getWaterAnimSpeed(), setWaterAnimSpeed)
// PE 0x1005C110 constructor / 0x1005C3C0 converter; executor 0x1005C200.
// PE 0x1005C3C0
BF2_RENDERER_PROPERTY(waterNormalMap, std::string, , g_Renderer != 0,
                      getWaterNormalMap(), setWaterNormalMap)
// PE 0x1005C440 constructor / 0x1005C540 converter.
// PE 0x1005C540
BF2_RENDERER_PROPERTY(waterSpecularColor, Vec4, : m_returnValue(), g_Renderer != 0,
                      getWaterSpecularColor(), setWaterSpecularColor)
// PE 0x1005C710 constructor / 0x1005C810 converter.
// PE 0x1005C810
BF2_RENDERER_PROPERTY(waterColor, Vec3, : m_returnValue(), g_Renderer != 0,
                      getWaterColor(), setWaterColor)
// PE 0x1005C9A0 constructor / 0x1005CA90 converter.
// PE 0x1005CA90
BF2_RENDERER_PROPERTY(waterSpecularPower, float, , g_Renderer != 0,
                      getWaterSpecularPower(), setWaterSpecularPower)

// SetConsoleClassDefaults("renderer", 1, 0) (0x101CE8CE) precedes drawHud: drawHud, drawConsole,
// drawFps and the watermark rows carry access level 1.
BF2_CONSOLE_OBJECT("renderer", 1, 0)

// drawHud - ctor 0x1005CB70 (type "bool"), active while g_Renderer exists (0x1005B930).
// PE 0x1005CC60
BF2_CONSOLE_PROPERTY_FN(drawHud, bool, g_Renderer != 0,
                        rendererGetDrawHud(), rendererSetDrawHud, kRendererConsoleTag)
// PE 0x1005CD10 constructor / 0x1005CE00 converter.
// PE 0x1005CE00
BF2_RENDERER_PROPERTY(drawConsole, bool, , g_Renderer != 0,
                      get_drawConsole(), set_drawConsole)
#undef BF2_RENDERER_PROPERTY
// PE 0x1005CFA0
BF2_CONSOLE_PROPERTY_FN(drawFps, int, g_Renderer != 0,
                        rendererGetDrawFps(), rendererSetDrawFps, kRendererConsoleTag)
// PE 0x1005D0A0, 0x1005D190
BF2_CONSOLE_PROPERTY_FN(drawWatermark, bool, g_Renderer != 0,
                        getDrawWatermark(), setDrawWatermark, kRendererConsoleTag)
// PE 0x1005D330: changing the name does not reload the texture.
// PE 0x1005D240, 0x1005C350, 0x1005D3B0
BF2_CONSOLE_PROPERTY_FN(watermarkFilename, std::string, g_Renderer != 0,
                        rendererGetWatermarkFilename(), rendererSetWatermarkFilename, kRendererConsoleTag)
// PE 0x1005D430, 0x1005D520
BF2_CONSOLE_PROPERTY_FN(watermarkScale, float, g_Renderer != 0,
                        getWatermarkScale(), setWatermarkScale, kRendererConsoleTag)
// PE 0x1005D5D0, 0x1005D6C0, 0x1005D750
BF2_CONSOLE_PROPERTY_FN(watermarkPos, Vec2, g_Renderer != 0,
                        getWatermarkPos(), setWatermarkPos, kRendererConsoleTag)

// shadermanager - SetConsoleClassDefaults("shadermanager", 2, 0) between drawFps and texturemanager
// in the shipped initialiser. Every binding is active while the shader manager exists (0x1005E850).
// reloadAllEffects (ctor 0x1005D860, executor 0x1005D8F0 -> 0x10023540), reloadEffect (0x1005D910,
// executor 0x1005DA10 -> 0x10023690), listEffects (0x1005DAE0, executor 0x1005DB70 -> 0x10022A80),
// then the eight bool switches (ctors 0x1005DB90 .. 0x1005E760; ShaderManager.cpp lists the arms).
void consoleReloadAllEffects() { shaderManagerReloadAllEffects(g_shaderManager); }

bool getCompileUsePS2A()                  { return shaderManagerGetConsoleSwitch(0); }
void setCompileUsePS2A(bool v)            { shaderManagerSetConsoleSwitch(0, v); }
bool getCompilePartialPrecisionTypes()    { return shaderManagerGetConsoleSwitch(1); }
void setCompilePartialPrecisionTypes(bool v) { shaderManagerSetConsoleSwitch(1, v); }
bool getCompileUsePartialPrecision()      { return shaderManagerGetConsoleSwitch(2); }
void setCompileUsePartialPrecision(bool v) { shaderManagerSetConsoleSwitch(2, v); }
bool getCompileUsePreShaders()            { return shaderManagerGetConsoleSwitch(3); }
void setCompileUsePreShaders(bool v)      { shaderManagerSetConsoleSwitch(3, v); }
bool getCompileSkipOptimizations()        { return shaderManagerGetConsoleSwitch(4); }
void setCompileSkipOptimizations(bool v)  { shaderManagerSetConsoleSwitch(4, v); }
bool getCompileWithDebug()                { return shaderManagerGetConsoleSwitch(5); }
void setCompileWithDebug(bool v)          { shaderManagerSetConsoleSwitch(5, v); }
bool getCompileDebugTerrain()             { return shaderManagerGetConsoleSwitch(6); }
void setCompileDebugTerrain(bool v)       { shaderManagerSetConsoleSwitch(6, v); }
bool getByPassDiceStates()                { return shaderManagerGetConsoleSwitch(7); }
void setByPassDiceStates(bool v)          { shaderManagerSetConsoleSwitch(7, v); }

BF2_CONSOLE_OBJECT("shadermanager", 2, 0)
// PE 0x1005D860
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(reloadAllEffects, consoleReloadAllEffects, g_shaderManager != 0,
                                   kRendererConsoleTag)
// PE 0x1005D910, 0x1005DA60
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(reloadEffect, shaderManagerConsoleReloadEffect,
                                   g_shaderManager != 0, std::string, kRendererConsoleTag)
// PE 0x1005DAE0
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(listEffects, shaderManagerListEffects, g_shaderManager != 0,
                                   kRendererConsoleTag)
// PE 0x1005DB90, 0x1005DCE0, 0x1005DC80
BF2_CONSOLE_PROPERTY_FN(compileUsePS2A, bool, g_shaderManager != 0,
                        getCompileUsePS2A(), setCompileUsePS2A, kRendererConsoleTag)
// PE 0x1005DD40, 0x1005DE90, 0x1005DE30
BF2_CONSOLE_PROPERTY_FN(compilePartialPrecisionTypes, bool, g_shaderManager != 0,
                        getCompilePartialPrecisionTypes(), setCompilePartialPrecisionTypes,
                        kRendererConsoleTag)
// PE 0x1005DEF0, 0x1005E040, 0x1005DFE0
BF2_CONSOLE_PROPERTY_FN(compileUsePartialPrecision, bool, g_shaderManager != 0,
                        getCompileUsePartialPrecision(), setCompileUsePartialPrecision,
                        kRendererConsoleTag)
// PE 0x1005E0A0, 0x1005E1F0, 0x1005E190
BF2_CONSOLE_PROPERTY_FN(compileUsePreShaders, bool, g_shaderManager != 0,
                        getCompileUsePreShaders(), setCompileUsePreShaders, kRendererConsoleTag)
// PE 0x1005E250, 0x1005E3A0, 0x1005E340
BF2_CONSOLE_PROPERTY_FN(compileSkipOptimizations, bool, g_shaderManager != 0,
                        getCompileSkipOptimizations(), setCompileSkipOptimizations,
                        kRendererConsoleTag)
// PE 0x1005E400, 0x1005E550, 0x1005E4F0
BF2_CONSOLE_PROPERTY_FN(compileWithDebug, bool, g_shaderManager != 0,
                        getCompileWithDebug(), setCompileWithDebug, kRendererConsoleTag)
// PE 0x1005E5B0, 0x1005E700, 0x1005E6A0
BF2_CONSOLE_PROPERTY_FN(compileDebugTerrain, bool, g_shaderManager != 0,
                        getCompileDebugTerrain(), setCompileDebugTerrain, kRendererConsoleTag)
// PE 0x1005E760, 0x1005E860
BF2_CONSOLE_PROPERTY_FN(byPassDiceStates, bool, g_shaderManager != 0,
                        getByPassDiceStates(), setByPassDiceStates, kRendererConsoleTag)

// texturemanager.customTextureSuffix - ctor 0x1005E910 (type "std::string", dynamic), active
// while the texture manager exists (0x1005EA00). Level Init.con files set it to pick their
// camouflage texture variant ("Woodland" on Dalian Plant, "" on Operation Clean Sweep).
BF2_CONSOLE_OBJECT("texturemanager", 2, 0)
// PE 0x1005EA90
BF2_CONSOLE_PROPERTY_FN(customTextureSuffix, std::string, g_textureManager != 0,
                        textureManagerGetCustomTextureSuffix(), textureManagerSetCustomTextureSuffix,
                        kRendererConsoleTag)

// [CHOSEN, not recovered] OpenBF2 mod: pure d3dx9_43 switches (D3dxCompile.h, pureSwitches). Each compile reads
// them again, so a change applies to the next shader built; renamed-away cache folder needed for shaders
// that were already built. Members "dx9.*" of the openbf2 object.
bool getDx9Gec() { return ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().gec != 0; }
void setDx9Gec(bool v) { ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().gec = v ? 1 : 0; }
bool getDx9Legacy31() { return ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().legacy31 != 0; }
void setDx9Legacy31(bool v) { ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().legacy31 = v ? 1 : 0; }
bool getDx9FailLog() { return ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().failLog != 0; }
void setDx9FailLog(bool v) { ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().failLog = v ? 1 : 0; }
bool getDx9SkipPs1x() { return ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().skipPs1x != 0; }
void setDx9SkipPs1x(bool v) { ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().skipPs1x = v ? 1 : 0; }
int getCoarseShading() { return ::bf2d9::coarseShading().load(); }
void setCoarseShading(int v) { ::bf2d9::coarseShading().store(v < 0 ? 0 : v > 3 ? 3 : v); }
int getCoarseSmoke() { return ::bf2d9::coarseSmoke().load(); }
void setCoarseSmoke(int v) { ::bf2d9::coarseSmoke().store(v < 0 ? 0 : v > 3 ? 3 : v); }
int getCoarseWater() { return ::bf2d9::coarseWater().load(); }
void setCoarseWater(int v) { ::bf2d9::coarseWater().store(v < 0 ? 0 : v > 3 ? 3 : v); }
bool getHdr() { return ::bf2d9::hdrWish().on.load(); }
void setHdr(bool v) { ::bf2d9::hdrWish().on.store(v); }
float getHdrWhite() { return ::bf2d9::hdrWish().white.load(); }
void setHdrWhite(float v) { ::bf2d9::hdrWish().white.store(v > 0.0f ? v : 0.0f); }
float getHdrBrightest() { return ::bf2d9::hdrWish().brightest.load(); }
void setHdrBrightest(float v) { ::bf2d9::hdrWish().brightest.store(v > 0.0f ? v : 0.0f); }
int getBindless() { return ::bf2rhi::bindlessMode() > 0 ? ::bf2rhi::bindlessMode() : 0; }
void setBindless(int v) { ::bf2rhi::bindlessSwitch().store(v < 0 ? 0 : v > 2 ? 2 : v); }
int getSteadyShaders() { return ::bf2rhi::steadyOn() ? 1 : 0; }
void setSteadyShaders(int v) { ::bf2rhi::steadySwitch().store(v > 0 ? 1 : 0); }
int getDrawLater() { return ::bf2rhi::drawLaterOn() ? 1 : 0; }
void setDrawLater(int v) { ::bf2rhi::drawLaterSwitch().store(v > 0 ? 1 : 0); }
int getDepthFirst() { return ::bf2rhi::depthFirstMode(); }
void setDepthFirst(int v) { ::bf2rhi::depthFirstSwitch().store(v < 0 ? 0 : v > 2 ? 2 : v); }
float getAutoLod() { return ::dice::hfe::geom::meshdetail::allowedPixels().load(); }
void setAutoLod(float v) { ::dice::hfe::geom::meshdetail::allowedPixels().store(v > 0.0f ? v < 16.0f ? v : 16.0f : 0.0f); }
int getAutoLodTriangles() { return ::dice::hfe::geom::meshdetail::minTriangles().load(); }
void setAutoLodTriangles(int v) { ::dice::hfe::geom::meshdetail::minTriangles().store(v < 400 ? 400 : v); }
bool getLowLatency() { return ::dice::hfe::latestart::enabled(); }
void setLowLatency(bool v) { ::dice::hfe::latestart::shared().on.store(v ? 1 : 0); }
bool getLodSteady() { return ::dice::hfe::geom::lodSteady().load(); }
void setLodSteady(bool v) { ::dice::hfe::geom::lodSteady().store(v); }
int getTextureFit() { return ::dice::hfe::dx9rend::texturefit::setting().load(); }
void setHeightMaps(bool v) { ::dice::hfe::geom::setHeightMapUser(::dice::hfe::geom::HeightMapsByConsole, v); }
bool getHeightMaps() { return (::dice::hfe::geom::heightMapUsers().load() & ::dice::hfe::geom::HeightMapsByConsole) != 0; }
void setTextureFit(int v) { ::dice::hfe::dx9rend::texturefit::setting().store(v <= 0 ? 0 : v < 64 ? 1 : v); }
bool getDx12Textures() { return ::dice::hfe::dx9rend::moderntextures::setting().load(); }
void setDx12Textures(bool v) { ::dice::hfe::dx9rend::moderntextures::setting().store(v); }
int getParticleRoom() { return ::dice::hfe::geom::particles::room().load(); }
void setParticleRoom(int v) { ::dice::hfe::geom::particles::room().store(v < 1 ? 1 : v > 16 ? 16 : v); }
int getParticleFast() { return ::dice::hfe::geom::particles::fast().load(); }
void setParticleFast(int v) { ::dice::hfe::geom::particles::fast().store(v > 0 ? 1 : 0); }
int getSmokeLayers() { return ::dice::hfe::geom::particles::layers().load(); }
void setSmokeLayers(int v) { ::dice::hfe::geom::particles::layers().store(v > 0 ? 1 : 0); }
int getSmokeCorners() { return ::dice::hfe::geom::particles::corners().load(); }
void setSmokeCorners(int v) { ::dice::hfe::geom::particles::corners().store(v > 0 ? 1 : 0); }
int getSmokeLightMap() { return ::dice::hfe::geom::particles::lightMap().load(); }
void setSmokeLightMap(int v) { ::dice::hfe::geom::particles::lightMap().store(v > 0 ? 1 : 0); }
int getHideCovered() { return ::dice::hfe::geom::hidden::setting().load(); }
void setHideCovered(int v) { ::dice::hfe::geom::hidden::setting().store(v > 0 ? 1 : 0); }
bool getDx9Sm3() { return ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().sm3 != 0; }
void setDx9Sm3(bool v) { ::dice::hfe::dx9rend::d3dxcompile::pureSwitches().sm3 = v ? 1 : 0; }

// [CHOSEN, not recovered] dx12-enhanced switches (Platform/Gfx11/EnhancedSwitches.h), all default 0. Members "gfx.*" of the openbf2 object.
int getGfx_quality() { return ::bf2gfx11::enhanced::quality::current().level; }
void setGfx_quality(int v)
{
    const int changed = ::bf2gfx11::enhanced::quality::set(v, ::dice::hfe::geom::enhancedNightOn());
    ::renddx9abi::logf("[enhanced quality] level %d (1 low, 2 medium, 3 high, 4 finer): %d switch(es) differ from the settings file", getGfx_quality(), changed);
}
// openbf2.gfx.enhanced.quality<Group>: -1 = as `quality` says, 0 off, 1 low, 2 medium, 3 high, 4 finer.
#define BF2_QUALITY_GROUP(NAME) \
int getGfx_quality##NAME() { return ::bf2gfx11::enhanced::quality::current().group[::bf2gfx11::enhanced::quality::NAME]; } \
void setGfx_quality##NAME(int v) \
{ \
    const int changed = ::bf2gfx11::enhanced::quality::setGroup(::bf2gfx11::enhanced::quality::NAME, v, ::dice::hfe::geom::enhancedNightOn()); \
    ::renddx9abi::logf("[enhanced quality] " #NAME " %d, level in use %d: %d switch(es) differ from the settings file", getGfx_quality##NAME(), ::bf2gfx11::enhanced::quality::levelOf(::bf2gfx11::enhanced::quality::NAME), changed); \
}
BF2_QUALITY_GROUP(Shadows)
BF2_QUALITY_GROUP(LampShadows)
BF2_QUALITY_GROUP(ContactShade)
BF2_QUALITY_GROUP(Fog)
BF2_QUALITY_GROUP(Reflections)
BF2_QUALITY_GROUP(Water)
BF2_QUALITY_GROUP(Surfaces)
BF2_QUALITY_GROUP(Ground)
BF2_QUALITY_GROUP(Smoke)
BF2_QUALITY_GROUP(GlobalLight)
#undef BF2_QUALITY_GROUP
bool getGfx_manyLights() { return ::bf2gfx11::enhanced::settings().manyLights.load() != 0; }
void setGfx_manyLights(bool v) { ::bf2gfx11::enhanced::settings().manyLights.store(v ? 1 : 0); }
bool getGfx_shadowTerrain() { return ::bf2gfx11::enhanced::settings().shadowTerrain.load() != 0; }
void setGfx_shadowTerrain(bool v) { ::bf2gfx11::enhanced::settings().shadowTerrain.store(v ? 1 : 0); }
bool getGfx_shadowOvergrowth() { return ::bf2gfx11::enhanced::settings().shadowOvergrowth.load() != 0; }
void setGfx_shadowOvergrowth(bool v) { ::bf2gfx11::enhanced::settings().shadowOvergrowth.store(v ? 1 : 0); }
bool getGfx_shadowUndergrowth() { return ::bf2gfx11::enhanced::settings().shadowUndergrowth.load() != 0; }
void setGfx_shadowUndergrowth(bool v) { ::bf2gfx11::enhanced::settings().shadowUndergrowth.store(v ? 1 : 0); }
bool getGfx_sm6() { return ::bf2gfx11::enhanced::settings().sm6.load() != 0; }
void setGfx_sm6(bool v) { ::bf2gfx11::enhanced::settings().sm6.store(v ? 1 : 0); }
bool getGfx_sm6FastMath() { return ::bf2gfx11::enhanced::settings().sm6FastMath.load() != 0; }
void setGfx_sm6FastMath(bool v) { ::bf2gfx11::enhanced::settings().sm6FastMath.store(v ? 1 : 0); }
bool getGfx_hdr() { return ::bf2gfx11::enhanced::settings().hdr.load() != 0; }
void setGfx_hdr(bool v) { ::bf2gfx11::enhanced::settings().hdr.store(v ? 1 : 0); }
float getGfx_redDotGlass() { return ::bf2gfx11::enhanced::settings().redDotGlass.load(); }
void setGfx_redDotGlass(float v) { ::bf2gfx11::enhanced::settings().redDotGlass.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_scopeGlass() { return ::bf2gfx11::enhanced::settings().scopeGlass.load(); }
void setGfx_scopeGlass(float v) { ::bf2gfx11::enhanced::settings().scopeGlass.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_sightBlur() { return ::bf2gfx11::enhanced::settings().sightBlur.load(); }
void setGfx_sightBlur(float v) { ::bf2gfx11::enhanced::settings().sightBlur.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
bool getGfx_dof() { return ::bf2gfx11::enhanced::settings().dof.load() != 0; }
void setGfx_dof(bool v) { ::bf2gfx11::enhanced::settings().dof.store(v ? 1 : 0); }
bool getGfx_softParticles() { return ::bf2gfx11::enhanced::settings().softParticles.load() != 0; }
void setGfx_softParticles(bool v) { ::bf2gfx11::enhanced::settings().softParticles.store(v ? 1 : 0); }
bool getGfx_ssao() { return ::bf2gfx11::enhanced::settings().ssao.load() != 0; }
void setGfx_ssao(bool v) { ::bf2gfx11::enhanced::settings().ssao.store(v ? 1 : 0); }
bool getGfx_water() { return ::bf2gfx11::enhanced::settings().water.load() != 0; }
void setGfx_water(bool v) { ::bf2gfx11::enhanced::settings().water.store(v ? 1 : 0); }
bool getGfx_waterFresnel() { return ::bf2gfx11::enhanced::settings().waterFresnel.load() != 0; }
void setGfx_waterFresnel(bool v) { ::bf2gfx11::enhanced::settings().waterFresnel.store(v ? 1 : 0); }
bool getGfx_waterGlitter() { return ::bf2gfx11::enhanced::settings().waterGlitter.load() != 0; }
void setGfx_waterGlitter(bool v) { ::bf2gfx11::enhanced::settings().waterGlitter.store(v ? 1 : 0); }
bool getGfx_waterDepthColor() { return ::bf2gfx11::enhanced::settings().waterDepthColor.load() != 0; }
void setGfx_waterDepthColor(bool v) { ::bf2gfx11::enhanced::settings().waterDepthColor.store(v ? 1 : 0); }
bool getGfx_heatHaze() { return ::bf2gfx11::enhanced::settings().heatHaze.load() != 0; }
void setGfx_heatHaze(bool v) { ::bf2gfx11::enhanced::settings().heatHaze.store(v ? 1 : 0); }
bool getGfx_heatHazeBarrel() { return ::bf2gfx11::enhanced::settings().heatHazeBarrel.load() != 0; }
void setGfx_heatHazeBarrel(bool v) { ::bf2gfx11::enhanced::settings().heatHazeBarrel.store(v ? 1 : 0); }
bool getGfx_heatHazeExhaust() { return ::bf2gfx11::enhanced::settings().heatHazeExhaust.load() != 0; }
void setGfx_heatHazeExhaust(bool v) { ::bf2gfx11::enhanced::settings().heatHazeExhaust.store(v ? 1 : 0); }
float getGfx_heatHazeStrength() { return ::bf2gfx11::enhanced::settings().heatHazeStrength.load(); }
void setGfx_heatHazeStrength(float v) { ::bf2gfx11::enhanced::settings().heatHazeStrength.store(v > 0.1f ? (v < 4.0f ? v : 4.0f) : 0.1f); }
bool getGfx_heatHazeScreen() { return ::bf2gfx11::enhanced::settings().heatHazeScreen.load() != 0; }
void setGfx_heatHazeScreen(bool v) { ::bf2gfx11::enhanced::settings().heatHazeScreen.store(v ? 1 : 0); }
bool getGfx_postPolish() { return ::bf2gfx11::enhanced::settings().postPolish.load() != 0; }
void setGfx_postPolish(bool v) { ::bf2gfx11::enhanced::settings().postPolish.store(v ? 1 : 0); }
float getGfx_sharpness() { return ::bf2gfx11::enhanced::settings().sharpness.load(); }
void setGfx_sharpness(float v) { ::bf2gfx11::enhanced::settings().sharpness.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_colourTone() { return ::bf2gfx11::enhanced::settings().colourTone.load(); }
void setGfx_colourTone(float v) { ::bf2gfx11::enhanced::settings().colourTone.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_effectLights() { return ::bf2gfx11::enhanced::settings().effectLights.load() != 0; }
void setGfx_effectLights(bool v) { ::bf2gfx11::enhanced::settings().effectLights.store(v ? 1 : 0); }
bool getGfx_lightFalloff() { return ::bf2gfx11::enhanced::settings().lightFalloff.load() != 0; }
void setGfx_lightFalloff(bool v) { ::bf2gfx11::enhanced::settings().lightFalloff.store(v ? 1 : 0); }
int getGfx_weaponLights() { return ::bf2gfx11::enhanced::settings().weaponLights.load(); }
void setGfx_weaponLights(int v) { ::bf2gfx11::enhanced::settings().weaponLights.store(v < 0 ? 0 : (v > 256 ? 256 : v)); }
int getGfx_tracerLights() { return ::bf2gfx11::enhanced::settings().tracerLights.load(); }
void setGfx_tracerLights(int v) { ::bf2gfx11::enhanced::settings().tracerLights.store(v < 0 ? 0 : (v > 256 ? 256 : v)); }
int getGfx_lightLimit() { return ::bf2gfx11::enhanced::settings().lightLimit.load(); }
void setGfx_lightLimit(int v) { ::bf2gfx11::enhanced::settings().lightLimit.store(v < 1 ? 1 : (v > 1024 ? 1024 : v)); }
int getGfx_lightFadeMeters() { return ::bf2gfx11::enhanced::settings().lightFadeMeters.load(); }
void setGfx_lightFadeMeters(int v) { ::bf2gfx11::enhanced::settings().lightFadeMeters.store(v < 0 ? 0 : v); }
bool getGfx_bloom() { return ::bf2gfx11::enhanced::settings().bloom.load() != 0; }
void setGfx_bloom(bool v) { ::bf2gfx11::enhanced::settings().bloom.store(v ? 1 : 0); }
bool getGfx_shockwave() { return ::bf2gfx11::enhanced::settings().shockwave.load() != 0; }
void setGfx_shockwave(bool v) { ::bf2gfx11::enhanced::settings().shockwave.store(v ? 1 : 0); }
float getGfx_shockwaveStrength() { return ::bf2gfx11::enhanced::settings().shockwaveStrength.load(); }
void setGfx_shockwaveStrength(float v) { ::bf2gfx11::enhanced::settings().shockwaveStrength.store(v > 0.1f ? (v < 4.0f ? v : 4.0f) : 0.1f); }
bool getGfx_mirror() { return ::bf2gfx11::enhanced::settings().mirror.load() != 0; }
void setGfx_mirror(bool v) { ::bf2gfx11::enhanced::settings().mirror.store(v ? 1 : 0); }
bool getGfx_cloudShade() { return ::bf2gfx11::enhanced::settings().cloudShade.load() != 0; }
bool getGfx_radialFog() { return ::bf2gfx11::enhanced::settings().radialFog.load() != 0; }
void setGfx_cloudShade(bool v) { ::bf2gfx11::enhanced::settings().cloudShade.store(v ? 1 : 0); }
void setGfx_radialFog(bool v) { ::bf2gfx11::enhanced::settings().radialFog.store(v ? 1 : 0); }
float getGfx_radialFogStrength() { return ::bf2gfx11::enhanced::settings().radialFogStrength.load(); }
void setGfx_radialFogStrength(float v) { ::bf2gfx11::enhanced::settings().radialFogStrength.store(v > 1.0f ? (v < 3.0f ? v : 3.0f) : 1.0f); }
bool getGfx_sunHaze() { return ::bf2gfx11::enhanced::settings().sunHaze.load() != 0; }
void setGfx_sunHaze(bool v) { ::bf2gfx11::enhanced::settings().sunHaze.store(v ? 1 : 0); }
bool getGfx_volumetricFog() { return ::bf2gfx11::enhanced::settings().volumetricFog.load() != 0; }
void setGfx_volumetricFog(bool v) { ::bf2gfx11::enhanced::settings().volumetricFog.store(v ? 1 : 0); }
bool getGfx_lampFog() { return ::bf2gfx11::enhanced::settings().lampFog.load() != 0; }
void setGfx_lampFog(bool v) { ::bf2gfx11::enhanced::settings().lampFog.store(v ? 1 : 0); }
bool getGfx_fireSize() { return ::bf2gfx11::enhanced::settings().fireSize.load() != 0; }
void setGfx_fireSize(bool v) { ::bf2gfx11::enhanced::settings().fireSize.store(v ? 1 : 0); }
float getGfx_flameLight() { return ::bf2gfx11::enhanced::settings().flameLight.load(); }
float getGfx_realFlash() { return ::bf2gfx11::enhanced::settings().realFlash.load(); }
float getGfx_realGloss() { return ::bf2gfx11::enhanced::settings().realGloss.load(); }
float getGfx_specularAA() { return ::bf2gfx11::enhanced::settings().specularAA.load(); }
bool getGfx_vanillaLightGlow() { return ::bf2gfx11::enhanced::settings().vanillaLightGlow.load() != 0; }
void setGfx_flameLight(float v) { ::bf2gfx11::enhanced::settings().flameLight.store(v > 0.0f ? (v < 4.0f ? v : 4.0f) : 0.0f); }
void setGfx_realFlash(float v) { ::bf2gfx11::enhanced::settings().realFlash.store(v > 0.0f ? (v < 4.0f ? v : 4.0f) : 0.0f); }
float getGfx_flashFade() { return ::bf2gfx11::enhanced::settings().flashFade.load(); }
void setGfx_flashFade(float v) { ::bf2gfx11::enhanced::settings().flashFade.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
void setGfx_realGloss(float v) { ::bf2gfx11::enhanced::settings().realGloss.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
void setGfx_specularAA(float v) { ::bf2gfx11::enhanced::settings().specularAA.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_godRays() { return ::bf2gfx11::enhanced::settings().godRays.load() != 0; }
void setGfx_godRays(bool v) { ::bf2gfx11::enhanced::settings().godRays.store(v ? 1 : 0); }
void setGfx_vanillaLightGlow(bool v) { ::bf2gfx11::enhanced::settings().vanillaLightGlow.store(v ? 1 : 0); }
float getGfx_vanillaLightGlowReach() { return ::bf2gfx11::enhanced::settings().vanillaLightGlowReach.load(); }
void setGfx_vanillaLightGlowReach(float v) { ::bf2gfx11::enhanced::settings().vanillaLightGlowReach.store(v > 1.0f ? (v < 8.0f ? v : 8.0f) : 1.0f); }
bool getGfx_nightShaders() { return ::bf2gfx11::enhanced::settings().nightShaders.load() != 0; }
void setGfx_nightShaders(bool v) { ::bf2gfx11::enhanced::settings().nightShaders.store(v ? 1 : 0); }
float getGfx_nightBounce() { return ::bf2gfx11::enhanced::settings().nightBounce.load(); }
void setGfx_nightBounce(float v) { ::bf2gfx11::enhanced::settings().nightBounce.store(v > 0.0f ? (v < 1000.0f ? v : 1000.0f) : 0.0f); }
float getGfx_moonLight() { return ::bf2gfx11::enhanced::settings().moonLight.load(); }
void setGfx_moonLight(float v) { ::bf2gfx11::enhanced::settings().moonLight.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_lampSeen() { return ::bf2gfx11::enhanced::settings().lampSeen.load(); }
void setGfx_lampSeen(float v) { ::bf2gfx11::enhanced::settings().lampSeen.store(v > 0.0f ? (v < 1.0f ? 1.0f : v < 2.0f ? v : 2.0f) : 0.0f); }
bool getGfx_lampSilhouettes() { return ::bf2gfx11::enhanced::settings().lampSilhouettes.load() != 0; }
void setGfx_lampSilhouettes(bool v) { ::bf2gfx11::enhanced::settings().lampSilhouettes.store(v ? 1 : 0); }
float getGfx_nightSky() { return ::bf2gfx11::enhanced::settings().nightSky.load(); }
void setGfx_nightSky(float v) { ::bf2gfx11::enhanced::settings().nightSky.store(v > 0.02f ? (v < 1.0f ? v : 1.0f) : 0.02f); }
float getGfx_backgroundLight() { return ::bf2gfx11::enhanced::settings().backgroundLight.load(); }
void setGfx_backgroundLight(float v) { ::bf2gfx11::enhanced::settings().backgroundLight.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
int getGfx_nightVision() { return ::bf2gfx11::enhanced::settings().nightVision.load(); }
void setGfx_nightVision(int v) { ::bf2gfx11::enhanced::settings().nightVision.store(v > 0 ? (v < 2 ? v : 2) : 0); }
bool getGfx_lampDirection() { return ::bf2gfx11::enhanced::settings().lampDirection.load() != 0; }
void setGfx_lampDirection(bool v) { ::bf2gfx11::enhanced::settings().lampDirection.store(v ? 1 : 0); }
bool getGfx_wind() { return ::bf2gfx11::enhanced::settings().wind.load() != 0; }
void setGfx_wind(bool v) { ::bf2gfx11::enhanced::settings().wind.store(v ? 1 : 0); }
float getGfx_windTime() { return ::bf2gfx11::enhanced::settings().windTime.load(); }
void setGfx_windTime(float v) { ::bf2gfx11::enhanced::settings().windTime.store(v >= 0.0f && v <= 512.0f ? v : -1.0f); }
bool getGfx_surface() { return ::bf2gfx11::enhanced::settings().surface.load() != 0; }
void setGfx_surface(bool v) { ::bf2gfx11::enhanced::settings().surface.store(v ? 1 : 0); }
float getGfx_surfaceRoughness() { return ::bf2gfx11::enhanced::settings().surfaceRoughness.load(); }
void setGfx_surfaceRoughness(float v) { ::bf2gfx11::enhanced::settings().surfaceRoughness.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_surfaceMetal() { return ::bf2gfx11::enhanced::settings().surfaceMetal.load(); }
void setGfx_surfaceMetal(float v) { ::bf2gfx11::enhanced::settings().surfaceMetal.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_parallax() { return ::bf2gfx11::enhanced::settings().parallax.load() != 0; }
bool getGfx_modelNormals() { return ::bf2gfx11::enhanced::settings().modelNormals.load() != 0; }
void setGfx_modelNormals(bool v) { ::bf2gfx11::enhanced::settings().modelNormals.store(v ? 1 : 0); }
bool getGfx_roundEnds() { return ::bf2gfx11::enhanced::settings().roundEnds.load() != 0; }
void setGfx_roundEnds(bool v) { ::bf2gfx11::enhanced::settings().roundEnds.store(v ? 1 : 0); }
void setGfx_parallax(bool v) { ::bf2gfx11::enhanced::settings().parallax.store(v ? 1 : 0); }
float getGfx_parallaxStrength() { return ::bf2gfx11::enhanced::settings().parallaxStrength.load(); }
void setGfx_parallaxStrength(float v) { ::bf2gfx11::enhanced::settings().parallaxStrength.store(v > 0.0f ? (v < 4.0f ? v : 4.0f) : 0.0f); }
float getGfx_parallaxShadow() { return ::bf2gfx11::enhanced::settings().parallaxShadow.load(); }
void setGfx_parallaxShadow(float v) { ::bf2gfx11::enhanced::settings().parallaxShadow.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_groundRelief() { return ::bf2gfx11::enhanced::settings().groundRelief.load(); }
void setGfx_groundRelief(float v) { ::bf2gfx11::enhanced::settings().groundRelief.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_softShadows() { return ::bf2gfx11::enhanced::settings().softShadows.load() != 0; }
void setGfx_softShadows(bool v) { ::bf2gfx11::enhanced::settings().softShadows.store(v ? 1 : 0); }
float getGfx_softShadowsStrength() { return ::bf2gfx11::enhanced::settings().softShadowsStrength.load(); }
void setGfx_softShadowsStrength(float v) { ::bf2gfx11::enhanced::settings().softShadowsStrength.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
bool getGfx_waterMirror() { return ::bf2gfx11::enhanced::settings().waterMirror.load() != 0; }
void setGfx_waterMirror(bool v) { ::bf2gfx11::enhanced::settings().waterMirror.store(v ? 1 : 0); }
float getGfx_waterMirrorStrength() { return ::bf2gfx11::enhanced::settings().waterMirrorStrength.load(); }
void setGfx_waterMirrorStrength(float v) { ::bf2gfx11::enhanced::settings().waterMirrorStrength.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_realLight() { return ::bf2gfx11::enhanced::settings().realLight.load() != 0; }
void setGfx_realLight(bool v) { ::bf2gfx11::enhanced::settings().realLight.store(v ? 1 : 0); }
bool getGfx_skyDirection() { return ::bf2gfx11::enhanced::settings().skyDirection.load() != 0; }
void setGfx_skyDirection(bool v) { ::bf2gfx11::enhanced::settings().skyDirection.store(v ? 1 : 0); }
bool getGfx_bumpLight() { return ::bf2gfx11::enhanced::settings().bumpLight.load() != 0; }
void setGfx_bumpLight(bool v) { ::bf2gfx11::enhanced::settings().bumpLight.store(v ? 1 : 0); }
bool getGfx_bounceFine() { return ::bf2gfx11::enhanced::settings().bounceFine.load() != 0; }
void setGfx_bounceFine(bool v) { ::bf2gfx11::enhanced::settings().bounceFine.store(v ? 1 : 0); }
bool getGfx_bounceSky() { return ::bf2gfx11::enhanced::settings().bounceSky.load() != 0; }
void setGfx_bounceSky(bool v) { ::bf2gfx11::enhanced::settings().bounceSky.store(v ? 1 : 0); }
bool getGfx_bounceDirections() { return ::bf2gfx11::enhanced::settings().bounceDirections.load() != 0; }
void setGfx_bounceDirections(bool v) { ::bf2gfx11::enhanced::settings().bounceDirections.store(v ? 1 : 0); }
bool getGfx_compute() { return ::bf2gfx11::enhanced::settings().compute.load() != 0; }
void setGfx_compute(bool v) { ::bf2gfx11::enhanced::settings().compute.store(v ? 1 : 0); }
bool getGfx_globalLight() { return ::bf2gfx11::enhanced::settings().globalLight.load() != 0; }
void setGfx_globalLight(bool v) { ::bf2gfx11::enhanced::settings().globalLight.store(v ? 1 : 0); }
int getGfx_lightMapDetail() { return ::bf2gfx11::enhanced::settings().lightMapDetail.load(); }
void setGfx_lightMapDetail(int v) { ::bf2gfx11::enhanced::settings().lightMapDetail.store(v < 0 ? 0 : v > 2 ? 2 : v); }
bool getGfx_groundShadows() { return ::bf2gfx11::enhanced::settings().groundShadows.load() != 0; }
bool getGfx_farShade() { return ::bf2gfx11::enhanced::settings().farShade.load() != 0; }
bool getGfx_objectLight() { return ::bf2gfx11::enhanced::settings().objectLight.load() != 0; }
void setGfx_groundShadows(bool v) { ::bf2gfx11::enhanced::settings().groundShadows.store(v ? 1 : 0); }
void setGfx_farShade(bool v) { ::bf2gfx11::enhanced::settings().farShade.store(v ? 1 : 0); }
void setGfx_objectLight(bool v) { ::bf2gfx11::enhanced::settings().objectLight.store(v ? 1 : 0); }
bool getGfx_tracedLamps() { return ::bf2gfx11::enhanced::settings().tracedLamps.load() != 0; }
void setGfx_tracedLamps(bool v) { ::bf2gfx11::enhanced::settings().tracedLamps.store(v ? 1 : 0); }
float getGfx_realLightStrength() { return ::bf2gfx11::enhanced::settings().realLightStrength.load(); }
void setGfx_realLightStrength(float v) { ::bf2gfx11::enhanced::settings().realLightStrength.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_realLightContrast() { return ::bf2gfx11::enhanced::settings().realLightContrast.load(); }
void setGfx_realLightContrast(float v) { ::bf2gfx11::enhanced::settings().realLightContrast.store(v > 1.0f ? (v < 2.5f ? v : 2.5f) : 1.0f); }
float getGfx_crownShade() { return ::bf2gfx11::enhanced::settings().crownShade.load(); }
void setGfx_crownShade(float v) { ::bf2gfx11::enhanced::settings().crownShade.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_sunMap() { return ::bf2gfx11::enhanced::settings().sunMap.load() != 0; }
void setGfx_sunMap(bool v) { ::bf2gfx11::enhanced::settings().sunMap.store(v ? 1 : 0); }
bool getGfx_hillShade() { return ::bf2gfx11::enhanced::settings().hillShade.load() != 0; }
void setGfx_hillShade(bool v) { ::bf2gfx11::enhanced::settings().hillShade.store(v ? 1 : 0); }
bool getGfx_thingShadows() { return ::bf2gfx11::enhanced::settings().thingShadows.load() != 0; }
void setGfx_thingShadows(bool v) { ::bf2gfx11::enhanced::settings().thingShadows.store(v ? 1 : 0); }
bool getGfx_ownHandShadow() { return ::bf2gfx11::enhanced::settings().ownHandShadow.load() != 0; }
void setGfx_ownHandShadow(bool v) { ::bf2gfx11::enhanced::settings().ownHandShadow.store(v ? 1 : 0); }
bool getGfx_sunMapQuick() { return ::bf2gfx11::enhanced::settings().sunMapQuick.load() != 0; }
void setGfx_sunMapQuick(bool v) { ::bf2gfx11::enhanced::settings().sunMapQuick.store(v ? 1 : 0); }
bool getGfx_ownBodyShadow() { return ::bf2gfx11::enhanced::settings().ownBodyShadow.load() != 0; }
void setGfx_ownBodyShadow(bool v) { ::bf2gfx11::enhanced::settings().ownBodyShadow.store(v ? 1 : 0); }
int getGfx_sunMapSize() { return ::bf2gfx11::enhanced::settings().sunMapSize.load(); }
void setGfx_sunMapSize(int v) { ::bf2gfx11::enhanced::settings().sunMapSize.store(v < 2048 ? 2048 : (v > 8192 ? 8192 : v)); }
int getGfx_lampShadow() { return ::bf2gfx11::enhanced::settings().lampShadow.load(); }
void setGfx_lampShadow(int v) { ::bf2gfx11::enhanced::settings().lampShadow.store(v < 0 ? -1 : v); }
int getGfx_lampShadowSoft() { return ::bf2gfx11::enhanced::settings().lampShadowSoft.load(); }
void setGfx_lampShadowSoft(int v) { ::bf2gfx11::enhanced::settings().lampShadowSoft.store(v < 0 ? 0 : v > 2 ? 2 : v); }
int getGfx_lampShadowQuick() { return ::bf2gfx11::enhanced::settings().lampShadowQuick.load(); }
void setGfx_lampShadowQuick(int v) { ::bf2gfx11::enhanced::settings().lampShadowQuick.store(v < 0 ? -1 : v); }
int getGfx_lampShadowMoving() { return ::bf2gfx11::enhanced::settings().lampShadowMoving.load(); }
void setGfx_lampShadowMoving(int v) { ::bf2gfx11::enhanced::settings().lampShadowMoving.store(v < 0 ? -1 : v); }
float getGfx_lampContact() { return ::bf2gfx11::enhanced::settings().lampContact.load(); }
void setGfx_lampContact(float v) { ::bf2gfx11::enhanced::settings().lampContact.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
int getGfx_lampShadowSize() { return ::bf2gfx11::enhanced::settings().lampShadowSize.load(); }
void setGfx_lampShadowSize(int v) { ::bf2gfx11::enhanced::settings().lampShadowSize.store(v < 256 ? 128 : (v < 512 ? 256 : 512)); }
bool getGfx_bounceLight() { return ::bf2gfx11::enhanced::settings().bounceLight.load() != 0; }
void setGfx_bounceLight(bool v) { ::bf2gfx11::enhanced::settings().bounceLight.store(v ? 1 : 0); }
float getGfx_bounceLightStrength() { return ::bf2gfx11::enhanced::settings().bounceLightStrength.load(); }
void setGfx_bounceLightStrength(float v) { ::bf2gfx11::enhanced::settings().bounceLightStrength.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
int getGfx_grassShade() { return ::bf2gfx11::enhanced::settings().grassShade.load(); }
void setGfx_grassShade(int v) { ::bf2gfx11::enhanced::settings().grassShade.store(v < 0 ? 0 : (v > 2 ? 2 : v)); }
float getGfx_waterWake() { return ::bf2gfx11::enhanced::settings().waterWake.load(); }
void setGfx_waterWake(float v) { ::bf2gfx11::enhanced::settings().waterWake.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_smokeEffects() { return ::bf2gfx11::enhanced::settings().smokeEffects.load() != 0; }
void setGfx_smokeEffects(bool v) { ::bf2gfx11::enhanced::settings().smokeEffects.store(v ? 1 : 0); }
bool getGfx_smokeLight() { return ::bf2gfx11::enhanced::settings().smokeLight.load() != 0; }
void setGfx_smokeLight(bool v) { ::bf2gfx11::enhanced::settings().smokeLight.store(v ? 1 : 0); }
bool getGfx_smokeLamps() { return ::bf2gfx11::enhanced::settings().smokeLamps.load() != 0; }
void setGfx_smokeLamps(bool v) { ::bf2gfx11::enhanced::settings().smokeLamps.store(v ? 1 : 0); }
bool getGfx_smokeBlown() { return ::bf2gfx11::enhanced::settings().smokeBlown.load() != 0; }
void setGfx_smokeBlown(bool v) { ::bf2gfx11::enhanced::settings().smokeBlown.store(v ? 1 : 0); }
float getGfx_wheelDust() { return ::bf2gfx11::enhanced::settings().wheelDust.load(); }
void setGfx_wheelDust(float v) { ::bf2gfx11::enhanced::settings().wheelDust.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_smokeShape() { return ::bf2gfx11::enhanced::settings().smokeShape.load(); }
void setGfx_smokeShape(float v) { ::bf2gfx11::enhanced::settings().smokeShape.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
int getGfx_smokeLightFast() { return ::bf2gfx11::enhanced::settings().smokeLightFast.load(); }
void setGfx_smokeLightFast(int v) { ::bf2gfx11::enhanced::settings().smokeLightFast.store(v < 0 ? 0 : v > 2 ? 2 : v); }
bool getGfx_sixWaySmoke() { return ::bf2gfx11::enhanced::settings().sixWaySmoke.load() != 0; }
void setGfx_sixWaySmoke(bool v) { ::bf2gfx11::enhanced::settings().sixWaySmoke.store(v ? 1 : 0); }
float getGfx_barrelGlow() { return ::bf2gfx11::enhanced::settings().barrelGlow.load(); }
void setGfx_barrelGlow(float v) { ::bf2gfx11::enhanced::settings().barrelGlow.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_bulletWake() { return ::bf2gfx11::enhanced::settings().bulletWake.load(); }
void setGfx_bulletWake(float v) { ::bf2gfx11::enhanced::settings().bulletWake.store(v > 0.0f ? (v < 4.0f ? v : 4.0f) : 0.0f); }
float getGfx_groundHeat() { return ::bf2gfx11::enhanced::settings().groundHeat.load(); }
void setGfx_groundHeat(float v) { ::bf2gfx11::enhanced::settings().groundHeat.store(v > 0.0f ? (v < 4.0f ? v : 4.0f) : 0.0f); }
float getGfx_heatMirage() { return ::bf2gfx11::enhanced::settings().heatMirage.load(); }
void setGfx_heatMirage(float v) { ::bf2gfx11::enhanced::settings().heatMirage.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_barrelSmoke() { return ::bf2gfx11::enhanced::settings().barrelSmoke.load(); }
void setGfx_barrelSmoke(float v) { ::bf2gfx11::enhanced::settings().barrelSmoke.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_smokeShade() { return ::bf2gfx11::enhanced::settings().smokeShade.load(); }
void setGfx_smokeShade(float v) { ::bf2gfx11::enhanced::settings().smokeShade.store(v > 0.0f ? (v < 1.0f ? v : v < 1.5f ? 1.0f : 2.0f) : 0.0f); }      // 2 = as calculated
float getGfx_smokeAir() { return ::bf2gfx11::enhanced::settings().smokeAir.load(); }
void setGfx_smokeAir(float v) { ::bf2gfx11::enhanced::settings().smokeAir.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
int getGfx_fogDetail() { return ::bf2gfx11::enhanced::settings().fogDetail.load(); }
void setGfx_fogDetail(int v) { ::bf2gfx11::enhanced::settings().fogDetail.store(v < 0 ? 0 : v > 3 ? 3 : v); }
int getGfx_bounceDetail() { return ::bf2gfx11::enhanced::settings().bounceDetail.load(); }
void setGfx_bounceDetail(int v) { ::bf2gfx11::enhanced::settings().bounceDetail.store(v < 0 ? 0 : v > 3 ? 3 : v); }
int getGfx_sunShadowDetail() { return ::bf2gfx11::enhanced::settings().sunShadowDetail.load(); }
void setGfx_sunShadowDetail(int v) { ::bf2gfx11::enhanced::settings().sunShadowDetail.store(v < 0 ? 0 : v > 3 ? 3 : v); }
int getGfx_mirrorDetail() { return ::bf2gfx11::enhanced::settings().mirrorDetail.load(); }
void setGfx_mirrorDetail(int v) { ::bf2gfx11::enhanced::settings().mirrorDetail.store(v < 0 ? 0 : v > 3 ? 3 : v); }
float getGfx_vehicleShade() { return ::bf2gfx11::enhanced::settings().vehicleShade.load(); }
void setGfx_vehicleShade(float v) { ::bf2gfx11::enhanced::settings().vehicleShade.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_grassShape() { return ::bf2gfx11::enhanced::settings().grassShape.load() != 0; }
void setGfx_grassShape(bool v) { ::bf2gfx11::enhanced::settings().grassShape.store(v ? 1 : 0); }
bool getGfx_grassTufts() { return ::bf2gfx11::enhanced::settings().grassTufts.load() != 0; }
void setGfx_grassTufts(bool v) { ::bf2gfx11::enhanced::settings().grassTufts.store(v ? 1 : 0); }
float getGfx_grassBlend() { return ::bf2gfx11::enhanced::settings().grassBlend.load(); }
void setGfx_grassBlend(float v) { ::bf2gfx11::enhanced::settings().grassBlend.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_groundTiling() { return ::bf2gfx11::enhanced::settings().groundTiling.load() != 0; }
void setGfx_groundTiling(bool v) { ::bf2gfx11::enhanced::settings().groundTiling.store(v ? 1 : 0); }
float getGfx_farRelief() { return ::bf2gfx11::enhanced::settings().farRelief.load(); }
void setGfx_farRelief(float v) { ::bf2gfx11::enhanced::settings().farRelief.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_rockRelief() { return ::bf2gfx11::enhanced::settings().rockRelief.load(); }
void setGfx_rockRelief(float v) { ::bf2gfx11::enhanced::settings().rockRelief.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
float getGfx_steepColour() { return ::bf2gfx11::enhanced::settings().steepColour.load(); }
void setGfx_steepColour(float v) { ::bf2gfx11::enhanced::settings().steepColour.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_wetGround() { return ::bf2gfx11::enhanced::settings().wetGround.load(); }
void setGfx_wetGround(float v) { ::bf2gfx11::enhanced::settings().wetGround.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_exposure() { return ::bf2gfx11::enhanced::settings().exposure.load() != 0; }
void setGfx_exposure(bool v) { ::bf2gfx11::enhanced::settings().exposure.store(v ? 1 : 0); }
bool getGfx_glare() { return ::bf2gfx11::enhanced::settings().glare.load() != 0; }
void setGfx_glare(bool v) { ::bf2gfx11::enhanced::settings().glare.store(v ? 1 : 0); }
float getGfx_glareStrength() { return ::bf2gfx11::enhanced::settings().glareStrength.load(); }
void setGfx_glareStrength(float v) { ::bf2gfx11::enhanced::settings().glareStrength.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
bool getGfx_depthLift() { return ::bf2gfx11::enhanced::settings().depthLift.load() != 0; }
void setGfx_depthLift(bool v) { ::bf2gfx11::enhanced::settings().depthLift.store(v ? 1 : 0); }
bool getGfx_lodFade() { return ::bf2gfx11::enhanced::settings().lodFade.load() != 0; }
void setGfx_lodFade(bool v) { ::bf2gfx11::enhanced::settings().lodFade.store(v ? 1 : 0); }
bool getGfx_timing() { return ::bf2gfx11::enhanced::settings().timing.load() != 0; }
void setGfx_timing(bool v) { ::bf2gfx11::enhanced::settings().timing.store(v ? 1 : 0); }
bool getGfx_temporalAA() { return ::bf2gfx11::enhanced::settings().temporalAA.load() != 0; }
void setGfx_temporalAA(bool v) { ::bf2gfx11::enhanced::settings().temporalAA.store(v ? 1 : 0); }
float getGfx_temporalScale() { return ::bf2gfx11::enhanced::settings().temporalScale.load(); }
void setGfx_temporalScale(float v) { ::bf2gfx11::enhanced::settings().temporalScale.store(v < 1.0f ? (v > 0.5f ? v : 0.5f) : 1.0f); }
int getGfx_fsr() { return ::bf2gfx11::enhanced::settings().fsr.load(); }
void setGfx_fsr(int v) { ::bf2gfx11::enhanced::settings().fsr.store(v > 0 ? (v < 2 ? 1 : 2) : 0); }
// Two switches with names for the one setting: the last one that is turned on counts, and turning one off leaves the other alone.
void setGfx_fsrKind(int kind, bool on) { std::atomic<int>& fsr = ::bf2gfx11::enhanced::settings().fsr; if (on) fsr.store(kind); else if (fsr.load() == kind) fsr.store(0); }
bool getGfx_amdFsr() { return getGfx_fsr() == 1; }
void setGfx_amdFsr(bool v) { setGfx_fsrKind(1, v); }
bool getGfx_thirdPartyFsr() { return getGfx_fsr() == 2; }
void setGfx_thirdPartyFsr(bool v) { setGfx_fsrKind(2, v); }
int getGfx_fsrMode() { return ::bf2gfx11::enhanced::settings().fsrMode.load(); }
void setGfx_fsrMode(int v) { ::bf2gfx11::enhanced::settings().fsrMode.store(v > 0 ? (v < 3 ? v : 3) : 0); }
float getGfx_fsrTextureDetail() { return ::bf2gfx11::enhanced::settings().fsrTextureDetail.load(); }
void setGfx_fsrTextureDetail(float v) { ::bf2gfx11::enhanced::settings().fsrTextureDetail.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_fsrSharpness() { return ::bf2gfx11::enhanced::settings().fsrSharpness.load(); }
void setGfx_fsrSharpness(float v) { ::bf2gfx11::enhanced::settings().fsrSharpness.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_floatScene() { return ::bf2gfx11::enhanced::settings().floatScene.load() != 0; }
void setGfx_floatScene(bool v) { ::bf2gfx11::enhanced::settings().floatScene.store(v ? 1 : 0); }
float getGfx_exposureStrength() { return ::bf2gfx11::enhanced::settings().exposureStrength.load(); }
void setGfx_exposureStrength(float v) { ::bf2gfx11::enhanced::settings().exposureStrength.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_skyShine() { return ::bf2gfx11::enhanced::settings().skyShine.load(); }
void setGfx_skyShine(float v) { ::bf2gfx11::enhanced::settings().skyShine.store(v > 0.0f ? (v < 2.0f ? v : 2.0f) : 0.0f); }
float getGfx_streetMirror() { return ::bf2gfx11::enhanced::settings().streetMirror.load(); }
void setGfx_streetMirror(float v) { ::bf2gfx11::enhanced::settings().streetMirror.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_localMirror() { return ::bf2gfx11::enhanced::settings().localMirror.load() != 0; }
void setGfx_localMirror(bool v) { ::bf2gfx11::enhanced::settings().localMirror.store(v ? 1 : 0); }
bool getGfx_skyMirror() { return ::bf2gfx11::enhanced::settings().skyMirror.load() != 0; }
void setGfx_skyMirror(bool v) { ::bf2gfx11::enhanced::settings().skyMirror.store(v ? 1 : 0); }
float getGfx_closeDetail() { return ::bf2gfx11::enhanced::settings().closeDetail.load(); }
float getGfx_waterFoam() { return ::bf2gfx11::enhanced::settings().waterFoam.load(); }
void setGfx_closeDetail(float v) { ::bf2gfx11::enhanced::settings().closeDetail.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
void setGfx_waterFoam(float v) { ::bf2gfx11::enhanced::settings().waterFoam.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_skyDetail() { return ::bf2gfx11::enhanced::settings().skyDetail.load(); }
void setGfx_skyDetail(float v) { ::bf2gfx11::enhanced::settings().skyDetail.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_handShade() { return ::bf2gfx11::enhanced::settings().handShade.load(); }
void setGfx_handShade(float v) { ::bf2gfx11::enhanced::settings().handShade.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_localExposure() { return ::bf2gfx11::enhanced::settings().localExposure.load(); }
void setGfx_localExposure(float v) { ::bf2gfx11::enhanced::settings().localExposure.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_clearAir() { return ::bf2gfx11::enhanced::settings().clearAir.load(); }
void setGfx_clearAir(float v) { ::bf2gfx11::enhanced::settings().clearAir.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
float getGfx_localExposureIndoors() { return ::bf2gfx11::enhanced::settings().localExposureIndoors.load(); }
void setGfx_localExposureIndoors(float v) { ::bf2gfx11::enhanced::settings().localExposureIndoors.store(v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f); }
bool getGfx_effectLightGlow() { return ::bf2gfx11::enhanced::settings().effectLightGlow.load() != 0; }
void setGfx_effectLightGlow(bool v) { ::bf2gfx11::enhanced::settings().effectLightGlow.store(v ? 1 : 0); }

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("dx9.gec", bool, true, getDx9Gec(), setDx9Gec, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("dx9.legacy31", bool, true, getDx9Legacy31(), setDx9Legacy31, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("dx9.failLog", bool, true, getDx9FailLog(), setDx9FailLog, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("dx9.skipPs1x", bool, true, getDx9SkipPs1x(), setDx9SkipPs1x, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("dx9.sm3", bool, true, getDx9Sm3(), setDx9Sm3, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.quality", int, true, getGfx_quality(), setGfx_quality, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityShadows", int, true, getGfx_qualityShadows(), setGfx_qualityShadows, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityLampShadows", int, true, getGfx_qualityLampShadows(), setGfx_qualityLampShadows, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityContactShade", int, true, getGfx_qualityContactShade(), setGfx_qualityContactShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityFog", int, true, getGfx_qualityFog(), setGfx_qualityFog, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityReflections", int, true, getGfx_qualityReflections(), setGfx_qualityReflections, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityWater", int, true, getGfx_qualityWater(), setGfx_qualityWater, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualitySurfaces", int, true, getGfx_qualitySurfaces(), setGfx_qualitySurfaces, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityGround", int, true, getGfx_qualityGround(), setGfx_qualityGround, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualitySmoke", int, true, getGfx_qualitySmoke(), setGfx_qualitySmoke, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.qualityGlobalLight", int, true, getGfx_qualityGlobalLight(), setGfx_qualityGlobalLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.manyLights", bool, true, getGfx_manyLights(), setGfx_manyLights, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.shadowTerrain", bool, true, getGfx_shadowTerrain(), setGfx_shadowTerrain, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.shadowOvergrowth", bool, true, getGfx_shadowOvergrowth(), setGfx_shadowOvergrowth, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.shadowUndergrowth", bool, true, getGfx_shadowUndergrowth(), setGfx_shadowUndergrowth, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.sm6", bool, true, getGfx_sm6(), setGfx_sm6, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.sm6FastMath", bool, true, getGfx_sm6FastMath(), setGfx_sm6FastMath, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.hdr", bool, true, getGfx_hdr(), setGfx_hdr, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.redDotGlass", float, true, getGfx_redDotGlass(), setGfx_redDotGlass, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.scopeGlass", float, true, getGfx_scopeGlass(), setGfx_scopeGlass, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sightBlur", float, true, getGfx_sightBlur(), setGfx_sightBlur, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.dof", bool, true, getGfx_dof(), setGfx_dof, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.softParticles", bool, true, getGfx_softParticles(), setGfx_softParticles, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.ssao", bool, true, getGfx_ssao(), setGfx_ssao, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.water", bool, true, getGfx_water(), setGfx_water, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterFresnel", bool, true, getGfx_waterFresnel(), setGfx_waterFresnel, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterGlitter", bool, true, getGfx_waterGlitter(), setGfx_waterGlitter, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterDepthColor", bool, true, getGfx_waterDepthColor(), setGfx_waterDepthColor, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatHaze", bool, true, getGfx_heatHaze(), setGfx_heatHaze, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatHazeBarrel", bool, true, getGfx_heatHazeBarrel(), setGfx_heatHazeBarrel, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatHazeExhaust", bool, true, getGfx_heatHazeExhaust(), setGfx_heatHazeExhaust, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatHazeStrength", float, true, getGfx_heatHazeStrength(), setGfx_heatHazeStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatHazeScreen", bool, true, getGfx_heatHazeScreen(), setGfx_heatHazeScreen, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.postPolish", bool, true, getGfx_postPolish(), setGfx_postPolish, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sharpness", float, true, getGfx_sharpness(), setGfx_sharpness, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.colourTone", float, true, getGfx_colourTone(), setGfx_colourTone, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.effectLights", bool, true, getGfx_effectLights(), setGfx_effectLights, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lightFalloff", bool, true, getGfx_lightFalloff(), setGfx_lightFalloff, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.effectLightGlow", bool, true, getGfx_effectLightGlow(), setGfx_effectLightGlow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.weaponLights", int, true, getGfx_weaponLights(), setGfx_weaponLights, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.tracerLights", int, true, getGfx_tracerLights(), setGfx_tracerLights, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lightLimit", int, true, getGfx_lightLimit(), setGfx_lightLimit, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lightFadeMeters", int, true, getGfx_lightFadeMeters(), setGfx_lightFadeMeters, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bloom", bool, true, getGfx_bloom(), setGfx_bloom, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.shockwave", bool, true, getGfx_shockwave(), setGfx_shockwave, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.shockwaveStrength", float, true, getGfx_shockwaveStrength(), setGfx_shockwaveStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.mirror", bool, true, getGfx_mirror(), setGfx_mirror, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.cloudShade", bool, true, getGfx_cloudShade(), setGfx_cloudShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.radialFog", bool, true, getGfx_radialFog(), setGfx_radialFog, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.radialFogStrength", float, true, getGfx_radialFogStrength(), setGfx_radialFogStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sunHaze", bool, true, getGfx_sunHaze(), setGfx_sunHaze, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.volumetricFog", bool, true, getGfx_volumetricFog(), setGfx_volumetricFog, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampFog", bool, true, getGfx_lampFog(), setGfx_lampFog, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.flameLight", float, true, getGfx_flameLight(), setGfx_flameLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.realFlash", float, true, getGfx_realFlash(), setGfx_realFlash, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.flashFade", float, true, getGfx_flashFade(), setGfx_flashFade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fireSize", bool, true, getGfx_fireSize(), setGfx_fireSize, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.realGloss", float, true, getGfx_realGloss(), setGfx_realGloss, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.specularAA", float, true, getGfx_specularAA(), setGfx_specularAA, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.godRays", bool, true, getGfx_godRays(), setGfx_godRays, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.vanillaLightGlow", bool, true, getGfx_vanillaLightGlow(), setGfx_vanillaLightGlow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.vanillaLightGlowReach", float, true, getGfx_vanillaLightGlowReach(), setGfx_vanillaLightGlowReach, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.nightShaders", bool, true, getGfx_nightShaders(), setGfx_nightShaders, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.nightBounce", float, true, getGfx_nightBounce(), setGfx_nightBounce, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.moonLight", float, true, getGfx_moonLight(), setGfx_moonLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampSeen", float, true, getGfx_lampSeen(), setGfx_lampSeen, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampSilhouettes", bool, true, getGfx_lampSilhouettes(), setGfx_lampSilhouettes, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.nightSky", float, true, getGfx_nightSky(), setGfx_nightSky, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.backgroundLight", float, true, getGfx_backgroundLight(), setGfx_backgroundLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.nightVision", int, true, getGfx_nightVision(), setGfx_nightVision, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampDirection", bool, true, getGfx_lampDirection(), setGfx_lampDirection, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.wind", bool, true, getGfx_wind(), setGfx_wind, kRendererConsoleTag)
// Written by the game from the shared world tick; do not set by hand.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.windTime", float, true, getGfx_windTime(), setGfx_windTime, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.surface", bool, true, getGfx_surface(), setGfx_surface, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.surfaceRoughness", float, true, getGfx_surfaceRoughness(), setGfx_surfaceRoughness, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.surfaceMetal", float, true, getGfx_surfaceMetal(), setGfx_surfaceMetal, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.parallax", bool, true, getGfx_parallax(), setGfx_parallax, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.modelNormals", bool, true, getGfx_modelNormals(), setGfx_modelNormals, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.roundEnds", bool, true, getGfx_roundEnds(), setGfx_roundEnds, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.parallaxStrength", float, true, getGfx_parallaxStrength(), setGfx_parallaxStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.parallaxShadow", float, true, getGfx_parallaxShadow(), setGfx_parallaxShadow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.groundRelief", float, true, getGfx_groundRelief(), setGfx_groundRelief, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.softShadows", bool, true, getGfx_softShadows(), setGfx_softShadows, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.softShadowsStrength", float, true, getGfx_softShadowsStrength(), setGfx_softShadowsStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterMirror", bool, true, getGfx_waterMirror(), setGfx_waterMirror, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterMirrorStrength", float, true, getGfx_waterMirrorStrength(), setGfx_waterMirrorStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.realLight", bool, true, getGfx_realLight(), setGfx_realLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.skyDirection", bool, true, getGfx_skyDirection(), setGfx_skyDirection, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bumpLight", bool, true, getGfx_bumpLight(), setGfx_bumpLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceFine", bool, true, getGfx_bounceFine(), setGfx_bounceFine, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceSky", bool, true, getGfx_bounceSky(), setGfx_bounceSky, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceDirections", bool, true, getGfx_bounceDirections(), setGfx_bounceDirections, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.compute", bool, true, getGfx_compute(), setGfx_compute, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.globalLight", bool, true, getGfx_globalLight(), setGfx_globalLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lightMapDetail", int, true, getGfx_lightMapDetail(), setGfx_lightMapDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.groundShadows", bool, true, getGfx_groundShadows(), setGfx_groundShadows, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.farShade", bool, true, getGfx_farShade(), setGfx_farShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.objectLight", bool, true, getGfx_objectLight(), setGfx_objectLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.tracedLamps", bool, true, getGfx_tracedLamps(), setGfx_tracedLamps, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.realLightStrength", float, true, getGfx_realLightStrength(), setGfx_realLightStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.realLightContrast", float, true, getGfx_realLightContrast(), setGfx_realLightContrast, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.crownShade", float, true, getGfx_crownShade(), setGfx_crownShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sunMap", bool, true, getGfx_sunMap(), setGfx_sunMap, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.hillShade", bool, true, getGfx_hillShade(), setGfx_hillShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.thingShadows", bool, true, getGfx_thingShadows(), setGfx_thingShadows, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.ownHandShadow", bool, true, getGfx_ownHandShadow(), setGfx_ownHandShadow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sunMapQuick", bool, true, getGfx_sunMapQuick(), setGfx_sunMapQuick, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.ownBodyShadow", bool, true, getGfx_ownBodyShadow(), setGfx_ownBodyShadow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sunMapSize", int, true, getGfx_sunMapSize(), setGfx_sunMapSize, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampShadow", int, true, getGfx_lampShadow(), setGfx_lampShadow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampShadowSoft", int, true, getGfx_lampShadowSoft(), setGfx_lampShadowSoft, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampShadowQuick", int, true, getGfx_lampShadowQuick(), setGfx_lampShadowQuick, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampShadowMoving", int, true, getGfx_lampShadowMoving(), setGfx_lampShadowMoving, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampContact", float, true, getGfx_lampContact(), setGfx_lampContact, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lampShadowSize", int, true, getGfx_lampShadowSize(), setGfx_lampShadowSize, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceLight", bool, true, getGfx_bounceLight(), setGfx_bounceLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceLightStrength", float, true, getGfx_bounceLightStrength(), setGfx_bounceLightStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.grassShade", int, true, getGfx_grassShade(), setGfx_grassShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterWake", float, true, getGfx_waterWake(), setGfx_waterWake, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeEffects", bool, true, getGfx_smokeEffects(), setGfx_smokeEffects, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeLight", bool, true, getGfx_smokeLight(), setGfx_smokeLight, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeLamps", bool, true, getGfx_smokeLamps(), setGfx_smokeLamps, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeBlown", bool, true, getGfx_smokeBlown(), setGfx_smokeBlown, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.wheelDust", float, true, getGfx_wheelDust(), setGfx_wheelDust, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeShape", float, true, getGfx_smokeShape(), setGfx_smokeShape, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeLightFast", int, true, getGfx_smokeLightFast(), setGfx_smokeLightFast, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sixWaySmoke", bool, true, getGfx_sixWaySmoke(), setGfx_sixWaySmoke, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.barrelGlow", float, true, getGfx_barrelGlow(), setGfx_barrelGlow, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bulletWake", float, true, getGfx_bulletWake(), setGfx_bulletWake, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.groundHeat", float, true, getGfx_groundHeat(), setGfx_groundHeat, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.heatMirage", float, true, getGfx_heatMirage(), setGfx_heatMirage, kRendererConsoleTag)
// openbf2.gfx.enhanced.<name> <value>: a trial on the level that runs now, no return value (Geom/MapHeat.h). The lasting value is in client_dx12.zip of the level.
#define BF2_CC_LEVEL_TRY(fnNameLiteral, T, target)                                                 \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 0, 1, 1, "void", false)                                       \
            m_argTypes[0] = #T;                                                                    \
    BF2_CC_TAIL(1, kRendererConsoleTag)                                                            \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 1) return;                                                               \
        const T value = BF2_CC_ARG(T, 0);                                                          \
        m_hasReturnValue = false;                                                                  \
        target(value);                                                                             \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(T, 1)                                                                       \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}
BF2_CC_LEVEL_TRY("gfx.enhanced.mapTemperature", float, geom::mapHeatTryTemperature)
BF2_CC_LEVEL_TRY("gfx.enhanced.mapMirageMaterials", std::string, geom::mapHeatTryMaterials)
#undef BF2_CC_LEVEL_TRY
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.barrelSmoke", float, true, getGfx_barrelSmoke(), setGfx_barrelSmoke, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeShade", float, true, getGfx_smokeShade(), setGfx_smokeShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.smokeAir", float, true, getGfx_smokeAir(), setGfx_smokeAir, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fogDetail", int, true, getGfx_fogDetail(), setGfx_fogDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.bounceDetail", int, true, getGfx_bounceDetail(), setGfx_bounceDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.sunShadowDetail", int, true, getGfx_sunShadowDetail(), setGfx_sunShadowDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.mirrorDetail", int, true, getGfx_mirrorDetail(), setGfx_mirrorDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.vehicleShade", float, true, getGfx_vehicleShade(), setGfx_vehicleShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.grassShape", bool, true, getGfx_grassShape(), setGfx_grassShape, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.grassTufts", bool, true, getGfx_grassTufts(), setGfx_grassTufts, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.grassBlend", float, true, getGfx_grassBlend(), setGfx_grassBlend, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.groundTiling", bool, true, getGfx_groundTiling(), setGfx_groundTiling, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.farRelief", float, true, getGfx_farRelief(), setGfx_farRelief, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.rockRelief", float, true, getGfx_rockRelief(), setGfx_rockRelief, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.steepColour", float, true, getGfx_steepColour(), setGfx_steepColour, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.wetGround", float, true, getGfx_wetGround(), setGfx_wetGround, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.exposure", bool, true, getGfx_exposure(), setGfx_exposure, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.exposureStrength", float, true, getGfx_exposureStrength(), setGfx_exposureStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.skyShine", float, true, getGfx_skyShine(), setGfx_skyShine, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.streetMirror", float, true, getGfx_streetMirror(), setGfx_streetMirror, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.localMirror", bool, true, getGfx_localMirror(), setGfx_localMirror, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.skyMirror", bool, true, getGfx_skyMirror(), setGfx_skyMirror, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.closeDetail", float, true, getGfx_closeDetail(), setGfx_closeDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.waterFoam", float, true, getGfx_waterFoam(), setGfx_waterFoam, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.skyDetail", float, true, getGfx_skyDetail(), setGfx_skyDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.handShade", float, true, getGfx_handShade(), setGfx_handShade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.localExposure", float, true, getGfx_localExposure(), setGfx_localExposure, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.clearAir", float, true, getGfx_clearAir(), setGfx_clearAir, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.localExposureIndoors", float, true, getGfx_localExposureIndoors(), setGfx_localExposureIndoors, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.glare", bool, true, getGfx_glare(), setGfx_glare, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.glareStrength", float, true, getGfx_glareStrength(), setGfx_glareStrength, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.depthLift", bool, true, getGfx_depthLift(), setGfx_depthLift, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.lodFade", bool, true, getGfx_lodFade(), setGfx_lodFade, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.timing", bool, true, getGfx_timing(), setGfx_timing, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.temporalAA", bool, true, getGfx_temporalAA(), setGfx_temporalAA, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.temporalScale", float, true, getGfx_temporalScale(), setGfx_temporalScale, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fsr", int, true, getGfx_fsr(), setGfx_fsr, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.amdFsr", bool, true, getGfx_amdFsr(), setGfx_amdFsr, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.thirdPartyFsr", bool, true, getGfx_thirdPartyFsr(), setGfx_thirdPartyFsr, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fsrMode", int, true, getGfx_fsrMode(), setGfx_fsrMode, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fsrTextureDetail", float, true, getGfx_fsrTextureDetail(), setGfx_fsrTextureDetail, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.fsrSharpness", float, true, getGfx_fsrSharpness(), setGfx_fsrSharpness, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.enhanced.floatScene", bool, true, getGfx_floatScene(), setGfx_floatScene, kRendererConsoleTag)

// [CHOSEN, not recovered] Use the shader sets of the mod (ShaderSet.h). Read when a level loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.useModShaders", bool, true, ::dice::hfe::dx9rend::shaderset::enabled(),
                              ::dice::hfe::dx9rend::shaderset::setEnabled, kRendererConsoleTag)

// [CHOSEN, not recovered] DX12: one colour for two or four pixels where the picture is even (D9CoarseShading.h). 0 = off, 1 to 3 = more and more. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.coarseShading", int, true, getCoarseShading(), setCoarseShading, kRendererConsoleTag)
// The same for smoke and dust. Both on: the level of coarseShading counts for both.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.coarseSmoke", int, true, getCoarseSmoke(), setCoarseSmoke, kRendererConsoleTag)
// The same for water. Its level counts only when the two others are off.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.coarseWater", int, true, getCoarseWater(), setCoarseWater, kRendererConsoleTag)

// [CHOSEN, not recovered] DX12: HDR10 on a screen that has it and with HDR on in Windows (Platform/Gfx11/d9/D9HdrOutput.h). 0 = off, 1 = on. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.hdr", bool, true, getHdr(), setHdr, kRendererConsoleTag)
// In nits: the white of the picture and the HUD (0 = as normal programs in Windows), and the brightest light (0 = what the screen can do). Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.hdrWhite", float, true, getHdrWhite(), setHdrWhite, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.hdrBrightest", float, true, getHdrBrightest(), setHdrBrightest, kRendererConsoleTag)

// [CHOSEN, not recovered] For a slow graphics card: the depth of ground, houses and vehicles goes to the card first, so its shaders leave out what is covered
// (Platform/Gfx11/rhi/RhiDepthFirst.h). DX11 and DX12. 0 = off, 1 = on, 2 = on with more lines in the log. Set it before the map loads; then it can be changed at any time.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.depthFirst", int, true, getDepthFirst(), setDepthFirst, kRendererConsoleTag)

// [CHOSEN, not recovered] DX12 with shader model 6 and the speed set: textures by number (Platform/Gfx11/rhi/RhiTextureNumbers.h). 0 = off, 1 = the shaders get the numbers of their textures,
// 2 = and draws of one pipeline that follow each other go to the card as one command. 1 and 2 live. On from 0, or back to 0: before the map loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.bindless", int, true, getBindless(), setBindless, kRendererConsoleTag)

// [CHOSEN, not recovered] DX12 with shader model 6: large pixel shaders get the values that never change on this level and with these settings written into them (Platform/Gfx11/rhi/RhiSteady.h).
// Shorter shaders, same picture. 0 = off, 1 = on. Live: they are made in the background some seconds later, and a draw whose values differ takes the normal shader.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.steadyShaders", int, true, getSteadyShaders(), setSteadyShaders, kRendererConsoleTag)

// [CHOSEN, not recovered] DX12: a thing whose shaders the graphics driver has not compiled yet is left out for a moment instead of stopping the game (Platform/Gfx11/rhi/RhiDrawLater.h).
// 0 = off, 1 = on. Can be changed at any time.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.drawLater", int, true, getDrawLater(), setDrawLater, kRendererConsoleTag)

// [CHOSEN, not recovered] Heavy models: coarser index lists where the triangles are too small to see (Geom/MeshDetail.h). The largest
// error in pixels, 0.5 is a good value, 0 = off. Set it before the map loads; then it can be changed at any time.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.autoLod", float, true, getAutoLod(), setAutoLod, kRendererConsoleTag)
// A material with fewer triangles than this keeps its full list. Read when a mesh loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.autoLodTriangles", int, true, getAutoLodTriangles(), setAutoLodTriangles, kRendererConsoleTag)
// [CHOSEN, not recovered] A house, vehicle or soldier that stands exactly where its simpler model starts does not change to and fro (Geom/LodSteady.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lowLatency", bool, true, getLowLatency(), setLowLatency, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.lodSteady", bool, true, getLodSteady(), setLodSteady, kRendererConsoleTag)
// [CHOSEN, not recovered] Large textures: if the textures of a map do not fit in the memory of the card, the largest start with a smaller mip
// (TextureFit.h). 0 = off, 1 = the room comes from the card, 64 or more = room in MB. Set it before the map loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.textureFit", int, true, getTextureFit(), setTextureFit, kRendererConsoleTag)
// [CHOSEN, not recovered] DX11 and DX12 take <texture>_dx12.dds instead of <texture>.dds when a mod has both, for example in BC7 (ModernTextures.h).
// 1 = on, 0 = off. Set it before the map loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.dx12Textures", bool, true, getDx12Textures(), setDx12Textures, kRendererConsoleTag)
// [CHOSEN, not recovered] Height maps beside the textures (<texture>_h.dds) are loaded and given to the shaders that read them (Geom/HeightMaps.h). DX11 and DX12.
// 0 = off, 1 = on. openbf2.gfx.enhanced.parallax loads them too. Set it before the map loads.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.heightMaps", bool, true, getHeightMaps(), setHeightMaps, kRendererConsoleTag)
// [CHOSEN, not recovered] Static objects that stand behind other things are not drawn (Geom/HiddenObjects.h). DX11 and DX12. 0 = off, 1 = on. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.hideCovered", int, true, getHideCovered(), setHideCovered, kRendererConsoleTag)
// [CHOSEN, not recovered] Room for more smoke, dust and fire (Geom/ParticleSystem/ParticleSwitches.h). All renderers.
// particleRoom: 1 to 16 times the particles of the original game in a level, set it before the map loads. particleFast: 0 = off, 1 = the same picture with less work of the processor. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.particleRoom", int, true, getParticleRoom(), setParticleRoom, kRendererConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.particleFast", int, true, getParticleFast(), setParticleFast, kRendererConsoleTag)
// Pictures of smoke that lie hidden behind thick smoke get no light (RendDX9/SmokeLayers.h). The smoke hides as much as before. DX11 and DX12, shaders of 2020 and later. 0 = off, 1 = on. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.smokeLayers", int, true, getSmokeLayers(), setSmokeLayers, kRendererConsoleTag)
// The empty corners of smoke, dust and fire are not drawn: the same picture with less work of the card (RendDX9/SmokeCorners.h). All renderers. 0 = off, 1 = on. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.smokeCorners", int, true, getSmokeCorners(), setSmokeCorners, kRendererConsoleTag)
// The light of each picture of smoke is worked out once, in a small texture, and not again for each pixel (RendDX9/SmokeLayers.h). DX11 and DX12, realistic shaders of 2026. 0 = off, 1 = on. Live.
BF2_CONSOLE_PROPERTY_FN_NAMED("gfx.smokeLightMap", int, true, getSmokeLightMap(), setSmokeLightMap, kRendererConsoleTag)

BF2_CONSOLE_OBJECT("Renderer", 2, 0)

// PE 0x100B1E27 (metadata), 0x100B1EE5 (executor), 0x100B4F7C (always active), 0x100B1E98 (argument
// parser: one float into persistent static storage; the executor never reads it).
class RendererFieldOfViewBinding : public ConsoleObjectBaseImpl
{
public:
    // PE 0x100B1E27
    RendererFieldOfViewBinding()
    {
        m_objectName = consoleDefaultStaticName();   // "Renderer" as passed (dword_10247C20)
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "fieldOfView1p";
        m_type = 1;
        m_minNoArgs = 0;
        m_maxNoArgs = 1;
        m_returnType = "float";
        m_hasReturnValue = false;
        m_isDynamic = false;
        m_argTypes[0] = "float";
        m_argNeedsConversion[0] = -1;
        consoleBindingList(kRendererConsoleTag).push_back(this);
    }
    virtual bool isObjectActive() const { return true; } // PE 0x100B4F7C.
    virtual void executeObjectMethod()
    {
        if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = 1.2f; // PE dword_10238FEC: the executor is its only reference.
        }
        else if (m_argCount == 1)
        {
            // shipped defect: consume the command without reading the parsed value or storing it.
            m_hasReturnValue = false;
        }
    }
    // PE 0x100B1E98
    virtual void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(float, 1)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    float m_returnValue;
};
static RendererFieldOfViewBinding s_fieldOfView1p;

// PE 0x100B0DAB. The activity check and each executor perform their own lookup.
IBase* consoleRoadCompiledRenderer()
{
    const renddx9abi::HostString className("RoadCompiledRenderer");
    return classManager->getSingleton(className);
}

bool getDisableFadeOnRoads()
{
    return geom::roadCompiledRendererConsoleDisableFade(consoleRoadCompiledRenderer()) != 0;
}
void setDisableFadeOnRoads(bool value)
{
    geom::roadCompiledRendererConsoleDisableFade(consoleRoadCompiledRenderer()) = value;
}
float getRoadDepthBias()
{
    return geom::roadCompiledRendererConsoleDepthBias(consoleRoadCompiledRenderer());
}
void setRoadDepthBias(float value)
{
    geom::roadCompiledRendererConsoleDepthBias(consoleRoadCompiledRenderer()) = value;
}
float getRoadSlopeScaleDepthBias()
{
    return geom::roadCompiledRendererConsoleSlopeScaleDepthBias(consoleRoadCompiledRenderer());
}
void setRoadSlopeScaleDepthBias(float value)
{
    geom::roadCompiledRendererConsoleSlopeScaleDepthBias(consoleRoadCompiledRenderer()) = value;
}
float getRoadLodDistanceModifier()
{
    return geom::roadCompiledRendererConsoleLodDistanceModifier(consoleRoadCompiledRenderer());
}
void setRoadLodDistanceModifier(float value)
{
    geom::roadCompiledRendererConsoleLodDistanceModifier(consoleRoadCompiledRenderer()) = value;
}

// PE 0x100B1FDB / 0x100B20E3 / 0x100B21E9 / 0x100B22EF.
// PE 0x100B1F11, 0x100B1F8E
BF2_CONSOLE_PROPERTY_FN(disableFadeOnRoads, bool, consoleRoadCompiledRenderer() != 0,
                        getDisableFadeOnRoads(), setDisableFadeOnRoads, kRendererConsoleTag)
// PE 0x100B2025, 0x100B6B6B, 0x100B2096
BF2_CONSOLE_PROPERTY_FN(roadDepthBias, float, consoleRoadCompiledRenderer() != 0,
                        getRoadDepthBias(), setRoadDepthBias, kRendererConsoleTag)
// PE 0x100B212B, 0x100B219C
BF2_CONSOLE_PROPERTY_FN(roadSlopeScaleDepthBias, float, consoleRoadCompiledRenderer() != 0,
                        getRoadSlopeScaleDepthBias(), setRoadSlopeScaleDepthBias, kRendererConsoleTag)
// PE 0x100B2231, 0x100B22A2
BF2_CONSOLE_PROPERTY_FN(roadLodDistMod, float, consoleRoadCompiledRenderer() != 0,
                        getRoadLodDistanceModifier(), setRoadLodDistanceModifier, kRendererConsoleTag)


} // anonymous namespace

bool registerRendererConsoleObjects()
{
    return mainConsoleObjects->registerConsoleObjects(
        consoleBindingList(kRendererConsoleTag));
}

bool unregisterRendererConsoleObjects()
{
    return mainConsoleObjects->unregisterConsoleObjects(
        consoleBindingList(kRendererConsoleTag));
}

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
