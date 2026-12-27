// [CHOSEN, not recovered] See EnhancedDepthLift.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedDepthLift.h"
#include "../Core/DepthMode.h"          // BF2_DX_REVDEPTH
#include "GeometryTemplateManager.h"
#include "IGeometryTemplate.h"
#include "EnhancedHeightMaps.h"               // enhancedBaseName
#include "EnhancedShaderRedirect.h"           // enhancedRaOverridesMounted
#include "StaticMesh.h"
#include "StaticMeshTemplate.h"
#include "XpLightManager.h"
#include "../Physics/HeightmapCluster.h"
#include "../../RendDX9Abi/Frontier.h"      // logf
#include "../../RendDX9Abi/PluginAbi.h"
#include "../../RendDX9Abi/PluginEntry.h"    // classManager
#include "../Platform/Gfx11/Switch.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend { bool rendererIsExpansionPack(); }       // BF2Render.cpp

namespace geom {

extern LightManager* g_LightManager;        // ModuleGeom.cpp

namespace {

// Triangles of one material of one LOD, numbered as in the file of the mesh. layers = 0: covered by other triangles, not drawn. tens = the shift stops growing at 10 * tens metres.
struct Run { unsigned short first, count; unsigned char layers, tens; };
struct Part { const char* mesh; unsigned char geom, lod, material; unsigned short triangles, run, runs; };      // triangles = 0: the study did not note the number; then the runs are one that covers all
#define OBF2_DEPTH_RUNS
const Run kRuns[] = {
#include "EnhancedDepthLift.inl"
};
#undef OBF2_DEPTH_RUNS
const Part kParts[] = {
#include "EnhancedDepthLift.inl"
};
const Part* const kPartsEnd = kParts + sizeof(kParts) / sizeof(kParts[0]);

constexpr unsigned int kFlipByte = 26;                      // of a vertex in the file: 1 = the texture is mirrored here. Goes into Pos.w of the vertex buffer (StaticMeshTemplate::buildVertexBuffers)

bool switchOn() { return ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().depthLift.load(std::memory_order_relaxed) != 0; }

} // namespace

unsigned int enhancedDepthLiftTriangles(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material,
                                        unsigned short* indices, unsigned int indexCount, unsigned char* vertices, unsigned int vertexCount, unsigned int stride)
{
    if (!indices || !vertices || stride <= kFlipByte || !switchOn() || !enhancedRaOverridesMounted()) return 0;
    const std::string name = enhancedBaseName(mesh);
    const Part* part = std::lower_bound(kParts, kPartsEnd, name.c_str(), [](const Part& a, const char* const b) { return std::strcmp(a.mesh, b) < 0; });
    while (part != kPartsEnd && name == part->mesh && (part->geom != geom || part->lod != lod || part->material != material)) ++part;
    if (part == kPartsEnd || name != part->mesh) return 0;
    const unsigned int triangles = indexCount / 3;
    if (part->triangles && part->triangles != triangles) return 0;                  // a mod has another mesh with this name
    unsigned int changed = 0;
    for (const Run* run = kRuns + part->run; run != kRuns + part->run + part->runs; ++run)
    {
        const unsigned int end = part->triangles ? (std::min)(triangles, static_cast<unsigned int>(run->first) + run->count) : triangles;
        for (unsigned int t = run->first; t < end; ++t, ++changed)
        {
            unsigned short* const corner = indices + 3 * t;
            if (!run->layers) { corner[1] = corner[2] = corner[0]; continue; }       // no area: the card drops it, and all counts stay
            for (int k = 0; k < 3; ++k)
            {
                if (corner[k] >= vertexCount) continue;
                unsigned char& byte = vertices[static_cast<std::size_t>(corner[k]) * stride + kFlipByte];
                const unsigned int layers = (byte >> 1) & 7u, tens = byte >> 4;
                // A corner that two raised triangles share takes the higher layer and the shorter limit.
                byte = static_cast<unsigned char>((byte & 1u) | ((std::max)(layers, static_cast<unsigned int>(run->layers)) << 1)
                                                  | ((tens ? (std::min)(tens, static_cast<unsigned int>(run->tens)) : run->tens) << 4));
            }
        }
    }
    return changed;
}

void enhancedDepthLift(float (&values)[4])
{
    std::fill(values, values + 4, 0.0f);
    if (!switchOn()) return;
    values[0] = 4.0f / 16777216.0f;         // one layer = 4 steps of a 24-bit depth buffer: the fewest without a wrong pixel in the study (1 cm at 50 m, 6 cm at 100 m)
    values[1] = 150.0f;                     // metres. 4 steps grow with the square of the distance; from here on one layer stays at 13 cm, so nothing shows through a wall. Parts of the list have their own, shorter limit
    values[3] = 0.041f;                     // near plane, for OBF2_FlatLift
    values[2] = 0.041f * 0.001f;            // near plane of the game (BF2Render.cpp) x 1 mm: close to the eye 4 steps are less than the rounding of a long wall and of two objects
    if (bf2depth::reversed())               // BF2_DX_REVDEPTH: nearer is larger there
    {
        values[0] = -values[0];
        values[2] = -values[2];
    }
}

namespace {

constexpr unsigned int kStaticMeshClass = 0x870CA653u;      // StaticMeshTemplate::getClassId
constexpr unsigned int kVisits = 200;                       // templates that are looked at in one frame
constexpr std::size_t  kMostPieces = 2000;                  // of one mesh. More than any map of the original game has
constexpr float        kOverlap = 0.002f;                   // metres. Pieces that only touch do not flicker

// Meshes that are built into each other: the pieces of one railway, one wall, one fence. The study found nearly all pairs of different objects with one plane in these.
// lowest = the first step of each piece. A sidewalk has 1, because it lies in the floor of the houses, which have 0.
struct Family { const char* names[2]; unsigned char lowest; };                          // beginnings of names of templates
const Family kFamilies[] = {
    { { "train_rail", "trail_rail" }, 0 }, { { "fence_corrugated", nullptr }, 0 }, { { "wirefence", nullptr }, 0 },
    { { "stnwalls", "ch_stnwalls" }, 0 }, { { "city_concretewall", nullptr }, 0 }, { { "sidewalk", nullptr }, 1 },
};
constexpr unsigned int kSteps = 3;

struct Piece { StaticMesh* mesh; const MeshBounds* box; const float* place; float middle[3], radius; };        // place = the object in the world, row vectors, no scale

struct Walk                                                 // game thread only
{
    std::string name;                                       // template that is looked at next
    std::unordered_map<const void*, std::size_t> done;      // template or family -> number of its objects when their steps were found
    std::chrono::steady_clock::time_point next;             // no work before this
    unsigned int meshes = 0, pieces = 0;                    // with a step, for the log
    bool changed = false;
} g_walk;

bool startsWith(const std::string& name, const char* const start) { return start && !name.compare(0, std::strlen(start), start); }

const Family* familyOf(const std::string& name)
{
    for (const Family& f : kFamilies)
        if (startsWith(name, f.names[0]) || startsWith(name, f.names[1])) return &f;
    return nullptr;
}

// Do the boxes of two objects overlap? The box of b, seen from a, on the three axes of a.
bool boxesMeet(const Piece& a, const Piece& b)
{
    const float low[3] = { a.box->min.x, a.box->min.y, a.box->min.z }, high[3] = { a.box->max.x, a.box->max.y, a.box->max.z };
    const float from[3] = { b.box->min.x, b.box->min.y, b.box->min.z }, to[3] = { b.box->max.x, b.box->max.y, b.box->max.z };
    for (int axis = 0; axis < 3; ++axis)
    {
        const float* const line = a.place + 4 * axis;
        float middle = 0.0f, half = 0.0f;
        for (int i = 0; i < 3; ++i) middle += (b.place[12 + i] - a.place[12 + i]) * line[i];
        for (int k = 0; k < 3; ++k)
        {
            const float turn = line[0] * b.place[4 * k] + line[1] * b.place[4 * k + 1] + line[2] * b.place[4 * k + 2];
            middle += turn * 0.5f * (from[k] + to[k]);
            half += std::fabs(turn) * 0.5f * (to[k] - from[k]);
        }
        const float need = (std::min)({ kOverlap, 0.5f * (high[axis] - low[axis]), half });         // a flat object overlaps by its thickness at most
        if ((std::min)(high[axis], middle + half) - (std::max)(low[axis], middle - half) < need) return false;
    }
    return true;
}

bool usable(const StaticMeshTemplate& mesh) { return mesh.m_loaded && !mesh.m_isWater && !mesh.m_isRoad && !mesh.m_isVegetation; }

// Every object gets the lowest step that no overlapping object before it has.
void findSteps(const std::vector<StaticMeshTemplate*>& meshes, const unsigned int lowest)
{
    std::vector<Piece> pieces;
    float widest = 0.0f;
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    for (StaticMeshTemplate* const mesh : meshes)
    {
        if (mesh->m_bounds.dirty) meshBoundsFinalize(mesh->m_bounds);
        const MeshBounds& box = mesh->m_bounds;
        const float centre[3] = { 0.5f * (box.min.x + box.max.x), 0.5f * (box.min.y + box.max.y), 0.5f * (box.min.z + box.max.z) };
        const float size[3] = { box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z };
        const float radius = 0.5f * std::sqrt(size[0] * size[0] + size[1] * size[1] + size[2] * size[2]);
        widest = (std::max)(widest, radius);
        for (StaticMesh* const object : mesh->m_instances)
        {
            object->m_depthStep = static_cast<unsigned char>(lowest);
            if (!object->m_transform) continue;
            Piece p = { object, &box, object->m_transform->m, {}, radius };
            for (int i = 0; i < 3; ++i) p.middle[i] = centre[0] * p.place[i] + centre[1] * p.place[4 + i] + centre[2] * p.place[8 + i] + p.place[12 + i];
            pieces.push_back(p);
        }
    }
    // By place, so the result does not depend on addresses. Two objects at the same place keep the order of the set.
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) {
        for (int i = 0; i < 3; ++i) if (a.middle[i] != b.middle[i]) return a.middle[i] < b.middle[i];
        return false; });
    bool any = false;
    for (std::size_t i = 1; i < pieces.size(); ++i)
    {
        Piece& now = pieces[i];
        unsigned int used[kSteps] = {};
        for (std::size_t j = i; j-- > 0 && now.middle[0] - pieces[j].middle[0] < now.radius + widest;)
        {
            const Piece& other = pieces[j];
            const float d[3] = { now.middle[0] - other.middle[0], now.middle[1] - other.middle[1], now.middle[2] - other.middle[2] }, reach = now.radius + other.radius;
            if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < reach * reach && boxesMeet(now, other) && boxesMeet(other, now)) ++used[other.mesh->m_depthStep - lowest];
        }
        const unsigned int step = static_cast<unsigned int>(std::min_element(used, used + kSteps) - used);        // 0 when nothing overlaps; the least used one when all are taken
        now.mesh->m_depthStep = static_cast<unsigned char>(lowest + step);
        if (step) { ++g_walk.pieces; any = true; }
    }
    if (any) ++g_walk.meshes;
}

