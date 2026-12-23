// [CHOSEN, not recovered] See PimpedSunMap.h.
#ifdef BF2_IMAGE_RENDDX9
#include "PimpedSunMap.h"
#include "GeometryTemplateManager.h"
#include "IGeometryTemplate.h"
#include "PimpedShaderRedirect.h"                  // pimpedTierRealism
#include "StaticMesh.h"
#include "StaticMeshRenderer.h"
#include "StaticMeshTemplate.h"
#include "XpLightManager.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"             // logf
#include "../Game/Objects/Visual/LightSource.h"
#include "../Platform/Gfx11/PimpedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/PimpedTiming.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend {
extern void* g_shaderManager;                      // ShaderManager.cpp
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
constexpr double kHalf = 96.0;                     // metres from the middle of the picture to its edge
constexpr double kStep = 24.0;                     // the camera moves this far before a new picture is made. OpenBF2_SunMap.hlsli ends the shadows at kHalf - kStep - 4
constexpr double kReach = 1000.0;                  // metres before and behind the middle, along the light. A low sun throws long shadows
constexpr double kAgain = 5.0;                     // seconds between two pictures from the same place
constexpr unsigned int kVisits = 400;              // templates and objects that are looked at in one frame
constexpr std::size_t kDraws = 64;                 // draws that are given away in one frame
constexpr std::size_t kWaiting = 4;                // slices that nobody has drawn: the draw does not run, start again later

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
    unsigned int      size = 0;                    // texels on a side
    bool              first = false, last = false;
    Place             place;
    std::vector<Draw> draws;
};

std::mutex         g_mutex;                        // guards the next two
std::vector<Slice> g_slices;                       // from the game thread to the draw thread
bool               g_wanted = false;

typedef std::chrono::steady_clock Clock;

struct Walk                                        // game thread only
{
    bool              on = false;                  // a picture is being made
    bool              made = false;                // `place` belongs to a finished or running picture
    unsigned int      picture = 0;
    unsigned int      size = 0;
    Place             place;
    Clock::time_point started;
    std::string       name;                        // template that is looked at now, empty = the first one
    const StaticMesh* mesh = 0;                    // the last object of it that was looked at. Only its address is used, to go on behind it: the object may be gone
    bool              first = true;
} g_walk;

