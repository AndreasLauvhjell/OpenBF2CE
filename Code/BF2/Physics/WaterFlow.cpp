// [CHOSEN, not recovered] OpenBF2 water currents and waterfall push. See WaterFlow.h.

#include "WaterFlow.h"
#include "WaterFlowTemplates.h"

#include <cmath>

#include "WaterTime.h"      // water_time::now: shared tick
#include "WaterWaves.h"     // water_waves::sinD: deterministic sine

namespace dice {
namespace hfe {
namespace world {
namespace water_flow {

namespace {

enum Kind { KindRiver = 0, KindFall = 1 };

struct Volume
{
    Kind  kind;
    float cx, cz;
    float dirX, dirZ;        // river: unit direction
    float halfLength;        // river
    float halfWidth;         // river; fall: radius
    float speed;
    float sink;              // fall
};

bool  g_enabled = false;
float g_flowMax = 3.0f;
float g_scale[ConsumerCount] = { 1.0f, 0.3f, 1.0f };
float g_relax = 0.8f;
float g_maxAccel = 3.0f;
bool  g_sinkCap = false;     // [CHOSEN] default off = the summed vertical push is not bounded (earlier behaviour)
float g_wakeSpeed = 0.3f;
float g_pulse = 0.1f;
Volume g_volume[kMaxVolumes];
int    g_count = 0;

const double kPulsePeriod = 15.0;      // [CHOSEN] seconds
const double kTwoPi = 6.283185307179586;

float clampf(float v, float lo, float hi)
{
    if (!(v >= lo)) v = lo;            // also catches NaN
    return v > hi ? hi : v;
}

bool finite(float v) { return v == v && v - v == 0.0f; }

float smooth01(float t)
{
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

bool  enabled() { return g_enabled; }
void  setEnabled(bool on) { g_enabled = on; }
float flowMax() { return g_flowMax; }
void  setFlowMax(float v) { g_flowMax = clampf(v, 0.0f, 10.0f); }
float scale(Consumer c) { return (c >= 0 && c < ConsumerCount) ? g_scale[c] : 0.0f; }
void  setScale(Consumer c, float v) { if (c >= 0 && c < ConsumerCount) g_scale[c] = clampf(v, 0.0f, 4.0f); }
float relax() { return g_relax; }
void  setRelax(float v) { g_relax = clampf(v, 0.0f, 4.0f); }
float maxAcceleration() { return g_maxAccel; }
bool  sinkCap() { return g_sinkCap; }
void  setSinkCap(bool on) { g_sinkCap = on; }
void  setMaxAcceleration(float v) { g_maxAccel = clampf(v, 0.0f, 10.0f); }
float wakeSpeed() { return g_wakeSpeed; }
void  setWakeSpeed(float v) { g_wakeSpeed = clampf(v, 0.0f, 5.0f); }
float pulse() { return g_pulse; }
void  setPulse(float v) { g_pulse = clampf(v, 0.0f, 0.5f); }

bool addRiver(float cx, float cz, float halfLength, float halfWidth, float yawDegrees, float speed)
{
    if (g_count >= kMaxVolumes || !finite(cx) || !finite(cz) || !finite(halfLength) || !finite(halfWidth)
        || !finite(yawDegrees) || !finite(speed) || halfLength <= 0.0f || halfWidth <= 0.0f)
        return false;
    // Yaw 0 = +x, 90 = +z, in degrees. Own sine, no libm trig.
    const double rad = static_cast<double>(yawDegrees) * (kTwoPi / 360.0);
    Volume& v = g_volume[g_count++];
    v.kind = KindRiver; v.cx = cx; v.cz = cz;
    v.dirX = static_cast<float>(water_waves::sinD(rad + 1.5707963267948966));
    v.dirZ = static_cast<float>(water_waves::sinD(rad));
    v.halfLength = halfLength; v.halfWidth = halfWidth;
    v.speed = clampf(speed, -10.0f, 10.0f); v.sink = 0.0f;
    return true;
}

bool addFall(float cx, float cz, float radius, float speed, float sink)
{
    if (g_count >= kMaxVolumes || !finite(cx) || !finite(cz) || !finite(radius) || !finite(speed)
        || !finite(sink) || radius <= 0.0f)
        return false;
    Volume& v = g_volume[g_count++];
    v.kind = KindFall; v.cx = cx; v.cz = cz; v.dirX = 0.0f; v.dirZ = 0.0f;
    v.halfLength = radius; v.halfWidth = radius;
    v.speed = clampf(speed, 0.0f, 10.0f); v.sink = clampf(sink, 0.0f, 20.0f);
    return true;
}

void clear() { g_count = 0; clearTemplates(); }
int  count() { return g_count; }

bool sampleAt(float x, float z, Sample& out)
{
    resolvePendingObjects();   // objects of openbf2.waterFlowTemplate rows become volumes here
    out.vx = out.vz = out.ay = 0.0f;
    if (g_count == 0)
        return false;
    float vx = 0.0f, vz = 0.0f, ay = 0.0f;
    bool any = false;
    for (int i = 0; i < g_count; ++i)
    {
        const Volume& v = g_volume[i];
        const float dx = x - v.cx, dz = z - v.cz;
        if (v.kind == KindRiver)
        {
            const float along = dx * v.dirX + dz * v.dirZ;
            const float across = dz * v.dirX - dx * v.dirZ;
            if (along > v.halfLength || along < -v.halfLength || across > v.halfWidth || across < -v.halfWidth)
                continue;
            const float w = across / v.halfWidth;
            const float edge = smooth01((v.halfLength - (along < 0.0f ? -along : along)) / (0.1f * v.halfLength));
            const float s = v.speed * (1.0f - w * w) * edge;
            vx += v.dirX * s;
            vz += v.dirZ * s;
            any = true;
        }
        else
        {
            const float d2 = dx * dx + dz * dz;
            const float r = v.halfWidth;
            if (d2 >= r * r)
                continue;
            const float d = std::sqrt(d2);
            const float u = 1.0f - d / r;
            if (d > 1.0e-4f)
            {
                const float s = v.speed * u * u / d;     // outflow along (dx, dz) / d
                vx += dx * s;
                vz += dz * s;
            }
            const float inner = 0.4f * r;
            if (d < inner)
            {
                const float k = 1.0f - d / inner;
                ay -= v.sink * k * k;
            }
            any = true;
        }
    }
    if (!any)
        return false;

    // Breathing, phase from the shared tick (same on server and clients).
    if (g_pulse > 0.0f)
    {
        const double phase = kTwoPi * (water_time::now() / kPulsePeriod);
        const float f = 1.0f + g_pulse * static_cast<float>(water_waves::sinD(phase));
        vx *= f; vz *= f;
    }

    const float speed2 = vx * vx + vz * vz;
    if (speed2 > g_flowMax * g_flowMax)
    {
        const float k = g_flowMax / std::sqrt(speed2);
        vx *= k; vz *= k;
    }
    out.vx = vx; out.vz = vz; out.ay = ay;
    return true;
}

bool acceleration(Consumer c, float x, float z, float bodyVx, float bodyVz, float submerged, Vec3& out)
{
    out.x = out.y = out.z = 0.0f;
    if (!g_enabled || submerged <= 0.0f)
        return false;
    const float factor = scale(c);
    if (factor <= 0.0f)
        return false;
    Sample s;
    if (!sampleAt(x, z, s))
        return false;
    const float k = (submerged > 1.0f ? 1.0f : submerged) * factor;
    // [CHOSEN] Stability at low tick rates: the explicit step has the factor 1 - dt * relax * k, which stays between
    // 0 and 1 (no overshoot) while relax * k <= ticksPerSecond. relax (<= 4) times k (<= 4) is at most 16, so at 30 Hz
    // and above the limit never applies and the numbers are exactly the old ones. The push is an acceleration, so
    // it needs no other rate scaling (sim/tickrate-sim.py: same drift at 30, 60 and 120 Hz).
    float rate = g_relax * k;
    const float limit = static_cast<float>(water_time::ticksPerSecond());
    if (rate > limit)
        rate = limit;
    float ax = rate * (s.vx - bodyVx);
    float az = rate * (s.vz - bodyVz);
    const float a2 = ax * ax + az * az;
    if (a2 > g_maxAccel * g_maxAccel)
    {
        const float m = g_maxAccel / std::sqrt(a2);
        ax *= m; az *= m;
    }
    float ay = s.ay * k;
    if (g_sinkCap)                                    // [CHOSEN] openbf2.water.flowSinkCap: overlapping pools no longer stack
        ay = ay > g_maxAccel ? g_maxAccel : (ay < -g_maxAccel ? -g_maxAccel : ay);
    out.x = ax; out.z = az; out.y = ay;
    return true;
}

bool wakes(float x, float z, float submerged)
{
    if (!g_enabled || submerged < 0.2f)
        return false;
    Sample s;
    if (!sampleAt(x, z, s))
        return false;
    return s.vx * s.vx + s.vz * s.vz > g_wakeSpeed * g_wakeSpeed || s.ay < -0.5f;
}

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice
