// [CHOSEN, not recovered] See EnhancedSunMap.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedSunMap.h"
#include "EnhancedLampShadow.h"                      // MovingCaster
#include "EnhancedStillMeshes.h"
#include "EnhancedNight.h"                            // enhancedNightMoonOn
#include "GeometryTemplateManager.h"
#include "IGeometryTemplate.h"
#include "Overgrowth/OverGrowth.h"
#include "Overgrowth/OverGrowthCell.h"
#include "EnhancedShaderRedirect.h"                  // enhancedTierYear
#include "StaticMesh.h"
#include "StaticMeshRenderer.h"
#include "StaticMeshTemplate.h"
#include "XpLightManager.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"             // logf
#include "../Core/PerfCache.h"
#include "../Game/Objects/Visual/LightSource.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/DrawListContexts.h"             // playListsJoin
#include "../RendDX9/EnhancedTiming.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend {
extern void* g_shaderManager;                      // ShaderManager.cpp
extern void* g_OverGrowth;                         // BF2Render.cpp
bool rendererIsNightMap();                         // BF2Render.cpp
}

namespace geom {

extern LightManager* g_LightManager;               // ModuleGeom.cpp
extern IBase*        g_StaticMeshRenderer;         // ModuleGeom.cpp
void fsQuadDrawerDrawCurrentEffect(unsigned int grid);                                           // FSQuadDrawer.cpp
void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture);      // XpLightManager.cpp

namespace {

using namespace stillmeshes;
struct Range
{
    double half;                                   // metres from the middle of the picture to its edge
    double step;                                   // the camera moves this far before a new picture is made. OBF2_SUNMAP_FADE in OpenBF2_SunMap.hlsli must end before half - step
    double again;                                  // seconds between two pictures from the same place
    double lost;                                   // the camera is this far from the middle: the shaders see little or nothing of the picture. First number of OBF2_SUNMAP_FADE
};
constexpr unsigned int kRanges = 2;
constexpr Range kRange[kRanges] = { { 96.0, 24.0, 5.0, 56.0 }, { 384.0, 96.0, 30.0, 230.0 } };      // sharp and near, coarse and wide
constexpr unsigned int kThings = 3;                // pictures with soldiers and vehicles, made anew in each frame. The last one: in each second frame when nothing in it is fast, without the small things
constexpr double kThingHalf[kThings] = { 12.8, 64.0, 409.6 };                          // metres, as Range::half. 0.6, 3 and 20 cm for each texel at 4096: a handle of 2 cm must keep its shadow
constexpr unsigned int kWideThings = 2;            // index of the last one
constexpr float kSmallThing = 1.6f;                // metres, radius. A soldier is less than ten texels in the last picture
constexpr float kFastThing = 0.1f;                 // metres, half a texel of the last picture: a thing that moved this far since then takes away the rest of that picture
constexpr double kMiddleBorder = 8.0;              // metres at the edge of the picture before it, where the last one shows through. 1 / 0.125 in obf2ThingKnown in OpenBF2_SunMap.hlsli
constexpr float kThingFar = 800.0f;                // metres from the camera: how far away a thing can be and still throw its shadow into them. Helicopters and jets with a low sun
constexpr double kThingAhead = 0.6;                // the middle lies before the camera by this part of `half`, at most
constexpr unsigned int kMostThings = 4096;         // texels on a side
constexpr unsigned int kBlock = 8;                 // texels of a picture for one of its small picture (sunMapQuick). obf2SunMapFree in OpenBF2_SunMap.hlsli divides by it
constexpr LONG kRoundRect = 16;                    // texels round the things that are made new with them: two blocks
constexpr double kThinNear = 40.0;                 // metres from the middle of the sharp picture: things this near are drawn four times, so that a rung or a rail thinner than a texel throws a whole shadow
constexpr float kThinShift = 0.25f;                // texels to each corner. With it a bar from half a texel on is never missed
constexpr double kThinSlope = 0.17;                // metres: the most that this can change the way of the light on a side that the sun lights
constexpr float kSmallPlant = 1.5f;                // metres, half the size of a plant. Smaller ones are not in the wide picture, where one texel is 19 cm
constexpr double kReach = 1000.0;                  // metres before and behind the middle, along the light. A low sun throws long shadows
constexpr unsigned int kVisits = 400;              // templates and objects that are looked at in one frame
constexpr std::size_t kDraws = 64;                 // draws that are given away in one frame
constexpr unsigned int kHurry = 8;                 // times as many of both while the camera has no picture: after a spawn, a jump of the camera or a level load
constexpr std::size_t kWaiting = 4;                // slices that nobody has drawn: the draw does not run, start again later
constexpr double kPause = 1.0;                     // seconds without a frame: a level was loaded, or the window was away. Old pictures do not count any more

struct Place                                       // where the picture lies. The three axes have length 1; `down` goes from the sun to the ground
{
    double right[3] = { 1, 0, 0 }, up[3] = { 0, 0, 1 }, down[3] = { 0, -1, 0 };
    double u = 0, v = 0, w = 0;                    // the middle, along the axes
};

struct Slice                                       // the work of one frame
{
    unsigned int      picture = 0;
    unsigned int      range = 0;                   // index in kRange
    unsigned int      size = 0;                    // texels on a side
    bool              first = false, last = false;
    bool              thin = false;                // as Walk::thin
    unsigned int      frames = 0;                  // of this picture until now, for the log
    Place             place;
    std::vector<Draw> draws;
};

std::mutex         g_mutex;                        // guards the next four
std::vector<Slice> g_slices;                       // from the game thread to the draw thread
bool               g_wanted = false;
bool               g_forget = false;               // to the draw thread: the pictures it has are of another level
bool               g_again = false;                // to the game thread: work or finished pictures were lost, make them anew
std::atomic<bool>  g_busy{false};                  // from the start of a picture until the shaders can read it, or until it was dropped. One picture at a time

typedef std::chrono::steady_clock Clock;

struct Walk                                        // game thread only
{
    struct Made { bool on = false; unsigned int size = 0; Place place; Clock::time_point started; } made[kRanges];      // the last picture of each range, finished or running
    bool              on = false;                  // a picture is being made
    unsigned int      picture = 0;
    unsigned int      range = 0;
    std::string       name;                        // template that is looked at now, empty = the first one
    const StaticMesh* mesh = 0;                    // the last object of it that was looked at. Only its address is used, to go on behind it: the object may be gone
    int               patch = -1;                  // -1 = the objects of the level, then the trees and bushes of the overgrowth, one square of the level after the other
    std::size_t       plant = 0;                   // the next one in that square
    bool              first = true;
    bool              thin = false;                // things near the middle of this picture are drawn four times
    unsigned int      hurry = 1;                   // 1 or kHurry
    unsigned int      frames = 0;                  // that have worked on this picture
} g_walk;

double dot(const double* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void startAgain()                                  // game thread. The shaders keep the old pictures until the new ones are ready
{
    g_walk.on = false;
    for (Walk::Made& m : g_walk.made) m.on = false;
    g_busy.store(false, std::memory_order_relaxed);
}

void forget(bool wanted)                           // game thread. The shaders get none of the old pictures any more
{
    startAgain();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.clear();
    g_wanted = wanted;
    g_forget = true;
    g_again = false;
}

unsigned int wantedSize()
{
    const int asked = ::bf2gfx11::enhanced::get().sunMapSize.load(std::memory_order_relaxed);
    return asked >= 8192 ? 8192u : asked >= 4096 ? 4096u : 2048u;
}

// The axes for this sun and the middle for this camera. The middle moves in whole texels, so the edges of the shadows do not move when a new picture takes over.
Place placeFor(const Vec3& sun, const float* camera, const Range& range, unsigned int size)
{
    Place p;
    const double length = std::sqrt(static_cast<double>(sun.x) * sun.x + static_cast<double>(sun.y) * sun.y + static_cast<double>(sun.z) * sun.z);
    p.down[0] = sun.x / length; p.down[1] = sun.y / length; p.down[2] = sun.z / length;
    const double flat = std::sqrt(p.down[0] * p.down[0] + p.down[2] * p.down[2]);
    if (flat > 1e-3) { p.right[0] = p.down[2] / flat; p.right[1] = 0.0; p.right[2] = -p.down[0] / flat; }
    p.up[0] = p.down[1] * p.right[2] - p.down[2] * p.right[1];
    p.up[1] = p.down[2] * p.right[0] - p.down[0] * p.right[2];
    p.up[2] = p.down[0] * p.right[1] - p.down[1] * p.right[0];
    const double texel = 2.0 * range.half / size;
    p.u = std::floor(dot(p.right, camera) / texel) * texel;
    p.v = std::floor(dot(p.up, camera) / texel) * texel;
    p.w = std::floor(dot(p.down, camera));
    return p;
}

// True when a ball in the world throws a shadow into the picture. The light is parallel, so its height does not matter.
bool reaches(const float* middle, double radius, const Place& place, double half)
{
    radius += half;
    return std::fabs(dot(place.right, middle) - place.u) < radius && std::fabs(dot(place.up, middle) - place.v) < radius;
}

// The same for an object. bounds = of its mesh
bool reaches(MeshBounds& bounds, const Mat4& world, const Place& place, double half)
{
    float middle[3];
    const double radius = ballOf(bounds, world, middle);
    return reaches(middle, radius, place, half);
}

// Bars, rungs and rails thinner than a texel: the solid materials of `out` from `first` on are there four times (closedPS in openbf2_sunmap.fx). Not leaves and wire fences: drawn once, their picture has the
// right share of holes, and four times it would be too dark. The copies count for kDraws as all draws do, so a frame has not more work, but the picture needs more frames.
void drawFourTimes(std::vector<Draw>& out, std::size_t first)
{
    for (std::size_t i = first, end = out.size(); i < end; ++i)
    {
        if (out[i].holes) continue;
        out[i].corner = 1u;
        for (unsigned int corner = 2u; corner <= 4u; ++corner)
        {
            Draw copy = out[i];
            copy.corner = corner;
            out.push_back(copy);
        }
    }
}

// Only in the sharp picture, and not with the cheaper shadows of sunShadowDetail 0 and 1.
bool thinWanted(unsigned int range) { return range == 0u && ::bf2gfx11::enhanced::get().sunShadowDetail.load(std::memory_order_relaxed) >= 2; }

// The objects of the level. True when all were looked at. The registry belongs to the game thread, and the sets of objects do not change while the lock is held. Both may change between two
// frames, so the walk goes on from a name and an address, not from an iterator.
bool walkObjects(std::vector<Draw>& out, unsigned int& visits)
{
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const Place& place = g_walk.made[g_walk.range].place;
    const double half = kRange[g_walk.range].half, texel = 2.0 * half / g_walk.made[g_walk.range].size;
    const bool thin = g_walk.thin;
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    GeometryTemplateRegistry::const_iterator at = g_walk.name.empty() ? registry->begin() : registry->lower_bound(g_walk.name);
    for (; at != registry->end(); ++at)
    {
        if (at->first != g_walk.name) { g_walk.name = at->first; g_walk.mesh = 0; }
        if (++visits > kVisits * g_walk.hurry) return false;
        StaticMeshTemplate* const found = drawable(at->second);
        if (!found) continue;
        StaticMeshTemplate& mesh = *found;
        StaticMeshTemplate::InstanceSet::const_iterator object = mesh.m_instances.upper_bound(const_cast<StaticMesh*>(g_walk.mesh));       // 0 lies before all
        for (; object != mesh.m_instances.end(); ++object)
        {
            if (++visits > kVisits * g_walk.hurry || out.size() >= kDraws * g_walk.hurry) return false;
            g_walk.mesh = *object;
            const StaticMesh& it = **object;
            if (it.m_ofOverGrowth) continue;                                   // lent to a tree that the camera sees now. walkPlants takes all trees
            if (!it.m_transform || !reaches(mesh.m_bounds, *it.m_transform, place, half)) continue;
            const std::size_t first = out.size();
            addMaterials(mesh, it.getGeomIndex(), *it.m_transform, renderer, out, texel);
            if (thin && reaches(mesh.m_bounds, *it.m_transform, place, kThinNear)) drawFourTimes(out, first);
        }
    }
    return true;
}

// The trees and bushes of the overgrowth. True when all were looked at. Their list is made when the level loads and does not change after that. Far from the camera the simple mesh is enough: the
// game draws the same one there.
bool walkPlants(std::vector<Draw>& out, unsigned int& visits)
{
    const OverGrowth* const plants = static_cast<const OverGrowth*>(dx9rend::g_OverGrowth);
    if (!plants || !plants->m_enabled || !plants->m_loaded || !plants->m_patches) return true;
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const Place& place = g_walk.made[g_walk.range].place;
    const double half = kRange[g_walk.range].half, texel = 2.0 * half / g_walk.made[g_walk.range].size;
    const int patches = plants->m_patchCountX * plants->m_patchCountZ;
    for (; g_walk.patch < patches; ++g_walk.patch, g_walk.plant = 0)
    {
        const OverGrowthPatch& patch = plants->m_patches[g_walk.patch];
        if (patch.instances.empty()) continue;
        if (++visits > kVisits * g_walk.hurry) return false;
        const Vec3 &low = patch.bounds.min, &high = patch.bounds.max;
        const float middle[3] = { 0.5f * (low.x + high.x), 0.5f * (low.y + high.y), 0.5f * (low.z + high.z) };
        const double x = high.x - low.x, y = high.y - low.y, z = high.z - low.z;
        if (!reaches(middle, 0.5 * std::sqrt(x * x + y * y + z * z), place, half)) continue;
        for (; g_walk.plant < patch.instances.size(); ++g_walk.plant)
        {
            if (++visits > kVisits * g_walk.hurry || out.size() >= kDraws * g_walk.hurry) return false;
            const OverGrowthInstance& plant = patch.instances[g_walk.plant];
            if (plant.geometryIndex < 0 || static_cast<std::size_t>(plant.geometryIndex) >= plants->m_geometries.size()) continue;
            const OverGrowthGeometryPair& kind = plants->m_geometries[plant.geometryIndex];
            StaticMeshTemplate* const simple = g_walk.range ? drawable(kind.lod.geometryTemplate) : 0;
            StaticMeshTemplate* const mesh = simple ? simple : drawable(kind.full.geometryTemplate);
            if (!mesh || !reaches(mesh->m_bounds, plant.transform, place, half) || (g_walk.range && mesh->m_bounds.radius < kSmallPlant)) continue;
            addMaterials(*mesh, 0, plant.transform, renderer, out, texel);
        }
    }
    return true;
}

// The work of one frame. True when the picture has everything.
bool walkOn(std::vector<Draw>& out)
{
    unsigned int visits = 0;
    if (g_walk.patch < 0)
    {
        if (!walkObjects(out, visits)) return false;
        g_walk.patch = 0;
        g_walk.plant = 0;
    }
    const bool done = walkPlants(out, visits);
    // Equal trees one after the other: the buffers and the texture stay bound.
    std::stable_sort(out.begin(), out.end(), [](const Draw& a, const Draw& b) { return a.vertices != b.vertices ? a.vertices < b.vertices : a.material < b.material; });
    return done;
}

} // namespace

void enhancedSunMapFrame()
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    world::LightSource* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;              // none in the menu and while a level loads
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (!on.sunMap.load(std::memory_order_relaxed) || !::bf2gfx11::active() || enhancedTierYear() < 2026 || !sky || !view || !g_GeometryTemplateManager || !g_StaticMeshRenderer
        || (dx9rend::rendererIsNightMap() && !enhancedNightMoonOn()) || sky->getDirection().y > -0.05f)      // a night without moonlight, and a sun on the horizon: no picture
    {
        if (g_walk.made[0].on || g_walk.made[1].on) forget(false);
        return;
    }
    const Clock::time_point now = Clock::now();
    static Clock::time_point before = now;
    if (std::chrono::duration<double>(now - before).count() > kPause) forget(true);
    before = now;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_slices.size() >= kWaiting)                                      // no frame was drawn: the pointers must not grow old
        {
            g_slices.clear();
            startAgain();
            return;
        }
        if (g_again) startAgain();
        g_again = false;
        g_wanted = true;
    }
    const unsigned int size = wantedSize();
    const auto lost = [](const Place& place, const Place& old, unsigned int range)
    {
        return std::fabs(place.u - old.u) >= kRange[range].lost || std::fabs(place.v - old.v) >= kRange[range].lost;
    };
    if (g_walk.on && g_walk.hurry == 1u)                                       // a picture in a hurry is ready soon. It must end, or a fast jet would never get one
    {
        const auto away = [&](unsigned int range)
        {
            return lost(placeFor(sky->getDirection(), &view->getViewMatrixPtr()->m[12], kRange[range], size), g_walk.made[range].place, range);
        };
        if (away(g_walk.range))                                                // the camera has jumped away from it: nobody needs it any more
        {
            g_walk.made[g_walk.range].on = g_walk.on = false;                  // its last slice was never given away, so only this thread waits for it. The next picture starts with an empty target
            g_busy.store(false, std::memory_order_relaxed);
        }
        else if (g_walk.range && away(0)) g_walk.hurry = kHurry;               // the sharp one is needed at once, and it must wait for this one
    }
    if (!g_walk.on)
    {
        if (g_busy.load(std::memory_order_acquire)) return;                    // the last one waits for the shaders
        for (unsigned int i = 0; i < kRanges && !g_walk.on; ++i)
        {
            Walk::Made& made = g_walk.made[i];
            const Place place = placeFor(sky->getDirection(), &view->getViewMatrixPtr()->m[12], kRange[i], size);
            const Place& old = made.place;
            const bool sameSun = place.down[0] * old.down[0] + place.down[1] * old.down[1] + place.down[2] * old.down[2] > 0.999999;
            if (made.on && sameSun && size == made.size && std::fabs(place.u - old.u) < kRange[i].step && std::fabs(place.v - old.v) < kRange[i].step
                && std::chrono::duration<double>(now - made.started).count() < kRange[i].again) continue;
            g_walk.hurry = !made.on || lost(place, old, i) ? kHurry : 1u;
            made.on = g_walk.on = g_walk.first = true;
            made.size = size;
            made.place = place;
            made.started = now;
            ++g_walk.picture;
            g_walk.range = i;
            g_walk.thin = thinWanted(i);
            g_walk.name.clear();
            g_walk.mesh = 0;
            g_walk.patch = -1;
            g_walk.frames = 0;
        }
        if (!g_walk.on) return;
        g_busy.store(true, std::memory_order_relaxed);
    }
    Slice slice;
    slice.draws.reserve(kDraws * g_walk.hurry + 16);
    slice.last = walkOn(slice.draws);
    slice.frames = ++g_walk.frames;
    if (slice.last) g_walk.on = false;
    if (slice.draws.empty() && !slice.last && !g_walk.first) return;
    slice.picture = g_walk.picture;
    slice.range = g_walk.range;
    slice.size = g_walk.made[g_walk.range].size;
    slice.first = g_walk.first;
    slice.place = g_walk.made[g_walk.range].place;
    slice.thin = g_walk.thin;
    g_walk.first = false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.push_back(std::move(slice));
}

