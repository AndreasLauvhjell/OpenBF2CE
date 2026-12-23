// [CHOSEN, not recovered] See HeatHazeSources.h. Built 2026-12-22 and run on one map, see docs/bf2ce/dx12-enhanced.md.
#ifdef BF2_IMAGE_RENDDX9
#include "HeatHazeSources.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"   // bf2gfx11::active()
#include "../RendDX9/RendDX9Base.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {
struct Source { float p[3]; float radius; float strength; double end; };
std::mutex g_lock;
std::vector<Source> g_sources;
const size_t kMaxSources = 32;
double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

void heatHazeAddSource(float x, float y, float z, float radius, float strength, float lifetime)
{
    if (!::bf2gfx11::enhanced::get().heatHaze.load(std::memory_order_relaxed) || !::bf2gfx11::active())   // DX11/DX12 only, like the shock wave
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    if (g_sources.size() >= kMaxSources)
        g_sources.erase(g_sources.begin());
    Source s = { { x, y, z }, radius, strength, now() + (lifetime > 0.0f ? lifetime : 0.05) };
    g_sources.push_back(s);
}

bool heatHazeActive()
{
    if (!::bf2gfx11::enhanced::get().heatHaze.load(std::memory_order_relaxed) || !::bf2gfx11::active())   // DX11/DX12 only, like the shock wave
        return false;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    // 0.1 s grace: the post stage asks "active?" at the start and again at the end of a frame; a source that dies in between must not flip the answer
    // (a frame that prepared the scene target must also finish it). Expired sources inside the grace are not drawn (heatHazeConstants skips them).
    g_sources.erase(std::remove_if(g_sources.begin(), g_sources.end(), [t](const Source& s) { return s.end < t - 0.1; }), g_sources.end());
    return !g_sources.empty();
}

int heatHazeConstants(HazeSourceGpu* out, int maxCount)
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
    for (const Source& s : g_sources) {
        if (count >= maxCount) break;
        if (s.end < t) continue;
        const float* m = vp->m;
        const float cx = s.p[0] * m[0] + s.p[1] * m[4] + s.p[2] * m[8]  + m[12];
        const float cy = s.p[0] * m[1] + s.p[1] * m[5] + s.p[2] * m[9]  + m[13];
        const float cw = s.p[0] * m[3] + s.p[1] * m[7] + s.p[2] * m[11] + m[15];
        if (cw <= 0.1f) continue;                                 // behind the camera
        const float nx = cx / cw, ny = cy / cw;
        if (nx < -1.3f || nx > 1.3f || ny < -1.3f || ny > 1.3f) continue;
        HazeSourceGpu g;
        g.x = nx * 0.5f + 0.5f;
        g.y = 0.5f - ny * 0.5f;                                   // uv origin top left
        // Projected radius: radius / distance, in screen heights, using the y scale of the projection (m[5]); the shader clamps it.
        g.radius = (std::min)(0.35f, std::fabs(s.radius * m[5] / cw) * 0.5f);
        g.strength = (std::min)(1.0f, (std::max)(0.0f, s.strength));
        out[count++] = g;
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
