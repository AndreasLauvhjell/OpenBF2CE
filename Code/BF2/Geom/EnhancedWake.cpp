// [CHOSEN, not recovered] See EnhancedWake.h.
#ifdef BF2_IMAGE_RENDDX9
#include "EnhancedWake.h"
#include "EnhancedRealLight.h"
#include "MeshTemplate.h"
#include "../Platform/Gfx11/EnhancedSwitches.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace dice { namespace hfe { namespace geom {

namespace {

constexpr double kLife = 14.0;              // seconds until a wake is gone. The same number as OBF2_WAKE_LIFE in OpenBF2_Strength.fxh
constexpr double kStep = 0.6;               // seconds between two points of the way: 22 of them last for 13 seconds
constexpr double kBlind = 3.0;              // a boat that is not drawn (behind the camera) is taken to go on straight ahead for so long
constexpr float  kJump = 60.0f;             // metres between two pictures: that is another boat, or it was put somewhere else
constexpr float  kReach = 600.0f;           // metres to the camera
constexpr float  kNoWater = -1000.0f;

struct Seen                                 // from the drawing threads
{
    const void* mesh;                       // only to compare, never read
    float bow[2], stern[2], halfWidth, halfLength;
    double time;
};

struct Point { float place[2]; float speed; double time; };

struct Track
{
    Seen last;
    float velocity[2];                      // metres per second
    std::vector<Point> points;              // the oldest first
    float away;
};

std::mutex         g_mutex;                 // guards g_seen
std::vector<Seen>  g_seen;
std::atomic<float> g_level{ kNoWater };     // height of the water, written by the draw thread
std::vector<Track> g_tracks;                // draw thread only

bool on() { return ::bf2gfx11::enhanced::get().waterWake.load(std::memory_order_relaxed) > 0.0f; }

double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

float length2(float x, float z) { return std::sqrt(x * x + z * z); }

void follow(Track& track, const Seen& now)
{
    const double passed = now.time - track.last.time;
    if (!(passed > 0.0)) return;
    const float x = now.stern[0] - track.last.stern[0], z = now.stern[1] - track.last.stern[1];
    // The place of a boat of another player moves in small steps: a mean over a quarter of a second.
    const float share = static_cast<float>(1.0 - std::exp(-passed / 0.25)), rate = static_cast<float>(1.0 / passed);
    track.velocity[0] += (x * rate - track.velocity[0]) * share;
    track.velocity[1] += (z * rate - track.velocity[1]) * share;
    track.last = now;
    const float speed = length2(track.velocity[0], track.velocity[1]);
    if (track.points.empty() || (now.time - track.points.back().time >= kStep && length2(now.stern[0] - track.points.back().place[0], now.stern[1] - track.points.back().place[1]) > 1.0f))
        track.points.push_back(Point{ { now.stern[0], now.stern[1] }, speed, now.time });
}

void write(const Track& track, double now, float (&boat)[4 * (2 + kWakePoints)])
{
    const Seen& last = track.last;
    const float ahead = static_cast<float>((std::min)(now - last.time, kBlind)), speed = length2(track.velocity[0], track.velocity[1]);
    // A boat that is gone for longer (sunk, or far away) makes no new wake: its way ends where it was seen last.
    const bool here = now - last.time < kBlind;
    const float moveX = here ? track.velocity[0] * ahead : 0.0f, moveZ = here ? track.velocity[1] * ahead : 0.0f;
    float* const place = boat + 8;
    unsigned int count = 0;
    const auto add = [&](float x, float z, float age, float fast)
    {
        if (count >= kWakePoints) return;
        float* const p = place + 4 * count++;
        p[0] = x; p[1] = z; p[2] = age; p[3] = fast;
    };
    if (here)
    {
        // The bow is where the stern will be in a moment: its age is below zero. A slow boat makes no wave there, so the limit of 3 seconds is never seen.
        add(last.bow[0] + moveX, last.bow[1] + moveZ, -(std::min)(2.0f * last.halfLength / (std::max)(speed, 0.1f), 3.0f), speed);
        add(last.stern[0] + moveX, last.stern[1] + moveZ, 0.0f, speed);
    }
    for (std::size_t i = track.points.size(); i-- > 0;)
        add(track.points[i].place[0], track.points[i].place[1], static_cast<float>(now - track.points[i].time), track.points[i].speed);
    if (count < 2) return;

    const float outward = 0.2f * std::sqrt(9.81f * 2.0f * last.halfLength);
    float low[2] = { place[0], place[1] }, high[2] = { place[0], place[1] };
    for (unsigned int i = 0; i < count; ++i)
        for (int c = 0; c < 2; ++c) { low[c] = (std::min)(low[c], place[4 * i + c]); high[c] = (std::max)(high[c], place[4 * i + c]); }
    const float edge = 2.0f * last.halfWidth + last.halfLength + outward * static_cast<float>(kLife);         // how far the bow waves get to the sides
    boat[0] = low[0] - edge; boat[1] = low[1] - edge; boat[2] = high[0] + edge; boat[3] = high[1] + edge;
    boat[4] = last.halfWidth; boat[5] = last.halfLength; boat[6] = outward; boat[7] = static_cast<float>(count);
}

} // namespace

