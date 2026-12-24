// [CHOSEN, not recovered] See EnhancedLampShadow.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedLampShadow.h"
#include "EnhancedShaderRedirect.h"                  // enhancedTierYear
#include "EnhancedStillMeshes.h"
#include "GeometryTemplateManager.h"
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "../../RendDX9Abi/Frontier.h"             // logf
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/DrawListContexts.h"             // playListsJoin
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
}

namespace geom {

extern IBase* g_StaticMeshRenderer;                // ModuleGeom.cpp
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
};

struct Lit                                         // a lamp in the picture that has its shadow of the still world: things that move get a shadow too
{
    unsigned int lamp = 0, block = 0;
    float        place[3] = { 0, 0, 0 };
    float        reach = 0.0f, distance2 = 0.0f;
};

std::mutex                g_mutex;                 // guards the next four
std::vector<Slice>        g_slices;                // from the game thread to the draw thread
std::vector<Lit>          g_lit;                   // the same way, the newest
bool                      g_wanted = false;
bool                      g_again = false;         // to the game thread: work or finished pictures were lost
constexpr unsigned int    kMostBlocks = 1024;      // as many as there are lights in the list (kTexMaxLights)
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
    Clock::time_point since, seen, made, lit;      // lit = in the picture, with a finished picture of its own
};
struct Work
{
    std::unordered_map<std::uintptr_t, Lamp> lamps;
    std::vector<std::uintptr_t> blocks;            // key of the lamp that has the block, 0 = free
    unsigned int      numbers = 0;
    unsigned int      side = 0;
    bool              on = false;
    std::uintptr_t    current = 0;                 // key of the lamp whose picture is being made, 0 = none
    bool              first = true;
    std::string       name;                        // template that is looked at now
    const StaticMesh* mesh = 0;                    // the last object of it that was looked at. Only its address is used
    Clock::time_point lastFrame, lastAgain;
} g_work;

void dropWork()                                    // the picture that is being made. A finished one of the same lamp stays
{
    if (!g_work.current) return;
    const auto it = g_work.lamps.find(g_work.current);
    if (it != g_work.lamps.end()) it->second.made = Clock::time_point();
    g_work.current = 0;
}

void forgetLamps()
{
    g_work.lamps.clear();
    g_work.blocks.clear();
    g_work.current = 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.clear();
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
        const float distance2 = seconds(it->second.seen, now) > kGone ? 1e30f : it->second.distance2;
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
            addMaterials(*mesh, it.getGeomIndex(), *it.m_transform, renderer, out, sidesOf(middle, radius));
        }
    }
    return true;
}

} // namespace

void enhancedLampShadowOf(std::uintptr_t key, const float* position, float range, float distance2, float (&out)[4])
{
    out[0] = position[0]; out[1] = position[1]; out[2] = position[2]; out[3] = -1.0f;
    if (!g_work.on || !key || !(range > 0.0f)) return;
    const Clock::time_point now = Clock::now();
    Lamp& lamp = g_work.lamps[key];
    const float x = position[0] - lamp.place[0], y = position[1] - lamp.place[1], z = position[2] - lamp.place[2];
    const float reach = (std::min)(range, kLongest);
    if (!lamp.number || x * x + y * y + z * z > kMoves * kMoves || reach > lamp.reach)             // new, moved, or stronger than its picture is deep
    {
        const int block = lamp.block;
        if (g_work.current == key) g_work.current = 0;
        lamp = Lamp();
        lamp.number = ++g_work.numbers;
        lamp.block = block;                                                    // `ready` says no until the new picture is there
        lamp.place[0] = position[0]; lamp.place[1] = position[1]; lamp.place[2] = position[2];
        lamp.reach = (std::min)(reach * 1.25f, kLongest);                      // the light of a fire goes up and down
        lamp.since = now;
    }
    lamp.seen = now;
    lamp.distance2 = distance2;
    if (!ready(lamp)) return;
    lamp.lit = now;
    out[0] = lamp.place[0]; out[1] = lamp.place[1]; out[2] = lamp.place[2];
    out[3] = static_cast<float>(lamp.block);
}