constexpr float kHalfCentimetre = 0.005f;                   // one step of a road model
constexpr float kMostRaise = 0.08f;                         // metres. A road model that lies deeper is hidden on purpose, or it is a bridge or a slope
constexpr float kFlat = 0.3f;                               // metres. A higher box is no flat piece of road
constexpr int   kRows = 16;                                 // places in each direction where the ground is measured
bool roadsWanted() { return switchOn() && enhancedTierYear() >= 2020; }      // the 2005 shaders show the places of the original game

// How far must each object of a road model go up, so that nine tenths of the ground under it lie below its top?
void findRaise(StaticMeshTemplate& mesh, const world::IHeightmapCluster& heights)
{
    if (mesh.m_bounds.dirty) meshBoundsFinalize(mesh.m_bounds);
    const MeshBounds& box = mesh.m_bounds;
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    if (!(box.max.y - box.min.y < kFlat)) return;
    for (StaticMesh* const object : mesh.m_instances)
    {
        if (!object->m_transform) continue;
        const float* const m = object->m_transform->m;
        std::vector<float> over;                            // the ground over the top of the model
        for (int i = 0; i < kRows * kRows; ++i)
        {
            const float u = (static_cast<float>(i % kRows) + 0.5f) / kRows, v = (static_cast<float>(i / kRows) + 0.5f) / kRows;
            const float x = box.min.x + u * (box.max.x - box.min.x), y = box.max.y, z = box.min.z + v * (box.max.z - box.min.z);
            const float place[3] = { x * m[0] + y * m[4] + z * m[8] + m[12], x * m[1] + y * m[5] + z * m[9] + m[13], x * m[2] + y * m[6] + z * m[10] + m[14] };
            over.push_back(static_cast<float>(heights.getWorldScaledHeightInWorldCoords(place[0], place[2])) - place[1]);
        }
        std::sort(over.begin(), over.end());
        const float raise = over[over.size() / 2] < kMostRaise ? (std::min)(over[over.size() * 9 / 10], kMostRaise) : 0.0f;
        const unsigned char step = raise > 0.1f * kHalfCentimetre ? static_cast<unsigned char>(std::ceil(raise / kHalfCentimetre - 0.1f)) : 0;
        const bool told = object->m_depthStep == step;
        object->m_depthStep = step;                         // one store: a drawing thread may read it
        if (told) continue;
        ::renddx9abi::logf("[enhanced depth] road model at %.0f/%.2f/%.0f lies under the ground: drawn %.1f cm higher", m[12], m[13], m[14], 100.0f * kHalfCentimetre * object->m_depthStep);
    }
}

} // namespace