void enhancedWakeNote(const void* mesh, const Mat4& body, const MeshBounds* box)
{
    if (!box || !on()) return;
    const float level = g_level.load(std::memory_order_relaxed);
    if (!(level > kNoWater)) return;
    const float width = box->max.x - box->min.x, length = box->max.z - box->min.z;
    if (!(width > 1.2f && length > 2.5f) || width > 30.0f || length > 150.0f || !(body.m[5] > 0.5f)) return;
    if (body.m[13] + box->min.y > level + 0.1f || body.m[13] + box->max.y < level + 0.2f) return;            // over the water, or under it
    const float x = 0.5f * (box->min.x + box->max.x);
    Seen s;
    s.mesh = mesh;
    for (int c = 0; c < 2; ++c)
    {
        const int k = c * 2;                // x and z of the rows of the matrix
        const float middle = body.m[12 + k] + x * body.m[k];
        s.bow[c] = middle + 0.92f * box->max.z * body.m[8 + k];
        s.stern[c] = middle + 0.92f * box->min.z * body.m[8 + k];
    }
    s.halfWidth = 0.5f * width;
    s.halfLength = 0.5f * length;
    s.time = seconds();
    const std::lock_guard<std::mutex> lock(g_mutex);
    for (Seen& other : g_seen) if (other.mesh == mesh) { other = s; return; }
    if (g_seen.size() < 64) g_seen.push_back(s);
}

void enhancedWake(const float (&camera)[3], float (&out)[kWakeFloats])
{
    std::memset(out, 0, sizeof(out));
    if (!on())
    {
        g_level.store(kNoWater, std::memory_order_relaxed);
        g_tracks.clear();
        return;
    }
    const float level = enhancedSeaLevel();
    if (level != g_level.load(std::memory_order_relaxed)) g_tracks.clear();         // another level
    g_level.store(level, std::memory_order_relaxed);
    static std::vector<Seen> seen;          // used again: no memory for each frame
    seen.clear();
    {
        const std::lock_guard<std::mutex> lock(g_mutex);
        seen.swap(g_seen);
    }
    if (!(level > kNoWater)) return;
    const double now = seconds();
    for (const Seen& s : seen)
    {
        Track* track = 0;
        for (Track& t : g_tracks)
            if (t.last.mesh == s.mesh && s.time - t.last.time < kLife && length2(s.stern[0] - t.last.stern[0], s.stern[1] - t.last.stern[1]) < kJump) track = &t;
        if (track) { follow(*track, s); continue; }
        for (Track& t : g_tracks) if (t.last.mesh == s.mesh) t.last.mesh = 0;       // the old wake stays on the water until it is gone
        g_tracks.push_back(Track{ s, { 0.0f, 0.0f }, {}, 0.0f });
    }
    for (Track& t : g_tracks)
    {
        t.points.erase(std::remove_if(t.points.begin(), t.points.end(), [now](const Point& p) { return now - p.time > kLife + kStep; }), t.points.end());
        t.away = length2(t.last.stern[0] - camera[0], t.last.stern[1] - camera[2]);
    }
    g_tracks.erase(std::remove_if(g_tracks.begin(), g_tracks.end(), [now](const Track& t) { return t.points.empty() && now - t.last.time > kBlind; }), g_tracks.end());

    // The nearest boats that move, or did a short time ago.
    static std::vector<const Track*> chosen;
    chosen.clear();
    for (const Track& t : g_tracks)
    {
        bool moved = length2(t.velocity[0], t.velocity[1]) > 1.0f;
        for (const Point& p : t.points) moved = moved || p.speed > 1.0f;
        if (moved && t.away < kReach) chosen.push_back(&t);
    }
    const std::size_t count = (std::min)(chosen.size(), static_cast<std::size_t>(kWakeBoats));
    if (!count) return;
    std::partial_sort(chosen.begin(), chosen.begin() + static_cast<std::ptrdiff_t>(count), chosen.end(), [](const Track* a, const Track* b) { return a->away < b->away; });
    enhancedFoamLight(out, out + 4);
    out[3] = static_cast<float>(count);
    out[7] = ::bf2gfx11::enhanced::get().waterWake.load(std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; ++i)
        write(*chosen[i], now, reinterpret_cast<float (&)[4 * (2 + kWakePoints)]>(out[8 + i * 4 * (2 + kWakePoints)]));
}

} } }
#endif
