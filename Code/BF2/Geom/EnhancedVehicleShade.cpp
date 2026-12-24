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
    bool        soldier;
    float       away;               // square of the distance to the camera, for the choice of the nearest
};

constexpr float kFar = 90.0f;               // metres to the camera: farther away than the effect of openbf2_bounce.fx reaches (85 m)
constexpr float kHigh = 12.0f;              // metres over the ground: from there on a helicopter takes 3 % of the sky or less
constexpr std::size_t kMost = 256;          // in one frame
constexpr float kSameSoldier = 0.3f;        // metres: the kit and the body of one soldier are two meshes with the same bones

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

void setUpright(Vehicle& v)
{
    v.side[0] = 1.0f; v.side[1] = v.side[2] = 0.0f;
    v.front[0] = v.front[1] = 0.0f; v.front[2] = 1.0f;
}

// The nearest `most` of the soldiers, or of the others, from `list`, as numbers for the shader.
std::size_t putNearest(std::vector<Vehicle>& list, bool soldiers, std::size_t most, const float (&camera)[3], float* out)
{
    const auto end = std::partition(list.begin(), list.end(), [soldiers](const Vehicle& v) { return v.soldier == soldiers && v.away < kFar * kFar; });
    const std::size_t count = (std::min)(static_cast<std::size_t>(end - list.begin()), most);
    std::partial_sort(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(count), end, [](const Vehicle& a, const Vehicle& b) { return a.away < b.away; });
    for (std::size_t i = 0; i < count; ++i)
    {
        const Vehicle& v = list[i];
        float* const o = out + i * 12;
        for (int k = 0; k < 3; ++k) { o[k] = v.middle[k] - camera[k]; o[4 + k] = v.side[k]; o[8 + k] = v.front[k]; }
        o[3] = v.half[0]; o[7] = v.half[1]; o[11] = soldiers ? -v.half[2] : v.half[2];
    }
    return count;
}

} // namespace

bool enhancedVehicleShadeOn() { return on(); }

void enhancedVehicleShadeFrame()
{
    const std::lock_guard<std::mutex> lock(g_mutex);
    g_complete.swap(g_now);
    g_now.clear();
}

void enhancedVehicleShadeNote(const void* mesh, const Mat4& body, const MeshBounds* box, float heightOverGround)
{
    if (!box || !on()) return;
    const float width = box->max.x - box->min.x, height = box->max.y - box->min.y, length = box->max.z - box->min.z;
    if (!(width > 1.0f && length > 1.5f && height > 0.7f && width * length > 2.5f) || width > 60.0f || length > 60.0f || height > 20.0f) return;      // weapons and boxes: too small.
    const float radius = 0.5f * std::sqrt(width * width + height * height + length * length);
    if (!(heightOverGround * (std::max)(radius, 2.0f) < kHigh)) return;

    Vehicle v;
    v.mesh = mesh;
    v.soldier = false;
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

void enhancedSoldierShadeNote(const void* mesh, const float* bones, unsigned int count)
{
    if (!on() || count < 8) return;         // a parachute, a bag, a soldier far away with a very simple mesh
    // The longest way through the body: from the bone that is farthest from the first one to the bone that is farthest from that.
    const auto farthest = [bones, count](const float* from) {
        const float* best = from;
        float most = 0.0f;
        for (unsigned int i = 0; i < count; ++i)
        {
            const float* const b = bones + i * 3;
            const float x = b[0] - from[0], y = b[1] - from[1], z = b[2] - from[2], square = x * x + y * y + z * z;
            if (square > most) { most = square; best = b; }
        }
        return best;
    };
    const float* const one = farthest(bones);
    const float* const two = farthest(one);
    float along[3] = { two[0] - one[0], two[1] - one[1], two[2] - one[2] };
    const float size = std::sqrt(along[0] * along[0] + along[1] * along[1] + along[2] * along[2]);
    if (!(size > 0.6f && size < 2.6f)) return;                                  // no soldier, or a broken pose
    for (float& c : along) c /= size;

    Vehicle v;
    v.mesh = mesh;
    v.soldier = true;
    v.away = 0.0f;
    setUpright(v);
    const bool lies = std::fabs(along[1]) < 0.6f;
    if (lies)
    {
        const float level = std::sqrt(along[0] * along[0] + along[2] * along[2]);
        for (int i = 0; i < 3; ++i) v.front[i] = along[i];
        v.side[0] = along[2] / level; v.side[2] = -along[0] / level;            // level, at a right angle to the body
    }
    // up = front x side, as in the shader
    const float up[3] = { v.front[1] * v.side[2] - v.front[2] * v.side[1], v.front[2] * v.side[0] - v.front[0] * v.side[2], v.front[0] * v.side[1] - v.front[1] * v.side[0] };
    const float* const axes[3] = { v.side, up, v.front };
    float middle[3];
    for (const int i : { 1, 0, 2 })         // the height first
    {
        float low = 1.0e30f, high = -1.0e30f;
        for (unsigned int k = 0; k < count; ++k)
        {
            if (!lies && i != 1 && bones[k * 3 + 1] > middle[1]) continue;       // standing: the place of the legs. Arms and weapon reach far to the front
            const float at = bones[k * 3] * axes[i][0] + bones[k * 3 + 1] * axes[i][1] + bones[k * 3 + 2] * axes[i][2];
            low = (std::min)(low, at);
            high = (std::max)(high, at);
        }
        middle[i] = 0.5f * (low + high);
        const float half = 0.5f * (high - low);
        if (i == 1) v.half[i] = lies ? (std::min)(half + 0.08f, 0.5f) : half + 0.12f;      // the bones end in the ankle and under the skull
        else if (i == 2 && lies) v.half[i] = half + 0.1f;
        else v.half[i] = (std::min)((std::max)(0.6f * half, 0.16f), 0.35f);     // legs fill only a part of the width
    }
    for (int i = 0; i < 3; ++i) v.middle[i] = middle[0] * axes[0][i] + middle[1] * axes[1][i] + middle[2] * axes[2][i];

    const std::lock_guard<std::mutex> lock(g_mutex);
    for (Vehicle& other : g_now)
    {
        if (!other.soldier) continue;
        const float x = other.middle[0] - v.middle[0], y = other.middle[1] - v.middle[1], z = other.middle[2] - v.middle[2];
        if (other.mesh != mesh && x * x + y * y + z * z > kSameSoldier * kSameSoldier) continue;
        if (v.half[1] + v.half[2] > other.half[1] + other.half[2]) other = v;
        return;
    }
    if (g_now.size() < kMost) g_now.push_back(v);
}

unsigned int enhancedVehicleShades(const float (&camera)[3], float (&out)[kVehicleShadeFloats])
{
    std::memset(out, 0, sizeof(out));
    if (!on()) return 0;
    static std::vector<Vehicle> list;       // draw thread only
    list.clear();
    {
        const std::lock_guard<std::mutex> lock(g_mutex);
        list = g_complete;
    }
    for (Vehicle& v : list)
    {
        const float d[3] = { v.middle[0] - camera[0], v.middle[1] - camera[1], v.middle[2] - camera[2] };
        v.away = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    }
    const std::size_t vehicles = putNearest(list, false, kNearVehicles, camera, out);
    return static_cast<unsigned int>(vehicles + putNearest(list, true, kNearSoldiers, camera, out + vehicles * 12));
}

} } }
#endif
