// [CHOSEN, not recovered] See EnhancedLampShadow.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedLampShadow.h"
#include "EnhancedLampGround.h"
#include "EnhancedNight.h"
#include "EnhancedShaderRedirect.h"                  // enhancedTierYear
#include "EnhancedStillMeshes.h"
#include "GeometryTemplateManager.h"
#include "Overgrowth/OverGrowth.h"
#include "Overgrowth/OverGrowthCell.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"             // logf
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/DrawListContexts.h"             // playListsJoin
#include "XpLightManager.h"
#include "../RendDX9/RendDX9Base.h"
#include "../RendDX9/ShaderParameter.h"
#include "../RendDX9/Texture.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe {

namespace dx9rend {
extern void* g_shaderManager;                      // ShaderManager.cpp
extern void* g_OverGrowth;                         // BF2Render.cpp
}

namespace geom {

extern IBase* g_StaticMeshRenderer;                // ModuleGeom.cpp
extern LightManager* g_LightManager;
void lightManagerSetRenderTargetTexture(unsigned int index, dx9rend::EngineTexture* texture);      // XpLightManager.cpp
void fsQuadDrawerDrawCurrentEffect(unsigned int grid);                                           // FSQuadDrawer.cpp

namespace {

using namespace stillmeshes;

constexpr unsigned int kSides = 6;                 // of a picture: +x -x +y -y +z -z
constexpr float kLiveNear = 0.1f;                  // metres. As LIVE_NEAR in openbf2_lampshadow.fx
constexpr unsigned int kLargest = 16384;           // texels: the largest side of a texture on a graphics card
constexpr float kLongest = 250.0f;                 // metres: no light reaches farther (the picture holds the way as a share of 256 m)
constexpr double kStandsStill = 1.0;               // seconds at one place before a light gets a picture
constexpr float kMoves = 0.5f;                     // metres: farther away it is another place. The middle of a fire moves a little
constexpr double kGone = 10.0;                     // seconds out of the list before a lamp gives its block to another one that needs it
constexpr double kAgain = 30.0;                    // seconds before a picture is made again ...
constexpr double kAgainPause = 1.0;                // ... and between two of those
constexpr unsigned int kVisits = 1500;             // templates and objects that are looked at in one frame
constexpr std::size_t kDraws = 48;                 // draws that are given away in one frame
constexpr std::size_t kWaiting = 4;                // slices that nobody has drawn: the draw does not run, start again later
constexpr double kQuickGone = 0.2;                 // seconds out of the list before a short light gives its block away
constexpr double kQuickAsk = 0.25;                 // seconds before a picture that did not come is asked for again
constexpr double kIndexPause = 2.0;                // seconds between two walks through the level for the index
constexpr float kCell = 32.0f;                     // metres: a square of the index
constexpr float kNearly = 3.0f;                    // metres that a rocket flies in one frame
constexpr float kSmallCaster = 0.9f;               // metres: a rocket or a rifle that the light sits on does not stop it. A soldier is larger
constexpr float kOwnLamp = 0.35f;                  // metres: what of a lamp post or a lamp on a wall lies nearer to the light does not stop it. Its glass and its shade
constexpr float kOwnWall = 0.06f;                  // the same for walls and roofs, and for all with short lights: a shell bursts on the wall, and the wall counts
constexpr float kHouse = 2.0f;                     // metres: an object that is wider and longer than this is no lamp. A lamp hangs closer under its ceiling than kOwnLamp
constexpr float kOwnNight = 2.5f;                  // metres: the same as kOwnLamp on a night level. There the light hangs under or over its glass, and half of the lamps have a second light 0.6 m higher: head, arm and post threw
                                                   // cones and arcs of shadow into the lit air, and the head stopped the light on a soldier under it
constexpr float kPost = 4.0f;                      // metres: a longer thing is a wall or a fence, no lamp post with its arm
constexpr float kLeastPlant = 0.75f;               // metres, half the size of a plant: smaller ones stop no light
constexpr float kPlantSeen = 0.1f;                 // half its size, as a share of the way from a short light: a tree farther away stops little of it
constexpr float kPlantNear = 12.0f;                // metres: a tree that is closer to the light has its fine mesh
constexpr float kBurning = 9.0f;                   // metres: the longest vehicle that a fire can sit in
constexpr float kBlasted = 4.0f;                   // metres: the same for an explosion. A gas tank or a barrel; a hut round a grenade is larger
constexpr float kNoPicture = -1.25f;               // to the shaders: walls can stand before this light, but nobody knows where
constexpr float kInCar = 0.1f;                     // metres round the box of a vehicle that still count as inside: the middle of a fire moves a little
constexpr float kBurnsNear = 1.5f;                 // metres round a fire in which the doors, the roof and the seats of a burning car stop no light. Its floor and the bed of a lorry do
constexpr double kPause = 1.0;                     // seconds without a frame: a level was loaded. All lamps are new

struct Slice                                       // the work of one frame
{
    unsigned int      lamp = 0;                    // number of the lamp
    unsigned int      block = 0;
    unsigned int      blocks = 0, side = 0;        // of the texture: number of blocks, texels on a side
    bool              first = false, last = false;
    float             place[3] = { 0, 0, 0 };
    float             reach = 0.0f;                // metres
    std::vector<Draw> draws;
    unsigned int      sides = 0;                   // that the light can reach
    std::shared_ptr<const LampGround> ground;      // drawn with the last part, null = none
    float             aim[3] = { 0, 0, 0 };        // where a lamp of the map looks, zero = not known
};

struct Lit                                         // a lamp in the picture that has its shadow of the still world: things that move get a shadow too
{
    unsigned int lamp = 0, block = 0;
    float        place[3] = { 0, 0, 0 };
    float        reach = 0.0f, distance2 = 0.0f;
    bool         quick = false, fire = false, carried = false;
    unsigned int sides = 0;                        // that its light can reach
};

std::mutex                g_mutex;                 // guards the next six
std::vector<Slice>        g_slices;                // from the game thread to the draw thread
std::vector<Slice>        g_quick;                 // whole pictures of short lights, the same way
unsigned int              g_quickFrames = 0;       // frames whose work is in g_quick
std::vector<Lit>          g_lit;                   // the same way, the newest
bool                      g_wanted = false;
bool                      g_again = false;         // to the game thread: work or finished pictures were lost
constexpr unsigned int    kMostBlocks = 1024;      // as many as there are lights in the list (kTexMaxLights)
std::atomic<bool>         g_indexOld(false);       // buffers of a template go: the index must not be used
std::atomic<unsigned int> g_owner[kMostBlocks];    // lamp whose finished picture lies in the block, 0 = none. Written by the draw thread

typedef std::chrono::steady_clock Clock;
double seconds(Clock::time_point from, Clock::time_point to) { return std::chrono::duration<double>(to - from).count(); }

struct Lamp                                        // game thread only
{
    unsigned int      number = 0;                  // never given twice
    float             place[3] = { 0, 0, 0 };      // where it was first seen
    float             reach = 0.0f;                // the picture has all within this way
    float             distance2 = 0.0f;
    int               block = -1;
    bool              quick = false;               // does not wait: its picture is made in the frame that asks
    bool              fire = false;
    bool              blast = false;
    bool              carried = false;
    bool              atNight = false;             // a placed lamp of a night level
    unsigned int      sides = 0;                   // of the picture that have the walls, one bit each
    float             aim[3] = { 0, 0, 0 };        // where a lamp of the map looks, zero = not known
    unsigned int      litFrame = 0;                // number of the frame in whose picture it is, for short lights
    Clock::time_point asked;
    Clock::time_point since, seen, made, lit;      // lit = in the picture, with a finished picture of its own
};
struct Work
{
    std::unordered_map<std::uintptr_t, Lamp> lamps;
    std::vector<std::uintptr_t> blocks;            // key of the lamp that has the block, 0 = free
    unsigned int      numbers = 0;
    unsigned int      side = 0;
    bool              on = false;
    unsigned int      level = 1;                   // goes up when all lamps are forgotten
    std::uintptr_t    current = 0;                 // key of the lamp whose picture is being made, 0 = none
    bool              first = true;
    std::string       name;                        // template that is looked at now
    const StaticMesh* mesh = 0;                    // the last object of it that was looked at. Only its address is used
    Clock::time_point lastFrame, lastAgain;
    std::vector<std::uintptr_t> asked;             // short lights that want a picture in this frame
    int               quick = 0;                   // the most of them in one frame, below 0 = no limit
    unsigned int      frame = 1;
    bool              full = false;                // one of them found no block
    bool              ground = false;              // the pictures that are made now have the ground ...
    bool              plants = false;              // ... and the trees of the overgrowth
} g_work;

// Where the still objects of the level are, for lights that cannot wait for a walk. Game thread only. An object can go at any time: `gather` asks its template whether it is still there.
struct Placed { StaticMeshTemplate* mesh; StaticMesh* object; };
struct Plant { int patch; unsigned int number; };  // a tree or a bush of the overgrowth. Their list does not change while a level runs
struct Index
{
    std::unordered_map<std::uint64_t, std::vector<Placed>> cells;
    std::vector<Placed> large;                     // wider than a cell
    void clear() { cells.clear(); large.clear(); }
};
struct IndexWork
{
    Index       now, next;
    bool        whole = false;                     // `now` holds the level
    bool        walking = false;
    std::unordered_map<std::uint64_t, std::vector<Plant>> plants;              // by cell, made once for a level
    float       widest = 0.0f;                     // metres, half the size of the largest plant
    const void* owner = 0;                         // the overgrowth that `plants` belongs to
    int         patch = 0;                         // that is looked at now, all = done
    std::string name;
    const StaticMesh* mesh = 0;
    Clock::time_point done;
} g_index;

std::uint64_t cellOf(int x, int z) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32 | static_cast<std::uint32_t>(z); }
int cellAt(float metres) { return static_cast<int>(std::floor(metres / kCell)); }

void forgetIndex()
{
    g_index.now.clear(); g_index.next.clear();
    g_index.plants.clear();
    g_index.owner = 0;
    g_index.patch = 0;
    g_index.widest = 0.0f;
    g_index.whole = g_index.walking = false;
    g_index.done = Clock::time_point();
}

const OverGrowth* overGrowth()                     // null while there is none
{
    const OverGrowth* const plants = static_cast<const OverGrowth*>(dx9rend::g_OverGrowth);
    return plants && plants->m_enabled && plants->m_loaded && plants->m_patches ? plants : 0;
}

StaticMeshTemplate* meshOf(const OverGrowth& all, const OverGrowthInstance& plant, bool fine)
{
    if (plant.geometryIndex < 0 || static_cast<std::size_t>(plant.geometryIndex) >= all.m_geometries.size()) return 0;
    const OverGrowthGeometryPair& kind = all.m_geometries[plant.geometryIndex];
    StaticMeshTemplate* const mesh = drawable(fine ? kind.full.geometryTemplate : kind.lod.geometryTemplate);
    return mesh ? mesh : drawable(fine ? kind.lod.geometryTemplate : kind.full.geometryTemplate);
}

// Where the trees and bushes of the overgrowth are, some in each frame. True when it knows them all and there are any.
bool walkPlants()
{
    const OverGrowth* const all = overGrowth();
    if (all != g_index.owner) { g_index.plants.clear(); g_index.owner = all; g_index.patch = 0; g_index.widest = 0.0f; }
    if (!all) return false;
    const int patches = all->m_patchCountX * all->m_patchCountZ;
    unsigned int visits = 0;
    for (; g_index.patch < patches && visits < 4u * kVisits; ++g_index.patch, ++visits)
    {
        const OverGrowthInstanceVector& here = all->m_patches[g_index.patch].instances;
        visits += static_cast<unsigned int>(here.size());
        for (unsigned int i = 0; i < here.size(); ++i)
        {
            StaticMeshTemplate* const mesh = meshOf(*all, here[i], true);
            if (!mesh) continue;
            float middle[3];
            const float radius = static_cast<float>(ballOf(mesh->m_bounds, here[i].transform, middle));
            if (radius < kLeastPlant) continue;
            g_index.widest = (std::max)(g_index.widest, radius);
            const Plant plant = { g_index.patch, i };
            g_index.plants[cellOf(cellAt(middle[0]), cellAt(middle[2]))].push_back(plant);
        }
    }
    return g_index.patch >= patches && !g_index.plants.empty();
}

// One part of the walk that makes the index.
void walkIndex(Clock::time_point now)
{
    if (g_indexOld.exchange(false, std::memory_order_acq_rel)) forgetIndex();
    if (!g_index.walking)
    {
        if (g_index.whole && seconds(g_index.done, now) < kIndexPause) return;
        g_index.next.clear();
        g_index.name.clear();
        g_index.mesh = 0;
        g_index.walking = true;
    }
    unsigned int visits = 0;
    const unsigned int most = g_index.whole ? kVisits / 3 : kVisits * 4;       // the first one of a level is needed soon
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    GeometryTemplateRegistry::const_iterator at = g_index.name.empty() ? registry->begin() : registry->lower_bound(g_index.name);
    for (; at != registry->end(); ++at)
    {
        if (at->first != g_index.name) { g_index.name = at->first; g_index.mesh = 0; }
        if (++visits > most) return;
        StaticMeshTemplate* const mesh = drawable(at->second);
        if (!mesh) continue;
        StaticMeshTemplate::InstanceSet::const_iterator object = mesh->m_instances.upper_bound(const_cast<StaticMesh*>(g_index.mesh));     // 0 lies before all
        for (; object != mesh->m_instances.end(); ++object)
        {
            if (++visits > most) return;
            g_index.mesh = *object;
            const StaticMesh& it = **object;
            if (it.m_ofOverGrowth || !it.m_transform) continue;
            float middle[3];
            const Placed placed = { mesh, *object };
            if (ballOf(mesh->m_bounds, *it.m_transform, middle) > 0.5 * kCell) g_index.next.large.push_back(placed);
            else g_index.next.cells[cellOf(cellAt(middle[0]), cellAt(middle[2]))].push_back(placed);
        }
    }
    std::swap(g_index.now, g_index.next);
    g_index.next.clear();
    g_index.whole = true;
    g_index.walking = false;
    g_index.done = now;
}

void dropWork()                                    // the picture that is being made. A finished one of the same lamp stays
{
    if (!g_work.current) return;
    const auto it = g_work.lamps.find(g_work.current);
    if (it != g_work.lamps.end()) it->second.made = Clock::time_point();
    g_work.current = 0;
}

void forgetLamps()
{
    if (!++g_work.level) g_work.level = 1;
    g_work.lamps.clear();
    g_work.blocks.clear();
    g_work.current = 0;
    g_work.asked.clear();
    g_work.full = false;
    g_work.ground = g_work.plants = false;
    forgetIndex();
    lampGroundForget();
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.clear();
    g_quick.clear();
    g_quickFrames = 0;
}

unsigned int wantedSide()
{
    const int asked = ::bf2gfx11::enhanced::get().lampShadowSize.load(std::memory_order_relaxed);
    return asked >= 512 ? 512u : asked >= 256 ? 256u : 128u;
}

unsigned int columnsOf(unsigned int side) { return kLargest / (3u * side); }                       // blocks side by side in the texture. As OpenBF2_LampShadow.hlsli
unsigned int roomOf(unsigned int side) { return columnsOf(side) * (kLargest / (2u * side)); }      // blocks in the largest texture

// The most pictures that the owner of the game allows; below 0 = no limit but the size of a texture.
unsigned int mostBlocks(unsigned int side)
{
    const int asked = ::bf2gfx11::enhanced::get().lampShadow.load(std::memory_order_relaxed);
    if (!asked || !::bf2gfx11::active() || enhancedTierYear() < 2026) return 0;
    const unsigned int room = (std::min)(roomOf(side), kMostBlocks);
    return asked < 0 ? room : (std::min)(static_cast<unsigned int>(asked), room);
}

bool ready(const Lamp& lamp) { return lamp.block >= 0 && g_owner[lamp.block].load(std::memory_order_acquire) == lamp.number; }

// A block for this lamp: a free one, that of a lamp that is gone, or that of one that is much farther away.
int blockFor(const Lamp& wants, Clock::time_point now)
{
    int best = -1;
    float farthest = wants.distance2 * 1.7f;                                   // 1.3 times the distance: two lamps do not take the block from each other again and again
    for (std::size_t i = 0; i < g_work.blocks.size(); ++i)
    {
        const auto it = g_work.blocks[i] ? g_work.lamps.find(g_work.blocks[i]) : g_work.lamps.end();
        if (it == g_work.lamps.end()) return static_cast<int>(i);
        const float distance2 = seconds(it->second.seen, now) > (it->second.quick ? kQuickGone : kGone) ? 1e30f : it->second.distance2;
        if (distance2 > farthest) { farthest = distance2; best = static_cast<int>(i); }
    }
    return best;
}

bool startNext(Clock::time_point now)
{
    std::uintptr_t next = 0, oldest = 0;
    const Lamp* nearest = 0;
    const Lamp* old = 0;
    for (const auto& entry : g_work.lamps)
    {
        const Lamp& lamp = entry.second;
        if (seconds(lamp.seen, now) > 0.5 || seconds(lamp.since, now) < kStandsStill) continue;
        if (lamp.block < 0 || lamp.made == Clock::time_point())
        {
            if (!nearest || lamp.distance2 < nearest->distance2) { nearest = &lamp; next = entry.first; }
        }
        else if (seconds(lamp.made, now) > kAgain && (!old || lamp.made < old->made)) { old = &lamp; oldest = entry.first; }
    }
    if (nearest && nearest->block < 0)
    {
        const int block = blockFor(*nearest, now);
        if (block < 0) next = 0;                                               // all blocks are with nearer lamps
        else
        {
            const auto before = g_work.blocks[block] ? g_work.lamps.find(g_work.blocks[block]) : g_work.lamps.end();
            if (before != g_work.lamps.end()) before->second.block = -1;
            g_work.blocks[block] = next;
            g_work.lamps[next].block = block;
        }
    }
    if (!next && oldest && seconds(g_work.lastAgain, now) > kAgainPause) { next = oldest; g_work.lastAgain = now; }
    if (!next) return false;
    g_work.lamps[next].made = now;
    g_work.current = next;
    g_work.first = true;
    g_work.name.clear();
    g_work.mesh = 0;
    return true;
}

// The sides of the picture that a ball can be in. `middle` = from the lamp. A side ends where another axis is as long as its own.
unsigned int sidesOf(const float* middle, double radius)
{
    const double slack = radius * 1.4143;
    unsigned int sides = 0;
    for (unsigned int side = 0; side < kSides; ++side)
    {
        const unsigned int axis = side / 2;
        const double ahead = (side & 1u ? -middle[axis] : middle[axis]) * 1.02 + slack;                 // the picture of a side is a little wider than 90 degrees
        if (ahead >= std::fabs(middle[(axis + 1) % 3]) && ahead >= std::fabs(middle[(axis + 2) % 3])) sides |= 1u << side;
    }
    return sides;
}

// The sides that a cone of light reaches. The corner of a side is 54.7 degrees from its middle.
unsigned int sidesOfCone(const float* axis, float cosOuter)
{
    if (cosOuter <= -1.0f) return (1u << kSides) - 1u;
    const float corner = 0.5774f, outer = std::sqrt((std::max)(1.0f - cosOuter * cosOuter, 0.0f));
    const float least = cosOuter * corner - outer * 0.8166f - 0.02f;             // cos(outer + 54.7 degrees), and a little more
    if (cosOuter <= -corner) return (1u << kSides) - 1u;                         // together 180 degrees or more
    unsigned int sides = 0;
    for (unsigned int side = 0; side < kSides; ++side)
        if ((side & 1u ? -axis[side / 2] : axis[side / 2]) >= least) sides |= 1u << side;
    return sides;
}

// A fire sits in this car, or on the bed of this lorry: only a part of it stops the light, see ownOf.
bool burnsIn(const Lamp& lamp, const StaticMeshTemplate& mesh, const Mat4& world)
{
    if (!lamp.fire && !lamp.blast) return false;
    const float* const m = world.m;
    const float low[3] = { mesh.m_bounds.min.x, mesh.m_bounds.min.y, mesh.m_bounds.min.z }, high[3] = { mesh.m_bounds.max.x, mesh.m_bounds.max.y, mesh.m_bounds.max.z };
    for (int axis = 0; axis < 3; ++axis)
    {
        if (high[axis] - low[axis] > (lamp.blast ? kBlasted : kBurning)) return false;                   // a house round a fire keeps its walls
        float at = 0.0f, size2 = 0.0f;
        for (int i = 0; i < 3; ++i) { at += (lamp.place[i] - m[12 + i]) * m[4 * axis + i]; size2 += m[4 * axis + i] * m[4 * axis + i]; }
        at /= (std::max)(size2, 1e-12f);
        if (at < low[axis] || at > high[axis]) return false;
    }
    return true;
}

// How near to the light a part of this object can be and not stop it. shader: wayOf in openbf2_lampshadow.fx, from a number of the matrix that no position needs
float ownOf(const Lamp& lamp, const StaticMeshTemplate& mesh, const Mat4& world)
{
    if (burnsIn(lamp, mesh, world)) return -kBurnsNear;
    if (lamp.quick) return kOwnWall;
    const MeshBounds& b = mesh.m_bounds;
    const float wide = b.max.x - b.min.x, deep = b.max.z - b.min.z;
    if ((std::min)(wide, deep) > kHouse) return kOwnWall;
    return lamp.atNight && (std::max)(wide, deep) <= kPost ? kOwnNight : kOwnLamp;
}
void setOwn(std::vector<Draw>& draws, std::size_t from, float own) { for (; from < draws.size(); ++from) draws[from].world[3] = own; }

// Metres of one texel at the nearest point of a ball. A side of the picture sees 90 degrees. way2 = the square of the way from the lamp to its middle.
double texelAt(double way2, double radius) { return 2.0 * (std::max)(std::sqrt(way2) - radius, 0.0) / (std::max)(g_work.side, 1u); }

// The trees and bushes of the overgrowth in the light of a lamp, their leaves with holes. Nothing is drawn where none stands.
void gatherPlants(const Lamp& lamp, std::vector<Draw>& out)
{
    const OverGrowth* const all = overGrowth();
    if (!all || all != g_index.owner || g_index.plants.empty()) return;
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const int patches = all->m_patchCountX * all->m_patchCountZ;
    const std::size_t before = out.size();
    const float around = lamp.reach + g_index.widest;
    for (int x = cellAt(lamp.place[0] - around); x <= cellAt(lamp.place[0] + around); ++x)
        for (int z = cellAt(lamp.place[2] - around); z <= cellAt(lamp.place[2] + around); ++z)
        {
            const auto cell = g_index.plants.find(cellOf(x, z));
            if (cell == g_index.plants.end()) continue;
            for (const Plant& plant : cell->second)
            {
                if (plant.patch >= patches || plant.number >= all->m_patches[plant.patch].instances.size()) continue;
                const OverGrowthInstance& it = all->m_patches[plant.patch].instances[plant.number];
                StaticMeshTemplate* mesh = meshOf(*all, it, false);
                if (!mesh) continue;
                float middle[3];
                const double radius = ballOf(mesh->m_bounds, it.transform, middle);
                double way2 = 0.0;
                for (int i = 0; i < 3; ++i) { middle[i] -= lamp.place[i]; way2 += static_cast<double>(middle[i]) * middle[i]; }
                if (way2 > (radius + lamp.reach) * (radius + lamp.reach)) continue;
                if (lamp.quick && radius * radius < kPlantSeen * kPlantSeen * way2) continue;
                if (way2 < (radius + kPlantNear) * (radius + kPlantNear))
                    if (StaticMeshTemplate* const fine = meshOf(*all, it, true)) mesh = fine;
                if (const unsigned int sides = sidesOf(middle, radius) & lamp.sides) addMaterials(*mesh, 0, it.transform, renderer, out, texelAt(way2, radius), sides);
            }
        }
    setOwn(out, before, kOwnWall);
    // Equal trees one after the other: the buffers and the texture stay bound
    std::stable_sort(out.begin() + before, out.end(), [](const Draw& a, const Draw& b) { return a.vertices != b.vertices ? a.vertices < b.vertices : a.material < b.material; });
}

// True when all objects of the level were looked at. As walkObjects in EnhancedSunMap.cpp.
bool walk(const Lamp& lamp, std::vector<Draw>& out)
{
    unsigned int visits = 0;
    GeometryTemplateRegistry* const registry = static_cast<IGeometryTemplateManager*>(g_GeometryTemplateManager)->getTemplateRegistry();
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    GeometryTemplateRegistry::const_iterator at = g_work.name.empty() ? registry->begin() : registry->lower_bound(g_work.name);
    for (; at != registry->end(); ++at)
    {
        if (at->first != g_work.name) { g_work.name = at->first; g_work.mesh = 0; }
        if (++visits > kVisits) return false;
        StaticMeshTemplate* const mesh = drawable(at->second);
        if (!mesh) continue;
        StaticMeshTemplate::InstanceSet::const_iterator object = mesh->m_instances.upper_bound(const_cast<StaticMesh*>(g_work.mesh));      // 0 lies before all
        for (; object != mesh->m_instances.end(); ++object)
        {
            if (++visits > kVisits || out.size() >= kDraws) return false;
            g_work.mesh = *object;
            const StaticMesh& it = **object;
            if (it.m_ofOverGrowth || !it.m_transform) continue;
            float middle[3];
            const double radius = ballOf(mesh->m_bounds, *it.m_transform, middle);
            double way2 = 0.0;
            for (int i = 0; i < 3; ++i) { middle[i] -= lamp.place[i]; way2 += static_cast<double>(middle[i]) * middle[i]; }
            if (way2 > (radius + lamp.reach) * (radius + lamp.reach)) continue;
            const std::size_t before = out.size();
            if (const unsigned int sides = sidesOf(middle, radius) & lamp.sides) addMaterials(*mesh, it.getGeomIndex(), *it.m_transform, renderer, out, texelAt(way2, radius), sides);
            setOwn(out, before, ownOf(lamp, *mesh, *it.m_transform));
        }
    }
    gatherPlants(lamp, out);
    return true;
}

// All still objects in the light of a lamp, from the index.
void gather(const Lamp& lamp, std::vector<Draw>& out)
{
    const StaticMeshRenderer& renderer = *static_cast<StaticMeshRenderer*>(static_cast<void*>(g_StaticMeshRenderer));
    const double texels = static_cast<double>(g_work.side);
    const std::lock_guard<std::mutex> lock(staticMeshInstancesLock());
    const auto add = [&](const std::vector<Placed>& list)
    {
        for (const Placed& placed : list)
        {
            if (!drawable(placed.mesh) || !placed.mesh->m_instances.count(placed.object)) continue;            // it is gone
            const StaticMesh& it = *placed.object;
            if (!it.m_transform) continue;
            float middle[3];
            const double radius = ballOf(placed.mesh->m_bounds, *it.m_transform, middle);
            double way2 = 0.0;
            for (int i = 0; i < 3; ++i) { middle[i] -= lamp.place[i]; way2 += static_cast<double>(middle[i]) * middle[i]; }
            if (way2 > (radius + lamp.reach) * (radius + lamp.reach)) continue;
            if (radius * radius * texels * texels < way2) continue;            // narrower than a texel
            const std::size_t before = out.size();
            if (const unsigned int sides = sidesOf(middle, radius) & lamp.sides) addMaterials(*placed.mesh, it.getGeomIndex(), *it.m_transform, renderer, out, texelAt(way2, radius), sides);
            setOwn(out, before, ownOf(lamp, *placed.mesh, *it.m_transform));
        }
    };
    add(g_index.now.large);
    const float around = lamp.reach + 0.5f * kCell;
    for (int x = cellAt(lamp.place[0] - around); x <= cellAt(lamp.place[0] + around); ++x)
        for (int z = cellAt(lamp.place[2] - around); z <= cellAt(lamp.place[2] + around); ++z)
        {
            const auto cell = g_index.now.cells.find(cellOf(x, z));
            if (cell != g_index.now.cells.end()) add(cell->second);
        }
    gatherPlants(lamp, out);
}

// A short light wants its picture now. False when it gets none in this frame.
bool askQuick(std::uintptr_t key, Lamp& lamp, Clock::time_point now)
{
    lamp.quick = true;
    if (ready(lamp)) return true;
    if (lamp.block >= 0 && lamp.asked != Clock::time_point() && seconds(lamp.asked, now) < kQuickAsk) return true;      // on its way
    if (!g_index.whole || (g_work.quick >= 0 && g_work.asked.size() >= static_cast<std::size_t>(g_work.quick))) return false;
    if (lamp.block < 0)
    {
        const int block = blockFor(lamp, now);
        if (block < 0) { g_work.full = true; return false; }
        const auto before = g_work.blocks[block] ? g_work.lamps.find(g_work.blocks[block]) : g_work.lamps.end();
        if (before != g_work.lamps.end()) before->second.block = -1;
        if (g_work.current && g_work.current == g_work.blocks[block]) g_work.current = 0;
        g_work.blocks[block] = key;
        lamp.block = block;
    }
    lamp.asked = lamp.made = now;
    g_work.asked.push_back(key);
    return true;
}

} // namespace

