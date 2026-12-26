// [CHOSEN, not recovered] See BulletWakes.h.
#ifdef BF2_IMAGE_RENDDX9
#include "BulletWakes.h"
#include "../Core/EnhancedFxEvents.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {
const double kLife = 0.35;                          // seconds that the trail is drawn: then the warm air is spread out and too weak to see
const float  kAges[kWakePoints] = { 0.0f, 0.004f, 0.012f, 0.025f, 0.045f, 0.075f, 0.12f, 0.18f, 0.26f, 0.35f };
const float  kSound = 343.0f;                       // metres per second: a slower round leaves no trail that shows
const float  kNearest = 10.0f, kFull = 15.0f;        // metres from the eye: where the trail begins, and how much further on it is full
const size_t kMostWakes = 24;

struct Place { float pos[3]; double when; float metres; };      // metres: on the path from the muzzle
struct Wake
{
    unsigned long long key;
    float  start[3], speed, calibre;
    double step;                                    // seconds between the last two steps of the simulation: the picture is one step behind, as with everything that moves
    std::vector<Place> places;                      // the newest one last
};
std::vector<Wake> g_wakes;                          // draw thread only

double nowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

Place placeAt(const Wake& w, double when)
{
    size_t i = 0;
    while (i + 1 < w.places.size() && w.places[i + 1].when < when) ++i;
    const Place& a = w.places[i];
    if (i + 1 >= w.places.size() || when <= a.when) return a;
    const Place& b = w.places[i + 1];
    const float part = (std::min)(static_cast<float>((when - a.when) / (std::max)(b.when - a.when, 1e-6)), 1.0f);
    Place p;
    for (int c = 0; c < 3; ++c) p.pos[c] = a.pos[c] + (b.pos[c] - a.pos[c]) * part;
    p.metres = a.metres + (b.metres - a.metres) * part;
    p.when = when;
    return p;
}
} // namespace

void bulletWakesPump(bool wanted)
{
    namespace P = ::dice::hfe::enhancedfx;
    static bool was = false;
    if (!wanted && !was) return;
    was = wanted;
    P::wantBullets(wanted);
    const double now = nowSeconds();
    P::drainBullets([now](const P::Ring::Bullet& note)          // the first frame after "off" still empties the table
    {
        Wake* wake = 0;
        for (Wake& w : g_wakes)                                 // the game uses the memory of a round again: the same round has the same start too
            if (w.key == note.key && std::memcmp(w.start, note.start, sizeof(w.start)) == 0) wake = &w;
        if (note.speed < kSound && !wake) return;
        if (!wake)
        {
            if (g_wakes.size() >= kMostWakes) g_wakes.erase(g_wakes.begin());      // the oldest one
            g_wakes.push_back(Wake());
            wake = &g_wakes.back();
            wake->key = note.key;
            std::memcpy(wake->start, note.start, sizeof(wake->start));
            wake->step = 1.0 / 30.0;
            Place first;
            std::memcpy(first.pos, note.start, sizeof(first.pos));
            const float x = note.pos[0] - note.start[0], y = note.pos[1] - note.start[1], z = note.pos[2] - note.start[2];
            first.when = now - (std::min)(static_cast<double>(std::sqrt(x * x + y * y + z * z) / note.speed), 0.1);
            first.metres = 0.0f;
            wake->places.push_back(first);
        }
        if (note.speed < kSound) return;                        // it slowed down: what it left stays and fades
        const Place& last = wake->places.back();
        Place p;
        std::memcpy(p.pos, note.pos, sizeof(p.pos));
        const float x = p.pos[0] - last.pos[0], y = p.pos[1] - last.pos[1], z = p.pos[2] - last.pos[2];
        p.when = now;
        p.metres = last.metres + std::sqrt(x * x + y * y + z * z);
        if (wake->places.size() > 1) wake->step = (std::min)((std::max)(now - last.when, 1.0 / 240.0), 0.1);
        wake->speed = note.speed;
        wake->calibre = note.calibre;
        wake->places.push_back(p);
    });
    for (Wake& w : g_wakes)
    {
        size_t old = 0;                                         // one place older than the trail stays, so that its end moves evenly
        while (old + 2 < w.places.size() && now - w.places[old + 1].when > kLife + w.step) ++old;
        w.places.erase(w.places.begin(), w.places.begin() + static_cast<std::ptrdiff_t>(old));
    }
    g_wakes.erase(std::remove_if(g_wakes.begin(), g_wakes.end(), [now](const Wake& w) { return now - w.places.back().when > kLife + w.step; }), g_wakes.end());
    if (!wanted) g_wakes.clear();
}