void enhancedSunMapBuffersGo()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_slices.empty()) return;                  // all that was given away is drawn
    g_slices.clear();
    g_again = true;
}

namespace {

struct Picture                                     // draw thread only
{
    dx9rend::EngineTexture* map = 0;               // read by the shaders: the picture of the near range in the left half, the wide one in the right half
    dx9rend::EngineTexture* target = 0;            // one picture that is being made
    IDirect3DSurface9*      depth = 0;
    unsigned int            size = 0;
    unsigned int            things = 0;            // texels on a side of the pictures with soldiers and vehicles. They lie below the others in `map`: two side by side, the last one below them. 0 = none
    dx9rend::EngineTexture* thingDepth = 0;        // drawn with the shadow passes of the game
    dx9rend::EngineTexture* thingTarget = 0;       // the same as metres along the light
    dx9rend::EngineTexture* blocks = 0;            // openbf2.gfx.enhanced.sunMapQuick: the shortest way of the light in each 4 x 4 texels of a picture, between two draws
    dx9rend::EngineTexture* stillNear = 0;         // ... in each 8 x 8 and 4 round them, of the picture in `target`
    dx9rend::EngineTexture* thingNear = 0;         // ... of a picture with soldiers and vehicles, between two draws
    bool                    quick = false;         // they were wanted when the textures were made
    bool                    quickNow = false;      // ... and are used in this frame
    bool                    smallIn[kRanges + kThings] = {};                     // the small picture in `map` belongs to the picture there
    RECT                    thingRect[kThings] = {};                           // where that picture in `map` is not empty. Outside of it no thing stops the light
    bool                    thingKnown[kThings] = { false, false, false };     // false = nothing was drawn there yet, so the whole picture is new
    unsigned int            failedSize = 0;
    unsigned int            drawing = 0;           // number of the picture in `target`, 0 = none
    unsigned int            draws = 0;
    bool                    complete = false;      // `target` goes into `map` when the next view begins: the shaders of this frame have the places of the old pictures
    bool                    drop = false;          // the textures go then too: the effects of this frame still get `map`
    unsigned int            range = 0;             // of `target`
    Place                   targetPlace;
    bool                    ready[kRanges] = { false, false };
    Place                   place[kRanges];
    unsigned int            most[kRanges] = { 0, 0 };                          // draws of the largest picture in the log
    Place                   thingPlace[kThings];                               // of this frame, the shaders have it already
    bool                    thingNew[kThings] = { false, false, false };       // this one is drawn in this frame
    bool                    thingEven = false;     // the last picture rests in each second frame
    bool                    thingsWait = false;    // the shaders have the places of this frame, the pictures are not drawn yet
    bool                    thingsDrawn = false;   // in the last frame. The shaders get no place before the first picture is there
} g_picture;
constexpr unsigned int kHousesAnswer = 1, kThingsAnswer = 2;
std::atomic<unsigned int> g_answers{0};            // from the draw thread to all: what the shaders of the last view got
float              g_answersFor[6] = {};           // ... place and direction of the camera of the first view of that frame. Guarded by g_mutex
bool g_thingFrame = false;                         // draw thread: a new frame began, and its first view sets the places

void takeForget()                                  // draw thread, holds g_mutex. Not later than the first work that came after it
{
    if (!g_forget) return;
    g_forget = false;
    for (bool& ready : g_picture.ready) ready = false;
    g_picture.complete = false;
    g_picture.drawing = 0;
}

unsigned int wantedThings(unsigned int size)
{
    return ::bf2gfx11::enhanced::get().thingShadows.load(std::memory_order_relaxed) ? (std::min)(size, kMostThings) : 0u;
}

bool wantedQuick() { return ::bf2gfx11::enhanced::get().sunMapQuick.load(std::memory_order_relaxed) != 0; }

dx9rend::Effect* sunMapEffect()
{
    static dx9rend::Effect* effect = 0;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        if (dx9rend::effectSourceExists("shaders/openbf2_sunmap.fx"))          // a missing file would open the retail "not found" retry dialog
            effect = static_cast<dx9rend::Effect*>(dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_sunmap"));
    }
    return effect;
}

bool makeTextures(unsigned int size)
{
    const unsigned int things = wantedThings(size);
    if (g_picture.size == size && g_picture.things == things && (!things || !wantedQuick() || g_picture.quick)) return !g_picture.drop;
    if (g_picture.size) { g_picture.drop = true; return false; }               // another size: a new picture starts within some seconds
    if (g_picture.failedSize == size) return false;
    enhancedSunMapRelease();
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_picture.map = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size * kRanges, size + 2 * things, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
    g_picture.target = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
    if (things)
    {
        g_picture.thingDepth = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(things, things, D3DFMT_D24X8, 1, D3DUSAGE_DEPTHSTENCIL, 0));
        g_picture.thingTarget = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(things, things, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
        if (wantedQuick() && dx9rend::effectHasTechnique(sunMapEffect(), "OpenBF2SunNear"))
        {
            const unsigned int most = (std::max)(size, things);
            g_picture.blocks = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(most / 4u, most / 4u, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
            g_picture.stillNear = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size / kBlock, size / kBlock, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
            g_picture.thingNear = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(things / kBlock, things / kBlock, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
        }
    }
    dx9rend::textureManagerSwapManaged(managed);
    const bool good = g_picture.map && g_picture.target && device && (!things || (g_picture.thingDepth && g_picture.thingTarget))
        && SUCCEEDED(device->CreateDepthStencilSurface(size, size, D3DFMT_D24X8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_picture.depth, 0));
    ::renddx9abi::logf("[enhanced light] sun map %ux%u, %.3f m for each texel near the camera, %.3f m farther away: %s", size, size, 2.0 * kRange[0].half / size, 2.0 * kRange[1].half / size,
        good ? "made" : "FAILED, no sharp sun shadows");
    if (good && things) ::renddx9abi::logf("[enhanced light] sun map: soldiers and vehicles in three more pictures %ux%u, %.4f, %.4f and %.4f m for each texel", things, things, 2.0 * kThingHalf[0] / things, 2.0 * kThingHalf[1] / things, 2.0 * kThingHalf[2] / things);
    if (good)
    {
        g_picture.size = size;
        g_picture.things = things;
        g_picture.quick = things && wantedQuick();
        if (g_picture.quick && !(g_picture.blocks && g_picture.stillNear && g_picture.thingNear)) ::renddx9abi::logf("[enhanced light] sun map: no small pictures (old openbf2_sunmap.fx or no memory), every place is searched");
    }
    else { enhancedSunMapRelease(); g_picture.failedSize = size; }
    return good;
}

void fillValues(const Place& p, double half, unsigned int size, float* out)            // 16 numbers
{
    const double whole = 2.0 * half;
    for (int i = 0; i < 3; ++i)
    {
        out[i] = static_cast<float>(p.right[i] / whole);
        out[4 + i] = static_cast<float>(-p.up[i] / whole);
        out[8 + i] = static_cast<float>(p.down[i]);
    }
    out[3] = static_cast<float>(0.5 - p.u / whole);
    out[7] = static_cast<float>(0.5 + p.v / whole);
    out[11] = static_cast<float>(kReach - p.w);
    out[12] = 1.0f / static_cast<float>(size);
    out[13] = static_cast<float>(whole / size);
    out[14] = static_cast<float>(2.0 * kReach);
    out[15] = 1.0f;
}

void drawSlice(const Slice& slice, dx9rend::Effect* effect)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    lightManagerSetRenderTargetTexture(0, g_picture.target);
    dx9rend::stateManagerSetDepthStencilSurface(g_picture.depth);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport to the whole picture
    if (slice.first) device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);        // 1 = the light gets through to the end
    if (slice.draws.empty()) return;

    float place[16];
    fillValues(slice.place, kRange[slice.range].half, slice.size, place);
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SunMap"));
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPPLACE"))->setValue(place, 0);
    dx9rend::ShaderParameter* const world = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPWORLD"));
    dx9rend::ShaderParameter* const unpack = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPUNPACK"));
    dx9rend::ShaderParameter* const holes = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER0"));
    dx9rend::ShaderParameter* const shift = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPSHIFT"));       // not in an older openbf2_sunmap.fx: then the copies change nothing
    float moved[4] = { 0.0f, 0.0f, static_cast<float>(kThinSlope / (2.0 * kReach)), 0.0f };
    unsigned int corner = 0;
    if (shift) shift->setValue(moved, 0);
    dx9rend::effectBegin(effect);
    for (unsigned int pass = 0; pass < 2u; ++pass)                             // closed materials, then those with holes
    {
        bool begun = false;
        for (const Draw& d : slice.draws)
        {
            if ((d.holes != 0) != (pass != 0)) continue;
            world->setValue(d.world, 0);
            unpack->setValue(d.unpack, 0);
            if (pass) holes->setValue(d.holes, 0);
            if (shift && d.corner != corner)
            {
                corner = d.corner;
                moved[0] = corner ? (corner & 1u ? kThinShift : -kThinShift) : 0.0f;
                moved[1] = corner ? (corner > 2u ? kThinShift : -kThinShift) : 0.0f;
                shift->setValue(moved, 0);
            }
            if (begun) dx9rend::effectCommitChanges(effect);
            else dx9rend::effectBeginPass(effect, pass);
            begun = true;
            drawNow(d);
        }
    }
    dx9rend::effectEnd(effect);
    holes->setValue(0, 0);                                                     // the effect keeps no reference
}

bool copyInto(const dx9rend::EngineTexture& picture, const dx9rend::EngineTexture& other, const RECT& place, const RECT* part = 0)      // part = of `picture`, 0 = all of it
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    IDirect3DSurface9* from = 0;
    IDirect3DSurface9* to = 0;
    const bool good = device && SUCCEEDED(static_cast<IDirect3DTexture9*>(picture.baseTexture)->GetSurfaceLevel(0, &from))
        && SUCCEEDED(static_cast<IDirect3DTexture9*>(other.baseTexture)->GetSurfaceLevel(0, &to)) && SUCCEEDED(device->StretchRect(from, part, to, &place, D3DTEXF_NONE));
    if (from) from->Release();
    if (to) to->Release();
    return good;
}