void enhancedLampShadowOf(std::uintptr_t key, const float* position, float range, float distance2, float (&out)[4], const LampShadowWish& wish)
{
    out[0] = position[0]; out[1] = position[1]; out[2] = position[2]; out[3] = -1.0f;
    if (!g_work.on || !key || !(range > 0.0f)) return;
    const Clock::time_point now = Clock::now();
    Lamp& lamp = g_work.lamps[key];
    const float x = position[0] - lamp.place[0], y = position[1] - lamp.place[1], z = position[2] - lamp.place[2];
    const float reach = (std::min)(range, kLongest);
    const unsigned int sides = sidesOfCone(wish.axis, wish.cosOuter);
    if (!lamp.number || x * x + y * y + z * z > (std::max)(wish.sway * wish.sway, kMoves * kMoves) || reach > lamp.reach || (sides & ~lamp.sides))             // new, moved, turned, or stronger than its picture is deep
    {
        const int block = lamp.block;
        if (g_work.current == key) g_work.current = 0;
        lamp = Lamp();
        lamp.number = ++g_work.numbers;
        lamp.block = block;                                                    // `ready` says no until the new picture is there
        lamp.place[0] = position[0]; lamp.place[1] = position[1]; lamp.place[2] = position[2];
        lamp.reach = (std::min)(reach * 1.25f, kLongest);                      // the light of a fire goes up and down
        lamp.sides = sides;
        lamp.since = now;
    }
    lamp.carried = wish.carried;
    lamp.atNight = wish.lamp && enhancedNightOn();
    const float along = std::sqrt(wish.axis[0] * wish.axis[0] + wish.axis[1] * wish.axis[1] + wish.axis[2] * wish.axis[2]);      // shorter than 1 while the lamp fades
    if (wish.lamp && along > 1e-3f) for (int i = 0; i < 3; ++i) lamp.aim[i] = wish.axis[i] / along;
    lamp.seen = now;
    lamp.distance2 = distance2;
    lamp.fire = wish.fire;
    lamp.blast = wish.blast;
    if (wish.quick && g_work.quick && askQuick(key, lamp, now))
    {
        lamp.lit = now;
        lamp.litFrame = g_work.frame;
        out[0] = lamp.place[0]; out[1] = lamp.place[1]; out[2] = lamp.place[2];
        out[3] = -2.0f - static_cast<float>(lamp.block);
        return;
    }
    if (!ready(lamp)) { if (wish.quick && g_work.quick) out[3] = kNoPicture; return; }
    lamp.lit = now;
    out[0] = lamp.place[0]; out[1] = lamp.place[1]; out[2] = lamp.place[2];
    out[3] = static_cast<float>(lamp.block);
}

