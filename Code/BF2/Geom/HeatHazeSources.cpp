// [CHOSEN, not recovered] See HeatHazeSources.h. Docs: docs/bf2ce/dx12-enhanced.md.
#ifdef BF2_IMAGE_RENDDX9
#include "HeatHazeSources.h"
#include "EnhancedLens.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"
#include "../Platform/Gfx11/Switch.h"   // bf2gfx11::active()
#include "../RendDX9/RendDX9Base.h"
#include "../RendMisc/IRenderView.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <utility>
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
        if (strength <= 0.004f || (s.ownView && enhancedLensThread())) continue;            // the lens does not show the weapon that carries it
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


// ---- Shock waves of explosions ----
namespace {
struct Blast { float p[3]; float size; double start; float radius, damage; bool armour; };      // radius 0 = only the name of the effect is known, armour is that of a vehicle then. size = cube root of the charge: the wave of a charge 8 times as large is the same at twice the distance and time
std::vector<Blast> g_blasts;
const size_t kMostBlasts = 32;
const float kSound = 340.0f;
const float kGroundGain = 1.8f;                                                 // the ground sends the lower half back: the wave of nearly twice the charge
const float kAirBends = 0.00027f;                                               // refraction of air of the usual density (index less 1)
const float kShown = 24.0f;                                                     // [CHOSEN] times the real bend: a real one moves the picture by a pixel or less. The switch shockwaveStrength comes on top
const float kFaint = 0.02f;                                                     // the wave ends where its pressure is this part of that of the air
// [CHOSEN] Charge from the numbers of the game: that of a hand grenade (9 m; one kills a soldier 1.4 times over) stands for 0.5 kg (a real one has 0.18: too little to be seen), and the charge grows with the square of radius * damage.
// The radii in the game are much closer to each other than real charges, so a straight ratio would make all waves alike.
const float kGrenade = 9.0f * 143.0f, kGrenadeCharge = 0.5f, kLeastCharge = 0.01f, kMostCharge = 100.0f;     // less than kLeastCharge: rounds of automatic cannons, no wave
const double kTogether = 0.5;                                                   // seconds and metres in which an effect belongs to an explosion of the game
const float kBeside = 8.0f;
// [CHOSEN] Larger waves also bend more, and the shader lets them move the picture farther (openbf2_shockwave.fx, shockClear: keep both alike). 1 for a hand grenade.
float clearness(float size) { return (std::min)(2.0f, (std::max)(0.75f, std::pow(size, 0.6f))); }
const float kDustSeconds = 1.4f, kDustPressure = 0.08f;

// Pressure of the front above that of the air (1 = that of the air). z = metres / cube root of the charge. Fit of Kinney and Graham to measured charges of TNT.
float frontPressure(float z)
{
    const float a = z / 4.5f, b = z / 0.048f, c = z / 0.32f, d = z / 1.35f;
    return 808.0f * (1.0f + a * a) / std::sqrt((1.0f + b * b) * (1.0f + c * c) * (1.0f + d * d));
}
// Time at which the front is at z = kStepZ * i, for a charge of 1 kg.
const int kSteps = 512;
const float kStepZ = 0.1f;
struct Travel
{
    float seconds[kSteps];
    Travel()
    {
        double t = 0.0;
        for (int i = 0; i < kSteps; ++i)
        {
            seconds[i] = static_cast<float>(t);
            t += kStepZ / (kSound * std::sqrt(1.0 + 6.0 / 7.0 * frontPressure((static_cast<float>(i) + 0.5f) * kStepZ)));
        }
    }
};
const Travel g_travel;
float travelled(float seconds)                                                  // z after this time, for 1 kg
{
    const float* const end = g_travel.seconds + kSteps;
    const float* const next = std::upper_bound(g_travel.seconds, end, seconds);
    if (next == g_travel.seconds) return 0.0f;
    if (next == end) return kStepZ * (kSteps - 1) + (seconds - end[-1]) * kSound;
    const int i = static_cast<int>(next - g_travel.seconds) - 1;
    return kStepZ * (static_cast<float>(i) + (seconds - next[-1]) / (next[0] - next[-1]));
}
const float kEndZ = []() { float z = 1.0f; while (frontPressure(z) > kFaint) z += 0.25f; return z; }();
const float kDustZ = []() { float z = 1.0f; while (frontPressure(z) > kDustPressure) z += 0.25f; return z; }();
bool tooSmall(const Blast& b) { return b.size * b.size * b.size < kGroundGain * kLeastCharge; }
double blastLife(const Blast& b)
{
    if (tooSmall(b)) return kTogether;
    const float wave = g_travel.seconds[(std::min)(kSteps - 1, static_cast<int>(kEndZ / kStepZ))], dust = g_travel.seconds[(std::min)(kSteps - 1, static_cast<int>(kDustZ / kStepZ))];
    return (std::max)(static_cast<double>((std::max)(wave * b.size, dust * b.size + kDustSeconds)), kTogether);
}
}

