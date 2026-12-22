// [CHOSEN, not recovered] Personal mod: ground vehicle driving changes for bots. Retail
// (libaidll.so ia-32: EntryCarMoveTo::execute 0x2C3C40, CarControl::actionStatusDecision 0x2BB970,
// Ghidra addresses) slows a car down towards every intermediate path point and caps it at 2-5 m/s
// whenever the navmesh ahead is not almost fully clear. Two changes, each with its own switch for
// A/B runs (environment of the server process, read once):
//   BF2_BOTDRIVE_APPROACH=0  retail approach slowdown (towards the current path point)
//   BF2_BOTDRIVE_SPACE=0     retail car front-space band (5 m/s cap below a 0.95 front ratio)
// Unset or any other value enables the change.

#ifndef AI_AIDLL_AI_MAIN_BOTDRIVETUNING_H
#define AI_AIDLL_AI_MAIN_BOTDRIVETUNING_H

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIBotActionPlan/BAPAMoveTo.h"
#include "CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace botdrivefix {

inline bool switchOn(const char* name)
{
    const char* const value = std::getenv(name);
    return !(value && std::strcmp(value, "0") == 0);
}

// Change A: slow down towards the move's goal, not towards each intermediate path point.
inline bool approachToGoal()
{
    static const bool on = switchOn("BF2_BOTDRIVE_APPROACH");
    return on;
}

// Change B: the car's speed limit grows smoothly with the free space ahead
// (maxSpeed - (1 - ratio) * (maxSpeed - 2) for every ratio >= 0, the formula retail only uses
// above 0.95). Below ratio 0 (an obstacle inside 1.3 radii) the retail band stays.
inline bool smoothSpaceLimit()
{
    static const bool on = switchOn("BF2_BOTDRIVE_SPACE");
    return on;
}

// The distance the move entries slow down against. Retail: `pointDistance`, the distance to the
// path point the entry steers at. With change A, while the path-finding move has a later path point,
// the straight-line distance to the move's goal is used instead (never less than `pointDistance`),
// so the vehicle keeps its speed past intermediate points. Corners still slow it down through the
// entries' path bend factor (BotNavigation::getLargestAngleDiff).
inline float approachDistance(Bot* bot, BAPAMoveTo* moveTo, const Vec2& position, float pointDistance)
{
    if (!approachToGoal() || !moveTo->usesPathfinding())
        return pointDistance;
    BotNavigation* const navigation = bot->getBotNavigation();
    Vec2 next;
    if (!navigation || !navigation->getSecondPoint(next))
        return pointDistance;
    const Vec3& goal = moveTo->getCoordinate();
    const float dx = goal.x - position.x;
    const float dz = goal.z - position.y;
    const float goalDistance = std::sqrt(dx * dx + dz * dz);
    return goalDistance > pointDistance ? goalDistance : pointDistance;
}

// Change E: a vehicle that is driving (move-to status 0) must have held its current status for
// BF2_BOTDRIVE_HOLD seconds (default 0.7, 0 = retail) before CarControl / TankControl may switch it
// into a manoeuvre (turn, pass, avoid). Leaving a manoeuvre back to driving is never delayed, and
// real blockages still switch at once: stuck, the front space under 0.7 radii, or a switch to
// reverse (8), back off (12) or pass backwards (13, 14). Stops the drive / turn / avoid flapping
// every tick that the drive log showed in run 9.
inline float holdTime()
{
    static float hold = -1.0f;
    if (hold < 0.0f)
    {
        hold = 0.7f;
        const char* const value = std::getenv("BF2_BOTDRIVE_HOLD");
        if (value)
        {
            const float parsed = static_cast<float>(std::atof(value));
            hold = parsed > 0.0f ? (parsed > 5.0f ? 5.0f : parsed) : 0.0f;
        }
    }
    return hold;
}

inline std::map<const Bot*, double>& lastStatusChange()
{
    static std::map<const Bot*, double> table;
    return table;
}

// Called at the end of actionStatusDecision with the status the call started from.
inline void holdStatus(Bot* bot, int before, float front, float radius, bool stuck)
{
    const float hold = holdTime();
    if (!(hold > 0.0f))
        return;
    BotMain* const botMain = static_cast<BotMain*>(bot);
    const int after = botMain->getMoveToStatus();
    if (after == before)
        return;
    const double t = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    double& last = lastStatusChange()[bot];
    const bool entering = before == 0 && after != 0;
    const bool emergency = stuck || front < radius * 0.7f || after == 8 || after == 12 || after == 13
                           || after == 14;
    if (entering && !emergency && t - last < hold)
    {
        botMain->setMoveToStatus(before);
        return;
    }
    last = t;
}

// Change F (pure pursuit): steer at the first path point at least max(8, min(25, speed + radius))
// metres ahead instead of at the current path point, so a vehicle cuts the polygon-edge zig-zag
// of the navmesh path. Path-finding moves only, and only while a later path point exists.
// BF2_BOTDRIVE_PURSUIT=0 = retail.
inline bool pursuit()
{
    static const bool on = switchOn("BF2_BOTDRIVE_PURSUIT");
    return on;
}

// Replaces `point` (the entry's steering point) with the look-ahead point. Returns true when it did.
inline bool lookAhead(Bot* bot, BAPAMoveTo* moveTo, const Vec2& position, float speed, float radius, Vec2& point)
{
    if (!pursuit() || !moveTo->usesPathfinding())
        return false;
    BotNavigation* const navigation = bot->getBotNavigation();
    Vec2 next;
    if (!navigation || !navigation->getSecondPoint(next))
        return false;
    float reach = speed + radius;
    if (reach < 8.0f)
        reach = 8.0f;
    if (reach > 25.0f)
        reach = 25.0f;
    Vec2 ahead = point;
    navigation->getFirstPointBeyondDist(position, reach, ahead);
    point = ahead;
    return true;
}

// Change G (BF2_BOTDRIVE_PATHFRONT=0 = retail): the free space ahead comes from a straight navmesh
// trace along the facing. Run 12 showed tanks and cars with the steering point straight ahead
// (angle 0) whose trace still stopped about 6 m out, so they flapped drive / turn back and drove
// at 22-30 % of their max speed. While the steering point (a path point, so on the navmesh corridor)
// is within about 20 degrees of the facing, the front space is at least the distance to it.
// Tank status 11 also needs room ahead before it drives on (BF2_BOTDRIVE_TANKTURN=0 = retail).
inline bool tankTurnFix()
{
    static const bool on = switchOn("BF2_BOTDRIVE_TANKTURN");
    return on;
}

inline bool pathFrontOn()
{
    static const bool on = switchOn("BF2_BOTDRIVE_PATHFRONT");
    return on;
}

// Optimised after run 13 (cars moving to an object were still space-bound 36 % of the time): full
// trust within about 20 degrees (dot 0.94), fading linearly to none at about 37 degrees (dot 0.8),
// so a steering point slightly off the nose still counts; the trusted distance is never below the
// look-ahead minimum of 8 m, so a near steering point on the final approach does not shrink it.
inline float pathFront(float front, float traceLength, float dot, float pathDistance)
{
    if (!pathFrontOn() || dot < 0.8f)
        return front;
    float trusted = pathDistance > 8.0f ? pathDistance : 8.0f;
    if (trusted > traceLength)
        trusted = traceLength;
    if (!(trusted > front))
        return front;
    const float weight = dot >= 0.94f ? 1.0f : (dot - 0.8f) / 0.14f;
    return front + (trusted - front) * weight;
}

} // namespace botdrivefix
} // namespace ai
} // namespace hfe
} // namespace dice

#endif