unsigned int enhancedLampShadowOn() { return g_work.on ? g_work.level : 0; }

void enhancedLampShadowFrame()
{
    const unsigned int side = wantedSide(), most = g_GeometryTemplateManager && g_StaticMeshRenderer ? mostBlocks(side) : 0;
    const Clock::time_point now = Clock::now();
    if (!most != !g_work.on || most < g_work.blocks.size() || side != g_work.side || seconds(g_work.lastFrame, now) > kPause) forgetLamps();
    g_work.on = most != 0;
    g_work.quick = most ? ::bf2gfx11::enhanced::get().lampShadowQuick.load(std::memory_order_relaxed) : 0;
    if (g_work.quick) walkIndex(now);
    else if (g_index.whole || g_index.walking) forgetIndex();
    g_work.side = side;
    g_work.lastFrame = now;
    const std::shared_ptr<const LampGround> ground = most ? lampGroundOfLevel() : std::shared_ptr<const LampGround>();
    const bool plants = most && walkPlants();
    if ((ground && !g_work.ground) || (plants && !g_work.plants))              // the pictures from before have none: again, one after the other
    {
        g_work.ground = ground != 0;
        g_work.plants = plants;
        for (auto& entry : g_work.lamps) entry.second.made = Clock::time_point();
        g_work.current = 0;
    }
    if (most > g_work.blocks.size())                                           // room for every light that stands still, in full rows. The pictures that are there stay
    {
        unsigned int need = 0;
        for (const auto& entry : g_work.lamps)
            if (seconds(entry.second.seen, now) < kGone && seconds(entry.second.since, now) >= kStandsStill) ++need;
        const unsigned int columns = columnsOf(side);
        if (g_work.quick) need = (std::max)(need, (std::min)(2u * columns, most));                     // short lights find free blocks
        if (g_work.full) need = (std::max)(need, static_cast<unsigned int>(g_work.blocks.size()) + 1u);
        if (need > g_work.blocks.size())
        {
            const unsigned int rows = (need + columns - 1) / columns;
            const unsigned int before = static_cast<unsigned int>(g_work.blocks.size());
            g_work.blocks.resize((std::min)((std::max)(rows * columns, before * 2u), most), std::uintptr_t(0));
        }
    }
    g_work.full = false;
    const unsigned int blocks = static_cast<unsigned int>(g_work.blocks.size());
    static std::vector<Slice> quick;                                           // whole pictures for this frame
    quick.clear();
    for (const std::uintptr_t key : g_work.asked)
    {
        const auto it = g_work.lamps.find(key);
        if (it == g_work.lamps.end() || it->second.block < 0) continue;        // a nearer light took its block
        const Lamp& lamp = it->second;
        Slice slice;
        gather(lamp, slice.draws);
        slice.lamp = lamp.number;
        slice.block = static_cast<unsigned int>(lamp.block);
        slice.blocks = blocks;
        slice.side = side;
        slice.first = slice.last = true;
        slice.reach = lamp.reach;
        for (int i = 0; i < 3; ++i) slice.place[i] = lamp.place[i];
        slice.sides = lamp.sides;
        slice.ground = ground;
        quick.push_back(std::move(slice));
    }
    g_work.asked.clear();
    const unsigned int frame = g_work.frame++;
    static std::vector<Lit> lit;                                               // keeps its memory
    lit.clear();
    if (const int moving = most ? ::bf2gfx11::enhanced::get().lampShadowMoving.load(std::memory_order_relaxed) : 0)
    {
        for (const auto& entry : g_work.lamps)
        {
            const Lamp& lamp = entry.second;
            if (lamp.block < 0 || (lamp.litFrame != frame && (seconds(lamp.lit, now) > 0.1 || !ready(lamp)))) continue;       // for short lights the draw thread looks whether the picture came
            Lit one;
            one.lamp = lamp.number; one.block = static_cast<unsigned int>(lamp.block);
            for (int i = 0; i < 3; ++i) one.place[i] = lamp.place[i];
            one.reach = lamp.reach; one.distance2 = lamp.distance2; one.quick = lamp.quick; one.fire = lamp.fire || lamp.blast; one.carried = lamp.carried; one.sides = lamp.sides;
            lit.push_back(one);
        }
        std::sort(lit.begin(), lit.end(), [](const Lit& a, const Lit& b) { return a.distance2 < b.distance2; });
        if (moving > 0 && lit.size() > static_cast<std::size_t>(moving)) lit.resize(static_cast<std::size_t>(moving));
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_wanted = most != 0;
        g_lit = lit;
        if (!blocks) return;
        if (++g_quickFrames > kWaiting) { g_quick.clear(); g_quickFrames = 1; }                    // as below
        for (Slice& slice : quick) g_quick.push_back(std::move(slice));
        if (g_slices.size() >= kWaiting) { g_slices.clear(); g_again = true; }                      // no frame was drawn: the pointers must not grow old
        if (g_again)                                                          // every picture that is not finished starts again
        {
            for (auto& entry : g_work.lamps)
                if (!ready(entry.second)) entry.second.made = Clock::time_point();
            dropWork();
        }
        g_again = false;
    }
    if (!g_work.current)
    {
        for (auto it = g_work.lamps.begin(); it != g_work.lamps.end();)        // lights that are gone and have no block
            if (it->second.block < 0 && seconds(it->second.seen, now) > kGone) it = g_work.lamps.erase(it); else ++it;
        if (!startNext(now)) return;
    }
    const Lamp& lamp = g_work.lamps[g_work.current];
    Slice slice;
    slice.draws.reserve(kDraws + 16);
    slice.last = walk(lamp, slice.draws);
    if (slice.draws.empty() && !slice.last && !g_work.first) return;
    slice.lamp = lamp.number;
    slice.block = static_cast<unsigned int>(lamp.block);
    slice.blocks = blocks;
    slice.side = side;
    slice.first = g_work.first;
    slice.sides = lamp.sides;
    slice.reach = lamp.reach;
    for (int i = 0; i < 3; ++i) { slice.place[i] = lamp.place[i]; slice.aim[i] = lamp.aim[i]; }
    g_work.first = false;
    if (slice.last) { g_work.current = 0; slice.ground = ground; }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.push_back(std::move(slice));
}

