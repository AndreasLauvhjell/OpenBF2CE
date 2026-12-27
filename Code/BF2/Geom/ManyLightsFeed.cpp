// [CHOSEN, not recovered] See ManyLightsFeed.h. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
// Reads only public LightManager and LightSource members; retail light selection (gatherLights, 3 per mesh) is not changed.
#ifdef BF2_IMAGE_RENDDX9
#include "ManyLightsFeed.h"
#include "EffectFlashLights.h"
#include "EnhancedLamps.h"
#include "EnhancedNight.h"
#include "EnhancedLampShadow.h"
#include "EnhancedShaderRedirect.h"
#include "WeaponLights.h"
#include "EnhancedFlames.h"
#include "EnhancedFlamePlace.h"
#include "EnhancedRealFlash.h"
#include "XpLightManager.h"
#include "../Core/PerfCache.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Game/Objects/Visual/LightSourceTemplate.h"
#include "../RendDX9/PipScope.h"               // pipScopeInLens
#include "../RendDX9/RendDX9Base.h"            // rendererGetRenderView
#include "../RendMisc/IRenderView.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/d9/D9LightList.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe { namespace dx9rend { bool rendererIsExpansionPack(); } } }       // BF2Render.cpp

namespace dice { namespace hfe { namespace geom {

extern LightManager* g_LightManager;

namespace {
std::atomic<std::uint64_t> g_publishedSize{ 0 };        // width << 32 | height of the view that has the newest list, 0 = none. For manyLightsReplaceOldLamps

std::uint64_t sizeKey(unsigned int width, unsigned int height) { return (std::uint64_t(width) << 32) | height; }

// `required` value that selects enabled, non-directional lights with emitter support (see LightManager::getVisibleLightsByMask).
const unsigned int kPointAndSpotMask = 0x7FFFFFFFu;
const unsigned int kLampMask = 0x1u | 0x10u | 0x800u | 0x8000u;      // enabled, casts static shadow, point light, supports emitters: what LightManager::getLightsByMask asks for each bit

// Camera position from the column-vector view-projection matrix M (clip = M * (p, 1)): the camera is the point where clip.x, clip.y and clip.w are all 0.
// Solves the 3x3 system rows 0, 1, 3 (Cramer). False for a degenerate matrix (then there is no distance fade).
bool cameraFromViewProj(const float* m, float out[3])
{
    const float a[3][3] = { { m[0], m[1], m[2] }, { m[4], m[5], m[6] }, { m[12], m[13], m[14] } };
    const float b[3] = { -m[3], -m[7], -m[15] };
    auto det3 = [](const float x[3][3]) {
        return x[0][0] * (x[1][1] * x[2][2] - x[1][2] * x[2][1]) - x[0][1] * (x[1][0] * x[2][2] - x[1][2] * x[2][0]) + x[0][2] * (x[1][0] * x[2][1] - x[1][1] * x[2][0]);
    };
    const float d = det3(a);
    if (d > -1e-12f && d < 1e-12f) return false;
    for (int c = 0; c < 3; ++c)
    {
        float t[3][3];
        std::memcpy(t, a, sizeof(t));
        for (int r = 0; r < 3; ++r) t[r][c] = b[r];
        out[c] = det3(t) / d;
    }
    return true;
}

// Per-light weight kept between frames (draw/game thread of the feed only): a light that is no longer chosen fades out over 4 frames
// and stays in the list until it reaches 0, so the limit never makes a light pop. Key = the engine light's address, or a hash of the flash's position and colour.
std::unordered_map<std::uintptr_t, float> g_weight;

const float kLampFar = 500.0f;             // metres

// When a lamp of the map got the picture of the walls round it (EnhancedLampShadow.h). Until then its light would go through walls and floors, so the light map keeps it.
std::unordered_map<std::uintptr_t, std::chrono::steady_clock::time_point> g_pictured;
unsigned int g_picturedLevel = 0;          // the pictures that these times belong to: the next level has other lamps
const float kLampComes = 0.5f;             // seconds in which one takes the place of the other

const float kPair = 1.5f;                  // metres between the two copies of a lamp of a night level
const float kSameFire = 2.5f;              // metres between the light of the flames and the light that the effect of the fire has from the original game

// The size of the light of a flame, a shot or an explosion: the length of its direction.
float sizeOf(const ::bf2gfx11::lights::SceneLight& light) { const float* const d = light.direction; return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); }

// The light of flames: EnhancedFlames.cpp marks it with a number that no cone has. This one says that the fire sits in a car (OBF2_BesideThing in OpenBF2_ManyLightsTex.hlsli).
const float kFireInCar = -3.25f;
bool isFire(const ::bf2gfx11::lights::SceneLight& light) { return light.spotScale > 0.0f && light.spotCosOuter < -2.0f && light.spotCosOuter > -3.5f; }

// A lamp with a direction takes the place of its light in the light map. The length of the direction says how much of it (OpenBF2_ManyLightsTex.hlsli), so both fade together.
void dim(::bf2gfx11::lights::SceneLight& light, float part)
{
    for (float& c : light.color) c *= part;
    if (light.spotScale > 0.0f) for (float& d : light.direction) d *= part;
}

// Column-vector form: clip = M * (p, 1). The four sides of the picture only.
bool inView(const float* m, const float* p, float radius)
{
    for (int side = 0; side < 4; ++side)
    {
        const float sign = side & 1 ? -1.0f : 1.0f;
        const float* const row = m + (side < 2 ? 0 : 4);
        const float x = m[12] + sign * row[0], y = m[13] + sign * row[1], z = m[14] + sign * row[2], w = m[15] + sign * row[3];
        if (x * p[0] + y * p[1] + z * p[2] + w < -radius * std::sqrt(x * x + y * y + z * z)) return false;
    }
    return true;
}

// False for a light of an effect, a vehicle or a soldier: no light map has it, whatever its template says.
bool ofTheLevel(const world::LightSource& light)
{
    for (world::IObject* above = light.getParent(); above; above = above->getParent())
    {
        const world::IObjectTemplate* const kind = above->getTemplate();
        const unsigned int id = kind ? kind->getClassID() : 0u;
        if (id == world::CID_EffectBundleTemplate || id == world::CID_SoldierTemplate || above->queryInterface(world::IID_IPlayerControlObject)) return false;
    }
    return true;
}

std::uintptr_t keyOfFlash(const ::bf2gfx11::lights::SceneLight& l)
{
    std::uint32_t h = 2166136261u;
    for (int i = 0; i < 3; ++i) { std::uint32_t v; std::memcpy(&v, &l.position[i], 4); h = (h ^ v) * 16777619u; }
    return std::uintptr_t(h) | 1u;   // odd: never the address of an aligned object
}
}

void manyLightsFrame()
{
    namespace L = ::bf2gfx11::lights;
    effectFlashLightsPumpEvents();   // effect start events from the game image (flash lights, heat haze); runs while manyLights is off too
    if (!::bf2gfx11::enhanced::get().manyLights.load(std::memory_order_relaxed) || !g_LightManager)
    {
        g_publishedSize.store(0, std::memory_order_relaxed);
        return;
    }

    L::Frame frame;
    // View for the tile binning. [INFERRED] The engine's Mat4 is row-vector (the code reads a transform's "translation row"), so
    // transpose into the column-vector form D9LightList expects. The view is the one LightManager::update just culled with: the main view in
    // renderFrame, the view of the caller in renderScene.
    if (auto* const view = dx9rend::rendererGetRenderView())
    {
        if (auto* const vp = view->getViewProjectionMatrixPtr())
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c)
                    frame.viewProj[r * 4 + c] = vp->m[c * 4 + r];
        if (const float* const port = view->getViewport()) { frame.viewWidth = static_cast<unsigned>(port[2]); frame.viewHeight = static_cast<unsigned>(port[3]); }
        frame.nearPlane = view->getNearPlane();
    }
    float cam[3] = { 0, 0, 0 };
    const bool haveCam = cameraFromViewProj(frame.viewProj, cam);

