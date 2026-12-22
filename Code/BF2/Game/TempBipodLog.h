// [TEMP] [CHOSEN, not recovered] Bipod deploy log (client and server, human players, read-only).
//
// One line when a weapon deploys (weapon, pose, eye, support point, view arc), one when it leaves
// (with the reason) and one when the support probe refuses (reason, eye). A repeated refusal with
// the same reason is written at most once a second. One line per fire call of a bipod weapon held by
// a human (deployed 0/1, deviation, recoil factor). One "hint on" line when the client's HUD hint
// comes on. Refusals carry the pose.
//
// On by default. The file is named by BF2_LOG_BIPOD (a path; "0" turns the log off). Without it the
// name is derived from BF2_LOG_CAMERA (".../camera-<run>-client.log" -> ".../bipod-..."), so the
// test start bats need no change, and otherwise it is openbf2-bipod-client.log (or -server) in the
// working directory. openbf2.debug.log 0 silences it where Core/TempLog.h exists. Stops at
// kMaxBytes.
//
// Included by DefaultBipodComp.cpp and GenericFireArm.cpp.
//
// [RETIRE-WHEN: bipod-deploy-verified] test tree only.

#ifndef GAME_TEMPBIPODLOG_H
#define GAME_TEMPBIPODLOG_H

#include "Objects/IObject.h"
#include "Objects/IObjectTemplate.h"
#include "../Math/Mat4.h"
#if __has_include("../Core/TempLog.h")
#include "../Core/TempLog.h"
#define BF2_TEMPBIPOD_ENABLED() ::dice::hfe::templog::enabled()
#else
#define BF2_TEMPBIPOD_ENABLED() true
#endif

#include <cstdio>
#include <cstdlib>
#include <string>

namespace dice {
namespace hfe {
namespace tempbipod {

const long kMaxBytes = 5l * 1024l * 1024l;
#if DEDICATED
const char* const kDefaultName = "openbf2-bipod-server.log";
#else
const char* const kDefaultName = "openbf2-bipod-client.log";
#endif

inline std::string logPath()
{
    const char* const named = std::getenv("BF2_LOG_BIPOD");
    if (named && *named)
        return std::string(named) == "0" ? std::string() : std::string(named);
    const char* const camera = std::getenv("BF2_LOG_CAMERA");
    if (camera && *camera)
    {
        std::string path(camera);
        const std::string::size_type slash = path.find_last_of("\\/");
        const std::string::size_type nameAt = slash == std::string::npos ? 0 : slash + 1;
        if (path.compare(nameAt, 7, "camera-") == 0)
        {
            path.replace(nameAt, 7, "bipod-");
            return path;
        }
    }
    return kDefaultName;
}

inline std::FILE* openFile()
{
    const std::string path = logPath();
    if (path.empty())
        return 0;
    std::FILE* const file = std::fopen(path.c_str(), "a");
    std::fprintf(stderr, file ? "[TEMP bipod] logging to %s\n" : "[TEMP bipod] cannot open %s\n",
                 path.c_str());
    if (file)
        std::fprintf(file, "# [TEMP bipod] log\n");
    return file;
}

// The open log, or null when it is off, silenced or full.
inline std::FILE* file()
{
    static std::FILE* const handle = openFile();
    if (!handle || !BF2_TEMPBIPOD_ENABLED() || std::ftell(handle) >= kMaxBytes)
        return 0;
    return handle;
}

inline void deployed(world::IObject* weapon, int tick, int pose, const Mat4& view,
                     const Vec3& rest, float yaw, float pitch, float arc, float distance)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d deploy %s pose=%d eye=%.2f,%.2f,%.2f rest=%.2f,%.2f,%.2f "
                     "yaw=%.1f pitch=%.1f arc=%.1f distance=%.2f\n",
                     tick, weapon->getTemplate()->getName().c_str(), pose, view.m[12],
                     view.m[13], view.m[14], rest.x, rest.y, rest.z, yaw, pitch, arc, distance);
        std::fflush(out);
    }
}

// A deploy started (support found); `by` is ads, press or turn.
inline void started(world::IObject* weapon, int tick, const char* by)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d start %s by=%s\n", tick,
                     weapon ? weapon->getTemplate()->getName().c_str() : "?", by);
        std::fflush(out);
    }
}

