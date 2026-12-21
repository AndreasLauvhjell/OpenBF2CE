// [TEMP] [CHOSEN, not recovered] Gunner hitbox log: why shots at seated soldiers (vehicle gunners)
// do or do not damage them. Read-only: it changes no game state.
//
// Off unless BF2_LOG_GUNNERHIT names a file ("0" is off too). openbf2.debug.log 0 silences it.
// Every line is flushed and starts with the wall clock in microseconds and the side (sv / cl).
// Line kinds (see META\notes\investigations\gunner-hitbox-log-guide.md):
//   part   - a projectile segment tested against a mesh part of a vehicle that carries a seated
//            soldier near the segment (hit, distance along the segment, rewound or live)
//   soldier - the skeleton test against a seated soldier (pose sample, bones, result)
//   contact - the contact a projectile keeps for the tick (earliest along the segment wins)
//   damage - server damage for a projectile contact on a seated soldier or on his vehicle
//   seat   - every 10th tick per seated soldier: transform, pose, seat animation input, bones,
//            seat id, ducking, flags, collision groups, physics and response enabled
//   geom   - once per projectile and seated soldier: shooter bearing, distance and height in the
//            vehicle's frame, seat PCO and id, yaw/pitch of every rotational bundle of the seat
//   step   - a chat line (test step marker), client and server
//   near   - a projectile segment passing within 1.5 m of a seated soldier's head (or 2.5 m of
//            his origin): was his vehicle in the candidate list, did the walk reach him, was he tested
//
// [RETIRE-WHEN: gunner-hitbox-diagnosed] test tree only; drop the commit before any release.

#ifndef CORE_TEMPGUNNERHITLOG_H
#define CORE_TEMPGUNNERHITLOG_H

