// [TEMP] [CHOSEN, not recovered] Altimeter log of the vehicle HUD (client only).
//
// Off unless the environment variable BF2_LOG_ALTIMETER names the log file; with it unset nothing is
// opened and nothing is written. The file stops growing at 5 MB. openbf2.debug.log 0 also silences it.
// One line per second of real time while the local player is in a vehicle, written from
// HudVehicleInformation::updateVehicleAngles (Menu/HudVehicleFrontiers.cpp).
//
// How to read a line (all lengths in metres):
//   tick, t, rate     simulation tick, world time (s), simulation rate (Hz)
//   calls             how often the HUD update ran since the previous line (about the frame rate)
//   vehicle, root     template names of the object the HUD reads and of its root; sameAsRoot 1 = it is the root
//   transformY        m[13] of the vehicle's absolute transformation: the number the altimeter is made from
//   sea               the sea level the HUD subtracts
//   altitude          ceil(transformY - sea), the number the HUD computes
//   shown             the text now stored in the HUD variable "AltitudeString" (compare with altitude)
//   rootY             m[13] of the root's absolute transformation
//   physPosY          y of the vehicle's physics node (absolute position)
//   physTransformY    m[13] of the physics node's absolute transformation
//   speedY            the physics node's vertical speed (m/s); speed = shown speed text (x10)
//   climbNeedle       the value of the HUD variable "VehicleElevationSpeedAngle"
//   hasPhysics        0 = the object has no physics node (speed and climb are not updated)
// altitude and shown should be equal and follow transformY; transformY should follow rootY and physPosY.
//
// [RETIRE-WHEN: altimeter-checked] test tree only.

#ifndef MENU_TEMPALTIMETERLOG_H
#define MENU_TEMPALTIMETERLOG_H

#if !DEDICATED

#include "../Core/SimulationTickRate.h"
#include "../Core/System.h"
#include "../Core/TempLog.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace dice {
namespace hfe {
namespace tempalt {

// Opens the file named by BF2_LOG_ALTIMETER for appending, or returns null.
inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_ALTIMETER");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
    {
        std::fprintf(stderr, "[TEMP altimeter] cannot open %s\n", path);
        return 0;
    }
    std::fprintf(file, "# [TEMP altimeter] one [TEMP alt] line per second of real time in a vehicle; stops at 5 MB\n");
    std::fprintf(file, "# simulation rate at open: %d Hz. altitude = ceil(transformY - sea); shown = text in HUD variable AltitudeString\n",
                 tickrate::ticksPerSecond());
    std::fprintf(file, "# compare: altitude with shown, and transformY with rootY and physPosY. Column list: see Menu/TempAltimeterLog.h\n");
    std::fflush(file);
    std::fprintf(stderr, "[TEMP altimeter] logging to %s\n", path);
    return file;
}

// The log file, or null while altimeter logging is off.
inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    return templog::enabled() ? file : 0;
}

// One HUD update of a vehicle. Writes at most one line per second of real time.
inline void probe(const char* vehicleName, const char* rootName, bool sameAsRoot, float transformY, float seaLevel,
                  int altitude, const char* shownAltitude, const char* shownSpeed, float climbNeedle,
                  float rootY, bool hasPhysics, float physicsPositionY, float physicsTransformY, float speedY)
{
    std::FILE* const file = log();
    if (!file)
        return;

    static unsigned int callsSinceLine = 0;
    static long long bytesWritten = 0;
    static bool stopped = false;
    static std::chrono::steady_clock::time_point lastLine;
    static bool haveLast = false;

    ++callsSinceLine;
    if (stopped)
        return;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    if (haveLast && std::chrono::duration_cast<std::chrono::milliseconds>(now - lastLine).count() < 1000)
        return;
    haveLast = true;
    lastLine = now;

    if (bytesWritten > 5LL * 1024 * 1024)
    {
        std::fprintf(file, "# size cap of 5 MB reached, logging stopped\n");
        std::fflush(file);
        stopped = true;
        return;
    }

    const int written = std::fprintf(file,
        "[TEMP alt] tick=%d t=%.3f rate=%d calls=%u vehicle=%s root=%s sameAsRoot=%d transformY=%.3f sea=%.3f "
        "altitude=%d shown=%s rootY=%.3f hasPhysics=%d physPosY=%.3f physTransformY=%.3f speedY=%.3f speed=%s "
        "climbNeedle=%.4f\n",
        WorldPref::getTickCount(), WorldPref::getWorldTime(), tickrate::ticksPerSecond(), callsSinceLine,
        vehicleName ? vehicleName : "-", rootName ? rootName : "-", sameAsRoot ? 1 : 0, transformY, seaLevel,
        altitude, shownAltitude ? shownAltitude : "-", rootY, hasPhysics ? 1 : 0, physicsPositionY,
        physicsTransformY, speedY, shownSpeed ? shownSpeed : "-", climbNeedle);
    if (written > 0)
        bytesWritten += written;
    callsSinceLine = 0;
    std::fflush(file);
}

} // namespace tempalt
} // namespace hfe
} // namespace dice

#endif // !DEDICATED

#endif // MENU_TEMPALTIMETERLOG_H
