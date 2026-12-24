// [CHOSEN, not recovered] See EnhancedVehicleShade.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedVehicleShade.h"
#include "MeshTemplate.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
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
    float       parts[24];          // the slabs of a vehicle, as in enhancedVehicleShades
    float       away;               // square of the distance to the camera, for the choice of the nearest
};

constexpr float kFar = 90.0f;               // metres to the camera: farther away than the effect of openbf2_bounce.fx reaches (85 m)
constexpr float kHigh = 12.0f;              // metres over the ground: from there on a helicopter takes 3 % of the sky or less
constexpr std::size_t kMost = 256;          // in one frame
constexpr float kSameSoldier = 0.3f;        // metres: the kit and the body of one soldier are two meshes with the same bones

std::mutex           g_mutex;               // guards the two lists
std::vector<Vehicle> g_now, g_complete;

// The body of one mesh, cut across into slabs. In the space of the mesh.
struct Shape { Vec3 low, high; float parts[24]; };
std::mutex                             g_shapeMutex;    // guards g_shapes
std::unordered_map<const void*, Shape> g_shapes;        // by the address of the mesh, which is only compared. A new mesh at an old address writes its own shape before it is drawn

constexpr int kAcross = 24, kAlong = 48;                // cells of the grid that the body is looked at with, from below and from above

struct Row { float left, right, bottom, top; int cells; };

// Cuts the rows into kVehicleSlabs pieces that differ least from boxes, and puts them into shape.parts, in metres from the middle of its box.
void cutIntoSlabs(const Row (&rows)[kAlong], float cellWide, Shape& shape)
{
    struct Sum { double n, l, ll, r, rr, b, bb, t; } sums[kAlong + 1] = {};
    for (int i = 0; i < kAlong; ++i)
    {
        const Row& q = rows[i];
        const Sum& s = sums[i];
        sums[i + 1] = { s.n + 1.0, s.l + q.left, s.ll + q.left * q.left, s.r + q.right, s.rr + q.right * q.right, s.b + q.bottom, s.bb + q.bottom * q.bottom, s.t + q.top };
    }
    const auto cost = [&sums](int from, int to) {
        const Sum& a = sums[from];
        const Sum& b = sums[to];
        const double n = b.n - a.n, l = b.l - a.l, r = b.r - a.r, h = b.b - a.b;
        return (b.ll - a.ll - l * l / n) + (b.rr - a.rr - r * r / n) + 2.0 * (b.bb - a.bb - h * h / n);
    };
    int best[kVehicleSlabs + 1] = { 0, kAlong / 4, kAlong / 2, 3 * kAlong / 4, kAlong };
    double least = 1.0e30;
    for (int a = 1; a < kAlong - 2; ++a)
        for (int b = a + 1; b < kAlong - 1; ++b)
        {
            const double sofar = cost(0, a) + cost(a, b);
            if (sofar >= least) continue;
            for (int c = b + 1; c < kAlong; ++c)
            {
                const double all = sofar + cost(b, c) + cost(c, kAlong);
                if (all < least) { least = all; best[1] = a; best[2] = b; best[3] = c; }
            }
        }
    const float middle[3] = { 0.5f * (shape.low.x + shape.high.x), 0.5f * (shape.low.y + shape.high.y), 0.5f * (shape.low.z + shape.high.z) };
    const float cellLong = (shape.high.z - shape.low.z) / kAlong;
    std::memset(shape.parts, 0, sizeof(shape.parts));
    for (unsigned int k = 0; k < kVehicleSlabs; ++k)
    {
        const Sum& a = sums[best[k]];
        const Sum& b = sums[best[k + 1]];
        const float n = static_cast<float>(b.n - a.n);
        float* const o = shape.parts + k * 4;
        o[0] = static_cast<float>(b.l - a.l) / n - middle[0];
        o[1] = static_cast<float>(b.r - a.r) / n - middle[0];
        o[2] = static_cast<float>(b.b - a.b) / n - middle[1];
        o[3] = (std::max)(static_cast<float>(b.t - a.t) / n - middle[1], o[2] + 0.05f);
        int cells = 0;
        for (int i = best[k]; i < best[k + 1]; ++i) cells += rows[i].cells;
        shape.parts[20 + k] = (std::min)(static_cast<float>(cells) * cellWide / (std::max)((o[1] - o[0]) * n, 1.0e-3f), 1.0f);
        if (k > 0) shape.parts[16 + k - 1] = shape.low.z + cellLong * static_cast<float>(best[k]) - middle[2];
    }
}

