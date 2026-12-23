// [CHOSEN, not recovered] See EnhancedVehicleShade.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedVehicleShade.h"
#include "MeshTemplate.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {

struct Vehicle
{
    const void* mesh;               // only to compare, never read
    float       middle[3];          // of the box, in the world
    float       side[3], front[3];  // directions, length 1
    float       half[3];            // half width, half height, half length in metres
    float       away;               // square of the distance to the camera, for the choice of the nearest
};

constexpr float kFar = 90.0f;               // metres to the camera: farther away than the effect of openbf2_bounce.fx reaches (85 m)
constexpr float kHigh = 8.0f;               // metres over the ground: from there on a vehicle takes no light worth to count
constexpr std::size_t kMost = 256;          // in one frame

std::mutex           g_mutex;               // guards the two lists
std::vector<Vehicle> g_now, g_complete;

bool on() { return ::bf2gfx11::enhanced::get().vehicleShade.load(std::memory_order_relaxed) > 0.0f; }

bool unit(const float* row, float (&out)[3])
{
    const float size = std::sqrt(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
    if (!(size > 0.5f && size < 2.0f)) return false;
    for (int i = 0; i < 3; ++i) out[i] = row[i] / size;
    return true;
}

} // namespace

void enhancedVehicleShadeFrame()
{
    const std::lock_guard<std::mutex> lock(g_mutex);
    g_complete.swap(g_now);
    g_now.clear();
}

void enhancedVehicleShadeNote(const void* mesh, const Mat4& body, const MeshBounds* box, float heightOverGround)
{
    if (!box || !on() || !(heightOverGround < kHigh)) return;
    const float width = box->max.x - box->min.x, height = box->max.y - box->min.y, length = box->max.z - box->min.z;
    if (!(width > 1.0f && length > 1.5f && height > 0.7f && width * length > 2.5f) || width > 60.0f || length > 60.0f || height > 20.0f) return;      // weapons and boxes: too small.

    Vehicle v;
    v.mesh = mesh;
    float up[3];
    if (!unit(&body.m[0], v.side) || !unit(&body.m[4], up) || !unit(&body.m[8], v.front) || up[1] < 0.5f) return;        // it lies on its side or on its roof: the box says little then
    const float x = 0.5f * (box->min.x + box->max.x), y = 0.5f * (box->min.y + box->max.y), z = 0.5f * (box->min.z + box->max.z);
    for (int i = 0; i < 3; ++i) v.middle[i] = body.m[12 + i] + x * body.m[i] + y * body.m[4 + i] + z * body.m[8 + i];
    // Wings and the tail of a helicopter fill only a small part of the box. A tank, a lorry and a jeep fill theirs: up to 4.4 m wide and 9 m long nothing changes.
    v.half[0] = 0.5f * (width > 4.4f ? 4.4f + 0.35f * (width - 4.4f) : width);
    v.half[1] = 0.5f * height;
    v.half[2] = 0.5f * (length > 9.0f ? 9.0f + 0.35f * (length - 9.0f) : length);
    v.away = 0.0f;

    const std::lock_guard<std::mutex> lock(g_mutex);
    if (g_now.size() >= kMost) return;
    for (const Vehicle& other : g_now) if (other.mesh == mesh) return;
    g_now.push_back(v);
}

unsigned int enhancedVehicleShades(const float (&camera)[3], float (&out)[kVehicleShadeFloats])
{
    std::memset(out, 0, sizeof(out));
    if (!on()) return 0;
    static std::vector<Vehicle> near8;      // draw thread only
    near8.clear();
    {
        const std::lock_guard<std::mutex> lock(g_mutex);
        near8 = g_complete;
    }
    for (Vehicle& v : near8)
    {
        const float d[3] = { v.middle[0] - camera[0], v.middle[1] - camera[1], v.middle[2] - camera[2] };
        v.away = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    }
    near8.erase(std::remove_if(near8.begin(), near8.end(), [](const Vehicle& v) { return !(v.away < kFar * kFar); }), near8.end());
    const std::size_t count = (std::min)(near8.size(), static_cast<std::size_t>(kVehicleShades));
    std::partial_sort(near8.begin(), near8.begin() + static_cast<std::ptrdiff_t>(count), near8.end(), [](const Vehicle& a, const Vehicle& b) { return a.away < b.away; });
    for (std::size_t i = 0; i < count; ++i)
    {
        const Vehicle& v = near8[i];
        float* const o = out + i * 12;
        for (int k = 0; k < 3; ++k) { o[k] = v.middle[k] - camera[k]; o[4 + k] = v.side[k]; o[8 + k] = v.front[k]; }
        o[3] = v.half[0]; o[7] = v.half[1]; o[11] = v.half[2];
    }
    return static_cast<unsigned int>(count);
}

} } }
#endif