void enhancedLampShadowFrame()
{
    const unsigned int side = wantedSide(), most = g_GeometryTemplateManager && g_StaticMeshRenderer ? mostBlocks(side) : 0;
    const Clock::time_point now = Clock::now();
    if (!most != !g_work.on || most < g_work.blocks.size() || side != g_work.side || seconds(g_work.lastFrame, now) > kPause) forgetLamps();
    g_work.on = most != 0;
    g_work.side = side;
    g_work.lastFrame = now;
    if (most > g_work.blocks.size())                                           // room for every light that stands still, in full rows. The pictures that are there stay
    {
        unsigned int need = 0;
        for (const auto& entry : g_work.lamps)
            if (seconds(entry.second.seen, now) < kGone && seconds(entry.second.since, now) >= kStandsStill) ++need;
        if (need > g_work.blocks.size())
        {
            const unsigned int columns = columnsOf(side), rows = (need + columns - 1) / columns;
            const unsigned int before = static_cast<unsigned int>(g_work.blocks.size());
            g_work.blocks.resize((std::min)((std::max)(rows * columns, before * 2u), most), std::uintptr_t(0));
        }
    }
    const unsigned int blocks = static_cast<unsigned int>(g_work.blocks.size());
    static std::vector<Lit> lit;                                               // keeps its memory
    lit.clear();
    if (const int moving = most ? ::bf2gfx11::enhanced::get().lampShadowMoving.load(std::memory_order_relaxed) : 0)
    {
        for (const auto& entry : g_work.lamps)
        {
            const Lamp& lamp = entry.second;
            if (seconds(lamp.lit, now) > 0.1 || !ready(lamp)) continue;
            Lit one;
            one.lamp = lamp.number; one.block = static_cast<unsigned int>(lamp.block);
            for (int i = 0; i < 3; ++i) one.place[i] = lamp.place[i];
            one.reach = lamp.reach; one.distance2 = lamp.distance2;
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
    slice.reach = lamp.reach;
    for (int i = 0; i < 3; ++i) slice.place[i] = lamp.place[i];
    g_work.first = false;
    if (slice.last) g_work.current = 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_slices.push_back(std::move(slice));
}

void enhancedLampShadowBuffersGo()
{
    std::lock_guard<std::mutex> lock(g_mutex);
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
    dx9rend::EngineTexture* liveDepth = 0;         // things that move, six sides of any lamps
    dx9rend::EngineTexture* liveTarget = 0;        // the same sides together with the still world
    unsigned int            blocks = 0, side = 0;
    unsigned int            live = 0;              // blocks behind those of the lamps, for things that move. Written anew in each frame, one side of a lamp in each sixth
    unsigned int            failedBlocks = 0, failedSide = 0;
    unsigned int            drawing = 0;           // number of the lamp in `target`, 0 = none
    unsigned int            finished = 0;          // for the log
    bool                    drop = false;          // the textures go when the next view begins: the effects of this frame still have `map`
} g_pictures;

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

void drawSlice(const Slice& slice, dx9rend::Effect* effect)
{
    IDirect3DDevice9* const device = static_cast<IDirect3DDevice9*>(dx9rend::renderDevice());
    lightManagerSetRenderTargetTexture(0, g_pictures.target);
    dx9rend::stateManagerSetDepthStencilSurface(g_pictures.depth);
    dx9rend::flushRenderTargetsSeam();                                         // sets the viewport to all sides
    if (slice.first) device->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFFFFFFFFu, 1.0f, 0);        // 1 = the light meets nothing
    if (slice.draws.empty()) return;

    dx9rend::effectSetTechniqueByName(effect, std::string("OpenBF2LampShadow"));
    const float place[4] = { slice.place[0], slice.place[1], slice.place[2], slice.reach * 1.05f };
    dx9rend::effectGetShaderParameterBorrowedTyped(effect, std::string("LAMPPLACE"))->setValue(place, 0);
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
        for (unsigned int pass = 0; pass < 2u; ++pass)                         // closed materials, then those with holes
        {
            bool begun = false;
            for (const Draw& d : slice.draws)
            {
                if (!(d.sides >> side & 1u) || (d.holes != 0) != (pass != 0)) continue;
                if (!chosen)
                {
                    const D3DVIEWPORT9 port = { side % 3 * g_pictures.side, side / 3 * g_pictures.side, g_pictures.side, g_pictures.side, 0.0f, 1.0f };
                    device->SetViewport(&port);
                    look->setValue(axes, 0);
                    chosen = true;
                }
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
bool takeOver(unsigned int block)
{
    const unsigned int columns = columnsOf(g_pictures.side);
    return copyInto(*g_pictures.map, *g_pictures.target, static_cast<LONG>(block % columns * g_pictures.side * 3), static_cast<LONG>(block / columns * g_pictures.side * 2));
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
    device->Clear(0, 0, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
    const float mapWidth = 1.0f / static_cast<float>(g_pictures.map->width), mapHeight = 1.0f / static_cast<float>(g_pictures.map->height);
    float parts[kSides][4] = {};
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
    dx9rend::stateManagerSetDepthStencilSurface(g_pictures.depth);             // liveDepth is read now
    dx9rend::flushRenderTargetsSeam();
    const D3DVIEWPORT9 whole = { 0, 0, width, height, 0.0f, 1.0f };
    device->SetViewport(&whole);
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
            const unsigned int touched = sidesOf(middle, caster.radius);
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
    static std::vector<Slice> mine;                                            // both keep their memory
    static std::vector<Lit> lit;
    mine.clear();
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        mine.swap(g_slices);
        lit = g_lit;
        if (!g_wanted) { g_pictures.drop = g_pictures.blocks != 0; return; }
    }
    if (mine.empty() && lit.empty() && g_live.sides.empty()) return;
    dx9rend::playListsJoin();                                                  // openbf2.mt.drawContexts: the shadow list uses the same effects on a worker
    dx9rend::Effect* const effect = lampEffect();
    if (!effect || (mine.empty() ? !g_pictures.blocks || g_pictures.drop : !makeTextures(mine.back().blocks, mine.back().side)))
    {
        mine.clear();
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
        drawSlice(slice, effect);
        if (!slice.last) continue;
        g_pictures.drawing = 0;
        g_owner[slice.block].store(takeOver(slice.block) ? slice.lamp : 0u, std::memory_order_release);
        ++g_pictures.finished;
        if ((g_pictures.finished & (g_pictures.finished - 1)) == 0)            // 1, 2, 4, 8 ...
            ::renddx9abi::logf("[enhanced light] lamp shadows: %u pictures made", g_pictures.finished);
    }
    drawLive(lit, effect);                                                     // after the still pictures: it reads them
    dx9rend::stateManagerPop();
    dx9rend::stateManagerSetRenderTarget(0, target);
    dx9rend::stateManagerSetDepthStencilSurface(dx9rend::rendererDepthStencilSurface());
    dx9rend::flushRenderTargetsSeam();                                         // selecting a target sets the viewport to its full size
    device->SetViewport(&viewport);
    if (target) target->Release();
    mine.clear();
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
    values[3] = 1.0f;
    return g_pictures.map;
}

unsigned int enhancedLampShadowLiveSerial() { return g_live.serial; }

bool enhancedLampShadowLive(float (&shadow)[4], float (&live)[4])
{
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