// The slabs from the box alone, for a mesh whose triangles are not known: wings and the tail of a helicopter fill only a small part of the box. A tank, a lorry and a jeep fill theirs.
void slabsOfBox(const MeshBounds& box, Shape& shape)
{
    shape.low = box.min;
    shape.high = box.max;
    const float width = box.max.x - box.min.x, height = box.max.y - box.min.y, length = box.max.z - box.min.z;
    const float half = 0.5f * (width > 4.4f ? 4.4f + 0.35f * (width - 4.4f) : width);
    std::memset(shape.parts, 0, sizeof(shape.parts));
    for (unsigned int k = 0; k < kVehicleSlabs; ++k)
    {
        float* const o = shape.parts + k * 4;
        o[0] = -half; o[1] = half; o[2] = -0.5f * height + (std::min)(0.4f, 0.25f * height); o[3] = 0.5f * height;
        shape.parts[20 + k] = 1.0f;
        if (k > 0) shape.parts[16 + k - 1] = (0.25f * static_cast<float>(k) - 0.5f) * length;
    }
}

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
std::size_t putNearest(std::vector<Vehicle>& list, bool soldiers, std::size_t most, const float (&camera)[3], float* out, float* parts)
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
        if (parts) std::memcpy(parts + i * 24, v.parts, sizeof(v.parts));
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

void enhancedVehicleShadeRead(const void* kind, const std::vector<Vec3>& corners)
{
    if (corners.size() < 3) return;
    Shape shape;
    shape.low = shape.high = corners[0];
    for (const Vec3& p : corners)
    {
        shape.low.x = (std::min)(shape.low.x, p.x); shape.low.y = (std::min)(shape.low.y, p.y); shape.low.z = (std::min)(shape.low.z, p.z);
        shape.high.x = (std::max)(shape.high.x, p.x); shape.high.y = (std::max)(shape.high.y, p.y); shape.high.z = (std::max)(shape.high.z, p.z);
    }
    const float width = shape.high.x - shape.low.x, length = shape.high.z - shape.low.z;
    if (!(width > 1.0f && width < 60.0f && length > 1.5f && length < 60.0f)) return;
    const float cellWide = width / kAcross, cellLong = length / kAlong;
    // The lowest and the highest place of the body in each cell, at its middle.
    std::vector<float> bottom(kAcross * kAlong, 1.0e30f), top(kAcross * kAlong, -1.0e30f);
    for (std::size_t i = 0; i + 2 < corners.size(); i += 3)
    {
        const Vec3& a = corners[i];
        const Vec3& b = corners[i + 1];
        const Vec3& c = corners[i + 2];
        const float area = (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z);
        if (std::fabs(area) < 1.0e-7f) continue;                                 // upright
        const int x0 = (std::max)(static_cast<int>(std::ceil(((std::min)({ a.x, b.x, c.x }) - shape.low.x) / cellWide - 0.5f)), 0);
        const int x1 = (std::min)(static_cast<int>(std::floor(((std::max)({ a.x, b.x, c.x }) - shape.low.x) / cellWide - 0.5f)), kAcross - 1);
        const int z0 = (std::max)(static_cast<int>(std::ceil(((std::min)({ a.z, b.z, c.z }) - shape.low.z) / cellLong - 0.5f)), 0);
        const int z1 = (std::min)(static_cast<int>(std::floor(((std::max)({ a.z, b.z, c.z }) - shape.low.z) / cellLong - 0.5f)), kAlong - 1);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x)
            {
                const float px = shape.low.x + (static_cast<float>(x) + 0.5f) * cellWide - a.x, pz = shape.low.z + (static_cast<float>(z) + 0.5f) * cellLong - a.z;
                const float v = (px * (c.z - a.z) - (c.x - a.x) * pz) / area, w = ((b.x - a.x) * pz - px * (b.z - a.z)) / area;
                if (v < 0.0f || w < 0.0f || v + w > 1.0f) continue;
                const float y = a.y + v * (b.y - a.y) + w * (c.y - a.y);
                float& lowest = bottom[z * kAcross + x];
                float& highest = top[z * kAcross + x];
                lowest = (std::min)(lowest, y);
                highest = (std::max)(highest, y);
            }
    }
    Row rows[kAlong];
    int filled = 0;
    double allBottom = 0.0, allTop = 0.0;
    for (int z = 0; z < kAlong; ++z)
    {
        Row& row = rows[z];
        row = { 0.0f, 0.0f, 0.0f, 0.0f, 0 };
        int first = kAcross, last = -1;
        for (int x = 0; x < kAcross; ++x)
        {
            const float y = bottom[z * kAcross + x];
            if (y > 1.0e29f) continue;
            first = (std::min)(first, x);
            last = x;
            row.bottom += y;
            row.top += top[z * kAcross + x];
            ++row.cells;
        }
        if (row.cells == 0) continue;
        filled += row.cells;
        allBottom += row.bottom;
        allTop += row.top;
        row.bottom /= static_cast<float>(row.cells);
        row.top /= static_cast<float>(row.cells);
        row.left = shape.low.x + cellWide * static_cast<float>(first);
        row.right = shape.low.x + cellWide * static_cast<float>(last + 1);
    }
    if (filled < 12) return;                                                    // a frame or a pole
    for (Row& row : rows)                                                       // nothing there: no width, and no say in the height
        if (row.cells == 0)
            row = { 0.5f * (shape.low.x + shape.high.x), 0.5f * (shape.low.x + shape.high.x), static_cast<float>(allBottom / filled), static_cast<float>(allTop / filled), 0 };
    cutIntoSlabs(rows, cellWide, shape);
    const std::lock_guard<std::mutex> lock(g_shapeMutex);
    g_shapes[kind] = shape;
}

