// [CHOSEN, not recovered] See HeatHazeSources.h. Docs: docs/bf2ce/dx12-enhanced.md.
#ifdef BF2_IMAGE_RENDDX9
#include "HeatHazeSources.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"   // bf2gfx11::active()
#include "../RendDX9/RendDX9Base.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {
struct Source
{
    int    kind;                             // 0 = lives for some seconds
    unsigned long long key;
    float  from[3], to[3];
    float  radius[2];
    float  strength;                         // that it should have
    float  level;                            // 0..1: grows and fades softly
    double start, end;                       // kind 0
    double seen;                             // the others: when it was set last
    bool   ownView;
};
std::mutex g_lock;
std::vector<Source> g_sources;
const size_t kMaxTimed = 32, kMaxKeyed = 96;
// [CHOSEN]
const double kGone = 0.15;                   // seconds without a new value: the source fades out from here
const float  kFadeIn = 5.0f, kFadeOut = 2.5f;          // of `level`, per second
const float  kRise = 1.2f;                   // metres per second that the hot air of an explosion rises

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool wanted()
{
    return ::bf2gfx11::enhanced::get().heatHaze.load(std::memory_order_relaxed) && ::bf2gfx11::active();       // DX11/DX12 only, like the shock wave
}

// One end of a source: x, y in clip space and w.
void toClip(const float* m, const float* p, float* c)
{
    c[0] = p[0] * m[0] + p[1] * m[4] + p[2] * m[8] + m[12];
    c[1] = p[0] * m[1] + p[1] * m[5] + p[2] * m[9] + m[13];
    c[2] = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
}
}

void heatHazeAddSource(float x, float y, float z, float radius, float strength, float lifetime)
{
    if (!wanted())
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    size_t timed = 0, oldest = g_sources.size();
    for (size_t i = 0; i < g_sources.size(); ++i)
        if (g_sources[i].kind == 0) { ++timed; if (oldest == g_sources.size()) oldest = i; }
    if (timed >= kMaxTimed)
        g_sources.erase(g_sources.begin() + static_cast<std::ptrdiff_t>(oldest));
    const double t = now();
    const Source s = { 0, 0u, { x, y, z }, { x, y, z }, { radius, radius }, strength, 0.0f, t, t + (std::max)(lifetime, 0.05f), t, false };
    g_sources.push_back(s);
}

void heatHazeSetSource(HazeKind kind, unsigned long long key, const float from[3], const float to[3], float radiusFrom, float radiusTo, float strength, bool ownView)
{
    if (!wanted())
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    Source* s = 0;
    size_t keyed = 0;
    for (Source& o : g_sources)
        if (o.kind != 0) { ++keyed; if (o.kind == kind && o.key == key) s = &o; }
    const double t = now();
    if (!s)
    {
        if (keyed >= kMaxKeyed || strength <= 0.0f)
            return;
        const Source fresh = { kind, key, {}, {}, {}, 0.0f, 0.0f, t, t, t, ownView };
        g_sources.push_back(fresh);
        s = &g_sources.back();
    }
    if (s->ownView != ownView) s->level = 0.0f;          // the place in one view does not fit the other
    for (int i = 0; i < 3; ++i) { s->from[i] = from[i]; s->to[i] = to[i]; }
    s->radius[0] = radiusFrom; s->radius[1] = radiusTo;
    s->strength = strength;
    s->ownView = ownView;
    s->seen = t;
}

bool heatHazeActive()
{
    std::lock_guard<std::mutex> guard(g_lock);
    if (!wanted())
    {
        g_sources.clear();
        return false;
    }
    const double t = now();
    // 0.1 s grace: the post stage asks "active?" at the start and again at the end of a frame; a source that dies in between must not flip the answer
    // (a frame that prepared the scene target must also finish it). Such a source has the strength 0 by then.
    g_sources.erase(std::remove_if(g_sources.begin(), g_sources.end(), [t](const Source& s)
    {
        return s.kind == 0 ? s.end < t - 0.1 : t - s.seen > kGone + 1.0 / kFadeOut + 0.1;
    }), g_sources.end());
    return !g_sources.empty();
}