bool copyToMap(const dx9rend::EngineTexture& picture, const RECT& place, const RECT* part = 0) { return copyInto(picture, *g_picture.map, place, part); }

bool hasSmall() { return g_picture.blocks && g_picture.stillNear && g_picture.thingNear; }

// Texel of `map` where the small picture `number` begins (0, 1 = still world, 2 to 4 = soldiers and vehicles). They lie right of the last picture with vehicles, four side by side, then the fifth.
POINT smallCorner(unsigned int number)
{
    const LONG side = static_cast<LONG>(g_picture.size / kBlock);
    const POINT corner = { static_cast<LONG>(g_picture.things) + side * static_cast<LONG>(number % 4u), static_cast<LONG>(g_picture.size + g_picture.things) + side * static_cast<LONG>(number / 4u) };
    return corner;
}

// texels = that count, on a side of `from`, which can be larger
void drawNear(dx9rend::Effect* effect, dx9rend::EngineTexture* from, unsigned int texels, dx9rend::EngineTexture* to, float step, float begin, const RECT& part)
{
    const float values[4] = { static_cast<float>(texels), step, begin, 1.0f / static_cast<float>(from->width) };
    lightManagerSetRenderTargetTexture(0, to);
    dx9rend::stateManagerSetDepthStencilSurface(0);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport and the scissor rectangle to the whole target
    static_cast<IDirect3DDevice9*>(dx9rend::renderDevice())->SetScissorRect(&part);
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SunNear"));
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("THINGSIZE"))->setValue(values, 0);
    dx9rend::ShaderParameter* const source = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER1"));
    source->setValue(from, 0);
    dx9rend::effectBegin(effect);
    dx9rend::effectBeginPass(effect, 0);
    fsQuadDrawerDrawCurrentEffect(0u);
    dx9rend::effectEnd(effect);
    source->setValue(0, 0);                                                    // the effect keeps no reference
}