int bulletWakesConstants(const float* m, const float tangents[2], float damp, BulletWakeGpu& out)
{
    int count = 0;
    const double now = nowSeconds();
    for (size_t n = g_wakes.size(); n > 0 && count < kWakeBullets; --n)
    {
        const Wake& w = g_wakes[n - 1];
        if (w.places.size() < 2) continue;
        // Text book numbers. The drag of the bullet warms the air: energy per metre = half density * speed^2 * drag area. The turbulent tube grows with the third root of its length.
        const float dragArea = 0.3f * 0.7854f * w.calibre * w.calibre;
        const double head = now - w.step, end = w.places.back().when;       // after the hit the head stays where it was, and the trail gets old
        float box[4] = { 2.0f, 2.0f, -1.0f, -1.0f };
        bool any = false;
        for (int i = 0; i < kWakePoints; ++i)
        {
            const double when = (std::max)((std::min)(head, end) - static_cast<double>(kAges[i]), w.places.front().when);
            const float age = static_cast<float>(head - when);
            const Place p = placeAt(w, when);
            const float d[3] = { p.pos[0] - m[12], p.pos[1] - m[13], p.pos[2] - m[14] };
            float* const point = out.points[count * kWakePoints + i];
            for (int c = 0; c < 3; ++c) point[c] = d[0] * m[4 * c] + d[1] * m[4 * c + 1] + d[2] * m[4 * c + 2];
            const float radius = (std::max)(w.calibre, 0.5f * std::cbrt(dragArea * w.speed * age));
            const float warmer = w.speed * w.speed * dragArea / (2.0f * 1005.0f * 3.1416f * radius * radius);       // kelvin
            point[3] = radius;
            float* const air = out.air[count * kWakePoints + i];
            const float left = age < static_cast<float>(kLife) ? 1.0f - age * age / static_cast<float>(kLife * kLife) : 0.0f;       // no sudden end
            air[0] = -0.92e-6f * (std::min)(warmer, 60.0f) * left;
            // 0.3 gram of drops of 2 micrometres in a cubic metre close behind the bullet. They are gone after a twentieth of a second.
            air[1] = 0.22f * damp * std::exp(-age / 0.04f) * (std::min)(9.0f * w.calibre * w.calibre / (radius * radius), 1.0f);
            air[2] = std::fmod(p.metres, 512.0f);
            air[3] = 0.0f;
            // Not close to the eye, where the shot began: there the trail ends at kNearest, weak at first.
            bool ends = false;
            if (point[2] < kNearest)
            {
                if (i == 0) { air[0] = air[1] = 0.0f; continue; }
                if (point[-4 + 2] <= kNearest) { std::memcpy(point, point - 4, 4 * sizeof(float)); air[0] = air[1] = 0.0f; air[2] = air[-4 + 2]; continue; }
                const float part = (kNearest - point[-4 + 2]) / (point[2] - point[-4 + 2]);
                for (int c = 0; c < 4; ++c) { point[c] = point[c - 4] + (point[c] - point[c - 4]) * part; air[c] = air[c - 4] + (air[c] - air[c - 4]) * part; }
                point[2] = kNearest;
                ends = true;
            }
            const float shown = ends ? 0.0f : (std::min)((point[2] - kNearest) / kFull, 1.0f);
            air[0] *= shown; air[1] *= shown;
            any = true;
            const float x = 0.5f + 0.5f * point[0] / (point[2] * tangents[0]), y = 0.5f - 0.5f * point[1] / (point[2] * tangents[1]);
            const float r = 3.0f * point[3] / point[2] + 0.004f * tangents[1];          // the last part: a pixel is wider than the trail
            box[0] = (std::min)(box[0], x - r / tangents[0]); box[1] = (std::min)(box[1], y - r / tangents[1]);
            box[2] = (std::max)(box[2], x + r / tangents[0]); box[3] = (std::max)(box[3], y + r / tangents[1]);
        }
        if (!any || box[2] <= 0.0f || box[3] <= 0.0f || box[0] >= 1.0f || box[1] >= 1.0f) continue;
        std::memcpy(out.boxes[count], box, sizeof(box));
        ++count;
    }
    for (int i = count; i < kWakeBullets; ++i) { out.boxes[i][0] = out.boxes[i][1] = 2.0f; out.boxes[i][2] = out.boxes[i][3] = -1.0f; }
    for (int i = count * kWakePoints; i < kWakeBullets * kWakePoints; ++i)
        for (int c = 0; c < 4; ++c) out.points[i][c] = out.air[i][c] = 0.0f;
    return count;
}

} } }
#endif
