// [TEMP] [CHOSEN, not recovered] Vehicle drop log (server side, where the landing is decided).
//
// Off unless the environment variable BF2_LOG_VDROP names the log file; with it unset nothing is opened
// and nothing is written. The file stops at 5 MB. openbf2.sv.debug.log 0 (or openbf2.debug.log 0 on a
// client) also silences it. Written from DropVehicle (Game/Objects/Game/DropVehicle.cpp).
//
// Events: attach (vehicle and parachute created), air (once per second of real time while not landed),
// stationaryStart / stationaryReset (the stationary time starts or goes back to 0), landed, chuteRemoved.
// Columns (metres, seconds, m/s):
//   tick, t, rate          simulation tick, world time, simulation rate (Hz)
//   vehicle, id            vehicle template name and the drop controller's address (one id per drop)
//   height                 vehicle y minus the terrain height below it (not water, not buildings)
//   vSpeed, speed          vertical speed and speed of the vehicle's physics node
//   inAir                  the physics node's in-air flag
//   moved                  distance moved since the previous update (one tick)
//   movedLimit             the landing test's distance per tick (0.1 m at 30 Hz, 0.1 x 30 / rate otherwise)
//   stationary             seconds the drop has moved less than movedLimit per tick (landed above 0.5)
//   onGround, groundLimit  ticks on the ground in a row, and the count it must exceed to land
//   chute                  1 while the drop still has its parachute
//
// [RETIRE-WHEN: vehicle-drop-tickrate-verified] test tree only.

#ifndef GAME_OBJECTS_GAME_TEMPVEHICLEDROPLOG_H
#define GAME_OBJECTS_GAME_TEMPVEHICLEDROPLOG_H

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../ObjectLayoutAccess.h"
#include "../../../Core/SimulationTickRate.h"
#include "../../../Core/System.h"
#include "../../../Core/TempLog.h"
#include "../../../Physics/HeightmapCluster.h"
#include "../../../Physics/IPhysicsNode.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace dice {
namespace hfe {
namespace world {
extern IBase* heightmapCluster;
} // namespace world

namespace tempvdrop {

// Opens the file named by BF2_LOG_VDROP for appending, or returns null.
inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_VDROP");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
    {
        std::fprintf(stderr, "[TEMP vdrop] cannot open %s\n", path);
        return 0;
    }
    std::fprintf(file, "# [TEMP vdrop] vehicle drop log; simulation rate at open %d Hz; stops at 5 MB\n",
                 tickrate::ticksPerSecond());
    std::fprintf(file, "# events: attach, air (1 per s), stationaryStart, stationaryReset, landed, chuteRemoved. "
                       "Landed when stationary > 0.5 s or onGround > groundLimit. Columns: see TempVehicleDropLog.h\n");
    std::fflush(file);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    return templog::enabled() ? file : 0;
}

inline bool enabled() { return log() != 0; }

// One line for one drop. Stops writing for good at 5 MB.
inline void line(const char* event, const void* drop, world::IObject* vehicle, float moved, float movedLimit,
                 float stationary, int onGround, int groundLimit, bool chute)
{
    std::FILE* const file = log();
    if (!file || !vehicle)
        return;
    static long long bytesWritten = 0;
    static bool stopped = false;
    if (stopped)
        return;
    if (bytesWritten > 5LL * 1024 * 1024)
    {
        std::fprintf(file, "# size cap of 5 MB reached, logging stopped\n");
        std::fflush(file);
        stopped = true;
        return;
    }

    const Vec3 p = vehicle->getAbsolutePosition();
    float height = 0.0f;
    if (world::heightmapCluster)
        height = p.y - static_cast<world::IHeightmapCluster*>(world::heightmapCluster)->getHeightInWorldCoords(p.x, p.z);
    Vec3 v = Vec3::getZero();
    bool inAir = false;
    world::IPhysicsNode* const node =
        static_cast<world::IPhysicsNode*>(world::object_detail::LayoutAccess::physicsNode(vehicle));
    if (node)
    {
        v = node->getPositionalSpeed();
        inAir = node->getIsInAir();
    }
    const int written = std::fprintf(file,
        "[TEMP vdrop] %s tick=%d t=%.3f rate=%d vehicle=%s id=%p height=%.2f vSpeed=%.2f speed=%.2f inAir=%d "
        "moved=%.4f movedLimit=%.4f stationary=%.3f onGround=%d groundLimit=%d chute=%d\n",
        event, WorldPref::getTickCount(), WorldPref::getWorldTime(), tickrate::ticksPerSecond(),
        vehicle->getTemplate()->getName().c_str(), drop, height, v.y,
        std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), inAir ? 1 : 0, moved, movedLimit, stationary, onGround,
        groundLimit, chute ? 1 : 0);
    if (written > 0)
        bytesWritten += written;
    std::fflush(file);
}

// True at most once per second of real time for one drop.
inline bool secondDue(const void* drop)
{
    static std::map<const void*, std::chrono::steady_clock::time_point> last;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    std::map<const void*, std::chrono::steady_clock::time_point>::iterator it = last.find(drop);
    if (it != last.end() && std::chrono::duration_cast<std::chrono::milliseconds>(now - it->second).count() < 1000)
        return false;
    last[drop] = now;
    return true;
}

// Whether this drop's stationary time was above zero at the previous update.
inline bool& wasStationary(const void* drop)
{
    static std::map<const void*, bool> flags;
    return flags[drop];
}

} // namespace tempvdrop
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_TEMPVEHICLEDROPLOG_H
