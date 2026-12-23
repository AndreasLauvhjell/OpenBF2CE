// [CHOSEN, not recovered] See EnhancedDepthLift.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedDepthLift.h"
#include "GeometryTemplateManager.h"
#include "IGeometryTemplate.h"
#include "EnhancedHeightMaps.h"               // enhancedBaseName
#include "EnhancedShaderRedirect.h"           // enhancedRaOverridesMounted
#include "StaticMesh.h"
#include "StaticMeshTemplate.h"
#include "XpLightManager.h"
#include "../../RendDX9Abi/Frontier.h"      // logf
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

struct Part { const char* mesh; unsigned char geom, lod, material, layers; };
const Part kParts[] = {
#include "EnhancedDepthLift.inl"
};
const Part* const kPartsEnd = kParts + sizeof(kParts) / sizeof(kParts[0]);

bool switchOn() { return ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().depthLift.load(std::memory_order_relaxed) != 0; }

} // namespace

float enhancedDepthLayers(const std::string& mesh, unsigned int geom, unsigned int lod, unsigned int material)
{
    if (!switchOn() || !enhancedRaOverridesMounted()) return 0.0f;
    const std::string name = enhancedBaseName(mesh);
    const Part* part = std::lower_bound(kParts, kPartsEnd, name.c_str(), [](const Part& a, const char* const b) { return std::strcmp(a.mesh, b) < 0; });
    for (; part != kPartsEnd && name == part->mesh; ++part)
        if (part->geom == geom && part->lod == lod && part->material == material) return static_cast<float>(part->layers);
    return 0.0f;
}

void enhancedDepthLift(float (&values)[4])
{
    std::fill(values, values + 4, 0.0f);
    if (!switchOn()) return;
    values[0] = 4.0f / 16777216.0f;         // one layer = 4 steps of a 24-bit depth buffer: the fewest without a wrong pixel in the study (1 cm at 50 m, 6 cm at 100 m)
    values[1] = 150.0f;                     // metres. 4 steps grow with the square of the distance; from here on one layer stays at 13 cm, so nothing shows through a wall
    values[2] = 0.041f * 0.001f;            // near plane of the game (BF2Render.cpp) x 1 mm: close to the eye 4 steps are less than the rounding of a long wall and of two objects
}

namespace {

constexpr unsigned int kStaticMeshClass = 0x870CA653u;      // StaticMeshTemplate::getClassId
constexpr unsigned int kVisits = 200;                       // templates that are looked at in one frame
constexpr std::size_t  kMostPieces = 2000;                  // of one mesh. More than any map of the original game has
constexpr float        kOverlap = 0.002f;                   // metres. Pieces that only touch do not flicker

struct Piece { StaticMesh* mesh; const float* place; float middle[3], radius; };        // place = the object in the world, row vectors, no scale

struct Walk                                                 // game thread only
{
    std::string name;                                       // template that is looked at next
    std::unordered_map<const void*, std::size_t> done;      // template -> number of its objects when their steps were found
    std::chrono::steady_clock::time_point next;             // no work before this
    unsigned int meshes = 0, pieces = 0;                    // with a step, for the log
    bool changed = false;
} g_walk;

// Do the boxes of two equal objects overlap? The box of b, seen from a, on the three axes of a.
bool boxesMeet(const MeshBounds& box, const Piece& a, const Piece& b)
{
    const float low[3] = { box.min.x, box.min.y, box.min.z }, high[3] = { box.max.x, box.max.y, box.max.z };
    for (int axis = 0; axis < 3; ++axis)
    {
        const float* const line = a.place + 4 * axis;
        float middle = 0.0f, half = 0.0f;
        for (int i = 0; i < 3; ++i) middle += (b.place[12 + i] - a.place[12 + i]) * line[i];
        for (int k = 0; k < 3; ++k)
        {
            const float turn = line[0] * b.place[4 * k] + line[1] * b.place[4 * k + 1] + line[2] * b.place[4 * k + 2];
            middle += turn * 0.5f * (low[k] + high[k]);
            half += std::fabs(turn) * 0.5f * (high[k] - low[k]);
        }
        const float need = (std::min)(kOverlap, 0.5f * (high[axis] - low[axis]));           // a flat object overlaps by its thickness at most
        if ((std::min)(high[axis], middle + half) - (std::max)(low[axis], middle - half) < need) return false;
    }
    return true;
}

// Every object gets the lowest step that no overlapping object before it has.
void findSteps(StaticMeshTemplate& mesh)
{
    if (mesh.m_bounds.dirty) meshBoundsFinalize(mesh.m_bounds);
    const MeshBounds& box = mesh.m_bounds;
    const float centre[3] = { 0.5f * (box.min.x + box.max.x), 0.5f * (box.min.y + box.max.y), 0.5f * (box.min.z + box.max.z) };
    const float size[3] = { box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z };
    const float radius = 0.5f * std::sqrt(size[0] * size[0] + size[1] * size[1] + size[2] * size[2]);
    std::vector<Piece> pieces;
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    pieces.reserve(mesh.m_instances.size());
    for (StaticMesh* const object : mesh.m_instances)
    {
        object->m_depthStep = 0;
        if (!object->m_transform) continue;
        Piece p = { object, object->m_transform->m, {}, radius };
        for (int i = 0; i < 3; ++i) p.middle[i] = centre[0] * p.place[i] + centre[1] * p.place[4 + i] + centre[2] * p.place[8 + i] + p.place[12 + i];
        pieces.push_back(p);
    }
    // By place, so the result does not depend on addresses. Two objects at the same place keep the order of the set.
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) {
        for (int i = 0; i < 3; ++i) if (a.middle[i] != b.middle[i]) return a.middle[i] < b.middle[i];
        return false; });
    bool any = false;
    for (std::size_t i = 1; i < pieces.size(); ++i)
    {
        Piece& now = pieces[i];
        unsigned int used[3] = { 0, 0, 0 };
        for (std::size_t j = i; j-- > 0 && now.middle[0] - pieces[j].middle[0] < 2.0f * radius;)
        {
            const Piece& other = pieces[j];
            const float d[3] = { now.middle[0] - other.middle[0], now.middle[1] - other.middle[1], now.middle[2] - other.middle[2] };
            if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 4.0f * radius * radius && boxesMeet(box, now, other) && boxesMeet(box, other, now)) ++used[other.mesh->m_depthStep];
        }
        const unsigned char step = static_cast<unsigned char>(std::min_element(used, used + 3) - used);        // 0 when nothing overlaps; the least used one when all three are taken
        now.mesh->m_depthStep = step;
        if (step) { ++g_walk.pieces; any = true; }
    }
    if (any) ++g_walk.meshes;
}

} // namespace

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
    unsigned int visits = 0;
    for (GeometryTemplateRegistry::const_iterator at = registry->lower_bound(g_walk.name); at != registry->end(); ++at)
    {
        if (++visits > kVisits) { g_walk.name = at->first; return; }
        if (!at->second || at->second->getClassId() != kStaticMeshClass) continue;
        StaticMeshTemplate& mesh = *static_cast<StaticMeshTemplate*>(at->second);
        const std::size_t count = mesh.m_instances.size();
        if (!mesh.m_loaded || mesh.m_isWater || mesh.m_isRoad || mesh.m_isVegetation || count < 2 || count > kMostPieces) continue;
        std::size_t& done = g_walk.done[&mesh];
        if (done == count) continue;
        done = count;
        findSteps(mesh);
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
