// [CHOSEN, not recovered] See PimpedTextures.h (threading rule at the top).
#ifdef BF2_IMAGE_RENDDX9
#include "PimpedTextures.h"
#include "PimpedShaderRedirect.h"
#include "../RendDX9/RendDX9Base.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/PimpedSwitches.h"
#include "../Platform/Gfx11/d9/D9LightList.h"
#include "XpLightManager.h"
#include "../Game/Objects/Visual/LightSource.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe { namespace geom {

extern LightManager* g_LightManager;   // ModuleGeom.cpp (same declaration as TerrainDraw.cpp)

namespace {

enum Slot { SlotLights = 0, SlotMasks = 1, SlotSun = 2, SlotParams = 3, SlotClipToWorld = 4, SlotCount };   // the first two are textures, the rest constants
// SlotParams = float4 (x on flag, y/z view size); SlotClipToWorld = float4[3], see clipToWorldRows; both stay zero when many lights are off
const char* const kNames[SlotCount] = { "OBF2LightsTexture", "OBF2MasksTexture", "OBF2SunDirection", "OBF2ManyLightsParams", "OBF2ClipToWorld" };
constexpr int kViews = 4;   // same as the producer store (D9LightList keeps up to 4 view sizes)

// What the pimped shaders read in the current view. `serial` changes only when a value changes, so an effect that already holds these values is left alone.
struct Values
{
    float sun[4] = { 0.0f, -1.0f, 0.0f, 0.0f };
    float params[4] = { 0, 0, 0, 0 };           // all zero = many lights off
    float rows[12] = {};
    IDirect3DTexture9* texture[2] = { 0, 0 };   // borrowed from g_view; the effects hold their own reference
    unsigned serial = 1;
};
struct Attached { ID3DXEffect* effect; D3DXHANDLE handle[SlotCount]; unsigned serial; };
struct ViewSet {            // draw thread only
    unsigned width = 0, height = 0;
    IDirect3DTexture9* texture[2] = { 0, 0 };
    unsigned long long frameNumber = 0;
    unsigned long long used = 0;   // BeginView counter, for replacing the oldest
};

std::mutex g_mutex;                       // guards g_attached (shader reload may attach/detach from another thread)
std::vector<Attached> g_attached;       // ShaderManager effects (Effect::bind), set in BeginView
// Ra effects (houses, vehicles, soldiers, leaves; made by Ra::EffectManager, hundreds of permutations): set when a queue begins with the effect, so an
// effect that is loaded but not drawn costs nothing. Entries without any of our names are kept too, so the names are looked up once per effect.
std::unordered_map<ID3DXEffect*, Attached> g_ra;
bool g_raWanted = false;                // at least one Ra effect declares one of our names
Values g_values;                        // written by the draw thread in BeginView
ViewSet g_view[kViews];
unsigned long long g_tick = 0;

bool wantedLocked() { return !g_attached.empty() || g_raWanted; }     // g_attached holds only effects that declare at least one name

// Looks the names up. True when the effect declares at least one.
bool findHandles(ID3DXEffect* effect, Attached& a)
{
    a.effect = effect;
    a.serial = 0;                       // never a value of Values::serial: the first use sets everything
    bool any = false;
    for (int i = 0; i < SlotCount; ++i)
    {
        a.handle[i] = effect->GetParameterByName(0, kNames[i]);
        any = any || a.handle[i] != 0;
    }
    return any;
}

// Gives the effect the values of this view when it does not hold them yet. The effect sends them with its next BeginPass.
void setValues(Attached& a, const Values& v)
{
    if (a.serial == v.serial) return;
    a.serial = v.serial;
    if (a.handle[SlotSun]) a.effect->SetFloatArray(a.handle[SlotSun], v.sun, 4);
    if (a.handle[SlotParams]) a.effect->SetFloatArray(a.handle[SlotParams], v.params, 4);
    if (a.handle[SlotClipToWorld]) a.effect->SetFloatArray(a.handle[SlotClipToWorld], v.rows, 12);
    for (int i = 0; i < 2; ++i)
        if (a.handle[i] && v.texture[i]) a.effect->SetTexture(a.handle[i], v.texture[i]);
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

// One row, RGBA32F, dynamic, DEFAULT pool (the DX layer has no device loss).
bool upload(IDirect3DTexture9*& texture, const std::vector<float>& data, unsigned width)
{
    if (!texture)
    {
        IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
        if (!device || FAILED(device->CreateTexture(width, 1, 1, D3DUSAGE_DYNAMIC, D3DFMT_A32B32G32R32F, D3DPOOL_DEFAULT, &texture, 0)))
        {
            texture = 0;
            return false;
        }
    }
    D3DLOCKED_RECT rect;
    if (FAILED(texture->LockRect(0, &rect, 0, D3DLOCK_DISCARD))) return false;
    std::memcpy(rect.pBits, data.data(), size_t(width) * 16);
    texture->UnlockRect(0);
    return true;
}

ViewSet& slotFor(unsigned width, unsigned height)
{
    ViewSet* oldest = &g_view[0];
    for (ViewSet& v : g_view)
    {
        if (v.width == width && v.height == height) return v;
        if (v.used < oldest->used) oldest = &v;
    }
    for (int i = 0; i < 2; ++i)
        if (oldest->texture[i]) { oldest->texture[i]->Release(); oldest->texture[i] = 0; }
    oldest->width = width; oldest->height = height; oldest->frameNumber = 0;
    return *oldest;
}

}

void pimpedTexturesAttach(ID3DXEffect* effect)
{
    if (!effect || !::bf2gfx11::active()) return;
    pimpedNoteEffect(effect, "shader manager");         // proof line: was this effect compiled from an override?
    Attached a;
    if (!findHandles(effect, a)) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_attached.push_back(a);   // the values are set by the next BeginView (before any draw of the frame)
}

void pimpedTexturesDetach(ID3DXEffect* effect)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_attached.erase(std::remove_if(g_attached.begin(), g_attached.end(), [effect](const Attached& a) { return a.effect == effect; }), g_attached.end());
}