int heatHazeConstants(HazeGpu& out, const float* handView, float handScale)
{
    std::memset(&out, 0, sizeof(out));
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (!view) return 0;
    const Mat4* const world = view->getViewProjectionMatrixPtr();                // row-vector form: clip = [x y z 1] * M
    const Mat4* const projection = view->getProjectionMatrixPtr();
    const float* const port = view->getViewport();
    if (!world || !projection || !port || port[2] <= 0.0f || port[3] <= 0.0f) return 0;
    const float aspect = port[2] / port[3];
    static double last = 0.0;                                                   // under the lock
    struct Seen { float size; float from[4], to[4]; float strength; float phase; };
    std::vector<Seen> list;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    const float step = static_cast<float>((std::min)(t - last, 0.1));
    last = t;
    for (Source& s : g_sources)
    {
        float strength = s.strength;
        float from[3] = { s.from[0], s.from[1], s.from[2] }, to[3] = { s.to[0], s.to[1], s.to[2] };
        if (s.kind == 0)
        {
            if (s.end < t) continue;
            const float age = static_cast<float>(t - s.start), part = static_cast<float>((t - s.start) / (s.end - s.start));
            strength *= (std::min)(1.0f, age / 0.15f) * (std::min)(1.0f, 2.0f * (1.0f - part));                    // grows quickly, fades in the second half of its life
            from[1] += kRise * age; to[1] = from[1] + 0.5f * s.radius[1];
        }
        else
        {
            const float target = t - s.seen > kGone ? 0.0f : 1.0f;
            s.level += target > s.level ? (std::min)(target - s.level, kFadeIn * step) : -(std::min)(s.level - target, kFadeOut * step);
            strength *= s.level;
        }
        if (strength <= 0.004f) continue;
        const bool inHands = s.ownView && handView && handScale > 0.0f;
        const float* const m = inHands ? handView : world->m;
        const float scale = 0.5f * (inHands ? handScale : projection->m[5]);     // radius / distance * scale = heights of the picture
        const float nearest = s.ownView ? 0.05f : 0.3f;
        float a[3], b[3];
        toClip(m, from, a);
        toClip(m, to, b);
        if (a[2] < nearest && b[2] < nearest) continue;                         // behind the camera
        float radius[2] = { s.radius[0], s.radius[1] };
        float* const low = a[2] < nearest ? a : b;                              // cut the end that is behind the camera
        if (low[2] < nearest)
        {
            const float* const high = low == a ? b : a;
            const int l = low == a ? 0 : 1;
            const float k = (nearest - low[2]) / (high[2] - low[2]);
            for (int i = 0; i < 3; ++i) low[i] += (high[i] - low[i]) * k;
            radius[l] += (radius[1 - l] - radius[l]) * k;
        }
        Seen g;
        const float limit = s.ownView ? 0.12f : 0.35f;
        const float* const ends[2] = { a, b };
        float* const places[2] = { g.from, g.to };
        for (int e = 0; e < 2; ++e)
        {
            places[e][0] = 0.5f + 0.5f * ends[e][0] / ends[e][2];
            places[e][1] = 0.5f - 0.5f * ends[e][1] / ends[e][2];               // the origin is at the top left
            places[e][2] = (std::min)(limit, radius[e] * scale / ends[e][2]);
            places[e][3] = s.ownView ? -1.0f : ends[e][2];
        }
        const float rx = (std::max)(g.from[2], g.to[2]) / aspect, ry = rx * aspect;
        if ((std::max)(g.from[0], g.to[0]) + rx < 0.0f || (std::min)(g.from[0], g.to[0]) - rx > 1.0f
            || (std::max)(g.from[1], g.to[1]) + ry < 0.0f || (std::min)(g.from[1], g.to[1]) - ry > 1.0f)
            continue;                                                           // beside the picture
        if (!s.ownView) strength *= (std::min)(1.0f, ((std::min)(a[2], b[2]) - 0.3f) / 1.5f);                      // the camera stands in it: not the whole picture
        const float x = (g.to[0] - g.from[0]) * aspect, y = g.to[1] - g.from[1];
        g.size = (g.from[2] + g.to[2] + std::sqrt(x * x + y * y)) * strength;
        if (!(g.size > 0.0005f)) continue;                                      // less than a pixel
        g.strength = (std::min)(1.0f, strength);
        g.phase = static_cast<float>((s.key / 16u + static_cast<unsigned long long>(s.kind) * 97u + static_cast<unsigned long long>(s.start * 10.0)) % 628u) * 0.01f;
        list.push_back(g);
    }
    std::sort(list.begin(), list.end(), [](const Seen& a, const Seen& b) { return a.size > b.size; });
    const int count = (std::min)(kHazeSources, static_cast<int>(list.size()));
    const float next = static_cast<int>(list.size()) > kHazeSources ? list[kHazeSources].size : 0.0f;       // the ones that are hardly larger than the first one left out are weak: no jump when they change places
    for (int i = 0; i < count; ++i)
    {
        std::memcpy(out.from[i], list[i].from, sizeof(out.from[i]));
        std::memcpy(out.to[i], list[i].to, sizeof(out.to[i]));
        out.power[i][0] = list[i].strength * (std::min)(1.0f, 4.0f * (1.0f - next / list[i].size));
        out.power[i][1] = list[i].phase;
    }
    return count;
}