// Experimental snap at the deploy moment, metres the eye moves up.
inline void snap(int tick, float metres)
{
    if (metres == 0.0f)
        return;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d snap %.3f\n", tick, metres);
        std::fflush(out);
    }
}

// The sill snap at the deploy moment: switch, edge found, the movement used (metres ahead and up,
// after the limits), the foot before it, the support and the edge.
inline void sill(int tick, bool on, bool edgeFound, float forward, float up, const Vec3& foot,
                 const Vec3& rest, const Vec3& edge)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d sill on=%d edge=%d forward=%.3f up=%.3f foot=%.2f,%.2f,%.2f "
                     "rest=%.2f,%.2f,%.2f edgeAt=%.2f,%.2f,%.2f\n",
                     tick, on ? 1 : 0, edgeFound ? 1 : 0, forward, up, foot.x, foot.y, foot.z,
                     rest.x, rest.y, rest.z, edge.x, edge.y, edge.z);
        std::fflush(out);
    }
}

// The camera clip check shortened the eye shift to `scale` of it. At most once a second.
inline void clipped(int tick, float scale)
{
    static int lastTick = 0;
    if (tick - lastTick >= 0 && tick - lastTick < 30)
        return;
    lastTick = tick;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d clip scale=%.2f\n", tick, scale);
        std::fflush(out);
    }
}

// An aim press that did not start a deploy although nothing was zoomed. `blocked` is the reason of
// the last input tick. At most once a second per `why`.
inline void pressIgnored(int tick, const char* why, const char* blocked, bool grounded)
{
    static const char* last = 0;
    static int lastTick = 0;
    if (why == last && tick - lastTick >= 0 && tick - lastTick < 30)
        return;
    last = why;
    lastTick = tick;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d press ignored why=%s blocked=%s grounded=%d\n", tick, why,
                     blocked ? blocked : "-", grounded ? 1 : 0);
        std::fflush(out);
    }
}

// A not grounded gap shorter than the grace time ended. At most once a second.
inline void groundGap(int tick, float seconds, bool deploying)
{
    static int lastTick = 0;
    if (!deploying && tick - lastTick >= 0 && tick - lastTick < 30)
        return;
    lastTick = tick;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d ground gap=%.3f deploying=%d\n", tick, seconds,
                     deploying ? 1 : 0);
        std::fflush(out);
    }
}

// The switch values at a deploy.
inline void switches(int tick, bool sillSnap, float snapTime, float grace, bool stay,
                     bool experimental)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d switches sillSnap=%d snapTime=%.2f groundGrace=%.2f stay=%d "
                     "experimental=%d\n",
                     tick, sillSnap ? 1 : 0, snapTime, grace, stay ? 1 : 0, experimental ? 1 : 0);
        std::fflush(out);
    }
}

// The third-person body starts or stops being posed.
inline void bodyPose(int tick, int player, bool posed, bool animated, bool loaded, int pose,
                     float x, float y, float z)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d body player=%d posed=%d anim=%d loaded=%d pose=%d "
                     "offset=%.2f,%.2f,%.2f\n",
                     tick, player, posed ? 1 : 0, animated ? 1 : 0, loaded ? 1 : 0, pose, x, y, z);
        std::fflush(out);
    }
}

// Third person: the body move and turn that put the gun on the aim line (once per 60 ticks).
// `applied` 0: the move was too long. `gun` is where the animation had the gun.
inline void fit(int tick, bool applied, float x, float y, float z, float turn, const Mat4& gun,
                const Mat4& target)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out,
                     "tick=%d fit applied=%d move=%.2f,%.2f,%.2f turn=%.1f gun=%.2f,%.2f,%.2f "
                     "gunAim=%.2f,%.2f,%.2f target=%.2f,%.2f,%.2f\n",
                     tick, applied ? 1 : 0, x, y, z, turn, gun.m[12], gun.m[13], gun.m[14],
                     gun.m[8], gun.m[9], gun.m[10], target.m[12], target.m[13], target.m[14]);
        std::fflush(out);
    }
}

