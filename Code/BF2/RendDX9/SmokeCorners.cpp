// [CHOSEN, not recovered] See SmokeCorners.h.
#ifdef BF2_IMAGE_RENDDX9
#include "../../RendDX9Abi/D3dx9Sdk.h"
#include "SmokeCorners.h"
#include "PipScope.h"
#include "Texture.h"
#include "../Geom/ParticleSystem/ParticleSwitches.h"
#include "../Platform/Gfx11/d9/D9CoarseShading.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace dice { namespace hfe { namespace dx9rend {

namespace {

// A picture with at least kSides[i] pixels on a side uses shape i. It holds all mips in which the cell has at least kTexels[i] texels. The square shows 1 / sqrt(2) of the cell, so the smallest mip that
// such a picture can use has 0.7 * kSides[i] texels: there is room for a target that is half as large as the program believes.
constexpr unsigned int kKinds = 3;
constexpr float kSides[kKinds] = { 512.0f, 256.0f, 128.0f };
constexpr float kTexels[kKinds] = { 160.0f, 80.0f, 40.0f };
constexpr float kMargin = 1.25f;               // texels: the filter reaches one texel, and the offsets have only 15 bits
constexpr unsigned int kWork = 200000;         // texels for each frame, so that a new effect does not stop the picture

struct Key
{
    IDirect3DBaseTexture9* texture;
    short first[2], second[2];
    float range[2];
    bool operator==(const Key& o) const
    {
        return texture == o.texture && !std::memcmp(first, o.first, sizeof(first)) && !std::memcmp(second, o.second, sizeof(second)) && range[0] == o.range[0] && range[1] == o.range[1];
    }
};
struct KeyHash
{
    std::size_t operator()(const Key& k) const
    {
        unsigned int words[4];
        std::memcpy(words, k.first, 4); std::memcpy(words + 1, k.second, 4); std::memcpy(words + 2, k.range, 8);
        std::size_t h = reinterpret_cast<std::size_t>(k.texture) >> 4;
        for (const unsigned int w : words) h = (h ^ w) * 16777619u;
        return h ^ (h >> 15);
    }
};
struct Entry { bool known = false, useful = false; SmokeShape shapes[kKinds]; };

std::mutex g_mutex;                            // the particles can be recorded on another thread than the one that reads
std::unordered_map<Key, Entry, KeyHash> g_entries;      // each one holds a reference to its texture, so an address never stands for another texture
std::vector<Key> g_wanted;

struct Point { float x, y; };

// One mip in the memory of the computer.
struct Level
{
    const unsigned char* bits;
    int pitch, width, height;
    D3DFORMAT format;

