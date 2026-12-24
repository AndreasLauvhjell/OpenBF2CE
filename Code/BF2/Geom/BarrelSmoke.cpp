// [CHOSEN, not recovered] See BarrelSmoke.h.
#ifdef BF2_IMAGE_RENDDX9
#include "BarrelSmoke.h"
#include "../Core/EnhancedFxEvents.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {
// [CHOSEN] numbers of a thin line of warm smoke in still air.
const double kLife = 1.5;                    // seconds that a part of the line lives
const double kStep = kLife / (kBarrelPoints - 2);      // seconds between two parts
const double kLongest = 6.0;                 // seconds that a barrel smokes after it was too hot
const float  kRise = 0.42f;                  // metres per second
const float  kThin = 0.006f, kWiden = 0.045f;          // radius in metres at the muzzle, and what it grows per second
const size_t kMostBarrels = 32;

struct Puff { float pos[3]; double born; float strength; };
struct Barrel
{
    unsigned long long key;
    float  pos[3];
    float  heat;
    bool   ownView;                          // the weapon in the hands of the player
    double overheated, seen;                 // seconds; overheated < 0: not since it cooled down
    std::vector<Puff> puffs;                 // the newest one last
};
std::vector<Barrel> g_barrels;               // draw thread only

double nowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
float strengthNow(const Barrel& b, double now)
{
    if (b.overheated < 0.0 || now - b.seen > 0.25) return 0.0f;        // not hot, or stowed or gone
    const float left = static_cast<float>(1.0 - (now - b.overheated) / kLongest);
    return left > 0.0f ? left * (std::min)(1.0f, (std::max)(0.0f, b.heat * 2.0f)) : 0.0f;
}

struct Seen { float x, y, w; };
Seen project(const float* m, const float* p)
{
    Seen s;
    const float x = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12], y = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
    s.w = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
    const float d = s.w > 0.02f ? s.w : 0.02f;
    s.x = 0.5f + 0.5f * x / d;
    s.y = 0.5f - 0.5f * y / d;
    return s;
}
} // namespace

void barrelSmokePump()
{
    namespace P = ::dice::hfe::enhancedfx;
    const bool wanted = ::bf2gfx11::active() && ::bf2gfx11::enhanced::get().barrelSmoke.load(std::memory_order_relaxed) > 0.0f;
    static bool was = false;
    if (!wanted && !was) return;
    was = wanted;
    P::wantBarrels(wanted);
    const double now = nowSeconds();
    P::drainBarrels([now](const P::Ring::Barrel& note)               // the first frame after "off" still empties the table
    {
        Barrel* barrel = 0;
        for (Barrel& b : g_barrels) if (b.key == note.key) barrel = &b;
        if (!barrel)
        {
            if (g_barrels.size() >= kMostBarrels)
                g_barrels.erase(std::min_element(g_barrels.begin(), g_barrels.end(), [](const Barrel& a, const Barrel& b) { return a.seen < b.seen; }));
            g_barrels.push_back(Barrel());
            barrel = &g_barrels.back();
            barrel->key = note.key;
            barrel->overheated = -1.0;
        }
        for (int i = 0; i < 3; ++i) barrel->pos[i] = note.pos[i];
        barrel->heat = note.heat;
        if (barrel->ownView != note.ownView) barrel->puffs.clear();     // the smoke of one view does not fit the other
        barrel->ownView = note.ownView;
        barrel->seen = now;
        if (note.overheated) barrel->overheated = now;
    });
    for (Barrel& b : g_barrels)
    {
        b.puffs.erase(std::remove_if(b.puffs.begin(), b.puffs.end(), [now](const Puff& p) { return now - p.born > kLife; }), b.puffs.end());
        const float strength = strengthNow(b, now);
        if (strength > 0.0f && (b.puffs.empty() || now - b.puffs.back().born >= kStep))
        {
            Puff p = { { b.pos[0], b.pos[1], b.pos[2] }, now, strength };
            b.puffs.push_back(p);
        }
    }
    g_barrels.erase(std::remove_if(g_barrels.begin(), g_barrels.end(), [now](const Barrel& b) { return b.puffs.empty() && now - b.seen > 1.0; }), g_barrels.end());
    if (!wanted) g_barrels.clear();
}