#include "TempLog.h"
#include "Ids.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"
#include "../Math/Mat4.h"
#include "../Math/Vec3.h"

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace tempgunnerhit {

inline std::FILE* openFile()
{
    const char* const name = std::getenv("BF2_LOG_GUNNERHIT");
    if (!name || !*name || std::strcmp(name, "0") == 0)
        return 0;
    std::FILE* const out = std::fopen(name, "a");
    if (!out)
    {
        std::fprintf(stderr, "[TEMP gunnerhit] cannot open %s\n", name);
        return 0;
    }
    std::fprintf(out, "# [TEMP gunnerhit] log. us = wall clock in microseconds\n");
    std::fflush(out);
    std::fprintf(stderr, "[TEMP gunnerhit] logging to %s\n", name);
    return out;
}

inline std::FILE* file()
{
    static std::FILE* const out = openFile();
    return out;
}

inline bool& capped()
{
    static bool value = false;
    return value;
}

inline bool on()
{
    if (!templog::enabled() || capped())
        return false;
    return file() != 0;
}

// Call only after on() answered true.
inline void write(const char* format, ...)
{
    std::FILE* const out = file();
    if (!out)
        return;
    const long long us = static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    std::fprintf(out, "us=%lld ", us);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
    std::fputc('\n', out);
    // Volume: flush at most every 100 ms, and stop writing past 512 MB per process.
    static long long lastFlushUs = 0;
    if (us - lastFlushUs >= 100000)
    {
        lastFlushUs = us;
        std::fflush(out);
        if (std::ftell(out) > 512L * 1024L * 1024L)
        {
            std::fprintf(out, "us=%lld # [TEMP gunnerhit] size cap reached, log stops\n", us);
            std::fflush(out);
            capped() = true;
        }
    }
}

inline const char* side(bool isServer) { return isServer ? "sv" : "cl"; }

inline const char* name(const world::IObject* object)
{
    if (!object || !object->getTemplate())
        return "-";
    return object->getTemplate()->getName().c_str();
}

// A soldier attached to a parent, i.e. sitting in (or standing on) a vehicle seat.
inline bool isSeatedSoldier(const world::IObject* object)
{
    return object && object->getTemplate()
        && object->getTemplate()->getClassID() == world::CID_SoldierTemplate
        && object->getParent() != 0;
}

inline float segmentPointDistance(const Vec3& start, const Vec3& end, const Vec3& point)
{
    const float dx = end.x - start.x, dy = end.y - start.y, dz = end.z - start.z;
    const float lengthSq = dx * dx + dy * dy + dz * dz;
    float t = 0.0f;
    if (lengthSq > 0.0f)
    {
        t = ((point.x - start.x) * dx + (point.y - start.y) * dy + (point.z - start.z) * dz) / lengthSq;
        if (t < 0.0f) t = 0.0f;
        else if (t > 1.0f) t = 1.0f;
    }
    const float cx = start.x + dx * t - point.x;
    const float cy = start.y + dy * t - point.y;
    const float cz = start.z + dz * t - point.z;
    return std::sqrt(cx * cx + cy * cy + cz * cz);
}

// The first seated soldier in the subtree of object whose position lies within radius of the
// segment, or 0. Depth-first over children and siblings.
inline world::IObject* seatedSoldierNear(world::IObject* object, const Vec3& start, const Vec3& end,
                                         float radius)
{
    for (world::IObject* child = object; child; child = child->getSibling())
    {
        if (isSeatedSoldier(child)
            && segmentPointDistance(start, end, child->getAbsolutePosition()) <= radius)
            return child;
        if (world::IObject* const found = seatedSoldierNear(child->getChild(), start, end, radius))
            return found;
    }
    return 0;
}

// The seated soldier near the segment on the vehicle that object belongs to (object's root), or 0.
inline world::IObject* seatedSoldierOnVehicleNear(world::IObject* object, const Vec3& start,
                                                  const Vec3& end, float radius = 6.0f)
{
    if (!object)
        return 0;
    world::IObject* root = object;
    while (root->getParent())
        root = root->getParent();
    if (isSeatedSoldier(object)
        && segmentPointDistance(start, end, object->getAbsolutePosition()) <= radius)
        return object;
    return seatedSoldierNear(root->getChild(), start, end, radius);
}

// A bone position (model space) moved into the world by frame, as Soldier::getSkeletonRayTestPoint does.
inline Vec3 boneWorld(const Mat4& bone, const Mat4& frame)
{
    const float x = bone.m[12], y = bone.m[13], z = bone.m[14];
    Vec3 out;
    out.x = frame.m[0] * x + frame.m[4] * y + frame.m[8]  * z + frame.m[12];
    out.y = frame.m[1] * x + frame.m[5] * y + frame.m[9]  * z + frame.m[13];
    out.z = frame.m[2] * x + frame.m[6] * y + frame.m[10] * z + frame.m[14];
    return out;
}

// Yaw of a transform's forward axis in degrees (0 = +z, positive towards +x).
inline float yawDegrees(const Mat4& frame)
{
    return std::atan2(frame.m[8], frame.m[10]) * 57.29578f;
}

inline float dot3(float ax, float ay, float az, float bx, float by, float bz)
{
    return ax * bx + ay * by + az * bz;
}

// point in the frame of transform: x right, y up, z forward (axes normalised).
inline Vec3 toLocal(const Mat4& frame, const Vec3& point)
{
    const float dx = point.x - frame.m[12], dy = point.y - frame.m[13], dz = point.z - frame.m[14];
    const float lr = std::sqrt(dot3(frame.m[0], frame.m[1], frame.m[2], frame.m[0], frame.m[1], frame.m[2]));
    const float lu = std::sqrt(dot3(frame.m[4], frame.m[5], frame.m[6], frame.m[4], frame.m[5], frame.m[6]));
    const float lf = std::sqrt(dot3(frame.m[8], frame.m[9], frame.m[10], frame.m[8], frame.m[9], frame.m[10]));
    Vec3 out;
    out.x = lr > 0.0f ? dot3(dx, dy, dz, frame.m[0], frame.m[1], frame.m[2]) / lr : 0.0f;
    out.y = lu > 0.0f ? dot3(dx, dy, dz, frame.m[4], frame.m[5], frame.m[6]) / lu : 0.0f;
    out.z = lf > 0.0f ? dot3(dx, dy, dz, frame.m[8], frame.m[9], frame.m[10]) / lf : 0.0f;
    return out;
}

// Bearing of a local point in degrees: 0 = straight ahead, +90 = right, +-180 = behind.
inline float bearingDegrees(const Vec3& local)
{
    return std::atan2(local.x, local.z) * 57.29578f;
}

// Yaw and pitch (degrees, pitch up positive) of child's forward axis in parent's frame.
inline void relativeAngles(const Mat4& child, const Mat4& parent, float& yaw, float& pitch)
{
    Vec3 tip;
    tip.x = parent.m[12] + child.m[8];
    tip.y = parent.m[13] + child.m[9];
    tip.z = parent.m[14] + child.m[10];
    const Vec3 local = toLocal(parent, tip);
    const float length = std::sqrt(local.x * local.x + local.y * local.y + local.z * local.z);
    yaw = std::atan2(local.x, local.z) * 57.29578f;
    float sine = length > 0.0f ? local.y / length : 0.0f;
    if (sine > 1.0f) sine = 1.0f;
    if (sine < -1.0f) sine = -1.0f;
    pitch = std::asin(sine) * 57.29578f;
}

// Yaw rate (deg/s) of an object, kept per side from its yaw samples. Sampling the same tick twice
// is harmless: the rate then comes from the sample before. -999 = no sample in the last 30 ticks.
inline float yawRate(bool server, unsigned int objectId, float yaw, int tick, float tickSeconds)
{
    struct Sample { int tick; float yaw; int previousTick; float previousYaw; };
    static std::map<unsigned int, Sample> samples[2];
    std::map<unsigned int, Sample>& side = samples[server ? 1 : 0];
    std::map<unsigned int, Sample>::iterator found = side.find(objectId);
    if (found == side.end())
    {
        Sample sample = {tick, yaw, -1, 0.0f};
        side[objectId] = sample;
        return -999.0f;
    }
    Sample& sample = found->second;
    if (tick != sample.tick)
    {
        sample.previousTick = sample.tick;
        sample.previousYaw = sample.yaw;
        sample.tick = tick;
    }
    sample.yaw = yaw;
    if (sample.previousTick < 0 || tick - sample.previousTick <= 0 || tick - sample.previousTick > 30)
        return -999.0f;
    float delta = yaw - sample.previousYaw;
    while (delta > 180.0f) delta -= 360.0f;
    while (delta < -180.0f) delta += 360.0f;
    return delta / (static_cast<float>(tick - sample.previousTick) * tickSeconds);
}

// The last head bone (47) of each seated soldier in the world, kept every tick by the soldier's own
// animation update so the near-miss line can measure against it without evaluating the skeleton.
struct HeadSample
{
    Vec3 head;
    int  tick;
};

inline std::map<unsigned int, HeadSample>& heads()
{
    static std::map<unsigned int, HeadSample> samples;
    return samples;
}

inline void rememberHead(unsigned int soldierId, const Vec3& head, int tick)
{
    HeadSample& sample = heads()[soldierId];
    sample.head = head;
    sample.tick = tick;
}

// True and the head when a sample exists for the soldier.
inline bool lastHead(unsigned int soldierId, Vec3& head, int& tick)
{
    std::map<unsigned int, HeadSample>::const_iterator found = heads().find(soldierId);
    if (found == heads().end())
        return false;
    head = found->second.head;
    tick = found->second.tick;
    return true;
}

// Every seated soldier in the subtree of object (children and siblings), appended to out.
template <typename Vector>
inline void collectSeatedSoldiers(world::IObject* object, Vector& out)
{
    for (world::IObject* child = object; child; child = child->getSibling())
    {
        if (isSeatedSoldier(child))
            out.push_back(child);
        collectSeatedSoldiers(child->getChild(), out);
    }
}

} // namespace tempgunnerhit
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPGUNNERHITLOG_H
