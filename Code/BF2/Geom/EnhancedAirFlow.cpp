// [CHOSEN, not recovered] See EnhancedAirFlow.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedAirFlow.h"
#include "BundledMesh.h"
#include "BundledMeshTemplate.h"
#include "EnhancedLampShadow.h"                      // MovingCaster
#include "EnhancedShaderRedirect.h"                  // enhancedTierYear
#include "HeatHazeSources.h"
#include "XpLightManager.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include "../RendDX9/DrawListContexts.h"             // playListsJoin
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe { namespace geom {

bool lightManagerIsBundledMesh(const MovingCaster& caster);      // XpLightManager.cpp

namespace {

constexpr float kRotorAir = 18.0f;          // m/s under the rotor of a helicopter that flies. From its weight and the area of the rotor: 8 t on 210 m2 give 12 m/s in the rotor and up to twice that below
constexpr float kRotorSlow = 3.0f, kRotorFast = 8.0f;           // radians each second: from here the air starts, from there it is full
constexpr float kJetSlow = 30.0f, kJetFast = 90.0f;             // m/s, the same for a jet
constexpr float kLookFar = 120.0f;          // metres from the camera. Without it the list ends where the shadows of the game end (40 m), and a jet or a landing helicopter was hardly ever in it
constexpr double kWarm = 6.0;               // seconds that hot gas is seen after a tank or a jet stopped
constexpr double kKept = 2.0;               // seconds that a machine counts after it went out of sight: the air behind a jet comes after it has passed

struct Machine
{
    const void* kind = 0;                   // the template of the mesh, only compared: another vehicle can get the address of one that was destroyed
    float  place[3] = { 0, 0, 0 };          // of the body, in the last frame
    float  speed[3] = { 0, 0, 0 };          // m/s, smoothed
    float  hub[3] = { 0, 0, 0 };            // from the body to the middle of the rotor, along the axes of the world
    float  down[3] = { 0, -1, 0 };
    float  radius = 0.0f;                   // 0 = no rotor found
    float  angle = 0.0f;
    float  level = 0.0f;                    // of the rotor, 0..1
    bool   isLong = false;
    float  axes[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };        // right, up, forward
    float  boxMin[3] = { 0, 0, 0 }, boxMax[3] = { 0, 0, 0 };             // of the hull, in the space of the mesh
    int    tank = -1;                       // index in kTanks
    double drove = -100.0;                  // when it moved last
    int    rotor = -1;                      // part of the mesh
    double seen = 0.0;
};
std::unordered_map<const void*, Machine> g_machines;      // by the address of the mesh, which is only compared
double g_now = 0.0;

double nowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// [CHOSEN] Where the engine of a tank blows out: side -1 = left, 0 = middle of the back; height as a share of the hull; strength. The M1 has a gas turbine, the others have a diesel engine.
struct TankKind { const char* name; float side, height, strength; };
const TankKind kTanks[] = { { "ustnk_m1a2", 0.0f, 0.65f, 0.9f }, { "rutnk_t90", -1.0f, 0.70f, 0.6f }, { "tnk_type98", -1.0f, 0.70f, 0.6f } };

int tankOf(const std::string& mesh)
{
    std::string name = mesh.substr(mesh.find_last_of("/\\") + 1);          // npos + 1 = 0
    for (char& c : name) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    for (int i = 0; i < 3; ++i) if (name.compare(0, std::strlen(kTanks[i].name), kTanks[i].name) == 0) return i;
    return -1;
}

// The part that is a main rotor: wide, thin, and it can turn. -1 = none.
int rotorOf(const BundledMeshTemplate& mesh, float& radius)
{
    int best = -1;
    radius = 0.0f;
    for (unsigned int i = 1; i < (std::min)(mesh.m_maxPartCount, 26u); ++i)
    {
        const MeshBounds* const box = mesh.m_partBounds[i];
        if (!box) continue;
        const float x = box->max.x - box->min.x, y = box->max.y - box->min.y, z = box->max.z - box->min.z, wide = 0.5f * (std::max)(x, z);
        if (wide > 3.5f && wide < 16.0f && y < 0.35f * wide && wide > radius) { radius = wide; best = static_cast<int>(i); }
    }
    return best;
}

void look(const BundledMesh& mesh, double now)
{
    if (!mesh.m_partTransforms || !mesh.m_template || !mesh.m_partTransforms[0]) return;
    const Mat4& body = *mesh.m_partTransforms[0];
    const float* const place = &body.m[12];
    std::unordered_map<const void*, Machine>::iterator known = g_machines.find(&mesh);
    if (known != g_machines.end() && known->second.kind != mesh.m_template)        // `rotor` is a part number of the old mesh. The new one can have fewer parts
    {
        g_machines.erase(known);
        known = g_machines.end();
    }
    if (known == g_machines.end())
    {
        const MeshBounds* const box = mesh.m_template->m_partBounds[0];
        if (!box || box->max.z - box->min.z < 6.0f || g_machines.size() >= 256) return;        // weapons, cars and soldiers' things are too small
        Machine m;
        m.kind = mesh.m_template;
        m.rotor = rotorOf(*mesh.m_template, m.radius);
        m.isLong = box->max.z - box->min.z > 9.0f;
        m.tank = tankOf(mesh.m_template->getName());
        m.boxMin[0] = box->min.x; m.boxMin[1] = box->min.y; m.boxMin[2] = box->min.z;
        m.boxMax[0] = box->max.x; m.boxMax[1] = box->max.y; m.boxMax[2] = box->max.z;
        std::memcpy(m.place, place, sizeof(m.place));
        m.seen = now;
        g_machines[&mesh] = m;
        return;
    }
    Machine& m = known->second;
    const float step = static_cast<float>(now - m.seen);
    if (step < 0.001f) return;
    float way[3];
    for (int i = 0; i < 3; ++i) way[i] = (place[i] - m.place[i]) / step;
    const bool jumped = step > 0.5f || dot(way, way) > 500.0f * 500.0f;       // out of sight for a while, or a new vehicle at the old address
    const float follow = (std::min)(1.0f, step * 6.0f);
    for (int i = 0; i < 3; ++i) { m.speed[i] = jumped ? 0.0f : m.speed[i] + (way[i] - m.speed[i]) * follow; m.place[i] = place[i]; }
    m.seen = now;
    for (int i = 0; i < 9; ++i) m.axes[i] = body.m[i / 3 * 4 + i % 3];
    if (dot(m.speed, m.speed) > 1.0f) m.drove = now;
    if (m.rotor < 0) return;
    const Mat4* const part = mesh.m_partTransforms[m.rotor];
    if (!part || std::fabs(dot(&part->m[4], &part->m[4]) - 1.0f) > 0.2f) { m.level *= 1.0f - follow; return; }      // hidden: the matrix is zero
    float turn = std::atan2(dot(&part->m[0], &body.m[8]), dot(&part->m[0], &body.m[0]));
    float moved = turn - m.angle;
    moved -= 6.2831853f * std::floor(moved / 6.2831853f + 0.5f);
    m.angle = turn;
    const bool upright = dot(&part->m[4], &body.m[4]) > 0.7f;
    const float target = jumped || !upright ? 0.0f : (std::min)(1.0f, (std::max)(0.0f, (std::fabs(moved) / step - kRotorSlow) / (kRotorFast - kRotorSlow)));
    m.level += (target - m.level) * (std::min)(1.0f, step * 1.5f);
    for (int i = 0; i < 3; ++i) { m.hub[i] = part->m[12 + i] - place[i]; m.down[i] = -part->m[4 + i]; }
}

float jetLevel(const Machine& m)
{
    if (m.rotor >= 0 || !m.isLong) return 0.0f;
    return (std::min)(1.0f, (std::max)(0.0f, (std::sqrt(dot(m.speed, m.speed)) - kJetSlow) / (kJetFast - kJetSlow)));
}

// Hot gas behind the engine, for the heat haze. The places are worked out from the size of the hull, not read from the game.
void exhaust(const void* key, const Machine& m, double now)
{
    const float* const right = &m.axes[0];
    const float* const up = &m.axes[3];
    const float* const ahead = &m.axes[6];
    const float cooling = (std::max)(0.0f, 1.0f - static_cast<float>((now - m.drove) / kWarm));
    float from[3], to[3], start = 0.0f, end = 0.0f, strength = 0.0f;
    if (m.rotor >= 0)                       // on both sides under the rotor, blown back and down
    {
        for (int i = 0; i < 3; ++i)
        {
            from[i] = m.place[i] + m.hub[i] + 1.0f * m.down[i] - 1.2f * ahead[i];
            to[i] = from[i] - 3.5f * ahead[i] + 0.8f * m.down[i];
        }
        start = 0.5f; end = 1.1f; strength = 0.8f * m.level;
    }
    else if (m.tank >= 0)
    {
        const TankKind& kind = kTanks[m.tank];
        const float x = kind.side * 0.45f * (m.boxMax[0] - m.boxMin[0]) + 0.5f * (m.boxMax[0] + m.boxMin[0]);
        const float y = m.boxMin[1] + kind.height * (m.boxMax[1] - m.boxMin[1]), z = m.boxMin[2] + (kind.side != 0.0f ? 1.0f : 0.1f);
        for (int i = 0; i < 3; ++i)
        {
            from[i] = m.place[i] + x * right[i] + y * up[i] + z * ahead[i];
            to[i] = from[i] - (kind.side != 0.0f ? 0.6f : 2.2f) * ahead[i] + (kind.side != 0.0f ? 1.4f * kind.side : 0.0f) * right[i] + 0.7f * (i == 1 ? 1.0f : 0.0f);
        }
        start = 0.3f; end = 0.8f; strength = kind.strength * cooling;
    }
    else if (m.isLong)                      // a jet: the nozzle is at the height of its axis, just before the end of the tail
    {
        for (int i = 0; i < 3; ++i)
        {
            from[i] = m.place[i] + (m.boxMin[2] + 0.8f) * ahead[i];
            to[i] = from[i] - 6.0f * ahead[i];
        }
        start = 0.5f; end = 1.2f; strength = (std::max)(jetLevel(m), 0.35f * cooling);
    }
    if (strength > 0.01f) heatHazeSetSource(HazeExhaust, static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(key)), from, to, start, end, strength, false);
}

} // namespace

void enhancedAirFlowFrame()
{
    const ::bf2gfx11::enhanced::Switches& on = ::bf2gfx11::enhanced::get();
    const bool hot = on.heatHaze.load(std::memory_order_relaxed) != 0 && on.heatHazeExhaust.load(std::memory_order_relaxed) != 0;
    if ((!on.wind.load(std::memory_order_relaxed) && !hot) || !::bf2gfx11::active() || enhancedTierYear() < 2020)
    {
        g_machines.clear();
        return;
    }
    dx9rend::playListsJoin();
    static std::vector<MovingCaster> things;            // keeps its memory
    things.clear();
    lightManagerMovingCasters(things, kLookFar);
    g_now = nowSeconds();
    for (const MovingCaster& thing : things)
        if (thing.radius > 3.0f && lightManagerIsBundledMesh(thing)) look(*static_cast<const BundledMesh*>(thing.geometry), g_now);
    for (std::unordered_map<const void*, Machine>::iterator at = g_machines.begin(); at != g_machines.end();)
        if (g_now - at->second.seen > kKept) at = g_machines.erase(at); else ++at;
    if (!hot) return;
    for (const std::pair<const void* const, Machine>& entry : g_machines)
        if (g_now - entry.second.seen < 0.1) exhaust(entry.first, entry.second, g_now);
}

void enhancedAirFlow(const float camera[3], float (&out)[kAirFloats])
{
    std::memset(out, 0, sizeof(out));
    struct Near { float away; const Machine* machine; float level; };
    Near list[kAirMachines];
    unsigned int count = 0;
    for (const std::pair<const void* const, Machine>& entry : g_machines)
    {
        const Machine& m = entry.second;
        const float gone = static_cast<float>(g_now - m.seen), level = (m.rotor >= 0 ? m.level : jetLevel(m)) * (1.0f - gone / static_cast<float>(kKept));
        if (level < 0.02f) continue;
        float away = 0.0f;
        for (int i = 0; i < 3; ++i) { const float d = m.place[i] + m.speed[i] * gone - camera[i]; away += d * d; }
        unsigned int at = count < kAirMachines ? count++ : kAirMachines;
        for (; at > 0 && list[at - 1].away > away; --at) if (at < kAirMachines) list[at] = list[at - 1];
        if (at < kAirMachines) { list[at].away = away; list[at].machine = &m; list[at].level = level; }
    }
    for (unsigned int k = 0; k < count; ++k)
    {
        const Machine& m = *list[k].machine;
        float* const v = out + 8 * k;
        const float gone = static_cast<float>(g_now - m.seen);
        for (int i = 0; i < 3; ++i)
        {
            v[i] = m.place[i] + m.speed[i] * gone + (m.rotor >= 0 ? m.hub[i] : 0.0f);
            v[4 + i] = m.rotor >= 0 ? m.down[i] * kRotorAir * list[k].level : m.speed[i];
        }
        v[3] = m.rotor >= 0 ? m.radius : -1.0f;
        v[7] = list[k].level;
    }
}

bool enhancedAirRotorNear(const float place[3])
{
    for (const std::pair<const void* const, Machine>& entry : g_machines)
    {
        const Machine& m = entry.second;
        if (m.rotor < 0 || m.level < 0.05f) continue;
        const float x = m.place[0] - place[0], y = m.place[1] - place[1], z = m.place[2] - place[2];
        if (x * x + z * z < 30.0f * 30.0f && std::fabs(y) < 80.0f) return true;
    }
    return false;
}

} } }
#endif