    bool solid(int x, int y) const
    {
        if (format == D3DFMT_A8R8G8B8)
            return bits[y * pitch + x * 4 + 3] != 0;
        const unsigned char* const block = bits + (y >> 2) * pitch + (x >> 2) * 16;
        const int place = (y & 3) * 4 + (x & 3);
        if (format == D3DFMT_DXT2 || format == D3DFMT_DXT3)
            return (block[place >> 1] >> ((place & 1) * 4) & 15) != 0;
        const int a = block[0], b = block[1];
        if (a > b && b) return true;
        unsigned long long codes = 0;
        for (int i = 0; i < 6; ++i) codes |= static_cast<unsigned long long>(block[2 + i]) << (8 * i);
        const int code = static_cast<int>(codes >> (3 * place) & 7);
        if (code < 2) return (code ? b : a) != 0;
        if (a > b) return true;                                             // b is 0: the steps between are above it
        if (code >= 6) return code == 7;
        return (a | b) != 0;
    }
    // Also outside the texture, for both ways in which a sampler can go on there.
    bool solidAt(int x, int y) const
    {
        const int xs[2] = { (std::min)((std::max)(x, 0), width - 1), ((x % width) + width) % width };
        const int ys[2] = { (std::min)((std::max)(y, 0), height - 1), ((y % height) + height) % height };
        if (xs[0] == xs[1] && ys[0] == ys[1]) return solid(xs[0], ys[0]);
        return solid(xs[0], ys[0]) || solid(xs[1], ys[1]) || solid(xs[0], ys[1]) || solid(xs[1], ys[0]);
    }
};

// The corners of everything in one cell that is not empty, one line of texels after the other.
unsigned int collect(const Level& level, const short offset[2], const float range[2], std::vector<Point>& points)
{
    const float width = static_cast<float>(level.width), height = static_cast<float>(level.height);
    const float left = offset[0] / 32767.0f * width, top = offset[1] / 32767.0f * height;
    const float across = range[0] * width, down = range[1] * height;
    const int x0 = static_cast<int>(std::floor(left - kMargin)), x1 = static_cast<int>(std::ceil(left + across + kMargin));
    const int y0 = static_cast<int>(std::floor(top - kMargin)), y1 = static_cast<int>(std::ceil(top + down + kMargin));
    unsigned int work = 0;
    for (int y = y0; y < y1; ++y)
    {
        int a = x0, b = x1 - 1;
        while (a < x1 && !level.solidAt(a, y)) ++a;
        work += static_cast<unsigned int>(a - x0) + 1;
        if (a == x1) continue;
        while (!level.solidAt(b, y)) --b;
        work += static_cast<unsigned int>(x1 - b);
        const float u[2] = { (a + 0.5f - kMargin - left) * 2.0f / across - 1.0f, (b + 0.5f + kMargin - left) * 2.0f / across - 1.0f };
        const float v[2] = { (y + 0.5f - kMargin - top) * 2.0f / down - 1.0f, (y + 0.5f + kMargin - top) * 2.0f / down - 1.0f };
        for (int i = 0; i < 4; ++i) { const Point p = { u[i & 1], v[i >> 1] }; points.push_back(p); }
    }
    return work;
}

double turn(const Point& o, const Point& a, const Point& b) { return (double(a.x) - o.x) * (double(b.y) - o.y) - (double(a.y) - o.y) * (double(b.x) - o.x); }

// The convex hull, then the side whose loss adds the least is taken out until eight are left.
void surround(std::vector<Point>& points, SmokeShape& shape)
{
    shape.count = 0;
    if (points.empty())
        return;
    std::sort(points.begin(), points.end(), [](const Point& a, const Point& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    std::vector<Point> hull;
    for (int pass = 0; pass < 2; ++pass)
    {
        const std::size_t least = hull.size() + 1;
        for (const Point& p : points)
        {
            while (hull.size() > least && turn(hull[hull.size() - 2], hull.back(), p) <= 0.0) hull.pop_back();
            hull.push_back(p);
        }
        hull.pop_back();
        std::reverse(points.begin(), points.end());
    }
    while (hull.size() > 8)
    {
        const std::size_t n = hull.size();
        double best = 1.0e30;
        std::size_t at = n;
        Point corner = { 0.0f, 0.0f };
        for (std::size_t i = 0; i < n; ++i)    // without the side i, i + 1
        {
            const Point &before = hull[(i + n - 1) % n], &a = hull[i], &b = hull[(i + 1) % n], &after = hull[(i + 2) % n];
            const double ax = double(a.x) - before.x, ay = double(a.y) - before.y, bx = double(b.x) - after.x, by = double(b.y) - after.y;
            const double across = ax * by - ay * bx;
            if (across >= -1.0e-9) continue;   // the two sides beside it do not meet
            const double t = ((double(b.x) - a.x) * by - (double(b.y) - a.y) * bx) / across;
            if (!(t >= 0.0)) continue;
            const Point meet = { static_cast<float>(a.x + ax * t), static_cast<float>(a.y + ay * t) };
            const double more = std::fabs(turn(a, b, meet));
            if (more < best) { best = more; at = i; corner = meet; }
        }
        if (at == n) break;
        hull[at] = corner;
        hull.erase(hull.begin() + (at + 1) % n);
    }
    if (hull.size() > 8 || hull.size() < 3)
    {
        shape.count = 4;                       // as good as never: the whole cell
        for (int i = 0; i < 4; ++i) { shape.x[i] = i == 1 || i == 2 ? 2.0f : -2.0f; shape.y[i] = i > 1 ? 2.0f : -2.0f; }
        return;
    }
    shape.count = static_cast<unsigned int>(hull.size());
    for (unsigned int i = 0; i < shape.count; ++i) { shape.x[i] = hull[i].x; shape.y[i] = hull[i].y; }
}

bool readable(IDirect3DTexture9* texture, D3DSURFACE_DESC& about)
{
    return SUCCEEDED(texture->GetLevelDesc(0, &about)) && about.Pool != D3DPOOL_DEFAULT && !(about.Usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL | D3DUSAGE_DYNAMIC))
        && (about.Format == D3DFMT_A8R8G8B8 || about.Format == D3DFMT_DXT2 || about.Format == D3DFMT_DXT3 || about.Format == D3DFMT_DXT4 || about.Format == D3DFMT_DXT5);
}

// All shapes of one pair of cells. Returns how much it read.
unsigned int measure(const Key& key, Entry& entry)
{
    unsigned int work = 1000;
    IDirect3DTexture9* const texture = static_cast<IDirect3DTexture9*>(key.texture);
    D3DSURFACE_DESC about;
    if (!readable(texture, about))
        return work;
    std::vector<Point> points, copy;
    const unsigned int levels = texture->GetLevelCount();
    unsigned int level = 0;
    for (unsigned int kind = 0; kind < kKinds; ++kind)
    {
        for (; level < levels; ++level)
        {
            if (FAILED(texture->GetLevelDesc(level, &about)) || (level && (std::max)(about.Width * key.range[0], about.Height * key.range[1]) < kTexels[kind]))
                break;
            D3DLOCKED_RECT locked;
            if (FAILED(texture->LockRect(level, &locked, 0, D3DLOCK_READONLY)) || !locked.pBits)
                return work;
            const Level now = { static_cast<const unsigned char*>(locked.pBits), static_cast<int>(locked.Pitch), static_cast<int>(about.Width), static_cast<int>(about.Height), about.Format };
            work += collect(now, key.first, key.range, points);
            if (std::memcmp(key.first, key.second, sizeof(key.first)))
                work += collect(now, key.second, key.range, points);
            texture->UnlockRect(level);
        }
        copy = points;
        surround(copy, entry.shapes[kind]);
    }
    entry.useful = true;
    return work;
}

void letGo()
{
    for (auto& entry : g_entries) entry.first.texture->Release();
    g_entries.clear();
    g_wanted.clear();
}

} // anonymous namespace

void smokeCornersBeginFrame()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!geom::particles::corners().load(std::memory_order_relaxed))
    {
        letGo();
        return;
    }
    for (unsigned int work = 0; !g_wanted.empty() && work < kWork; g_wanted.pop_back())
    {
        Entry& entry = g_entries[g_wanted.back()];
        work += measure(g_wanted.back(), entry);
        entry.known = true;
    }
}