namespace {
bool shockWanted() { return ::bf2gfx11::enhanced::get().shockwave.load(std::memory_order_relaxed) && ::bf2gfx11::active(); }
bool beside(const Blast& b, float x, float y, float z, double t, double seconds, float metres)
{
    const float dx = b.p[0] - x, dy = b.p[1] - y, dz = b.p[2] - z;
    return t - b.start < seconds && dx * dx + dy * dy + dz * dz < metres * metres;
}
void addBlast(const Blast& b)                                                   // under the lock
{
    if (g_blasts.size() >= kMostBlasts)
        g_blasts.erase(g_blasts.begin());
    g_blasts.push_back(b);
}
}

void shockwaveAddSource(float x, float y, float z, float kilograms, bool vehicle)
{
    if (!shockWanted() || !(kilograms > 0.0f))
        return;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    for (const Blast& b : g_blasts)                                             // the game gave its numbers already. The shell that destroys a vehicle does not stand for the vehicle
        if (b.radius > 0.0f && (b.armour || !vehicle) && beside(b, x, y, z, t, kTogether, kBeside)) return;
    const Blast b = { { x, y, z }, std::pow(kGroundGain * kilograms, 1.0f / 3.0f), t, 0.0f, 0.0f, vehicle };
    addBlast(b);
}

void shockwaveAddBlast(float x, float y, float z, float radius, float damage, bool armour)
{
    if (!shockWanted() || !(radius > 0.0f) || !(damage > 0.0f))
        return;
    const float part = radius * damage / kGrenade, kilograms = (std::min)(kMostCharge, kGrenadeCharge * part * part);
    std::lock_guard<std::mutex> guard(g_lock);
    static std::vector<std::pair<float, float> > told;                          // each pair of numbers once in the log
    if (told.size() < 64 && std::find(told.begin(), told.end(), std::make_pair(radius, damage)) == told.end())
    {
        told.push_back(std::make_pair(radius, damage));
        std::fprintf(stderr, "[enhanced fx] shock wave: %s, radius %.1f m, damage %.0f -> like %.2f kg%s\n", armour ? "vehicle or thing" : "weapon", radius, damage, kilograms, kilograms < kLeastCharge ? ", no wave" : "");
    }
    const double t = now();
    const float size = std::pow(kGroundGain * (std::max)(kilograms, 0.0001f), 1.0f / 3.0f);
    const Blast fresh = { { x, y, z }, size, t, radius, damage, armour };
    for (Blast& b : g_blasts)
        if (b.radius == radius && b.damage == damage && b.armour == armour && beside(b, x, y, z, t, 0.1, 0.5f)) return;      // the same one again
    for (Blast& b : g_blasts)                                                   // its effect came first: that wave gets the right size
        if (b.radius <= 0.0f && (armour || !b.armour) && beside(b, x, y, z, t, kTogether, kBeside))
        {
            b.size = size; b.radius = radius; b.damage = damage; b.armour = armour;
            return;
        }
    addBlast(fresh);                                                            // also a very small one: the effect of the same explosion finds it and makes no wave of its own
}

bool shockwaveActive()
{
    if (!shockWanted())
        return false;
    std::lock_guard<std::mutex> guard(g_lock);
    const double t = now();
    g_blasts.erase(std::remove_if(g_blasts.begin(), g_blasts.end(), [t](const Blast& b) { return t - b.start > blastLife(b) + 0.1; }), g_blasts.end());   // same 0.1 s grace as the haze
    return std::any_of(g_blasts.begin(), g_blasts.end(), [](const Blast& b) { return !tooSmall(b); });
}