void pimpedTexturesApplyRa(ID3DXEffect* effect)
{
    if (!effect || !pimpedRaOverridesMounted()) return;     // stock shaders (also D3D9 and the 2005 zip): one atomic read
    bool firstUse = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        std::unordered_map<ID3DXEffect*, Attached>::iterator it = g_ra.find(effect);
        if (it == g_ra.end())
        {
            Attached a;
            if (findHandles(effect, a)) g_raWanted = true;
            it = g_ra.emplace(effect, a).first;
            firstUse = true;
        }
        setValues(it->second, g_values);                    // compares one number when nothing is new; without our names it only stores that number
    }
    if (firstUse) pimpedNoteEffect(effect, "Ra");           // has a lock of its own and may read the tier file: not under g_mutex
}

void pimpedTexturesForgetRa()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_ra.clear();                                           // the effects are about to be released; a new effect can get the same address
    g_raWanted = false;
}

namespace {

// Fills `v` for a view of this size. Constant values stay constant, so a view with many lights off changes nothing after the first one.
void fillValues(Values& v, unsigned width, unsigned height)
{
    namespace L = ::bf2gfx11::lights;
    // Sun direction (from the sun to the scene, as the engine's SunDirection); level data, read on the draw thread like TerrainDraw does.
    // The sky light is the sun object (LightSource::setAsSkyLight at the start of a level). In the menu and while a level loads there is none, and
    // LightManager::getSunDirection would read a null pointer; the value of before then stays.
    v.sun[0] = g_values.sun[0]; v.sun[1] = g_values.sun[1]; v.sun[2] = g_values.sun[2];     // written only by this thread
    if (g_LightManager)
        if (world::LightSource* const sky = g_LightManager->getSkyLight()) { const Vec3 d = sky->getDirection(); v.sun[0] = d.x; v.sun[1] = d.y; v.sun[2] = d.z; }
    if (!::bf2gfx11::pimped::get().manyLights.load(std::memory_order_relaxed)) return;
    // Every early return below leaves the many-lights constants at zero: the shaders then add no lights, never the lights of another view.
    static L::Frame frame;              // draw thread only; keeps its memory between frames
    if (!L::latestFor(width, height, frame) || frame.viewWidth == 0 || frame.viewHeight == 0) return;       // not a view the feed published
    ViewSet& set = slotFor(frame.viewWidth, frame.viewHeight);
    set.used = ++g_tick;
    if (frame.number != set.frameNumber)
    {
        L::View view;
        std::memcpy(view.viewProj, frame.viewProj, sizeof(view.viewProj));
        view.width = frame.viewWidth; view.height = frame.viewHeight; view.nearPlane = frame.nearPlane;
        L::TextureData data;
        if (!L::packTextureData(frame, view, data)) return;
        if (!upload(set.texture[SlotLights], data.lights, L::kTexLightsWidth) || !upload(set.texture[SlotMasks], data.masks, L::kTexMasksWidth)) return;
        set.frameNumber = frame.number;
    }
    if (!set.texture[0] || !set.texture[1] || !clipToWorldRows(frame.viewProj, v.rows)) { std::memset(v.rows, 0, sizeof(v.rows)); return; }
    v.texture[0] = set.texture[0];
    v.texture[1] = set.texture[1];
    v.params[0] = 1.0f;
    v.params[1] = static_cast<float>(frame.viewWidth);
    v.params[2] = static_cast<float>(frame.viewHeight);
    v.params[3] = ::bf2gfx11::pimped::get().lightFalloff.load(std::memory_order_relaxed) ? 1.0f : 0.0f;
}

bool sameValues(const Values& a, const Values& b)
{
    return std::memcmp(a.sun, b.sun, sizeof(a.sun)) == 0 && std::memcmp(a.params, b.params, sizeof(a.params)) == 0
        && std::memcmp(a.rows, b.rows, sizeof(a.rows)) == 0 && a.texture[0] == b.texture[0] && a.texture[1] == b.texture[1];
}

}

void pimpedTexturesBeginView(unsigned width, unsigned height)
{
    if (!::bf2gfx11::active()) return;
    pimpedSummaryTick();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (!wantedLocked()) return;
    }
    Values now;
    fillValues(now, width, height);                         // creates and fills textures: not under g_mutex (it uses only draw thread data)
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!sameValues(now, g_values))
    {
        now.serial = g_values.serial + 1;
        if (now.serial == 0) now.serial = 1;                // 0 means "never set"
        g_values = now;
    }
    for (Attached& a : g_attached) setValues(a, g_values);
}

} } }
#endif