void smokeCornersRelease()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    letGo();
}

bool smokeCornersFind(const EngineTexture* texture, const short first[2], const short second[2], const float range[2], float pixels, SmokeShape& shape)
{
    if (::bf2d9::coarseShading().load(std::memory_order_relaxed) || ::bf2d9::coarseSmoke().load(std::memory_order_relaxed) || pipScopeInLens())
        pixels *= 0.25f;                       // smaller mips: one colour for up to 4 x 4 pixels, or the picture of a lens, which is smaller than the screen
    unsigned int kind = 0;
    while (kind < kKinds && !(pixels >= kSides[kind])) ++kind;
    if (kind == kKinds || !texture || !texture->baseTexture || texture->resourceType != D3DRTYPE_TEXTURE || !(range[0] > 0.0f) || !(range[1] > 0.0f))
        return false;
    Key key;
    key.texture = texture->baseTexture;
    std::memcpy(key.first, first, sizeof(key.first));
    std::memcpy(key.second, second, sizeof(key.second));
    std::memcpy(key.range, range, sizeof(key.range));
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto found = g_entries.find(key);
    if (found == g_entries.end())
    {
        key.texture->AddRef();
        g_entries[key];
        g_wanted.push_back(key);
        return false;
    }
    if (!found->second.known || !found->second.useful)
        return false;
    shape = found->second.shapes[kind];
    return true;
}

} } } // namespace dice::hfe::dx9rend
#endif