double dot(const double* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

void stop()
{
    g_walk.on = g_walk.made = false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.clear();
    g_wanted = false;
}

unsigned int wantedSize()
{
    const int asked = ::bf2gfx11::pimped::get().sunMapSize.load(std::memory_order_relaxed);
    return asked >= 8192 ? 8192u : asked >= 4096 ? 4096u : 2048u;
}

// The axes for this sun and the middle for this camera. The middle moves in whole texels, so the edges of the shadows do not move when a new picture takes over.
Place placeFor(const Vec3& sun, const float* camera, unsigned int size)
{
    Place p;
    const double length = std::sqrt(static_cast<double>(sun.x) * sun.x + static_cast<double>(sun.y) * sun.y + static_cast<double>(sun.z) * sun.z);
    p.down[0] = sun.x / length; p.down[1] = sun.y / length; p.down[2] = sun.z / length;
    const double flat = std::sqrt(p.down[0] * p.down[0] + p.down[2] * p.down[2]);
    if (flat > 1e-3) { p.right[0] = p.down[2] / flat; p.right[1] = 0.0; p.right[2] = -p.down[0] / flat; }
    p.up[0] = p.down[1] * p.right[2] - p.down[2] * p.right[1];
    p.up[1] = p.down[2] * p.right[0] - p.down[0] * p.right[2];
    p.up[2] = p.down[0] * p.right[1] - p.down[1] * p.right[0];
    const double texel = 2.0 * kHalf / size;
    p.u = std::floor(dot(p.right, camera) / texel) * texel;
    p.v = std::floor(dot(p.up, camera) / texel) * texel;
    p.w = std::floor(dot(p.down, camera));
    return p;
}

void addMaterials(const StaticMeshTemplate& mesh, const StaticMesh& object, const StaticMeshRenderer& renderer, std::vector<Draw>& out)
{
    const int geom = object.getGeomIndex();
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
        std::memcpy(d.world, object.m_transform->m, sizeof(d.world));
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

// True when the ball round the object throws a shadow into the picture. The light is parallel, so its height does not matter.
bool reaches(const MeshBounds& bounds, const Mat4& world, const Place& place)
{
    const float* const m = world.m;
    const Vec3& c = bounds.center;
    float middle[3];
    double stretch = 0.0;
    for (int i = 0; i < 3; ++i)
    {
        middle[i] = c.x * m[i] + c.y * m[4 + i] + c.z * m[8 + i] + m[12 + i];
        stretch = (std::max)(stretch, static_cast<double>(m[4 * i]) * m[4 * i] + static_cast<double>(m[4 * i + 1]) * m[4 * i + 1] + static_cast<double>(m[4 * i + 2]) * m[4 * i + 2]);
    }
    const double radius = bounds.radius * std::sqrt(stretch) + kHalf;
    return std::fabs(dot(place.right, middle) - place.u) < radius && std::fabs(dot(place.up, middle) - place.v) < radius;
}

// One piece of the way through all still objects. True when it is done. The registry and the sets of objects belong to the game thread; they may change between two frames, so the walk goes on
// from a name and an address, not from an iterator.
bool walkOn(std::vector<Draw>& out)
{
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    unsigned int visits = 0;
    GeometryTemplateRegistry::const_iterator at = g_walk.name.empty() ? registry->begin() : registry->lower_bound(g_walk.name);
    for (; at != registry->end(); ++at)
    {
        if (at->first != g_walk.name) { g_walk.name = at->first; g_walk.mesh = 0; }
        if (++visits > kVisits) return false;
        if (!at->second || at->second->getClassId() != kStaticMeshClass) continue;
        StaticMeshTemplate& mesh = *static_cast<StaticMeshTemplate*>(at->second);
        if (!mesh.m_loaded || !mesh.m_vertexStream || !mesh.m_indexBuffer || mesh.m_isWater || mesh.m_isRoad) continue;
        if (mesh.m_bounds.dirty) meshBoundsFinalize(mesh.m_bounds);
        StaticMeshTemplate::InstanceSet::const_iterator object = mesh.m_instances.upper_bound(const_cast<StaticMesh*>(g_walk.mesh));       // 0 lies before all
        for (; object != mesh.m_instances.end(); ++object)
        {
            if (++visits > kVisits || out.size() >= kDraws) return false;
            g_walk.mesh = *object;
            if ((*object)->m_transform && reaches(mesh.m_bounds, *(*object)->m_transform, g_walk.place)) addMaterials(mesh, **object, renderer, out);
        }
    }
    return true;
}

} // namespace

void pimpedSunMapFrame()
{
    const ::bf2gfx11::pimped::Switches& on = ::bf2gfx11::pimped::get();
    world::LightSource* const sky = g_LightManager ? g_LightManager->getSkyLight() : 0;              // none in the menu and while a level loads
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (!on.sunMap.load(std::memory_order_relaxed) || !::bf2gfx11::active() || !pimpedTierRealism() || !sky || !view || !g_GeometryTemplateManager || !g_StaticMeshRenderer
        || dx9rend::rendererIsExpansionPack() || sky->getDirection().y > -0.05f)                     // night maps, and a sun on the horizon: no picture
    {
        if (g_walk.made) stop();
        return;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_slices.size() >= kWaiting)                                      // no frame was drawn: the pointers must not grow old
        {
            g_slices.clear();
            g_walk.on = g_walk.made = false;
            return;
        }
        g_wanted = true;
    }
    if (!g_walk.on)
    {
        const unsigned int size = wantedSize();
        const Place place = placeFor(sky->getDirection(), &view->getViewMatrixPtr()->m[12], size);
        const Clock::time_point now = Clock::now();
        const Place& old = g_walk.place;
        const bool sameSun = place.down[0] * old.down[0] + place.down[1] * old.down[1] + place.down[2] * old.down[2] > 0.999999;
        if (g_walk.made && sameSun && size == g_walk.size && std::fabs(place.u - old.u) < kStep && std::fabs(place.v - old.v) < kStep
            && std::chrono::duration<double>(now - g_walk.started).count() < kAgain) return;
        g_walk.on = g_walk.made = g_walk.first = true;
        ++g_walk.picture;
        g_walk.size = size;
        g_walk.place = place;
        g_walk.started = now;
        g_walk.name.clear();
        g_walk.mesh = 0;
    }
    Slice slice;
    slice.draws.reserve(kDraws + 16);
    slice.last = walkOn(slice.draws);
    if (slice.last) g_walk.on = false;
    if (slice.draws.empty() && !slice.last && !g_walk.first) return;
    slice.picture = g_walk.picture;
    slice.size = g_walk.size;
    slice.first = g_walk.first;
    slice.place = g_walk.place;
    g_walk.first = false;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.push_back(std::move(slice));
}