// The stationary MG animation's inputs: blend -1 sit .. 1 stand, turn frame -1 .. 1.
inline void poseAnim(int tick, int pose, float blend, float turn, float gunY, float yawFromDeploy)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d anim pose=%d blend=%.2f turn=%.2f gunY=%.2f yaw=%.1f\n", tick,
                     pose, blend, turn, gunY, yawFromDeploy);
        std::fflush(out);
    }
}

// Client: a switch the server's value replaced (number as in packSettings).
inline void serverSwitch(int tick, int index, float before, float now)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d server switch %d: %.2f -> %.2f\n", tick, index, before, now);
        std::fflush(out);
    }
}

// Client: the server's word about another player's bipod.
inline void remotePose(int tick, int player, bool posed, float x, float y, float z)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d remote player=%d posed=%d shift=%.2f,%.2f,%.2f\n", tick, player,
                     posed ? 1 : 0, x, y, z);
        std::fflush(out);
    }
}

// Once per second while deployed: how far the anchor holds the camera (cm) and the state.
inline void anchor(int tick, float err3pCm, float err1pCm, float appliedCm, bool zoomed, int pose,
                   const char* weapon)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d anchor foot3pToAnchor=%.1fcm foot1pToAnchor=%.1fcm lock1pApplied=%.1fcm zoomed=%d pose=%d weapon=%s\n",
                     tick, err3pCm, err1pCm, appliedCm, zoomed ? 1 : 0, pose, weapon);
        std::fflush(out);
    }
}

// [TEMP] lockModel: hinge error (cm) of the 3P eye shift and of the 1P gun after the 1P lock.
inline void lockModel(int tick, bool lockModel, float hinge3pCm, float hinge1pCm, bool zoomed,
                      bool blocked)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d lockmodel=%d hinge3p=%.2fcm hinge1p=%.2fcm zoomed=%d eyeBlocked=%d\n",
                     tick, lockModel ? 1 : 0, hinge3pCm, hinge1pCm, zoomed ? 1 : 0, blocked ? 1 : 0);
        std::fflush(out);
    }
}

// [TEMP] lockModel: a look was cut because the eye would be in a wall or the ground.
inline void lookStop(int tick, float yawCut, float pitchCut)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d lookstop yawCut=%.3f pitchCut=%.3f\n", tick, yawCut, pitchCut);
        std::fflush(out);
    }
}

inline void left(const char* reason, int tick)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d leave %s\n", tick, reason);
        std::fflush(out);
    }
}

// One fire call: the deviation the shot starts from and the factor on its recoil force.
inline void shot(world::IObject* weapon, int tick, bool isDeployed, int count, float deviation,
                 float recoil)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d shot %s deployed=%d count=%d deviation=%.4f recoil=%.3f\n",
                     tick, weapon->getTemplate()->getName().c_str(), isDeployed ? 1 : 0, count,
                     deviation, recoil);
        std::fflush(out);
    }
}

// The HUD hint came on: the probe without aim found a support.
inline void hint(world::IObject* weapon, int tick, int pose, const Mat4& view, const Vec3& rest)
{
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d hint on %s pose=%d eye=%.2f,%.2f,%.2f rest=%.2f,%.2f,%.2f\n",
                     tick, weapon->getTemplate()->getName().c_str(), pose, view.m[12], view.m[13],
                     view.m[14], rest.x, rest.y, rest.z);
        std::fflush(out);
    }
}

inline void refused(const char* reason, int tick, int pose, const Vec3& eye)
{
    static const char* last = 0;
    static int lastTick = 0;
    if (reason == last && tick - lastTick >= 0 && tick - lastTick < 30)
        return;
    last = reason;
    lastTick = tick;
    if (std::FILE* const out = file())
    {
        std::fprintf(out, "tick=%d refused %s pose=%d eye=%.2f,%.2f,%.2f\n", tick, reason, pose,
                     eye.x, eye.y, eye.z);
        std::fflush(out);
    }
}

} // namespace tempbipod
} // namespace hfe
} // namespace dice

#undef BF2_TEMPBIPOD_ENABLED

#endif // GAME_TEMPBIPODLOG_H