// ---- Shock wave rings ----
namespace {
struct Ring { float p[3]; float maxRadius; float speed; float strength; double start; };
std::vector<Ring> g_rings;
const size_t kMaxRings = 8;
inline double ringLife(const Ring& r) { return double(r.maxRadius) / (std::max)(double(r.speed), 1.0); }
}

void shockwaveAddSource(float x, float y, float z, float maxRadius, float speed, float strength)
{
    if (!::bf2gfx11::enhanced::get().shockwave.load(std::memory_order_relaxed) || !::bf2gfx11::active())
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_rings.size() >= kMaxRings)
        g_rings.erase(g_rings.begin());
    Ring r = { { x, y, z }, maxRadius, speed, strength, now() };
    g_rings.push_back(r);
}

bool shockwaveActive()
{
    if (!::bf2gfx11::enhanced::get().shockwave.load(std::memory_order_relaxed) || !::bf2gfx11::active())
        return false;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    g_rings.erase(std::remove_if(g_rings.begin(), g_rings.end(), [t](const Ring& r) { return t - r.start > ringLife(r) + 0.1; }), g_rings.end());   // same 0.1 s grace as the haze
    return !g_rings.empty();
}

int shockwaveConstants(ShockRingGpu* out, int maxCount)
{
    auto* const view = dx9rend::rendererGetRenderView();
    if (!view || !out || maxCount <= 0) return 0;
    const Mat4* const vp = view->getViewProjectionMatrixPtr();   // row-vector form: clip = [x y z 1] * M
    if (!vp) return 0;
    const float* const port = view->getViewport();
    if (!port || port[3] <= 0.0f) return 0;
    int count = 0;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    for (const Ring& r : g_rings) {
        if (count >= maxCount) break;
        const double age = t - r.start, life = ringLife(r);
        if (age < 0.0 || age > life) continue;
        const float* m = vp->m;
        const float cx = r.p[0] * m[0] + r.p[1] * m[4] + r.p[2] * m[8]  + m[12];
        const float cy = r.p[0] * m[1] + r.p[1] * m[5] + r.p[2] * m[9]  + m[13];
        const float cw = r.p[0] * m[3] + r.p[1] * m[7] + r.p[2] * m[11] + m[15];
        if (cw <= 0.1f) continue;                                 // behind the camera
        const float nx = cx / cw, ny = cy / cw;
        if (nx < -1.6f || nx > 1.6f || ny < -1.6f || ny > 1.6f) continue;
        const float worldRadius = float(age) * r.speed;
        const float u = float(age / life);                        // 0..1
        ShockRingGpu g;
        g.x = nx * 0.5f + 0.5f;
        g.y = 0.5f - ny * 0.5f;
        g.radius = (std::min)(1.2f, std::fabs(worldRadius * m[5] / cw) * 0.5f);   // screen heights, same projection as the haze
        g.halfThickness = (std::max)(0.008f, g.radius * 0.12f);
        const float fadeIn = (std::min)(1.0f, float(age) / 0.04f), fadeOut = (1.0f - u) * (1.0f - u);
        g.strength = (std::min)(1.0f, (std::max)(0.0f, r.strength * fadeIn * fadeOut));
        if (g.strength <= 0.001f) continue;
        out[count++] = g;
    }
    return count;
}

} } }
#endif