namespace {

struct Picture                                     // draw thread only
{
    dx9rend::EngineTexture* map[2] = { 0, 0 };     // [0] is read by the shaders, [1] is being made
    IDirect3DSurface9*      depth = 0;
    unsigned int            size = 0;
    unsigned int            failedSize = 0;
    unsigned int            drawing = 0;           // number of the picture in map[1], 0 = none
    unsigned int            draws = 0;
    bool                    ready = false;
    bool                    drop = false;          // the textures go when the next view begins: the effects of this frame still get map[0]
    Place                   place;                 // of map[0]
    unsigned int            made = 0;
} g_picture;

bool makeTextures(unsigned int size)
{
    if (g_picture.size == size) return !g_picture.drop;
    if (g_picture.size) { g_picture.drop = true; return false; }               // another size: a new picture starts within some seconds
    if (g_picture.failedSize == size) return false;
    pimpedSunMapRelease();
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    const int managed = dx9rend::textureManagerSwapManaged(0);
    for (dx9rend::EngineTexture*& map : g_picture.map)
        map = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(size, size, D3DFMT_R32F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    const bool good = g_picture.map[0] && g_picture.map[1] && device
        && SUCCEEDED(device->CreateDepthStencilSurface(size, size, D3DFMT_D24X8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_picture.depth, 0));
    ::renddx9abi::logf("[pimped light] sun map %ux%u, %.3f m for each texel: %s", size, size, 2.0 * kHalf / size, good ? "made" : "FAILED, no sharp sun shadows");
    if (good) g_picture.size = size;
    else { pimpedSunMapRelease(); g_picture.failedSize = size; }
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

void fillValues(const Place& p, unsigned int size, float (&out)[kSunMapFloats])
{
    const double whole = 2.0 * kHalf;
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
    lightManagerSetRenderTargetTexture(0, g_picture.map[1]);
    dx9rend::stateManagerSetDepthStencilSurface(g_picture.depth);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport to the whole picture
    if (slice.first) device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);        // 1 = the light gets through to the end
    if (slice.draws.empty()) return;

    float place[kSunMapFloats];
    fillValues(slice.place, slice.size, place);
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

void pimpedSunMapDraw()
{
    static std::vector<Slice> mine;                                            // keeps its memory
    mine.clear();
    bool wanted;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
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
    if (!effect || !makeTextures(mine.back().size)) { mine.clear(); return; }

    const dx9rend::PimpedTimed timed(dx9rend::PassSunMap);
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    dx9rend::flushRenderTargetsSeam();
    D3DVIEWPORT9 viewport;
    device->GetViewport(&viewport);
    IDirect3DSurface9* const target = dx9rend::stateManagerGetRenderTarget(0);
    if (target) target->AddRef();
    dx9rend::stateManagerPush();
    bool swapped = false;                                                      // the shaders of this frame still read the old picture: it must not be drawn over now. The next one is skipped then
    for (const Slice& slice : mine)
    {
        if (swapped || slice.size != g_picture.size) continue;
        if (slice.first) { g_picture.drawing = slice.picture; g_picture.draws = 0; }
        if (slice.picture != g_picture.drawing) continue;                      // its first part was dropped
        drawSlice(slice, effect);
        g_picture.draws += static_cast<unsigned int>(slice.draws.size());
        if (!slice.last) continue;
        std::swap(g_picture.map[0], g_picture.map[1]);
        g_picture.place = slice.place;
        g_picture.ready = true;
        g_picture.drawing = 0;
        swapped = true;
        if (g_picture.made++ == 0) ::renddx9abi::logf("[pimped light] sun map: the first picture is ready, %u draws", g_picture.draws);
    }
    dx9rend::stateManagerPop();
    dx9rend::stateManagerSetRenderTarget(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::flushRenderTargetsSeam();                                         // selecting a target sets the viewport to its full size
    device->SetViewport(&viewport);
    if (target) target->Release();
    mine.clear();
}

const dx9rend::EngineTexture* pimpedSunMap(float (&values)[kSunMapFloats])
{
    if (g_picture.drop) pimpedSunMapRelease();
    if (!g_picture.ready || !::bf2gfx11::pimped::get().sunMap.load(std::memory_order_relaxed)) return 0;
    fillValues(g_picture.place, g_picture.size, values);
    return g_picture.map[0];
}

void pimpedSunMapRelease()
{
    for (dx9rend::EngineTexture*& map : g_picture.map)
        if (map) dx9rend::textureReleaseRef(map);                              // nulls the slot
    if (g_picture.depth) g_picture.depth->Release();
    g_picture = Picture();
}

} } }
#endif