// The small picture of `picture`, whose texels in `part` are new. part begins and ends at whole blocks. Returns the blocks that are new now: all that reach into the part without its outermost blocks, which
// are there only because their neighbours read them.
RECT drawSmall(dx9rend::Effect* effect, dx9rend::EngineTexture* picture, unsigned int texels, dx9rend::EngineTexture* result, const RECT& part)
{
    const LONG block = static_cast<LONG>(kBlock), side = static_cast<LONG>(texels) / block;
    const RECT quarter = { part.left / 4, part.top / 4, part.right / 4, part.bottom / 4 };
    const RECT blocks = { part.left ? part.left / block + 1 : 0, part.top ? part.top / block + 1 : 0, part.right / block < side ? part.right / block - 1 : side, part.bottom / block < side ? part.bottom / block - 1 : side };
    drawNear(effect, picture, texels, g_picture.blocks, 4.0f, 0.0f, quarter);
    drawNear(effect, g_picture.blocks, texels / 4u, result, 2.0f, -1.0f, blocks);
    return blocks;
}

// The finished picture of the still world: cables and thin poles get a minus sign (thinPS in openbf2_sunmap.fx). It is made in the target of the moving things, which is free until drawThings writes over
// it. Without that target, or with another size, cables stay as dark as they are thick.
void markThin(const Slice& slice, dx9rend::Effect* effect)
{
    if (!g_picture.thingTarget || g_picture.things != g_picture.size) return;
    const LONG size = static_cast<LONG>(g_picture.size);
    const RECT whole = { 0, 0, size, size };
    const float scale[4] = { static_cast<float>(size), static_cast<float>(2.0 * kReach), slice.range ? 1.0f : 2.0f, static_cast<float>(2.0 * kRange[slice.range].half / size) };
    lightManagerSetRenderTargetTexture(0, g_picture.thingTarget);
    dx9rend::stateManagerSetDepthStencilSurface(g_picture.depth);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport to the whole picture
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SunThin"));
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("THINGSIZE"))->setValue(scale, 0);
    dx9rend::ShaderParameter* const from = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER1"));
    from->setValue(g_picture.target, 0);
    const float wider[4] = { 0.0f, 0.0f, 0.0f, slice.thin ? static_cast<float>(kThinNear * size / (2.0 * kRange[slice.range].half)) : 0.0f };
    if (dx9rend::ShaderParameter* const shift = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPSHIFT"))) shift->setValue(wider, 0);
    dx9rend::effectBegin(effect);
    dx9rend::effectBeginPass(effect, 0);
    fsQuadDrawerDrawCurrentEffect(0u);
    dx9rend::effectEnd(effect);
    from->setValue(0, 0);                                                      // the effect keeps no reference
    copyInto(*g_picture.thingTarget, *g_picture.target, whole);
}

// Where `inside` can be in a picture, with room round it, from one whole block to another. Empty (all 0) without things.
RECT rectOf(const std::vector<const MovingCaster*>& inside, const Place& place, double half, LONG texels)
{
    RECT rect = {};
    for (const MovingCaster* const caster : inside)
    {
        const double perMetre = texels / (2.0 * half), round = (caster->radius * 1.25 + 0.5) * perMetre + kRoundRect;      // more than the ball that the game itself culls with
        const double x = (dot(place.right, caster->middle) - place.u + half) * perMetre, y = (half - dot(place.up, caster->middle) + place.v) * perMetre;
        const auto inPicture = [texels](double at) { return static_cast<LONG>((std::min)((std::max)(at, 0.0), static_cast<double>(texels))); };
        const LONG block = static_cast<LONG>(kBlock), left = inPicture(x - round) / block * block, top = inPicture(y - round) / block * block;
        const LONG right = (inPicture(x + round) + block - 1) / block * block, bottom = (inPicture(y + round) + block - 1) / block * block;
        if (left >= right || top >= bottom) continue;
        const RECT one = { left, top, right, bottom };
        if (rect.left >= rect.right) { rect = one; continue; }
        rect.left = (std::min)(rect.left, one.left);
        rect.top = (std::min)(rect.top, one.top);
        rect.right = (std::max)(rect.right, one.right);
        rect.bottom = (std::max)(rect.bottom, one.bottom);
    }
    return rect;
}

