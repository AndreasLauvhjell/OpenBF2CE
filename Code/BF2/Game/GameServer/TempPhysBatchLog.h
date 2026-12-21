// [TEMP] [CHOSEN, not recovered] Physics log for the bot-only batch test of tick rates (30/60/120 Hz).
//
// Off unless the environment variable BF2_LOG_PHYSBATCH names the log file. The file stops at 5 MB.
// openbf2.sv.debug.log 0 also silences it. Server only. Sums are written once per game minute and per map:
//   veh   per occupied vehicle type: speed, acceleration, turn rate, time off the ground, time standing, flips
//   foot  soldiers on foot: speed, jump height, fast falls
//   death all players: on foot, in a vehicle, while falling fast
//   proj  per projectile type that lives 0.6 s: speed in the first and third 0.2 s and the vertical acceleration
// Positions are compared over the same game time at every tick rate (0.1 s for speeds, 0.2 s for
// projectiles), so a difference between rates is a difference in the physics, not in the sampling.
// Reader: tools/physbatch/compare_physbatch.py (outside the repository).
//
// [RETIRE-WHEN: tickrate-physics-batch-compared] test tree only.

#ifndef GAME_GAMESERVER_TEMPPHYSBATCHLOG_H
#define GAME_GAMESERVER_TEMPPHYSBATCHLOG_H

#include "../../Core/SimulationTickRate.h"
#include "../../Core/System.h"
#include "../../Core/TempLog.h"
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"
#include "../../Physics/HeightmapCluster.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../IGame.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <set>
#include <string>

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;   // Core/Globals.cpp

} // namespace world