void enhancedLampShadowBuffersGo()
{
    g_indexOld.store(true, std::memory_order_release);
    std::lock_guard<std::mutex> lock(g_mutex);
    g_quick.clear();
    if (g_slices.empty()) return;
    g_slices.clear();
    g_again = true;
}

namespace {

struct Pictures                                    // draw thread only
{
    dx9rend::EngineTexture* map = 0;               // read by the shaders
    dx9rend::EngineTexture* target = 0;            // the block that is being made
    dx9rend::EngineTexture* before = 0;            // the smaller `map` of this frame: the effects still have it. It goes when the next view begins
    IDirect3DSurface9*      depth = 0;
    dx9rend::EngineTexture* quickTarget = 0;       // the same for short lights: `target` holds a picture that is made over some frames
    IDirect3DSurface9*      quickDepth = 0;
    dx9rend::EngineTexture* liveDepth = 0;         // things that move, six sides of any lamps
    dx9rend::EngineTexture* liveTarget = 0;        // the same sides together with the still world
    unsigned int            blocks = 0, side = 0;
    unsigned int            live = 0;              // blocks behind those of the lamps, for things that move. Written anew in each frame, one side of a lamp in each sixth
    unsigned int            failedBlocks = 0, failedSide = 0;
    unsigned int            drawing = 0;           // number of the lamp in `target`, 0 = none
    unsigned int            finished = 0;          // for the log
    bool                    drop = false;          // the textures go when the next view begins: the effects of this frame still have `map`
} g_pictures;
float g_place[kMostBlocks][3];                     // draw thread: from where the picture in the block was taken

dx9rend::EngineTexture* emptyMap(unsigned int blocks, unsigned int side)
{
    const unsigned int columns = columnsOf(side), width = columns * side * 3, height = (blocks + columns - 1) / columns * side * 2;
    const int managed = dx9rend::textureManagerSwapManaged(0);
    dx9rend::EngineTexture* const map = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    ::renddx9abi::logf("[enhanced light] lamp shadows: room for %u pictures with 6 x %u x %u texels, %u MB: %s", blocks, side, side, (width * height) >> 19, map ? "made" : "FAILED");
    return map;
}

// Copies `from` into `to` with its upper left corner at the given place.
bool copyInto(dx9rend::EngineTexture& to, dx9rend::EngineTexture& from, LONG left, LONG top)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    IDirect3DSurface9* source = 0;
    IDirect3DSurface9* target = 0;
    D3DSURFACE_DESC size;
    bool good = device && SUCCEEDED(static_cast<IDirect3DTexture9*>(from.baseTexture)->GetSurfaceLevel(0, &source))
        && SUCCEEDED(static_cast<IDirect3DTexture9*>(to.baseTexture)->GetSurfaceLevel(0, &target)) && SUCCEEDED(source->GetDesc(&size));
    if (good)
    {
        const RECT place = { left, top, left + static_cast<LONG>(size.Width), top + static_cast<LONG>(size.Height) };
        good = SUCCEEDED(device->StretchRect(source, 0, target, &place, D3DTEXF_NONE));
    }
    if (source) source->Release();
    if (target) target->Release();
    return good;
}