    static std::vector<world::LightSource*> visible; // game thread only, reused (renderFrame and renderScene run there)
    visible.clear();
    g_LightManager->getVisibleLightsByMask(visible, kPointAndSpotMask, 0u);
    const bool longLamps = haveCam && enhancedLampsWanted();
    if (longLamps)      // the visible list knows a lamp only by its short reach of the original, so its light would go out while it is still in the picture: all lamps come from the list of the level
    {
        visible.erase(std::remove_if(visible.begin(), visible.end(), [](world::LightSource* src) { return src && enhancedIsLamp(static_cast<const world::LightSourceTemplate*>(src->getTemplate())); }), visible.end());
        static std::vector<world::LightSource*> lamps;
        lamps.clear();
        g_LightManager->getLightsByMask(lamps, kLampMask, 0u);
        for (world::LightSource* const src : lamps)
            if (src && enhancedIsLamp(static_cast<const world::LightSourceTemplate*>(src->getTemplate()))) visible.push_back(src);
    }

    struct Item { float importance; L::SceneLight light; float range; std::uintptr_t key; bool quick; bool carried; bool placed = false; bool free = false; bool atFlame = false; L::SceneLight flame; float flameRange = 0.0f; std::uintptr_t flameKey = 0; float blastPlace[3] = { 0, 0, 0 }; float blastReach = 0.0f; };
    static std::vector<Item> items;
    items.clear();
    items.reserve(visible.size());
    const float dynamicScale = g_LightManager->getDynamicLightRangeScale();
    const bool ownFlashes = weaponLightsWanted();
    for (world::LightSource* const src : visible)
    {
        if (!src) continue;
        float range = src->getAttenuationRange2();           // retail caps this at 100 m (LightSource::setAttenuationRange2)
        const world::LightSourceTemplate* const templ = static_cast<const world::LightSourceTemplate*>(src->getTemplate());
        if (templ && templ->getIsDynamic()) range *= dynamicScale;
        if (!(range > 0.01f)) continue;
        if (ownFlashes && templ && weaponLightsReplace(templ->getName())) continue;       // WeaponLights.cpp has a longer one for it

        Item it;
        const Vec3& p = src->getAbsolutePosition();
        const Vec3& c = src->getColor();
        const float intensity = src->getHDRIntensity() > 0.0f ? src->getHDRIntensity() : 1.0f; // [INFERRED] 0 = unset
        it.light.position[0] = p.x; it.light.position[1] = p.y; it.light.position[2] = p.z;
        it.light.invRangeSq = 1.0f / (range * range);
        it.light.color[0] = c.x * intensity; it.light.color[1] = c.y * intensity; it.light.color[2] = c.z * intensity;
        // Spot: cone angles in degrees (full angle) -> cosine of the half angles. 0 or >= 180 = point light.
        // The type of the template decides, not the angle: a point light has angles too (22.5 degrees when nothing is set), and all lamps of the maps are point lights.
        const int type = templ ? templ->getLightTypeEnum() : 1;          // LightSourceTypeNames: 1 point, 2 spot, 3 projector
        const float outerDeg = type == 2 || type == 3 ? src->getConeAngle2() : 0.0f;
        if (outerDeg > 0.0f && outerDeg < 180.0f)
        {
            const float innerDeg = (std::min)(src->getConeAngle1(), outerDeg);
            const float toRad = 0.017453292519943295f * 0.5f;
            const float cosOuter = std::cos(outerDeg * toRad), cosInner = std::cos(innerDeg * toRad);
            const Vec3& d = src->getAbsoluteDirection();
            it.light.direction[0] = d.x; it.light.direction[1] = d.y; it.light.direction[2] = d.z;
            it.light.spotCosOuter = cosOuter;
            it.light.spotScale = 1.0f / (std::max)(cosInner - cosOuter, 1e-4f);
        }
        else
        {
            it.light.direction[0] = it.light.direction[1] = it.light.direction[2] = 0.0f;
            it.light.spotCosOuter = 0.0f;
            it.light.spotScale = 0.0f;
        }
        it.importance = (c.x + c.y + c.z) * intensity * range * range;
        const bool nightLamp = enhancedIsNightLamp(templ) && ofTheLevel(*src);
        if (nightLamp)                                      // openbf2.gfx.enhanced.nightShaders
        {
            const Vec3& all = g_LightManager->getDynamicPointColor();      // brighter in the dark parts of the level (updateExpansionLighting)
            it.light.color[0] *= all.x; it.light.color[1] *= all.y; it.light.color[2] *= all.z;
            enhancedNightLamp(*templ, it.light);
        }
        if (templ && enhancedLamp(*templ, it.light, range) && longLamps)           // openbf2.gfx.enhanced.lampDirection
        {
            const float dx = p.x - cam[0], dy = p.y - cam[1], dz = p.z - cam[2];
            const float part = (std::min)((kLampFar - std::sqrt(dx * dx + dy * dy + dz * dz)) / (0.25f * kLampFar), 1.0f);      // far away the baked light of the lamp takes over
            if (!(part > 0.0f) || !inView(frame.viewProj, it.light.position, range)) continue;
            dim(it.light, part);
        }
        it.range = range;
        it.quick = it.carried = templ && templ->getIsDynamic();
        it.placed = nightLamp || enhancedIsLamp(templ);
        it.key = reinterpret_cast<std::uintptr_t>(src) & ~std::uintptr_t(1);
        items.push_back(it);
    }
    {   // flash lights of effects (openbf2.gfx.enhanced.effectLights), of weapons and of tracers: same list, same sort
        static std::vector<FlashItem> flashes;
        flashes.clear();
        enhancedRealFlashFrame(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
        effectFlashLightsCollect(flashes);
        weaponLightsCollect(haveCam ? cam : 0, flashes);
        enhancedFlamesCollect(flashes);
        enhancedRealFlashMotorsCollect(flashes);
        for (const FlashItem& f : flashes) { Item it; it.quick = true; it.carried = false; it.light = f.light; it.range = f.range; it.importance = f.importance; it.light.invRangeSq = -std::fabs(it.light.invRangeSq); /* negative = effect flash light, read by the xpack twins */ it.key = f.key ? static_cast<std::uintptr_t>(f.key) : keyOfFlash(f.light); it.blastReach = f.blastReach; std::copy(f.blastPlace, f.blastPlace + 3, it.blastPlace); items.push_back(it); }
    }
    static EnhancedFlamePlace flamePlace;              // game thread, as the rest here
    const EnhancedFlamePlace::Clock::time_point frameTime = EnhancedFlamePlace::Clock::now();
    for (Item& it : items)
    {
        if (!isFire(it.light)) continue;
        const EnhancedFlamePlace::Stand stand = flamePlace.comeOut(it.key, it.light.position, std::sqrt(sizeOf(it.light)), frameTime);
        it.free = stand == EnhancedFlamePlace::kFree;
        if (stand == EnhancedFlamePlace::kInCar) it.light.spotCosOuter = kFireInCar;
    }
    flamePlace.tidy(frameTime);
    // The effect of a fire has a small light of the original game too, one point somewhere in the thing that burns. It goes to the light of the flames and takes the shadow of that one: from two places they gave
    // two shadows. It keeps its colour and reach, for the light of the flames alone is weaker than both.
    static std::vector<Item> flames;
    flames.clear();
    for (const Item& it : items) if (isFire(it.light)) flames.push_back(it);
    for (Item& it : items)
    {
        if (!it.carried) continue;
        for (const Item& flame : flames)
        {
            const float dx = it.light.position[0] - flame.light.position[0], dy = it.light.position[1] - flame.light.position[1], dz = it.light.position[2] - flame.light.position[2];
            if (dx * dx + dy * dy + dz * dz > kSameFire * kSameFire) continue;
            std::copy(flame.light.position, flame.light.position + 3, it.light.position);
            it.carried = false;
            it.atFlame = true;
            it.free = flame.free;
            it.flame = flame.light;
            if (flame.light.spotCosOuter == kFireInCar && !(it.light.spotScale > 0.0f)) it.light.spotScale = -1.0f;      // a point light: the shader reads the rest only when this is above 0
            it.flameRange = flame.range;
            it.flameKey = flame.key;
            break;
        }
    }
    static uint64_t counter = 0;
    frame.number = ++counter;
    const ::bf2gfx11::enhanced::Switches& sw = ::bf2gfx11::enhanced::get();
    const int limit = (std::min<int>)(std::max<int>(sw.lightLimit.load(std::memory_order_relaxed), 1), int(L::kTexMaxLights));
    const float fadeMeters = float(sw.lightFadeMeters.load(std::memory_order_relaxed));
    if (limit >= int(L::kTexMaxLights) && !(fadeMeters > 0.0f))
    {
        // Default: the old order. Most important first, so a tile that overflows keeps the lights that matter (stable order for equal values).
        std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.importance > b.importance; });
        g_weight.clear();
    }
    else
    {
        // Limited list (tier 2015/2020/2026 values, see note 12). Strength on screen = importance / distance^2. Lights chosen last frame get a 25 % bonus so the choice does
        // not flip between two similar lights; the distance fade reaches 0 at the fade distance, so a light leaves smoothly; the rank fade does the same at the limit.
        struct Ranked { size_t index; float score; };
        static std::vector<Ranked> ranked;
        ranked.clear();
        for (size_t i = 0; i < items.size(); ++i)
        {
            const L::SceneLight& l = items[i].light;
            float dist2 = 1.0f;
            if (haveCam)
            {
                const float dx = l.position[0] - cam[0], dy = l.position[1] - cam[1], dz = l.position[2] - cam[2];
                dist2 = (std::max)(dx * dx + dy * dy + dz * dz, 1.0f);
            }
            float fade = 1.0f;
            if (haveCam && fadeMeters > 0.0f)
            {
                const float t = (std::sqrt(dist2) - 0.75f * fadeMeters) / (0.25f * fadeMeters);   // 0 at 75 %, 1 at 100 %
                const float s = (std::min)((std::max)(t, 0.0f), 1.0f);
                fade = 1.0f - s * s * (3.0f - 2.0f * s);
            }
            if (!(fade > 0.0f)) continue;
            dim(items[i].light, fade);
            float score = items[i].importance / dist2;
            const auto old = g_weight.find(items[i].key);
            if (old != g_weight.end() && old->second > 0.0f) score *= 1.25f;
            ranked.push_back({ i, score });
        }
        std::stable_sort(ranked.begin(), ranked.end(), [](const Ranked& a, const Ranked& b) { return a.score > b.score; });
        static std::unordered_map<std::uintptr_t, float> next;
        next.clear();
        static std::vector<Item> kept;
        kept.clear();
        for (size_t r = 0; r < ranked.size(); ++r)
        {
            Item it = items[ranked[r].index];
            const bool chosen = int(r) < limit;
            const auto old = g_weight.find(it.key);
            // A new light that is chosen starts at full weight (flashes must not be late); only leaving fades, over 4 frames.
            float w = (old != g_weight.end()) ? old->second : (chosen ? 1.0f : 0.0f);
            w = chosen ? (std::min)(w + 0.25f, 1.0f) : (std::max)(w - 0.25f, 0.0f);
            if (!(w > 0.0f)) continue;
            next[it.key] = w;
            dim(it.light, w);
            kept.push_back(it);
        }
        g_weight.swap(next);
        items.swap(kept);   // already in score order
    }
    const size_t count = (std::min<size_t>)(items.size(), L::kMaxSceneLights);
    frame.lights.reserve(count);
    frame.range.reserve(count);
    frame.shadow.resize(count * 4);
    const unsigned int pictures = enhancedLampShadowOn();
    if (pictures != g_picturedLevel) { g_pictured.clear(); g_picturedLevel = pictures; }
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    const bool realSize = ::bf2gfx11::enhanced::get().fireSize.load(std::memory_order_relaxed) != 0;
    // Night levels: many lamps hang there twice, the second one beside or over the first. Both light soldiers and vehicles, and one picture says for both what a wall stops.
    static std::vector<size_t> firsts;
    static std::vector<std::pair<size_t, size_t> > pairs;                      // second, first
    firsts.clear();
    pairs.clear();
    if (pictures && enhancedNightOn())
        for (size_t i = 0; i < count; ++i)
            if (items[i].placed && !enhancedNightSecond(items[i].light)) firsts.push_back(i);
    const auto firstOfPair = [&](const float* place)
    {
        int best = -1;
        float least = kPair * kPair;
        for (const size_t i : firsts)
        {
            const float* const other = items[i].light.position;
            const float x = place[0] - other[0], y = place[1] - other[1], z = place[2] - other[2], way2 = x * x + y * y + z * z;
            if (way2 < least) { least = way2; best = static_cast<int>(i); }
        }
        return best;
    };
    for (size_t i = 0; i < count; ++i)
    {
        const Item& it = items[i];
        frame.lights.push_back(it.light);
        if (!realSize && it.light.spotScale > 0.0f && it.light.spotCosOuter < -2.0f && it.light.spotCosOuter > -1000.0f)      // not the lamps of the level
        {
            L::SceneLight& same = frame.lights.back();
            same.direction[0] = 1.0f; same.direction[1] = same.direction[2] = 0.0f; same.spotScale = 0.5f;
        }           // flames, shots and explosions: a ball of 1 m, to compare. The shadow keeps the real size
        frame.range.push_back(it.range);
        const float dx = it.light.position[0] - cam[0], dy = it.light.position[1] - cam[1], dz = it.light.position[2] - cam[2];
        float shadow[4];
        const L::SceneLight& l = it.atFlame ? it.flame : it.light;
        const bool blast = it.blastReach > 0.0f;
        const float reach = it.atFlame ? (std::max)(it.range, it.flameRange) : it.range;
        const bool fire = isFire(l);      // EnhancedFlames.cpp: the middle of a wide fire sways by 0.18 of its width along each axis
        const bool round = l.spotScale > 0.0f && l.spotCosOuter < -1000.0f;      // a lamp that looks nowhere
        const LampShadowWish wish = { it.quick && inView(frame.viewProj, l.position, reach), fire && !it.free, fire ? 0.5f + 0.7f * std::sqrt(sizeOf(l)) : 0.0f, it.carried,
            { round ? 0.0f : l.direction[0], round ? 0.0f : l.direction[1], round ? 0.0f : l.direction[2] }, l.spotScale > 0.0f && l.spotCosOuter > -0.2f ? l.spotCosOuter : -1.0f, it.placed, blast };       // below: lamps, flames and shots, whose numbers mean something else
        const int first = enhancedNightSecond(l) ? firstOfPair(l.position) : -1;
        if (first >= 0) { std::copy(l.position, l.position + 3, shadow); shadow[3] = -1.0f; pairs.push_back(std::make_pair(i, static_cast<size_t>(first))); }      // one picture for both, see below
        else enhancedLampShadowOf(it.atFlame ? it.flameKey : it.key, blast ? it.blastPlace : it.light.position, blast ? it.blastReach : reach, haveCam ? dx * dx + dy * dy + dz * dz : 0.0f, shadow, wish);
        std::copy(shadow, shadow + 4, &frame.shadow[i * 4]);
        if (pictures && it.placed && !enhancedNightOn())       // a night level has no other light: a soldier would be dark until the picture is there. On walls the red of the light map has the lamp anyway
        {
            float part = 0.0f;
            if (shadow[3] < -0.5f && shadow[3] > -1.5f) g_pictured.erase(it.key);      // -1 = no picture
            else part = (std::min)(std::chrono::duration<float>(now - g_pictured.emplace(it.key, now).first->second).count() / kLampComes, 1.0f);
            dim(frame.lights.back(), part);
        }
    }
    for (const auto& pair : pairs) std::copy(&frame.shadow[pair.second * 4], &frame.shadow[pair.second * 4] + 4, &frame.shadow[pair.first * 4]);
    const std::uint64_t size = frame.viewWidth && frame.viewHeight ? sizeKey(frame.viewWidth, frame.viewHeight) : 0;
    L::publish(std::move(frame));
    g_publishedSize.store(size, std::memory_order_release);
}

bool enhancedIsSoldier(const world::IObject& object)
{
    const world::IObjectTemplate* const kind = object.getTemplate();
    return kind && kind->getClassID() == world::CID_SoldierTemplate;
}

bool manyLightsReplaceOldLamps()
{
    if (!::dice::hfe::perfcache::on(::dice::hfe::perfcache::OldLamps) || !::bf2gfx11::active() || !::bf2gfx11::enhanced::get().manyLights.load(std::memory_order_relaxed)) return false;
    const std::uint64_t size = g_publishedSize.load(std::memory_order_acquire);
    if (!size || enhancedTierYear() < 2020 || dx9rend::rendererIsExpansionPack()) return false;
    if (dx9rend::pipScopeInLens()) return true;             // the lens has the lamps of the main view, sorted anew (enhancedTexturesLensBegin)
    auto* const view = dx9rend::rendererGetRenderView();
    const float* const port = view ? view->getViewport() : 0;
    return port && size == sizeKey(static_cast<unsigned int>(port[2]), static_cast<unsigned int>(port[3]));
}

} } } // namespace dice::hfe::geom
#endif // BF2_IMAGE_RENDDX9
