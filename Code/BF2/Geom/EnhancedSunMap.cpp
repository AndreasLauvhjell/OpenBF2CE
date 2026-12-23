// [CHOSEN, not recovered] See EnhancedSunMap.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedSunMap.h"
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
#include "../Game/Objects/Visual/LightSource.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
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
bool rendererIsExpansionPack();                    // BF2Render.cpp
void vertexBufferBindStream(void* wrapper, unsigned int stream);
void indexBufferBind(void* wrapper);
void vertexDeclarationBind(void* wrapper);
void rendererDrawIndexedPrimitive(unsigned int primCount, unsigned int type, int baseVertex, unsigned int minIndex, unsigned int numVertices, unsigned int startIndex);
}

namespace geom {

extern LightManager* g_LightManager;               // ModuleGeom.cpp
extern IBase*        g_StaticMeshRenderer;         // ModuleGeom.cpp
void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture);      // XpLightManager.cpp

namespace {

constexpr unsigned int kStaticMeshClass = 0x870CA653u;     // StaticMeshTemplate::getClassId
struct Range
{
    double half;                                   // metres from the middle of the picture to its edge
    double step;                                   // the camera moves this far before a new picture is made. OBF2_SUNMAP_FADE in OpenBF2_SunMap.hlsli must end before half - step
    double again;                                  // seconds between two pictures from the same place
};
constexpr unsigned int kRanges = 2;
constexpr Range kRange[kRanges] = { { 96.0, 24.0, 5.0 }, { 384.0, 96.0, 30.0 } };      // sharp and near, coarse and wide
constexpr float kSmallPlant = 1.5f;                // metres, half the size of a plant. Smaller ones are not in the wide picture, where one texel is 19 cm
constexpr double kReach = 1000.0;                  // metres before and behind the middle, along the light. A low sun throws long shadows
constexpr unsigned int kVisits = 400;              // templates and objects that are looked at in one frame
constexpr std::size_t kDraws = 64;                 // draws that are given away in one frame
constexpr std::size_t kWaiting = 4;                // slices that nobody has drawn: the draw does not run, start again later
constexpr double kPause = 1.0;                     // seconds without a frame: a level was loaded, or the window was away. Old pictures do not count any more

struct Place                                       // where the picture lies. The three axes have length 1; `down` goes from the sun to the ground
{
    double right[3] = { 1, 0, 0 }, up[3] = { 0, 0, 1 }, down[3] = { 0, -1, 0 };
    double u = 0, v = 0, w = 0;                    // the middle, along the axes
};

struct Draw                                        // one material of one object
{
    void* vertices;                                // buffers of the template
    void* indices;
    void* leafCoordinates;                         // second stream, only for a material with holes whose coordinates lie there
    void* holes;                                   // texture whose alpha has the holes, null = closed
    void* declaration;
    float world[16];
    float unpack[4];                               // size of the packed positions, w = size of the packed texture coordinates
    const StaticMeshMaterial* material;            // for its first vertex, which is read at the draw: mergeShadowIndexRanges changes it and the indices once for each template
    unsigned int primitives, type, minIndex, vertexCount, startIndex;
};

struct Slice                                       // the work of one frame
{
    unsigned int      picture = 0;
    unsigned int      range = 0;                   // index in kRange
    unsigned int      size = 0;                    // texels on a side
    bool              first = false, last = false;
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

void addMaterials(const StaticMeshTemplate& mesh, int geom, const Mat4& place, const StaticMeshRenderer& renderer, std::vector<Draw>& out)
{
    if (geom < 0 || static_cast<std::size_t>(geom) >= mesh.m_materials.size() || mesh.m_materials[geom].empty()) return;
    for (const StaticMeshMaterial& material : mesh.m_materials[geom][0])       // the finest version: a wall must not lie in the shade of a coarser copy of itself
    {
        if (material.m_alphaMode == 1u || !material.m_shaderMaterial) continue;                                         // glass
        Draw d = {};
        d.vertices = mesh.m_vertexStream;
        d.indices = mesh.m_indexBuffer;
        d.declaration = mesh.m_compressVertexData ? renderer.m_decl34 : renderer.m_decl2C;
        if (material.m_alphaMode == 2u)                                        // leaves, wire fences: as StaticMesh::drawShadowMap
        {
            const ShaderMaterial& shader = *material.m_shaderMaterial;
            const bool ownCoordinates = !mesh.m_isVegetation && shader.shaderCombo != 10u && shader.shaderCombo != 0u;
            if (shader.textures[ownCoordinates ? 2 : 1]) d.holes = shader.textures[1];
            if (d.holes && ownCoordinates)
            {
                d.leafCoordinates = mesh.m_streamIndexA >= 0 && mesh.m_streamIndexA < 5 ? mesh.m_uvStreams[mesh.m_streamIndexA] : 0;
                if (d.leafCoordinates) d.declaration = renderer.m_decl30;
                else d.holes = 0;
            }
        }
        std::memcpy(d.world, place.m, sizeof(d.world));
        d.unpack[0] = mesh.m_decompressScale.x; d.unpack[1] = mesh.m_decompressScale.y; d.unpack[2] = mesh.m_decompressScale.z;
        d.unpack[3] = mesh.m_uvDecompress;
        d.primitives = static_cast<unsigned int>(material.getPrimitiveCount());
        d.type = static_cast<unsigned int>(material.getDword1F0());
        d.material = &material;
        d.minIndex = static_cast<unsigned int>(material.slot_0x1C());
        d.vertexCount = static_cast<unsigned int>(material.getVertexCount());
        d.startIndex = static_cast<unsigned int>(material.getIndexStart());
        if (d.primitives) out.push_back(d);
    }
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
    if (bounds.dirty) meshBoundsFinalize(bounds);
    const float* const m = world.m;
    const Vec3& c = bounds.center;
    float middle[3];
    double stretch = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        middle[i] = c.x * m[i] + c.y * m[4 + i] + c.z * m[8 + i] + m[12 + i];
        stretch = (std::max)(stretch, static_cast<double>(m[4 * i]) * m[4 * i] + static_cast<double>(m[4 * i + 1]) * m[4 * i + 1] + static_cast<double>(m[4 * i + 2]) * m[4 * i + 2]);
    }
    return reaches(middle, bounds.radius * std::sqrt(stretch), place, half);
}

StaticMeshTemplate* drawable(IGeometryTemplate* geometry)
{
    if (!geometry || geometry->getClassId() != kStaticMeshClass) return 0;
    StaticMeshTemplate* const mesh = static_cast<StaticMeshTemplate*>(geometry);
    return mesh->m_loaded && mesh->m_vertexStream && mesh->m_indexBuffer && !mesh->m_isWater && !mesh->m_isRoad ? mesh : 0;
}

// The objects of the level. True when all were looked at. The registry belongs to the game thread, and the sets of objects do not change while the lock is held. Both may change between two
// frames, so the walk goes on from a name and an address, not from an iterator.
bool walkObjects(std::vector<Draw>& out, unsigned int& visits)
{
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const Place& place = g_walk.made[g_walk.range].place;
    const double half = kRange[g_walk.range].half;
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    GeometryTemplateRegistry::const_iterator at = g_walk.name.empty() ? registry->begin() : registry->lower_bound(g_walk.name);
    for (; at != registry->end(); ++at)
    {
        if (at->first != g_walk.name) { g_walk.name = at->first; g_walk.mesh = 0; }
        if (++visits > kVisits) return false;
        StaticMeshTemplate* const found = drawable(at->second);
        if (!found) continue;
        StaticMeshTemplate& mesh = *found;
        StaticMeshTemplate::InstanceSet::const_iterator object = mesh.m_instances.upper_bound(const_cast<StaticMesh*>(g_walk.mesh));       // 0 lies before all
        for (; object != mesh.m_instances.end(); ++object)
        {
            if (++visits > kVisits || out.size() >= kDraws) return false;
            g_walk.mesh = *object;
            const StaticMesh& it = **object;
            if (it.m_ofOverGrowth) continue;                                   // lent to a tree that the camera sees now. walkPlants takes all trees
            if (it.m_transform && reaches(mesh.m_bounds, *it.m_transform, place, half)) addMaterials(mesh, it.getGeomIndex(), *it.m_transform, renderer, out);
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
    const double half = kRange[g_walk.range].half;
    const int patches = plants->m_patchCountX * plants->m_patchCountZ;
    for (; g_walk.patch < patches; ++g_walk.patch, g_walk.plant = 0)
    {
        const OverGrowthPatch& patch = plants->m_patches[g_walk.patch];
        if (patch.instances.empty()) continue;
        if (++visits > kVisits) return false;
        const Vec3 &low = patch.bounds.min, &high = patch.bounds.max;
        const float middle[3] = { 0.5f * (low.x + high.x), 0.5f * (low.y + high.y), 0.5f * (low.z + high.z) };
        const double x = high.x - low.x, y = high.y - low.y, z = high.z - low.z;
        if (!reaches(middle, 0.5 * std::sqrt(x * x + y * y + z * z), place, half)) continue;
        for (; g_walk.plant < patch.instances.size(); ++g_walk.plant)
        {
            if (++visits > kVisits || out.size() >= kDraws) return false;
            const OverGrowthInstance& plant = patch.instances[g_walk.plant];
            if (plant.geometryIndex < 0 || static_cast<std::size_t>(plant.geometryIndex) >= plants->m_geometries.size()) continue;
            const OverGrowthGeometryPair& kind = plants->m_geometries[plant.geometryIndex];
            StaticMeshTemplate* const simple = g_walk.range ? drawable(kind.lod.geometryTemplate) : 0;
            StaticMeshTemplate* const mesh = simple ? simple : drawable(kind.full.geometryTemplate);
            if (!mesh || !reaches(mesh->m_bounds, plant.transform, place, half) || (g_walk.range && mesh->m_bounds.radius < kSmallPlant)) continue;
            addMaterials(*mesh, 0, plant.transform, renderer, out);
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
        || dx9rend::rendererIsExpansionPack() || sky->getDirection().y > -0.05f)                     // night maps, and a sun on the horizon: no picture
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
    if (!g_walk.on)
    {
        if (g_busy.load(std::memory_order_acquire)) return;                    // the last one waits for the shaders
        const unsigned int size = wantedSize();
        for (unsigned int i = 0; i < kRanges && !g_walk.on; ++i)
        {
            Walk::Made& made = g_walk.made[i];
            const Place place = placeFor(sky->getDirection(), &view->getViewMatrixPtr()->m[12], kRange[i], size);
            const Place& old = made.place;
            const bool sameSun = place.down[0] * old.down[0] + place.down[1] * old.down[1] + place.down[2] * old.down[2] > 0.999999;
            if (made.on && sameSun && size == made.size && std::fabs(place.u - old.u) < kRange[i].step && std::fabs(place.v - old.v) < kRange[i].step
                && std::chrono::duration<double>(now - made.started).count() < kRange[i].again) continue;
            made.on = g_walk.on = g_walk.first = true;
            made.size = size;
            made.place = place;
            made.started = now;
            ++g_walk.picture;
            g_walk.range = i;
            g_walk.name.clear();
            g_walk.mesh = 0;
            g_walk.patch = -1;
            g_walk.frames = 0;
        }
        if (!g_walk.on) return;
        g_busy.store(true, std::memory_order_relaxed);
    }
    Slice slice;
    slice.draws.reserve(kDraws + 16);
    slice.last = walkOn(slice.draws);
    slice.frames = ++g_walk.frames;
    if (slice.last) g_walk.on = false;
    if (slice.draws.empty() && !slice.last && !g_walk.first) return;
    slice.picture = g_walk.picture;
    slice.range = g_walk.range;
    slice.size = g_walk.made[g_walk.range].size;
    slice.first = g_walk.first;
    slice.place = g_walk.made[g_walk.range].place;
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
} g_picture;

void takeForget()                                  // draw thread, holds g_mutex. Not later than the first work that came after it
{
    if (!g_forget) return;
    g_forget = false;
    for (bool& ready : g_picture.ready) ready = false;
    g_picture.complete = false;
    g_picture.drawing = 0;
}

bool makeTextures(unsigned int size)
{
    if (g_picture.size == size) return !g_picture.drop;
    if (g_picture.size) { g_picture.drop = true; return false; }               // another size: a new picture starts within some seconds
    if (g_picture.failedSize == size) return false;
    enhancedSunMapRelease();
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_picture.map = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size * kRanges, size, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
    g_picture.target = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    const bool good = g_picture.map && g_picture.target && device
        && SUCCEEDED(device->CreateDepthStencilSurface(size, size, D3DFMT_D24X8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_picture.depth, 0));
    ::renddx9abi::logf("[enhanced light] sun map %ux%u, %.3f m for each texel near the camera, %.3f m farther away: %s", size, size, 2.0 * kRange[0].half / size, 2.0 * kRange[1].half / size,
        good ? "made" : "FAILED, no sharp sun shadows");
    if (good) g_picture.size = size;
    else { enhancedSunMapRelease(); g_picture.failedSize = size; }
    return good;
}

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

void fillValues(const Place& p, const Range& range, unsigned int size, float* out)      // 16 numbers
{
    const double whole = 2.0 * range.half;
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
    fillValues(slice.place, kRange[slice.range], slice.size, place);
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2SunMap"));
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPPLACE"))->setValue(place, 0);
    dx9rend::ShaderParameter* const world = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPWORLD"));
    dx9rend::ShaderParameter* const unpack = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("SUNMAPUNPACK"));
    dx9rend::ShaderParameter* const holes = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER0"));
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
            if (begun) dx9rend::effectCommitChanges(effect);
            else dx9rend::effectBeginPass(effect, pass);
            begun = true;
            dx9rend::vertexBufferBindStream(d.vertices, 0);
            if (d.leafCoordinates) dx9rend::vertexBufferBindStream(d.leafCoordinates, 1);
            dx9rend::indexBufferBind(d.indices);
            dx9rend::vertexDeclarationBind(d.declaration);
            dx9rend::rendererDrawIndexedPrimitive(d.primitives, d.type, static_cast<int>(d.material->getVertexStart()), d.minIndex, d.vertexCount, d.startIndex);
        }
    }
    dx9rend::effectEnd(effect);
    holes->setValue(0, 0);                                                     // the effect keeps no reference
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
    if (mine.empty()) return;
    dx9rend::Effect* const effect = sunMapEffect();
    if (!effect || !makeTextures(mine.back().size))
    {
        if (mine.back().last) g_busy.store(false, std::memory_order_release);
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
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    IDirect3DSurface9* from = 0;
    IDirect3DSurface9* to = 0;
    const LONG size = static_cast<LONG>(g_picture.size), left = size * static_cast<LONG>(g_picture.range);
    const RECT half = { left, 0, left + size, size };
    const bool good = device && SUCCEEDED(static_cast<IDirect3DTexture9*>(g_picture.target->baseTexture)->GetSurfaceLevel(0, &from))
        && SUCCEEDED(static_cast<IDirect3DTexture9*>(g_picture.map->baseTexture)->GetSurfaceLevel(0, &to)) && SUCCEEDED(device->StretchRect(from, 0, to, &half, D3DTEXF_NONE));
    if (from) from->Release();
    if (to) to->Release();
    return good;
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
    if (!(g_picture.ready[0] || g_picture.ready[1]) || !::bf2gfx11::enhanced::get().sunMap.load(std::memory_order_relaxed)) return 0;
    for (unsigned int i = 0; i < kRanges; ++i)
        if (g_picture.ready[i]) fillValues(g_picture.place[i], kRange[i], g_picture.size, values + 16 * i);
    return g_picture.map;
}

void enhancedSunMapRelease()
{
    if (g_picture.map) dx9rend::textureReleaseRef(g_picture.map);              // nulls the slot
    if (g_picture.target) dx9rend::textureReleaseRef(g_picture.target);
    if (g_picture.depth) g_picture.depth->Release();
    if (g_picture.size)                                                        // finished pictures go too, also one that the game thread still waits for
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_again = true;
    }
    g_picture = Picture();
}

} } }
#endif