// More room; the pictures of the lamps keep their places, because the number of columns stays. Those of things that move are not older than a frame.
void growTextures(unsigned int blocks, unsigned int live)
{
    live = (std::min)(live, roomOf(g_pictures.side) - blocks);
    if (blocks <= g_pictures.blocks && live <= g_pictures.live) return;
    if (g_pictures.before || (g_pictures.failedBlocks && blocks + live >= g_pictures.failedBlocks)) return;
    dx9rend::EngineTexture* map = emptyMap(blocks + live, g_pictures.side);
    if (!map || !copyInto(*map, *g_pictures.map, 0, 0))
    {
        if (map) dx9rend::textureReleaseRef(map);
        g_pictures.failedBlocks = blocks + live;
        return;
    }
    g_pictures.before = g_pictures.map;
    g_pictures.map = map;
    g_pictures.blocks = blocks;
    g_pictures.live = live;
}

bool makeTextures(unsigned int blocks, unsigned int side)
{
    if (g_pictures.blocks && g_pictures.side == side)
    {
        if (blocks > g_pictures.blocks && !g_pictures.drop) growTextures(blocks, g_pictures.live);                  // without it the nearest lamps have pictures and the others none
        return !g_pictures.drop;
    }
    if (g_pictures.blocks) { g_pictures.drop = true; return false; }
    if (g_pictures.failedBlocks && blocks >= g_pictures.failedBlocks && g_pictures.failedSide == side) return false;
    enhancedLampShadowRelease();
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    const unsigned int width = side * 3, height = side * 2;
    g_pictures.map = emptyMap(blocks, side);
    const int managed = dx9rend::textureManagerSwapManaged(0);
    g_pictures.target = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    const bool good = g_pictures.map && g_pictures.target && device
        && SUCCEEDED(device->CreateDepthStencilSurface(width, height, D3DFMT_D24X8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_pictures.depth, 0));
    if (good) { g_pictures.blocks = blocks; g_pictures.side = side; }
    else { enhancedLampShadowRelease(); g_pictures.failedBlocks = blocks; g_pictures.failedSide = side; }
    return good;
}