// World to the picture for the shadow passes of the game: the same place as sunMapVS in openbf2_sunmap.fx, and the depth is the share of the whole way.
void thingMatrices(const Place& p, double half, unsigned int texels, Mat4& view, Mat4& projection)
{
    const double* const axes[3] = { p.right, p.up, p.down };
    const double middle[3] = { p.u, p.v, p.w - kReach };
    view = Mat4::getIdentity();
    for (int column = 0; column < 3; ++column)
    {
        for (int row = 0; row < 3; ++row) view.m[row * 4 + column] = static_cast<float>(axes[column][row]);
        view.m[12 + column] = static_cast<float>(-middle[column]);
    }
    projection = Mat4::getIdentity();
    projection.m[0] = projection.m[5] = static_cast<float>(1.0 / half);
    projection.m[10] = static_cast<float>(1.0 / (2.0 * kReach));
    projection.m[12] = -1.0f / static_cast<float>(texels);                     // half a texel to the left and up: D3D9 has the middle of a pixel at its corner
    projection.m[13] = 1.0f / static_cast<float>(texels);
}

// The last picture rests in each second frame. A jet or a tank that moves fast would then run ahead of its shadow and back in each second frame. True when a thing whose shadow the camera can see in that
// picture has moved too far since it was drawn. `drawn` = the things of that time. A thing that lies fully in the picture before it does not count: that one is new in each frame.
bool movedFar(const std::vector<MovingCaster>& now, const std::vector<MovingCaster>& drawn)
{
    const Place &wide = g_picture.thingPlace[kWideThings], &middle = g_picture.thingPlace[kWideThings - 1];
    std::size_t next = 0;                                                      // the lists have nearly always the same order
    for (const MovingCaster& caster : now)
    {
        if (caster.radius < kSmallThing || !reaches(caster.middle, caster.radius, wide, kThingHalf[kWideThings])) continue;
        const double inside = kThingHalf[kWideThings - 1] - kMiddleBorder - caster.radius;
        if (std::fabs(dot(middle.right, caster.middle) - middle.u) < inside && std::fabs(dot(middle.up, caster.middle) - middle.v) < inside) continue;
        std::size_t left = drawn.size();
        while (left && drawn[next % drawn.size()].geometry != caster.geometry) { ++next; --left; }
        if (!left) return true;                                                // it is new here
        const MovingCaster& old = drawn[next++ % drawn.size()];
        const float x = caster.middle[0] - old.middle[0], y = caster.middle[1] - old.middle[1], z = caster.middle[2] - old.middle[2];
        if (x * x + y * y + z * z > kFastThing * kFastThing) return true;
    }
    return false;
}

// Soldiers and vehicles into their pictures. The mesh is the one that the camera sees: a simpler one would throw spots on it.
void drawThings(dx9rend::Effect* effect)
{
    static std::vector<MovingCaster> casters;                                  // both keep their memory
    static std::vector<const MovingCaster*> inside;
    static std::vector<MovingCaster> wideCasters;                              // of the last time that the last picture was drawn. Their pointers are only compared
    casters.clear();
    lightManagerMovingCasters(casters, kThingFar, true);
    if (!g_picture.thingNew[kWideThings]) g_picture.thingNew[kWideThings] = movedFar(casters, wideCasters);      // the same place, so the shaders have it already
    if (g_picture.thingNew[kWideThings]) wideCasters = casters;
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    IDirect3DSurface9* const depth = dx9rend::textureGetLevelSurface(g_picture.thingDepth, 0, 0x7FFFFFFFu);
    if (!depth) return;
    const int bundled = g_LightManager->getBundledMeshShadowLod(), skinned = g_LightManager->getSkinnedMeshShadowLod();
    const LONG size = static_cast<LONG>(g_picture.size), texels = static_cast<LONG>(g_picture.things);
    const RECT whole = { 0, 0, texels, texels };
    const float scale[4] = { static_cast<float>(texels), 0.0f, 0.0f, 0.0f };
    const bool quick = g_picture.quickNow && hasSmall();
    bool good = true;
    for (unsigned int i = 0; i < kThings; ++i)
    {
        if (!g_picture.thingNew[i]) continue;
        g_picture.thingNew[i] = false;
        const Place& place = g_picture.thingPlace[i];
        inside.clear();
        for (const MovingCaster& caster : casters)
            if ((i != kWideThings || caster.radius >= kSmallThing) && reaches(caster.middle, caster.radius, place, kThingHalf[i])) inside.push_back(&caster);
        // With sunMapQuick only the part where a thing is now or was in the last picture is made new
        const RECT now = quick ? rectOf(inside, place, kThingHalf[i], texels) : whole;
        RECT part = now;
        if (!quick || !g_picture.thingKnown[i] || !g_picture.smallIn[kRanges + i]) part = whole;
        else if (part.left >= part.right) part = g_picture.thingRect[i];
        else if (g_picture.thingRect[i].left < g_picture.thingRect[i].right)
        {
            const RECT& before = g_picture.thingRect[i];
            part.left = (std::min)(part.left, before.left);
            part.top = (std::min)(part.top, before.top);
            part.right = (std::max)(part.right, before.right);
            part.bottom = (std::max)(part.bottom, before.bottom);
        }
        g_picture.thingRect[i] = now;
        if (part.left >= part.right) continue;                                 // nothing there, now and before
        lightManagerSetRenderTargetTexture(0, g_picture.thingTarget);          // the shaders of the game can write a colour here too. It is written over below
        dx9rend::stateManagerSetDepthStencilSurface(depth);
        dx9rend::flushRenderTargetsSeam();                                     // sets the viewport to the whole picture
        device->SetScissorRect(&whole);                                        // the passes of the game turn the scissor test on
        device->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
        if (!inside.empty())
        {
            Mat4 view, projection;
            thingMatrices(place, kThingHalf[i], g_picture.things, view, projection);
            if (i != kWideThings)                                              // there the simpler mesh of the game is finer than the texels
            {
                g_LightManager->setBundledMeshShadowLod(0);
                g_LightManager->setSkinnedMeshShadowLod(0);
            }
            lightManagerDrawCasters(inside.data(), inside.size(), view, projection);
            g_LightManager->setBundledMeshShadowLod(bundled);
            g_LightManager->setSkinnedMeshShadowLod(skinned);
        }
        dx9rend::stateManagerSetDepthStencilSurface(g_picture.depth);          // thingDepth is read now
        dx9rend::flushRenderTargetsSeam();
        device->SetScissorRect(&part);
        dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SunThings"));
        dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("THINGSIZE"))->setValue(scale, 0);
        dx9rend::ShaderParameter* const from = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER1"));
        from->setValue(g_picture.thingDepth, 0);
        dx9rend::effectBegin(effect);
        dx9rend::effectBeginPass(effect, 0);
        fsQuadDrawerDrawCurrentEffect(0u);
        dx9rend::effectEnd(effect);
        from->setValue(0, 0);
        const LONG left = i == kWideThings ? 0 : texels * static_cast<LONG>(i), top = i == kWideThings ? size + texels : size;
        const RECT to = { left + part.left, top + part.top, left + part.right, top + part.bottom };
        g_picture.thingKnown[i] = copyToMap(*g_picture.thingTarget, to, &part);
        good = g_picture.thingKnown[i] && good;
        g_picture.smallIn[kRanges + i] = false;
        if (quick)
        {
            const RECT blocks = drawSmall(effect, g_picture.thingDepth, g_picture.things, g_picture.thingNear, part);
            const POINT corner = smallCorner(kRanges + i);
            const RECT there = { corner.x + blocks.left, corner.y + blocks.top, corner.x + blocks.right, corner.y + blocks.bottom };
            g_picture.smallIn[kRanges + i] = copyToMap(*g_picture.thingNear, there, &blocks);
        }
    }
    depth->Release();
    g_picture.thingsDrawn = good;
    g_picture.thingsWait = false;
}

} // namespace