bool barrelSmokeConstants(const float* worldView, const float* handView, float worldTangent, float handTangent, BarrelSmokeGpu& out)
{
    const double now = nowSeconds();
    struct Near { float distance; const Barrel* barrel; };
    std::vector<Near> list;
    for (const Barrel& b : g_barrels)
    {
        if (b.puffs.empty()) continue;
        const float w = project(b.ownView && handView ? handView : worldView, b.puffs.back().pos).w;
        if (w > 0.05f && w < 60.0f) { const Near n = { w, &b }; list.push_back(n); }
    }
    std::sort(list.begin(), list.end(), [](const Near& a, const Near& b) { return a.distance < b.distance; });
    bool any = false;
    for (int i = 0; i < kBarrelSmokes; ++i)
    {
        float* const bound = out.bounds[i];
        bound[0] = bound[1] = 2.0f; bound[2] = bound[3] = -1.0f;
        for (int k = 0; k < kBarrelPoints; ++k)
            for (int c = 0; c < 4; ++c) out.points[i * kBarrelPoints + k][c] = out.strength[i * kBarrelPoints + k][c] = 0.0f;
        if (static_cast<size_t>(i) >= list.size()) continue;
        const Barrel& b = *list[i].barrel;
        const bool inHands = b.ownView && handView;
        const float tangent = inHands ? handTangent : worldTangent;
        const float own = static_cast<float>(b.key / 16u % 628u) * 0.01f;
        // The first point is the muzzle itself while it smokes, then the parts from new to old. Points that are left over repeat the last one.
        const float strength = strengthNow(b, now);
        const int extra = strength > 0.0f ? 1 : 0;
        const int count = (std::min)(kBarrelPoints, static_cast<int>(b.puffs.size()) + extra);
        for (int k = 0; k < kBarrelPoints; ++k)
        {
            const int at = (std::min)(k, count - 1);
            Puff p;
            if (extra && at == 0) { for (int c = 0; c < 3; ++c) p.pos[c] = b.pos[c]; p.born = now; p.strength = strength; }
            else p = b.puffs[b.puffs.size() - 1u - static_cast<size_t>(at - extra)];
            const float age = static_cast<float>(now - p.born);
            const float sway = 0.035f * age * age;                      // straight at first, then it swings
            const float turn = static_cast<float>(std::fmod(p.born * 2.3, 6.2831853)) + own;
            p.pos[0] += sway * std::sin(turn);
            p.pos[1] += kRise * age;
            p.pos[2] += sway * std::cos(turn * 2.0f);
            const Seen s = project(inHands ? handView : worldView, p.pos);
            const float radius = (kThin + kWiden * age) / ((std::max)(s.w, 0.05f) * tangent * 2.0f);
            float* const point = out.points[i * kBarrelPoints + k];
            point[0] = s.x; point[1] = s.y; point[2] = radius;
            point[3] = inHands ? -1.0f : s.w;
            const float old = static_cast<float>((std::min)(1.0, age / kLife));
            out.strength[i * kBarrelPoints + k][0] = s.w > 0.05f ? p.strength * (1.0f - old) * (std::min)(1.0f, 0.35f + age * 4.0f) : 0.0f;
            bound[0] = (std::min)(bound[0], s.x - 2.5f * radius); bound[1] = (std::min)(bound[1], s.y - 2.5f * radius);
            bound[2] = (std::max)(bound[2], s.x + 2.5f * radius); bound[3] = (std::max)(bound[3], s.y + 2.5f * radius);
        }
        any = any || (bound[2] > 0.0f && bound[3] > 0.0f && bound[0] < 1.0f && bound[1] < 1.0f);
    }
    return any;
}

} } }
#endif