dx9rend::Effect* lampEffect()
{
    static dx9rend::Effect* effect = 0;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        if (dx9rend::effectSourceExists("shaders/openbf2_lampshadow.fx"))      // a missing file would open the retail "not found" retry dialog
            effect = static_cast<dx9rend::Effect*>(dx9rend::shaderManagerGetEffect(dx9rend::g_shaderManager, "shaders/openbf2_lampshadow"));
    }
    return effect;
}

void drawSlice(const Slice& slice, dx9rend::Effect* effect, dx9rend::EngineTexture* target, IDirect3DSurface9* depth)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    lightManagerSetRenderTargetTexture(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(depth);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport to all sides
    if (slice.first) device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);        // 1 = the light meets nothing
    LampGroundPart ground;
    if (slice.ground) ground = lampGroundRound(*slice.ground, slice.place, slice.reach);
    if (ground.size && !lampGroundReady(slice.ground)) ground.size = 0;
    if (slice.draws.empty() && !ground.size) return;

    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2LampShadow"));
    const float place[4] = { slice.place[0], slice.place[1], slice.place[2], slice.reach * 1.05f };
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPPLACE"))->setValue(place, 0);
    const float aim[4] = { slice.aim[0], slice.aim[1], slice.aim[2], kOwnLamp };
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPAIM"))->setValue(aim, 0);
    dx9rend::ShaderParameter* const look = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPSIDE"));
    dx9rend::ShaderParameter* const world = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPWORLD"));
    dx9rend::ShaderParameter* const unpack = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPUNPACK"));
    dx9rend::ShaderParameter* const holes = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER0"));
    const float texels = static_cast<float>(g_pictures.side);
    for (unsigned int side = 0; side < kSides; ++side)
    {
        // The three axes of the side as in OBF2_LampShadow: right, up, ahead. w: 4 texels of the side lie outside of the 90 degrees, for the soft edge; half a texel (D3D9 rule for pixels)
        const unsigned int axis = side / 2;
        float axes[12] = {};
        axes[axis == 0 ? 2 : 0] = 1.0f;
        axes[4 + (axis == 1 ? 2 : 1)] = 1.0f;
        axes[8 + axis] = side & 1u ? -1.0f : 1.0f;
        axes[3] = (texels - 4.0f) / texels;
        axes[7] = 1.0f / texels;
        bool chosen = false;
        const auto choose = [&]()
        {
            if (chosen) return;
            const D3DVIEWPORT9 port = { side % 3 * g_pictures.side, side / 3 * g_pictures.side, g_pictures.side, g_pictures.side, 0.0f, 1.0f };
            device->SetViewport(&port);
            look->setValue(axes, 0);
            chosen = true;
        };
        const bool land = ground.size && (slice.sides >> side & 1u) && (side != 2u || ground.highest > slice.place[1]);           // side 2 looks up
        for (unsigned int pass = 0; pass < 2u; ++pass)                         // closed materials, then those with holes
        {
            bool begun = false;
            if (land && !pass)
            {
                static const float kAsItIs[16] = { 1, 0, 0, kOwnWall, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 }, kOne[4] = { 1, 1, 1, 0 };
                choose();
                world->setValue(kAsItIs, 0);
                unpack->setValue(kOne, 0);
                dx9rend::effectBegin(effect);
                dx9rend::effectBeginPass(effect, pass);
                begun = true;
                lampGroundDraw(*slice.ground, ground);
            }
            for (const Draw& d : slice.draws)
            {
                if (!(d.sides >> side & 1u) || (d.holes != 0) != (pass != 0)) continue;
                choose();
                world->setValue(d.world, 0);
                unpack->setValue(d.unpack, 0);
                if (pass) holes->setValue(d.holes, 0);
                if (begun) dx9rend::effectCommitChanges(effect);
                else { dx9rend::effectBegin(effect); dx9rend::effectBeginPass(effect, pass); }
                begun = true;
                drawNow(d);
            }
            if (begun) dx9rend::effectEnd(effect);
        }
    }
    holes->setValue(0, 0);                                                     // the effect keeps no reference
}

// The finished picture goes into its block.
bool takeOver(unsigned int block, dx9rend::EngineTexture& target)
{
    const unsigned int columns = columnsOf(g_pictures.side);
    return copyInto(*g_pictures.map, target, static_cast<LONG>(block % columns * g_pictures.side * 3), static_cast<LONG>(block / columns * g_pictures.side * 2));
}

bool makeQuickTargets()
{
    if (g_pictures.quickTarget && g_pictures.quickDepth) return true;
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    const unsigned int width = g_pictures.side * 3, height = g_pictures.side * 2;
    const int managed = dx9rend::textureManagerSwapManaged(0);
    if (!g_pictures.quickTarget) g_pictures.quickTarget = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    if (!g_pictures.quickDepth && FAILED(device->CreateDepthStencilSurface(width, height, D3DFMT_D24X8, D3DMULTISAMPLE_NONE, 0, TRUE, &g_pictures.quickDepth, 0))) g_pictures.quickDepth = 0;
    return g_pictures.quickTarget && g_pictures.quickDepth;
}

void finish(const Slice& slice, dx9rend::EngineTexture& target)
{
    const bool good = takeOver(slice.block, target);
    for (int i = 0; i < 3; ++i) g_place[slice.block][i] = slice.place[i];
    g_owner[slice.block].store(good ? slice.lamp : 0u, std::memory_order_release);
    ++g_pictures.finished;
    if ((g_pictures.finished & (g_pictures.finished - 1)) == 0)                // 1, 2, 4, 8 ...
        ::renddx9abi::logf("[enhanced light] lamp shadows: %u pictures made", g_pictures.finished);
}

} // namespace