float enhancedRoadRaise(const unsigned char step) { return step && roadsWanted() ? kHalfCentimetre * static_cast<float>(step) : 0.0f; }

void enhancedDepthStepsFrame()
{
    if (!switchOn() || !g_GeometryTemplateManager || !enhancedRaOverridesMounted()) return;
    if (!g_LightManager || !g_LightManager->getSkyLight())              // the menu, or a level loads: the addresses of the last level mean nothing any more
    {
        if (!g_walk.done.empty()) g_walk = Walk();
        return;
    }
    if (dx9rend::rendererIsExpansionPack()) return;                     // its shaders are not all known
    if (g_walk.name.empty() && std::chrono::steady_clock::now() < g_walk.next) return;
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const world::IHeightmapCluster* const roads = roadsWanted() && classManager
        ? static_cast<world::IHeightmapCluster*>(static_cast<void*>(classManager->getSingleton(renddx9abi::HostString("HeightmapCluster")))) : nullptr;
    unsigned int visits = 0;
    for (GeometryTemplateRegistry::const_iterator at = registry->lower_bound(g_walk.name); at != registry->end(); ++at)
    {
        if (++visits > kVisits) { g_walk.name = at->first; return; }
        if (!at->second || at->second->getClassId() != kStaticMeshClass) continue;
        StaticMeshTemplate& mesh = *static_cast<StaticMeshTemplate*>(at->second);
        if (mesh.m_isRoad)
        {
            const std::size_t placed = mesh.m_loaded && roads ? mesh.m_instances.size() : 0;
            if (!placed || g_walk.done[&mesh] == placed) continue;
            g_walk.done[&mesh] = placed;
            findRaise(mesh, *roads);
            visits += static_cast<unsigned int>(placed);
            continue;
        }
        const Family* const family = familyOf(at->first);
        std::vector<StaticMeshTemplate*> meshes;
        std::size_t count = 0;
        if (!family) { if (usable(mesh)) { meshes.push_back(&mesh); count = mesh.m_instances.size(); } }
        else for (const char* const start : family->names)
            for (GeometryTemplateRegistry::const_iterator piece = registry->lower_bound(start ? start : ""); start && piece != registry->end() && startsWith(piece->first, start); ++piece)
                if (piece->second && piece->second->getClassId() == kStaticMeshClass && usable(*static_cast<StaticMeshTemplate*>(piece->second)))
                {
                    meshes.push_back(static_cast<StaticMeshTemplate*>(piece->second));
                    count += meshes.back()->m_instances.size();
                }
        if (count < (family && family->lowest ? 1u : 2u) || count > kMostPieces) continue;
        std::size_t& done = g_walk.done[family ? static_cast<const void*>(family) : &mesh];
        if (done == count) continue;
        done = count;
        findSteps(meshes, family ? family->lowest : 0u);
        g_walk.changed = true;
        visits += static_cast<unsigned int>(count / 4);
    }
    if (g_walk.changed) ::renddx9abi::logf("[enhanced depth] overlapping pieces: %u object(s) of %u mesh(es) are drawn a little closer to the eye", g_walk.pieces, g_walk.meshes);
    g_walk.changed = false;
    g_walk.name.clear();
    g_walk.next = std::chrono::steady_clock::now() + std::chrono::seconds(3);
}

} } }
#endif
