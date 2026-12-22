// [CHOSEN, not recovered] Personal mod: smoke clouds as the AI sees them.
//
// Smoke in BF2 is only a particle effect: it has no collision and the dedicated server never
// treats it as an obstacle. This registry gives the engine a simple model of every live cloud so
// the bot sight query (BFObjectEnvironment::testBotSightOcclusion) can test lines against it.
//
// A cloud is a sphere that grows from 0 to the full radius over smokeGrowTime, holds, and shrinks
// to nothing over its last 5 seconds. Two sources register clouds
// (Game/Objects/Projectiles/GenericProjectile.cpp, server only):
//   - a projectile whose detonation end effect is a smoke effect (hand smoke, hgr_smoke) adds a
//     fixed cloud where it detonates, living smokeGrenadeTime;
//   - a projectile whose own template name contains "smoke" and that has no smoke end effect
//     (vehicle smoke, Smokeflare) carries a moving cloud while it exists; after the round is gone
//     the cloud stays where it was for smokeVehicleTime.
// Engine image only. Single-threaded use from the server update.

#ifndef CORE_BOTSMOKEVOLUMES_H
#define CORE_BOTSMOKEVOLUMES_H

#include "BotSightSettings.h"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dice {
namespace hfe {
namespace botsmoke {

struct Cloud
{
    const void* key;       // the moving source's projectile, 0 for a fixed cloud
    float  x, y, z;        // centre
    double start;          // release time
    double end;            // the cloud is gone at this time
    double lastTouch;      // last refresh of a moving source
    float  lingerTime;     // seconds the cloud stays after its moving source stopped refreshing
};

// Monotonic seconds; clouds only need relative time.
inline double now()
{
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline std::vector<Cloud>& clouds()
{
    static std::vector<Cloud> list;
    return list;
}

// Removes expired clouds.
inline void prune(double t)
{
    std::vector<Cloud>& list = clouds();
    for (std::size_t i = 0; i < list.size();)
    {
        if (list[i].end <= t)
        {
            list[i] = list.back();
            list.pop_back();
        }
        else
        {
            ++i;
        }
    }
}

// A fixed cloud (hand smoke) at its detonation point.
inline void addFixed(float x, float y, float z, float lifeTime)
{
    const double t = now();
    prune(t);
    Cloud c;
    c.key = 0;
    c.x = x; c.y = y; c.z = z;
    c.start = t;
    c.end = t + (lifeTime > 1.0f ? lifeTime : 1.0f);
    c.lastTouch = t;
    c.lingerTime = 0.0f;
    clouds().push_back(c);
}

// Refreshes the moving cloud carried by `key` (vehicle smoke round). A key not refreshed for more
// than a second is a stale address reused by a new round, so it starts a new cloud.
inline bool touchMoving(const void* key, float x, float y, float z, float lingerTime)
{
    const double t = now();
    std::vector<Cloud>& list = clouds();
    for (std::size_t i = 0; i < list.size(); ++i)
    {
        Cloud& c = list[i];
        if (c.key != key)
            continue;
        if (t - c.lastTouch > 1.0)
        {
            c.key = 0;          // the old round's cloud keeps lingering where it was
            break;
        }
        c.x = x; c.y = y; c.z = z;
        c.lastTouch = t;
        c.lingerTime = lingerTime;
        c.end = t + lingerTime;
        return false;
    }
    prune(t);
    Cloud c;
    c.key = key;
    c.x = x; c.y = y; c.z = z;
    c.start = t;
    c.lastTouch = t;
    c.lingerTime = lingerTime;
    c.end = t + lingerTime;
    list.push_back(c);
    return true;
}

// Radius of a cloud at time t.
inline float radiusAt(const Cloud& c, double t, const botsight::Settings& s)
{
    if (t >= c.end || t < c.start)
        return 0.0f;
    float r = s.smokeRadius;
    const double age = t - c.start;
    if (s.smokeGrowTime > 0.0f && age < s.smokeGrowTime)
        r *= static_cast<float>(age / s.smokeGrowTime);
    const double left = c.end - t;
    if (left < 5.0)
        r *= static_cast<float>(left / 5.0);
    return r;
}

// Metres of smoke on the segment from -> to, and whether `from` lies inside a cloud.
inline void chord(const float from[3], const float to[3], const botsight::Settings& s,
                  float& length, bool& fromInside, int& live)
{
    length = 0.0f;
    fromInside = false;
    const double t = now();
    prune(t);
    const std::vector<Cloud>& list = clouds();
    live = static_cast<int>(list.size());

    const float dx = to[0] - from[0];
    const float dy = to[1] - from[1];
    const float dz = to[2] - from[2];
    const float segLenSq = dx * dx + dy * dy + dz * dz;
    if (segLenSq <= 1e-6f)
        return;
    const float segLen = std::sqrt(segLenSq);

    for (std::size_t i = 0; i < list.size(); ++i)
    {
        const Cloud& c = list[i];
        const float r = radiusAt(c, t, s);
        if (r <= 0.0f)
            continue;
        // Ray from + u * d (u in [0, 1]) against the sphere.
        const float fx = from[0] - c.x;
        const float fy = from[1] - c.y;
        const float fz = from[2] - c.z;
        const float a = segLenSq;
        const float b = 2.0f * (fx * dx + fy * dy + fz * dz);
        const float cc = fx * fx + fy * fy + fz * fz - r * r;
        if (cc <= 0.0f)
            fromInside = true;
        const float disc = b * b - 4.0f * a * cc;
        if (disc <= 0.0f)
            continue;
        const float root = std::sqrt(disc);
        float u0 = (-b - root) / (2.0f * a);
        float u1 = (-b + root) / (2.0f * a);
        if (u0 < 0.0f) u0 = 0.0f;
        if (u1 > 1.0f) u1 = 1.0f;
        if (u1 > u0)
            length += (u1 - u0) * segLen;
    }
}

} // namespace botsmoke
} // namespace hfe
} // namespace dice

#endif // CORE_BOTSMOKEVOLUMES_H