namespace {

struct LiveSide { const Lit* lamp; unsigned int side; std::vector<const MovingCaster*> casters; };

// The numbers of the sides with things that move, for the shaders. Draw thread only.
struct LiveTable
{
    std::vector<unsigned short> sides;             // 6 for each lamp block: 0 = the still picture is enough, else 1 + the place behind the lamp blocks
    unsigned int serial = 1;                       // new when `sides` changes
} g_live;

// The view and the projection of one side, the same as lampVS in openbf2_lampshadow.fx.
void sideMatrices(const Lit& lamp, unsigned int side, float texels, Mat4& view, Mat4& projection)
{
    const unsigned int axis = side / 2;
    float axes[3][3] = {};
    axes[0][axis == 0 ? 2 : 0] = 1.0f;
    axes[1][axis == 1 ? 2 : 1] = 1.0f;
    axes[2][axis] = side & 1u ? -1.0f : 1.0f;
    view = Mat4::getIdentity();
    for (int column = 0; column < 3; ++column)
    {
        for (int row = 0; row < 3; ++row) view.m[row * 4 + column] = axes[column][row];
        view.m[12 + column] = -(axes[column][0] * lamp.place[0] + axes[column][1] * lamp.place[1] + axes[column][2] * lamp.place[2]);
    }
    projection = Mat4::getIdentity();
    projection.m[0] = projection.m[5] = (texels - 4.0f) / texels;
    projection.m[8] = -1.0f / texels;
    projection.m[9] = 1.0f / texels;
    projection.m[10] = lamp.reach / (lamp.reach - kLiveNear);
    projection.m[11] = 1.0f;
    projection.m[14] = -kLiveNear * projection.m[10];
    projection.m[15] = 0.0f;
}

bool makeLiveTargets()
{
    if (g_pictures.liveDepth && g_pictures.liveTarget) return true;
    const unsigned int width = g_pictures.side * 3, height = g_pictures.side * 2;
    const int managed = dx9rend::textureManagerSwapManaged(0);
    if (!g_pictures.liveDepth) g_pictures.liveDepth = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_D24X8, 1, D3DUSAGE_DEPTHSTENCIL, 0));
    if (!g_pictures.liveTarget) g_pictures.liveTarget = static_cast<dx9rend::EngineTexture*>(dx9rend::textureManagerCreateEmpty(width, height, D3DFMT_R16F, 1, D3DUSAGE_RENDERTARGET, 0));
    dx9rend::textureManagerSwapManaged(managed);
    return g_pictures.liveDepth && g_pictures.liveTarget;
}

// Up to six sides of any lamps: things that move into liveDepth, together with the still pictures into liveTarget, from there into a block behind those of the lamps.
bool drawLiveBlock(const LiveSide* sides, unsigned int count, unsigned int block, dx9rend::Effect* effect)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    IDirect3DSurface9* const depth = dx9rend::textureGetLevelSurface(g_pictures.liveDepth, 0, 0x7FFFFFFFu);
    if (!depth) return false;
    const unsigned int texels = g_pictures.side, columns = columnsOf(texels), width = texels * 3, height = texels * 2;
    lightManagerSetRenderTargetTexture(0, g_pictures.liveTarget);              // the shaders of the game can write a colour here too. It is not read
    dx9rend::stateManagerSetDepthStencilSurface(depth);
    dx9rend::flushRenderTargetsSeam();
    // Clear keeps to the viewport and the scissor. When the same target stays set, they are still those of the last side of the block before
    const D3DVIEWPORT9 full = { 0, 0, width, height, 0.0f, 1.0f };
    const RECT all = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
    device->SetViewport(&full);
    device->SetScissorRect(&all);
    device->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    const float mapWidth = 1.0f / static_cast<float>(g_pictures.map->width), mapHeight = 1.0f / static_cast<float>(g_pictures.map->height);
    float parts[kSides][4] = {};
    // The mesh that the camera sees near by: a simpler one throws spots on it. As drawThings in EnhancedSunMap.cpp
    const int bundled = g_LightManager ? g_LightManager->getBundledMeshShadowLod() : 0, skinned = g_LightManager ? g_LightManager->getSkinnedMeshShadowLod() : 0;
    if (g_LightManager) { g_LightManager->setBundledMeshShadowLod(0); g_LightManager->setSkinnedMeshShadowLod(0); }
    for (unsigned int i = 0; i < count; ++i)
    {
        const unsigned int side = sides[i].side, still = sides[i].lamp->block;
        const LONG left = static_cast<LONG>(i % 3 * texels), top = static_cast<LONG>(i / 3 * texels);
        const D3DVIEWPORT9 port = { static_cast<DWORD>(left), static_cast<DWORD>(top), texels, texels, 0.0f, 1.0f };
        const RECT inside = { left, top, left + static_cast<LONG>(texels), top + static_cast<LONG>(texels) };
        device->SetViewport(&port);
        device->SetScissorRect(&inside);                                       // the passes of the game turn the scissor test on
        Mat4 view, projection;
        sideMatrices(*sides[i].lamp, side, static_cast<float>(texels), view, projection);
        lightManagerDrawCasters(sides[i].casters.data(), sides[i].casters.size(), view, projection);
        parts[i][0] = static_cast<float>((still % columns * 3 + side % 3) * texels) * mapWidth;
        parts[i][1] = static_cast<float>((still / columns * 2 + side / 3) * texels) * mapHeight;
        parts[i][2] = sides[i].lamp->reach;
    }
    if (g_LightManager) { g_LightManager->setBundledMeshShadowLod(bundled); g_LightManager->setSkinnedMeshShadowLod(skinned); }
    dx9rend::stateManagerSetDepthStencilSurface(g_pictures.depth);             // liveDepth is read now
    dx9rend::flushRenderTargetsSeam();
    device->SetViewport(&full);
    const float size[4] = { static_cast<float>(texels), 0.0f, mapWidth, mapHeight };
    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2LampLive"));
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LIVEPARTS"))->setValue(parts, 0);
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LIVESIZE"))->setValue(size, 0);
    dx9rend::ShaderParameter* const still = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER1"));
    dx9rend::ShaderParameter* const moving = dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("TEXLAYER2"));
    still->setValue(g_pictures.map, 0);
    moving->setValue(g_pictures.liveDepth, 0);
    dx9rend::effectBegin(effect);
    dx9rend::effectBeginPass(effect, 0);
    fsQuadDrawerDrawCurrentEffect(0u);
    dx9rend::effectEnd(effect);
    still->setValue(0, 0);
    moving->setValue(0, 0);
    depth->Release();
    return copyInto(*g_pictures.map, *g_pictures.liveTarget, static_cast<LONG>(block % columns * width), static_cast<LONG>(block / columns * height));
}

// Soldiers and vehicles in the light of the lamps: only the sides of a lamp that have one are drawn.
void drawLive(const std::vector<Lit>& lit, dx9rend::Effect* effect)
{
    static std::vector<MovingCaster> casters;                                  // both keep their memory
    static std::vector<LiveSide> sides;
    casters.clear();
    sides.clear();
    std::vector<unsigned short> table(static_cast<std::size_t>(g_pictures.blocks) * kSides, 0);
    if (!lit.empty()) lightManagerMovingCasters(casters);
    for (const Lit& lamp : lit)
    {
        if (casters.empty() || lamp.block >= g_pictures.blocks || g_owner[lamp.block].load(std::memory_order_relaxed) != lamp.lamp) continue;
        LiveSide own[kSides];
        for (const MovingCaster& caster : casters)
        {
            float middle[3];
            float way2 = 0.0f;
            for (int i = 0; i < 3; ++i) { middle[i] = caster.middle[i] - lamp.place[i]; way2 += middle[i] * middle[i]; }
            if (way2 > (caster.radius + lamp.reach) * (caster.radius + lamp.reach)) continue;
            if (lamp.quick && caster.radius < kSmallCaster && way2 < caster.radius * caster.radius) continue;
            if (lamp.fire && caster.radius < 0.5f * kBurning && lightManagerInCaster(caster, lamp.place, kInCar)) continue;        // a vehicle that burns, wherever the fire sits in it. One that stands beside the fire stops the light
            if (lamp.carried && way2 < caster.radius * caster.radius) continue;
            const unsigned int touched = sidesOf(middle, caster.radius) & lamp.sides;
            for (unsigned int side = 0; side < kSides; ++side)
                if (touched >> side & 1u) own[side].casters.push_back(&caster);
        }
        for (unsigned int side = 0; side < kSides; ++side)
            if (!own[side].casters.empty() && sides.size() < 4095u)            // the shaders get two numbers of 12 bits in one float
            {
                own[side].lamp = &lamp;
                own[side].side = side;
                sides.push_back(std::move(own[side]));
            }
    }
    if (!sides.empty())
    {
        const unsigned int need = static_cast<unsigned int>(sides.size() + kSides - 1) / kSides;
        if (need > g_pictures.live)
        {
            const unsigned int columns = columnsOf(g_pictures.side);
            growTextures(g_pictures.blocks, (std::max)((need + columns - 1) / columns * columns, g_pictures.live * 2u));
        }
        const std::size_t fits = (std::min)(sides.size(), static_cast<std::size_t>(g_pictures.live) * kSides);         // the nearest lamps come first
        if (fits && makeLiveTargets())
            for (std::size_t first = 0; first < fits; first += kSides)
            {
                const unsigned int count = static_cast<unsigned int>((std::min)(fits - first, static_cast<std::size_t>(kSides)));
                if (!drawLiveBlock(&sides[first], count, g_pictures.blocks + static_cast<unsigned int>(first / kSides), effect)) continue;
                for (std::size_t i = first; i < first + count; ++i) table[sides[i].lamp->block * kSides + sides[i].side] = static_cast<unsigned short>(i + 1);
            }
    }
    if (table != g_live.sides) { g_live.sides.swap(table); ++g_live.serial; }
}

} // namespace