void enhancedVehicleShadeNote(const void* mesh, const void* kind, const Mat4& body, const MeshBounds* box, float heightOverGround, bool underRoof)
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
    Shape shape;
    {
        const std::lock_guard<std::mutex> lock(g_shapeMutex);
        const std::unordered_map<const void*, Shape>::const_iterator found = g_shapes.find(kind);
        if (found != g_shapes.end()) shape = found->second;
        else slabsOfBox(*box, shape);
    }
    const float x = 0.5f * (shape.low.x + shape.high.x), y = 0.5f * (shape.low.y + shape.high.y), z = 0.5f * (shape.low.z + shape.high.z);
    for (int i = 0; i < 3; ++i) v.middle[i] = body.m[12 + i] + x * body.m[i] + y * body.m[4 + i] + z * body.m[8 + i];
    v.half[0] = 0.5f * (shape.high.x - shape.low.x);
    v.half[1] = 0.5f * (shape.high.y - shape.low.y);
    v.half[2] = 0.5f * (shape.high.z - shape.low.z);
    std::memcpy(v.parts, shape.parts, sizeof(v.parts));
    v.parts[19] = underRoof ? 1.0f : 0.0f;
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

unsigned int enhancedVehicleShades(const float (&camera)[3], float (&out)[kVehicleShadeFloats], float (&parts)[kVehiclePartFloats])
{
    static_assert(kVehiclePartFloats == kNearVehicles * 24, "the 24 numbers of Vehicle::parts");
    std::memset(out, 0, sizeof(out));
    std::memset(parts, 0, sizeof(parts));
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
    const std::size_t vehicles = putNearest(list, false, kNearVehicles, camera, out, parts);
    return static_cast<unsigned int>(vehicles + putNearest(list, true, kNearSoldiers, camera, out + vehicles * 12, nullptr));
}

} } }
#endif