void enhancedSunMapDraw()
{
    static std::vector<Slice> mine;                                            // keeps its memory
    mine.clear();
    bool wanted;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        takeForget();
        mine.swap(g_slices);
        wanted = g_wanted;
    }
    if (!wanted)
    {
        g_picture.drop = g_picture.size != 0;
        return;
    }
    const bool things = g_picture.thingsWait && !g_picture.drop && g_LightManager;
    if (mine.empty() && !things)
    {
        if (g_picture.size && wantedThings(g_picture.size) != g_picture.things) g_picture.drop = true;      // the switch thingShadows: other textures
        return;
    }
    dx9rend::playListsJoin();                                                  // openbf2.mt.drawContexts: the shadow list uses the same effects on a worker
    dx9rend::Effect* const effect = sunMapEffect();
    if (!effect || (!mine.empty() && !makeTextures(mine.back().size)))
    {
        if (!mine.empty() && mine.back().last) g_busy.store(false, std::memory_order_release);
        mine.clear();
        return;
    }

    const dx9rend::EnhancedTimed timed(dx9rend::PassSunMap);
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    dx9rend::flushRenderTargetsSeam();
    D3DVIEWPORT9 viewport;
    device->GetViewport(&viewport);
    IDirect3DSurface9* const target = dx9rend::stateManagerGetRenderTarget(0);
    if (target) target->AddRef();
    dx9rend::stateManagerPush();
    for (const Slice& slice : mine)
    {
        const bool fits = slice.size == g_picture.size && !g_picture.complete;
        if (slice.first && fits) { g_picture.drawing = slice.picture; g_picture.draws = 0; }
        if (!fits || slice.picture != g_picture.drawing)                       // its first part was dropped
        {
            if (slice.last) g_busy.store(false, std::memory_order_release);
            continue;
        }
        drawSlice(slice, effect);
        g_picture.draws += static_cast<unsigned int>(slice.draws.size());
        if (!slice.last) continue;
        markThin(slice, effect);
        if (hasSmall())
        {
            const LONG texels = static_cast<LONG>(g_picture.size);
            const RECT all = { 0, 0, texels, texels };
            drawSmall(effect, g_picture.target, g_picture.size, g_picture.stillNear, all);
        }
        g_picture.range = slice.range;
        g_picture.targetPlace = slice.place;
        g_picture.complete = true;
        g_picture.drawing = 0;
        if (g_picture.draws > g_picture.most[slice.range] * 5 / 4)             // the first picture, and later ones that are clearly larger
        {
            g_picture.most[slice.range] = g_picture.draws;
            ::renddx9abi::logf("[enhanced light] sun map: a picture of %.0f m is ready, %u draws in %u frames", 2.0 * kRange[slice.range].half, g_picture.draws, slice.frames);
        }
    }
    if (things) drawThings(effect);
    dx9rend::stateManagerPop();
    dx9rend::stateManagerSetRenderTarget(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::flushRenderTargetsSeam();                                         // selecting a target sets the viewport to its full size
    device->SetViewport(&viewport);
    if (target) target->Release();
    mine.clear();
}

namespace {

// The finished picture goes into its half of the map.
bool takeOver()
{
    const LONG size = static_cast<LONG>(g_picture.size), left = size * static_cast<LONG>(g_picture.range);
    const RECT half = { left, 0, left + size, size };
    g_picture.smallIn[g_picture.range] = false;
    if (hasSmall())
    {
        const LONG side = size / static_cast<LONG>(kBlock);
        const POINT corner = smallCorner(g_picture.range);
        const RECT there = { corner.x, corner.y, corner.x + side, corner.y + side };
        g_picture.smallIn[g_picture.range] = copyToMap(*g_picture.stillNear, there);
    }
    return copyToMap(*g_picture.target, half);
}

// Soldiers and vehicles: where their pictures lie in this frame. The first view of a frame decides. A mirror view or a scope reads the same pictures.
void thingPlaces(float* values)
{
    float* const sizes = values + 32 + 16 * kThings;
    sizes[0] = 1.0f / static_cast<float>(g_picture.size * kRanges);
    sizes[1] = 1.0f / static_cast<float>(g_picture.size + 2 * g_picture.things);
    sizes[2] = static_cast<float>(g_picture.size);
    sizes[3] = static_cast<float>(g_picture.things);
    world::LightSource* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Mat4* const camera = view ? view->getViewMatrixPtr() : 0;
    if (!g_picture.things || !sky || !camera || !::bf2gfx11::enhanced::get().thingShadows.load(std::memory_order_relaxed)) { g_picture.thingsDrawn = g_picture.thingsWait = false; return; }
    if (g_thingFrame)
    {
        g_thingFrame = false;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            for (int k = 0; k < 3; ++k) { g_answersFor[k] = camera->m[12 + k]; g_answersFor[3 + k] = camera->m[8 + k]; }
        }
        g_picture.quickNow = wantedQuick();
        if (g_picture.thingsWait) g_picture.thingsDrawn = false;               // the last frame did not draw them
        g_picture.thingEven = !g_picture.thingEven;
        for (unsigned int i = 0; i < kThings; ++i)
        {
            if (i == kWideThings && g_picture.thingEven && g_picture.thingsDrawn) continue;      // the picture and its place stay
            g_picture.thingNew[i] = true;
            const Range range = { kThingHalf[i], 0.0, 0.0 };
            float middle[3];
            for (int k = 0; k < 3; ++k) middle[k] = camera->m[12 + k] + camera->m[8 + k] * static_cast<float>(kThingAhead * kThingHalf[i]);
            g_picture.thingPlace[i] = placeFor(sky->getDirection(), middle, range, g_picture.things);
        }
        g_picture.thingsWait = true;
    }
    if (!g_picture.thingsDrawn) return;
    for (unsigned int i = 0; i < kThings; ++i) fillValues(g_picture.thingPlace[i], kThingHalf[i], g_picture.things, values + 32 + 16 * i);
    float* const corners = sizes + 4;                                            // obf2SunMapFree. All zero = every place is searched
    if (!g_picture.quickNow || !hasSmall()) return;
    for (unsigned int i = 0; i < kRanges + kThings; ++i)
        if (!g_picture.smallIn[i] && (i >= kRanges || g_picture.ready[i])) return;
    const POINT corner = smallCorner(0);
    corners[0] = static_cast<float>(corner.x);
    corners[1] = static_cast<float>(corner.y);
    corners[2] = static_cast<float>(g_picture.size / kBlock);
    corners[3] = 1.0f;
}

} // namespace