void enhancedLampShadowDraw()
{
    static std::vector<Slice> mine;                                            // all three keep their memory
    static std::vector<Slice> quick;
    static std::vector<Lit> lit;
    mine.clear();
    quick.clear();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        mine.swap(g_slices);
        quick.swap(g_quick);
        g_quickFrames = 0;
        lit = g_lit;
        if (!g_wanted) { g_pictures.drop = g_pictures.blocks != 0; return; }
    }
    if (mine.empty() && quick.empty() && lit.empty() && g_live.sides.empty()) return;
    dx9rend::playListsJoin();                                                  // openbf2.mt.drawContexts: the shadow list uses the same effects on a worker
    dx9rend::Effect* const effect = lampEffect();
    const Slice* const newest = !quick.empty() && (mine.empty() || quick.back().blocks >= mine.back().blocks) ? &quick.back() : mine.empty() ? 0 : &mine.back();
    if (!effect || (!newest ? !g_pictures.blocks || g_pictures.drop : !makeTextures(newest->blocks, newest->side)))
    {
        mine.clear();
        quick.clear();
        if (!g_pictures.drop) return;                                          // no file or no memory: the game thread asks again after kAgain
        std::lock_guard<std::mutex> lock(g_mutex);
        g_again = true;
        return;
    }

    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    dx9rend::flushRenderTargetsSeam();
    D3DVIEWPORT9 viewport;
    device->GetViewport(&viewport);
    IDirect3DSurface9* const target = dx9rend::stateManagerGetRenderTarget(0);
    if (target) target->AddRef();
    dx9rend::stateManagerPush();
    for (const Slice& slice : mine)
    {
        if (slice.first) g_pictures.drawing = slice.lamp;
        if (slice.lamp != g_pictures.drawing || slice.side != g_pictures.side || slice.block >= g_pictures.blocks) continue;      // its first part was dropped
        drawSlice(slice, effect, g_pictures.target, g_pictures.depth);
        if (!slice.last) continue;
        g_pictures.drawing = 0;
        finish(slice, *g_pictures.target);
    }
    if (!quick.empty() && makeQuickTargets())
    {
        for (const Slice& slice : quick)
        {
            if (slice.side != g_pictures.side || slice.block >= g_pictures.blocks) continue;
            drawSlice(slice, effect, g_pictures.quickTarget, g_pictures.quickDepth);
            finish(slice, *g_pictures.quickTarget);
        }
        ++g_live.serial;                                                       // enhancedLampShadowLive knows more now
    }
    drawLive(lit, effect);                                                     // after the still pictures: it reads them
    dx9rend::stateManagerPop();
    dx9rend::stateManagerSetRenderTarget(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::flushRenderTargetsSeam();                                         // selecting a target sets the viewport to its full size
    device->SetViewport(&viewport);
    if (target) target->Release();
    mine.clear();
    quick.clear();
}

const dx9rend::EngineTexture* enhancedLampShadow(float (&values)[4])
{
    if (g_pictures.drop) enhancedLampShadowRelease();
    if (g_pictures.before) dx9rend::textureReleaseRef(g_pictures.before);
    if (!g_pictures.blocks || !::bf2gfx11::enhanced::get().lampShadow.load(std::memory_order_relaxed)) return 0;
    const unsigned int columns = columnsOf(g_pictures.side);
    values[0] = 1.0f / static_cast<float>(g_pictures.side * 3 * columns);
    values[1] = 1.0f / static_cast<float>(g_pictures.side * 2 * ((g_pictures.blocks + g_pictures.live + columns - 1) / columns));
    values[2] = static_cast<float>(g_pictures.side);
    values[3] = 1.0f + static_cast<float>(::bf2gfx11::enhanced::get().lampShadowSoft.load(std::memory_order_relaxed));      // 1 = sharp, 2 = soft, 3 = soft and cheap
    return g_pictures.map;
}

unsigned int enhancedLampShadowLiveSerial() { return g_live.serial; }

bool enhancedLampShadowLive(float (&shadow)[4], float (&live)[4])
{
    if (shadow[3] < -1.5f)                                                     // a short light: is the picture there, or one from close by (the draw can be a frame ahead or behind)?
    {
        const unsigned int block = static_cast<unsigned int>(-2.0f - shadow[3] + 0.5f);
        shadow[3] = kNoPicture;
        if (block >= g_pictures.blocks || !g_owner[block].load(std::memory_order_relaxed)) return false;
        const float x = g_place[block][0] - shadow[0], y = g_place[block][1] - shadow[1], z = g_place[block][2] - shadow[2];
        if (x * x + y * y + z * z > kNearly * kNearly) return false;
        for (int i = 0; i < 3; ++i) shadow[i] = g_place[block][i];
        shadow[3] = static_cast<float>(block);
    }
    if (shadow[3] < 0.0f || !g_pictures.blocks || !::bf2gfx11::enhanced::get().lampShadow.load(std::memory_order_relaxed)) return false;
    const std::size_t at = static_cast<std::size_t>(shadow[3]) * kSides;
    if (at + kSides > g_live.sides.size()) return false;
    const unsigned short* const sides = &g_live.sides[at];
    if (!(sides[0] | sides[1] | sides[2] | sides[3] | sides[4] | sides[5])) return false;
    for (int i = 0; i < 3; ++i) live[i] = static_cast<float>(sides[2 * i] + 4096u * sides[2 * i + 1]);
    live[3] = static_cast<float>(g_pictures.blocks);
    shadow[3] += 0.5f;
    return true;
}

void enhancedLampShadowRelease()
{
    if (!g_live.sides.empty()) { g_live.sides.clear(); ++g_live.serial; }
    if (g_pictures.liveDepth) dx9rend::textureReleaseRef(g_pictures.liveDepth);
    if (g_pictures.liveTarget) dx9rend::textureReleaseRef(g_pictures.liveTarget);
    if (g_pictures.map) dx9rend::textureReleaseRef(g_pictures.map);            // nulls the slot
    if (g_pictures.before) dx9rend::textureReleaseRef(g_pictures.before);
    if (g_pictures.target) dx9rend::textureReleaseRef(g_pictures.target);
    if (g_pictures.depth) g_pictures.depth->Release();
    if (g_pictures.quickTarget) dx9rend::textureReleaseRef(g_pictures.quickTarget);
    if (g_pictures.quickDepth) g_pictures.quickDepth->Release();
    lampGroundRelease();
    if (g_pictures.blocks)
    {
        for (std::atomic<unsigned int>& owner : g_owner) owner.store(0u, std::memory_order_release);
        std::lock_guard<std::mutex> lock(g_mutex);
        g_again = true;
    }
    g_pictures = Pictures();
}

} } }
#endif
