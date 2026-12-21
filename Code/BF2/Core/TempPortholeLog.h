// [TEMP] [CHOSEN, not recovered] Test log for porthole seats. Read-only: it changes no game state.
//
// Off unless BF2_LOG_PORTHOLE names a file ("0" is off too). Server and client need different
// files. openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence it when Core/TempLog.h is present.
// Every line is flushed and starts with the wall clock in milliseconds. The file stops growing
// after kMaxLines lines.
//
// [RETIRE-WHEN: porthole-seats-tested] test tree only.

#ifndef CORE_TEMPPORTHOLELOG_H
#define CORE_TEMPPORTHOLELOG_H

#if defined(__has_include)
#if __has_include("TempLog.h")
#include "TempLog.h"
#define BF2_TEMPPORTHOLE_HAS_TEMPLOG 1
#endif
#endif

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <utility>

namespace dice {
namespace hfe {
namespace tempporthole {

const unsigned long kMaxLines = 100000ul;

inline std::FILE* openFile()
{
    const char* const named = std::getenv("BF2_LOG_PORTHOLE");
    if (!named || !*named || std::strcmp(named, "0") == 0)
        return 0;
    std::FILE* const file = std::fopen(named, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP porthole] cannot open %s\n", named);
    else
        std::fprintf(stderr, "[TEMP porthole] logging to %s\n", named);
    return file;
}

inline std::FILE* file()
{
    static std::FILE* const opened = openFile();
    return opened;
}

inline bool enabled()
{
#if defined(BF2_TEMPPORTHOLE_HAS_TEMPLOG)
    if (!templog::enabled())
        return false;
#endif
    return file() != 0;
}

inline void line(const char* format, ...)
{
    static unsigned long written = 0;
    if (!enabled() || written >= kMaxLines)
        return;
    ++written;

    std::FILE* const out = file();
    const long long ms = static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    std::fprintf(out, "%lld ", ms);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(out, format, arguments);
    va_end(arguments);
    std::fputc('\n', out);
    std::fflush(out);
}

// One stay in a porthole seat. The "stay" lines answer whether the occupant, bot or player,
// shoots and what the shots hit: one every kReportMs while seated and one on leaving.
struct Stay
{
    std::string seat;
    bool isBot;
    bool muzzleLogged;
    long long entered;
    long long reported;
    unsigned int shots;                 // projectiles launched (server)
    unsigned int tracers;               // tracer rounds created (each side counts its own)
    unsigned int enemyHits;             // collisions with enemy soldiers (server)
    unsigned int friendlyHits;          // collisions with friendly soldiers (server)
    unsigned int otherHits;             // all other collisions, the own vehicle included
    unsigned int ownVehicleHits;

    // Target availability, sampled on the server (see Soldier.cpp). Times in milliseconds.
    long long sampled;                  // time of the last sample
    int targetState;                    // at the last sample: 0 no visible enemy, 1 in arc, 2 only outside
    long long inArcMs;                  // a visible enemy inside the port's arc
    long long inArcNearMs;              // ... one of them within kNearTarget metres
    long long inArcMovingMs;            // ... while the vehicle was faster than kMovingSpeed m/s
    long long outArcMs;                 // visible enemies, all outside the arc
    long long noEnemyMs;
    unsigned int shotsInArc;            // shots while the last sample was "in arc"
    float nearestInArc;                 // closest visible in-arc enemy of the stay, metres; 0 = none
    float lastX, lastY, lastZ;          // vehicle position at the last sample
};

const long long kReportMs = 10000;
const long long kSampleMs = 500;
const float kNearTarget = 100.0f;
const float kMaxTarget = 300.0f;        // farther enemies are not counted at all
const float kMovingSpeed = 3.0f;

inline long long nowMs()
{
    return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Keyed by side (true = server) and player id; a listen server has both in one process.
inline std::map<std::pair<bool, int>, Stay>& stays()
{
    static std::map<std::pair<bool, int>, Stay> map;
    return map;
}

inline Stay* stay(bool server, int player)
{
    if (!enabled())
        return 0;
    const std::map<std::pair<bool, int>, Stay>::iterator found =
        stays().find(std::make_pair(server, player));
    return found == stays().end() ? 0 : &found->second;
}

inline void report(bool server, int player, Stay& s, const char* when)
{
    s.reported = nowMs();
    line("%s stay %s p%d isBot=%d seat=%s seconds=%lld shots=%u tracers=%u enemyHits=%u friendlyHits=%u "
         "otherHits=%u ownVehicleHits=%u",
         server ? "server" : "client", when, player, s.isBot ? 1 : 0, s.seat.c_str(),
         (s.reported - s.entered) / 1000, s.shots, s.tracers, s.enemyHits, s.friendlyHits, s.otherHits,
         s.ownVehicleHits);
    if (server)
        line("server targets %s p%d isBot=%d seat=%s inArcMs=%lld inArcNearMs=%lld inArcMovingMs=%lld "
             "outArcOnlyMs=%lld noEnemyMs=%lld shotsInArc=%u shotsElse=%u nearestInArc=%.0f",
             when, player, s.isBot ? 1 : 0, s.seat.c_str(), s.inArcMs, s.inArcNearMs,
             s.inArcMovingMs, s.outArcMs, s.noEnemyMs, s.shotsInArc, s.shots - s.shotsInArc,
             s.nearestInArc);
}

inline void stayStarted(bool server, int player, bool isBot, const char* seat)
{
    if (!enabled())
        return;
    Stay& s = stays()[std::make_pair(server, player)];
    s.seat = seat;
    s.isBot = isBot;
    s.muzzleLogged = false;
    s.entered = s.reported = nowMs();
    s.shots = s.tracers = s.enemyHits = s.friendlyHits = s.otherHits = s.ownVehicleHits = 0;
    s.sampled = 0;
    s.targetState = 0;
    s.inArcMs = s.inArcNearMs = s.inArcMovingMs = s.outArcMs = s.noEnemyMs = 0;
    s.shotsInArc = 0;
    s.nearestInArc = s.lastX = s.lastY = s.lastZ = 0.0f;
}

inline void stayTick(bool server, int player)
{
    Stay* const s = stay(server, player);
    if (s && nowMs() - s->reported >= kReportMs)
        report(server, player, *s, "running");
}

inline void stayEnded(bool server, int player)
{
    Stay* const s = stay(server, player);
    if (!s)
        return;
    report(server, player, *s, "ended");
    stays().erase(std::make_pair(server, player));
}

} // namespace tempporthole
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPPORTHOLELOG_H