int shockwaveConstants(ShockGpu& out)
{
    std::memset(&out, 0, sizeof(out));
    dx9rend::IRenderView* const view = dx9rend::rendererGetRenderView();
    if (!view) return 0;
    const Mat4* const world = view->getViewProjectionMatrixPtr();                // row-vector form: clip = [x y z 1] * M
    const Mat4* const projection = view->getProjectionMatrixPtr();
    if (!world || !projection || !(projection->m[0] > 0.0f) || !(projection->m[5] > 0.0f)) return 0;
    const float* const m = world->m;
    const float wide = 1.0f / projection->m[0], high = 1.0f / projection->m[5];
    out.right[0] = m[0] * wide; out.right[1] = m[1] * high; out.right[2] = m[3];
    out.up[0] = m[4] * wide;    out.up[1] = m[5] * high;    out.up[2] = m[7];
    struct Seen { float much; float ball[4], wave[4]; };
    std::vector<Seen> list;
    {
        std::lock_guard<std::mutex> guard(g_lock);
        const double t = now();
        for (const Blast& b : g_blasts)
        {
            const float age = static_cast<float>(t - b.start);
            if (age < 0.0f || age > blastLife(b) || tooSmall(b)) continue;
            Seen s;
            float clip[3];
            toClip(m, b.p, clip);
            s.ball[0] = clip[0] * wide; s.ball[1] = clip[1] * high; s.ball[2] = clip[2];
            const float z = (std::max)(travelled(age / b.size), 0.25f), radius = z * b.size;
            s.ball[3] = radius;
            const float over = frontPressure(z), ratio = (1.0f + 6.0f * (1.0f + over)) / (7.0f + over);           // density behind the front against that of the air
            s.wave[0] = kAirBends * kShown * clearness(b.size) * ::bf2gfx11::enhanced::get().shockwaveStrength.load(std::memory_order_relaxed) * (ratio - 1.0f) * (std::min)(1.0f, (std::max)(0.0f, (over - kFaint) / kFaint));
            s.wave[1] = (std::min)(0.6f * radius, 0.51f * std::sqrt(b.size * radius));                            // Sadovsky: the pressure lasts 1.5 ms * sqrt(size * radius)
            s.wave[2] = 0.06f + 0.01f * radius;
            const float away = std::sqrt(s.ball[0] * s.ball[0] + s.ball[1] * s.ball[1] + s.ball[2] * s.ball[2]);
            const float reach = (std::min)(radius, kDustZ * b.size);
            const float dusty = age < g_travel.seconds[static_cast<int>(kDustZ / kStepZ)] * b.size + kDustSeconds ? reach / (std::max)(away, reach) : 0.0f;
            s.wave[3] = dusty > 0.02f ? b.size : -b.size;
            // A ball wholly behind the camera, or too small and weak to move a pixel.
            const bool ahead = s.ball[2] + radius > 0.3f;
            const float bend = s.wave[0] * std::sqrt(2.0f * radius / s.wave[2]);                                  // at the edge, radians. A pixel is about 0.0008
            if (!ahead || bend < 0.0002f || radius < 0.002f * away) s.wave[0] = 0.0f;
            if (!ahead || !(s.wave[0] > 0.0f || s.wave[3] > 0.0f)) continue;
            s.much = (s.wave[0] > 0.0f ? bend * 1000.0f : 0.0f) * radius / (std::max)(away, radius) + 0.3f * dusty;
            list.push_back(s);
        }
    }
    std::sort(list.begin(), list.end(), [](const Seen& a, const Seen& b) { return a.much > b.much; });
    const int count = (std::min)(kShockBalls, static_cast<int>(list.size()));
    for (int i = 0; i < count; ++i)
    {
        std::memcpy(out.ball[i], list[i].ball, sizeof(out.ball[i]));
        std::memcpy(out.wave[i], list[i].wave, sizeof(out.wave[i]));
    }
    return count;
}

} } }
#endif