namespace tempphys {

inline std::FILE* openFile()
{
    const char* const path = std::getenv("BF2_LOG_PHYSBATCH");
    if (!path || !*path)
        return 0;
    std::FILE* const file = std::fopen(path, "a");
    if (!file)
        std::fprintf(stderr, "[TEMP phys] cannot open %s\n", path);
    return file;
}

inline std::FILE* log()
{
    static std::FILE* const file = openFile();
    if (!file || !templog::enabled() || std::ftell(file) >= 5L * 1024L * 1024L)
        return 0;
    return file;
}

struct VehicleSum
{
    VehicleSum()
        : samples(0), moving(0), speedSum(0), speedMax(0), accels(0), accelSum(0), turns(0), turnSum(0),
          air(0), still(0), flips(0) {}
    unsigned int samples, moving;
    double speedSum, speedMax;
    unsigned int accels;
    double accelSum;
    unsigned int turns;
    double turnSum;
    unsigned int air, still, flips;
};

struct FootSum
{
    FootSum() : moving(0), speedSum(0), speedMax(0), jumps(0), jumpSum(0), falls(0), fallSum(0) {}
    unsigned int moving;
    double speedSum, speedMax;
    unsigned int jumps;
    double jumpSum;
    unsigned int falls;
    double fallSum;
};

struct ProjectileSum
{
    ProjectileSum() : n(0), firstSum(0), thirdSum(0), gravitySum(0) {}
    unsigned int n;
    double firstSum, thirdSum, gravitySum;
};

struct VehicleState
{
    VehicleState() : tick(0), x(0), y(0), z(0), speed(-1), yaw(0), flipped(false) {}
    int tick;
    float x, y, z, speed, yaw;
    bool flipped;
};

struct PlayerState
{
    PlayerState()
        : tick(0), sampleTick(0), x(0), y(0), z(0), sx(0), sz(0), vy(0), alive(false), inVehicle(false),
          jumping(false), falling(false), jumpStart(0), jumpPeak(0), fallStart(0) {}
    int tick, sampleTick;
    float x, y, z, sx, sz, vy;
    bool alive, inVehicle, jumping, falling;
    float jumpStart, jumpPeak, fallStart;
};

struct ProjectileState
{
    ProjectileState() : lastTick(-1000), age(0) {}
    int lastTick, age;
    float x[4], y[4], z[4];
};

struct State
{
    State() : windowStart(0), deathsFoot(0), deathsVehicle(0), deathsFalling(0) {}
    std::string map;
    int windowStart;
    std::map<std::string, VehicleSum> vehicleSums;
    std::map<std::string, ProjectileSum> projectileSums;
    FootSum foot;
    unsigned int deathsFoot, deathsVehicle, deathsFalling;
    std::map<const world::IObject*, VehicleState> vehicles;
    std::map<int, PlayerState> players;
    std::map<const world::IObject*, ProjectileState> projectiles;
};

inline State& state()
{
    static State value;
    return value;
}

inline double ratio(double sum, unsigned int n) { return n ? sum / n : 0.0; }

inline void flush(std::FILE* file, State& s, int now)
{
    const int rate = tickrate::ticksPerSecond();
    const char* const map = s.map.c_str();
    const double seconds = static_cast<double>(now - s.windowStart) / rate;
    for (std::map<std::string, VehicleSum>::const_iterator it = s.vehicleSums.begin(); it != s.vehicleSums.end(); ++it)
    {
        const VehicleSum& v = it->second;
        std::fprintf(file,
                     "[TEMP phys] veh rate=%d map=%s name=%s sec=%.1f samples=%u moving=%u speed=%.3f speedmax=%.3f "
                     "accels=%u accel=%.3f turns=%u turn=%.3f air=%u still=%u flips=%u\n",
                     rate, map, it->first.c_str(), seconds, v.samples, v.moving, ratio(v.speedSum, v.moving),
                     v.speedMax, v.accels, ratio(v.accelSum, v.accels), v.turns, ratio(v.turnSum, v.turns), v.air,
                     v.still, v.flips);
    }
    std::fprintf(file,
                 "[TEMP phys] foot rate=%d map=%s sec=%.1f moving=%u speed=%.3f speedmax=%.3f jumps=%u jump=%.3f "
                 "falls=%u fall=%.3f\n",
                 rate, map, seconds, s.foot.moving, ratio(s.foot.speedSum, s.foot.moving), s.foot.speedMax,
                 s.foot.jumps, ratio(s.foot.jumpSum, s.foot.jumps), s.foot.falls,
                 ratio(s.foot.fallSum, s.foot.falls));
    std::fprintf(file, "[TEMP phys] death rate=%d map=%s sec=%.1f foot=%u vehicle=%u falling=%u\n", rate, map,
                 seconds, s.deathsFoot, s.deathsVehicle, s.deathsFalling);
    for (std::map<std::string, ProjectileSum>::const_iterator it = s.projectileSums.begin();
         it != s.projectileSums.end(); ++it)
    {
        const ProjectileSum& p = it->second;
        std::fprintf(file, "[TEMP phys] proj rate=%d map=%s name=%s n=%u first=%.3f third=%.3f gravity=%.3f\n", rate,
                     map, it->first.c_str(), p.n, ratio(p.firstSum, p.n), ratio(p.thirdSum, p.n),
                     ratio(p.gravitySum, p.n));
    }
    std::fflush(file);
    s.vehicleSums.clear();
    s.projectileSums.clear();
    s.foot = FootSum();
    s.deathsFoot = s.deathsVehicle = s.deathsFalling = 0;
}

/// A server projectile's update. Samples its position at 0, 0.2, 0.4 and 0.6 s of flight.
inline void projectile(const world::IObject& object)
{
    if (!log() || !object.getTemplate())
        return;
    State& s = state();
    const int now = static_cast<int>(WorldPref::getTickCount());
    const int step = tickrate::ticksPerSecond() / 5;
    ProjectileState& p = s.projectiles[&object];
    if (p.lastTick == now)
        return;
    p.age = (p.lastTick == now - 1) ? p.age + 1 : 0;   // a gap means a reused (cached) projectile
    p.lastTick = now;
    if (step <= 0 || p.age > 3 * step || p.age % step != 0)
        return;
    const int index = p.age / step;
    const Vec3& at = object.getAbsolutePosition();
    p.x[index] = at.x;
    p.y[index] = at.y;
    p.z[index] = at.z;
    if (index != 3)
        return;
    const double first = std::sqrt((p.x[1] - p.x[0]) * (p.x[1] - p.x[0]) + (p.y[1] - p.y[0]) * (p.y[1] - p.y[0])
                                   + (p.z[1] - p.z[0]) * (p.z[1] - p.z[0])) * 5.0;
    const double third = std::sqrt((p.x[3] - p.x[2]) * (p.x[3] - p.x[2]) + (p.y[3] - p.y[2]) * (p.y[3] - p.y[2])
                                   + (p.z[3] - p.z[2]) * (p.z[3] - p.z[2])) * 5.0;
    const double gravity = ((p.y[3] - p.y[2]) - (p.y[2] - p.y[1])) * 25.0;
    // Standing objects (mines, packs) and bounces are not flight.
    if (first < 2.0 || third < 2.0 || std::fabs(gravity) > 60.0)
        return;
    ProjectileSum& sum = s.projectileSums[object.getTemplate()->getName()];
    ++sum.n;
    sum.firstSum += first;
    sum.thirdSum += third;
    sum.gravitySum += gravity;
}

/// Called once per server tick while the round is playing.
inline void serverTick()
{
    std::FILE* const file = log();
    if (!file || !game || !world::playerManager)
        return;
    State& s = state();
    const int now = static_cast<int>(WorldPref::getTickCount());
    const int rate = tickrate::ticksPerSecond();
    const int interval = rate / 10;
    if (interval <= 0)
        return;
    const std::string map = game->getCurrentMapName();
    if (map != s.map)
    {
        if (!s.map.empty())
            flush(file, s, now);
        s.map = map;
        s.windowStart = now;
        s.vehicles.clear();
        s.players.clear();
        s.projectiles.clear();
    }
    else if (now - s.windowStart >= 60 * rate || now < s.windowStart)
    {
        flush(file, s, now);
        s.windowStart = now;
        s.projectiles.clear();
    }

    const bool sample = now % interval == 0;
    std::set<const world::IObject*> seen;
    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        world::IPlayer* const player = *it;
        if (!player)
            continue;
        PlayerState& p = s.players[player->getId()];
        const bool alive = player->getIsAlive();
        world::IObject* const vehicle = alive ? player->getVehicle() : 0;
        if (!alive || !vehicle)
        {
            if (p.alive && !alive && p.tick == now - 1)
            {
                if (p.inVehicle)
                    ++s.deathsVehicle;
                else
                    ++s.deathsFoot;
                if (p.vy < -8.0f)
                    ++s.deathsFalling;
            }
            p = PlayerState();
            continue;
        }
        const bool inVehicle = vehicle != player->getDefaultVehicle();
        const world::IObject* root = vehicle;
        while (root->getParent())
            root = root->getParent();
        const Vec3& at = root->getAbsolutePosition();
        bool continuous = p.alive && p.tick == now - 1 && p.inVehicle == inVehicle;
        if (continuous)
        {
            const float dx = at.x - p.x, dy = at.y - p.y, dz = at.z - p.z;
            if (dx * dx + dy * dy + dz * dz > 100.0f)   // a teleport, not movement
                continuous = false;
        }
        if (!continuous)
        {
            p = PlayerState();
            p.sampleTick = -1000000;
        }
        else if (!inVehicle)
        {
            const float vy = (at.y - p.y) * rate;
            if (!p.jumping && vy > 2.5f)
            {
                p.jumping = true;
                p.jumpStart = p.y;
                p.jumpPeak = at.y;
            }
            if (p.jumping)
            {
                if (at.y > p.jumpPeak)
                    p.jumpPeak = at.y;
                if (vy <= 0.0f)
                {
                    const float height = p.jumpPeak - p.jumpStart;
                    if (height > 0.4f && height < 3.0f)
                    {
                        ++s.foot.jumps;
                        s.foot.jumpSum += height;
                    }
                    p.jumping = false;
                }
            }
            if (!p.falling && vy < -6.0f)
            {
                p.falling = true;
                p.fallStart = p.y;
            }
            else if (p.falling && vy > -1.0f)
            {
                ++s.foot.falls;
                s.foot.fallSum += p.fallStart - at.y;
                p.falling = false;
            }
            p.vy = vy;
        }
        else
            p.vy = (at.y - p.y) * rate;

        p.alive = true;
        p.inVehicle = inVehicle;
        p.tick = now;
        p.x = at.x;
        p.y = at.y;
        p.z = at.z;

        if (!sample)
            continue;
        if (!inVehicle)
        {
            if (p.sampleTick == now - interval)
            {
                const double speed = std::sqrt((at.x - p.sx) * (at.x - p.sx) + (at.z - p.sz) * (at.z - p.sz)) * 10.0;
                if (speed > 0.5)
                {
                    ++s.foot.moving;
                    s.foot.speedSum += speed;
                    if (speed > s.foot.speedMax)
                        s.foot.speedMax = speed;
                }
            }
            p.sampleTick = now;
            p.sx = at.x;
            p.sz = at.z;
            continue;
        }
        if (!seen.insert(root).second || !root->getTemplate())
            continue;   // one sample per vehicle, whatever the crew size
        const Mat4& transform = root->getAbsoluteTransformation();
        const float yaw = std::atan2(transform.m[8], transform.m[10]) * 57.29578f;
        const bool flipped = transform.m[5] < 0.3f;
        VehicleState& v = s.vehicles[root];
        if (v.tick == now - interval)
        {
            VehicleSum& sum = s.vehicleSums[root->getTemplate()->getName()];
            const float dx = at.x - v.x, dy = at.y - v.y, dz = at.z - v.z;
            const float speed = std::sqrt(dx * dx + dy * dy + dz * dz) * 10.0f;
            if (speed < 500.0f)
            {
                ++sum.samples;
                if (speed > 1.0f)
                {
                    ++sum.moving;
                    sum.speedSum += speed;
                    if (speed > sum.speedMax)
                        sum.speedMax = speed;
                    float turn = std::fabs(yaw - v.yaw);
                    if (turn > 180.0f)
                        turn = 360.0f - turn;
                    if (turn > 0.1f)
                    {
                        ++sum.turns;
                        sum.turnSum += turn * 10.0f;
                    }
                    if (v.speed >= 0.0f && speed - v.speed > 0.05f)
                    {
                        ++sum.accels;
                        sum.accelSum += (speed - v.speed) * 10.0f;
                    }
                }
                else
                    ++sum.still;
                if (world::heightmapCluster
                    && at.y - static_cast<world::IHeightmapCluster*>(world::heightmapCluster)
                                  ->getHeightInWorldCoords(at.x, at.z) > 3.0f)
                    ++sum.air;
                if (flipped && !v.flipped)
                    ++sum.flips;
                v.speed = speed;
            }
        }
        else
            v.speed = -1.0f;
        v.tick = now;
        v.x = at.x;
        v.y = at.y;
        v.z = at.z;
        v.yaw = yaw;
        v.flipped = flipped;
    }
}

} // namespace tempphys
} // namespace hfe
} // namespace dice

#endif // GAME_GAMESERVER_TEMPPHYSBATCHLOG_H