const dx9rend::EngineTexture* enhancedSunMap(float (&values)[kSunMapFloats])
{
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        takeForget();
    }
    if (g_picture.drop) enhancedSunMapRelease();
    if (g_picture.complete)
    {
        g_picture.complete = false;
        g_picture.ready[g_picture.range] = takeOver();
        g_picture.place[g_picture.range] = g_picture.targetPlace;
        g_busy.store(false, std::memory_order_release);
    }
    if (!(g_picture.ready[0] || g_picture.ready[1]) || !::bf2gfx11::enhanced::get().sunMap.load(std::memory_order_relaxed))
    {
        g_answers.store(0, std::memory_order_relaxed);
        return 0;
    }
    for (unsigned int i = 0; i < kRanges; ++i)
        if (g_picture.ready[i]) fillValues(g_picture.place[i], kRange[i].half, g_picture.size, values + 16 * i);
    // At night only OBF2_MoonShare may read the pictures of houses: every other shader would take light from the lamps and the sky there.
    if (dx9rend::rendererIsNightMap())
        for (unsigned int i = 0; i < kRanges; ++i) values[16 * i + 15] = -values[16 * i + 15];
    thingPlaces(values);
    // sunShadowDetail 1: four reads and no wide edge where the coarser pictures count, 0: everywhere
    values[87] += 2.0f * static_cast<float>(2 - (std::min)((std::max)(::bf2gfx11::enhanced::get().sunShadowDetail.load(std::memory_order_relaxed), 0), 2));
    g_answers.store((g_picture.ready[0] && g_picture.ready[1] ? kHousesAnswer : 0u) | (g_picture.things && g_picture.thingsDrawn ? kThingsAnswer : 0u), std::memory_order_relaxed);
    return g_picture.map;
}

bool enhancedSunMapWhole()
{
    return ::bf2gfx11::enhanced::get().sunMap.load(std::memory_order_relaxed) && g_picture.map && !g_picture.drop && g_picture.ready[0] && g_picture.things && g_picture.thingsDrawn;
}

SunMapAnswers enhancedSunMapAnswers()
{
    SunMapAnswers a;
    if (dx9rend::rendererIsNightMap()) return a;                                                // the old maps have to stay: the shaders of the night read them
    const unsigned int now = g_answers.load(std::memory_order_relaxed);
    if (!now || !::dice::hfe::perfcache::on(::dice::hfe::perfcache::OldShadows) || enhancedTierRealism() == 0 || enhancedTierYear() < 2026) return a;
    world::LightSource* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    const Mat4* const camera = view ? view->getViewMatrixPtr() : 0;
    if (!sky || !camera || sky->getDirection().y > -0.05f) return a;
    {
        // The pictures belong to the first view of a frame. Another view, or a camera that jumped, gets the old maps in full
        std::lock_guard<std::mutex> lock(g_mutex);
        float way2 = 0.0f, same = 0.0f;
        for (int k = 0; k < 3; ++k)
        {
            way2 += (camera->m[12 + k] - g_answersFor[k]) * (camera->m[12 + k] - g_answersFor[k]);
            same += camera->m[8 + k] * g_answersFor[3 + k];
        }
        if (way2 > 100.0f || same < 0.95f) return a;
    }
    a.houses = (now & kHousesAnswer) != 0;
    a.things = (now & kThingsAnswer) != 0;
    const Range middle = { kThingHalf[1], 0.0, 0.0 };
    float at[3];
    for (int k = 0; k < 3; ++k)
    {
        a.camera[k] = camera->m[12 + k];
        at[k] = camera->m[12 + k] + camera->m[8 + k] * static_cast<float>(kThingAhead * kThingHalf[1]);          // as in thingPlaces
    }
    const Place place = placeFor(sky->getDirection(), at, middle, kMostThings);
    std::copy(place.right, place.right + 3, a.right);
    std::copy(place.up, place.up + 3, a.up);
    std::copy(place.down, place.down + 3, a.down);
    a.u = place.u;
    a.v = place.v;
    return a;
}

bool enhancedSunMapAnswersThing(const SunMapAnswers& a, const float (&middle)[3], float radius)
{
    if (!a.things) return false;
    constexpr double kMore = 2.0;                  // metres: the camera of the draw thread is that of another view or frame, and the place is rounded to its texels
    const double room = kThingHalf[1] - kMiddleBorder - kMore - radius;
    if (!(std::fabs(dot(a.right, middle) - a.u) < room && std::fabs(dot(a.up, middle) - a.v) < room)) return false;
    // The way of the light through the middle of the thing: does the shadow pass the camera?
    const float to[3] = { a.camera[0] - middle[0], a.camera[1] - middle[1], a.camera[2] - middle[2] };
    const double along = dot(a.down, to), far2 = to[0] * to[0] + to[1] * to[1] + to[2] * to[2], ball = radius + 2.0;
    return along < -ball || far2 - along * along > ball * ball;
}

void enhancedSunMapBeginFrame() { g_thingFrame = true; }

void enhancedSunMapRelease()
{
    if (g_picture.map) dx9rend::textureReleaseRef(g_picture.map);              // nulls the slot
    if (g_picture.target) dx9rend::textureReleaseRef(g_picture.target);
    if (g_picture.depth) g_picture.depth->Release();
    if (g_picture.thingDepth) dx9rend::textureReleaseRef(g_picture.thingDepth);
    if (g_picture.thingTarget) dx9rend::textureReleaseRef(g_picture.thingTarget);
    if (g_picture.blocks) dx9rend::textureReleaseRef(g_picture.blocks);
    if (g_picture.stillNear) dx9rend::textureReleaseRef(g_picture.stillNear);
    if (g_picture.thingNear) dx9rend::textureReleaseRef(g_picture.thingNear);
    if (g_picture.size)                                                        // finished pictures go too, also one that the game thread still waits for
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_again = true;
    }
    g_picture = Picture();
    g_answers.store(0, std::memory_order_relaxed);
}

} } }
#endif
