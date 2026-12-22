// [CHOSEN, not recovered] Personal mod: mine ambush plan data and a sprinting point move, used by
// AIBotBehaviour/BBC4.cpp (decision) and AIBotBehaviourPattern/BBPC4.cpp (plan).
//
// Ambush kinds (tuning in Core/OpenBF2BotMines.h, openbf2.sv.ai.mines.ambush*):
// - AmbushRoad: an engineer sees an enemy ground vehicle ambushRoadMin..Max away that drives toward one
//   of its side's flags, with the bot inside the corridor between them and vehicle navmesh along the
//   line. It sprints to a point on that line ahead of the vehicle, throws 1-3 AT mines spread across
//   it and sprints 15 m to the side.
// - AmbushClose: an engineer sees an enemy ground vehicle closer than ambushCloseMax. It sprints at
//   the vehicle, throws one AT mine at it and sprints 15 m away from it.
// - AmbushClaymore: a sniper sees enemy soldiers ambushMin..Max away coming toward one of its side's
//   flags, with the bot in the corridor and on soldier navmesh. It places 1-2 claymores facing them a
//   few metres ahead, sprints about 10 m back toward the flag, goes prone and lets Fire take over.

#ifndef AI_AIDLL_AI_MAIN_BOTMINESAMBUSH_H
#define AI_AIDLL_AI_MAIN_BOTMINESAMBUSH_H

#include "../AIBotActionPlan/BAPAMoveToFinding.h"
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;

namespace botmines {

enum AmbushKind
{
    AmbushNone     = 0,
    AmbushRoad     = 1,
    AmbushClose    = 2,
    AmbushClaymore = 3,
    C4Bridge       = 4,   // spec ops: 2 C4 on a bridge segment, then blow at once or when an enemy is on it
    C4Flag         = 5,   // spec ops: 1-2 C4 at the cap spots, 30 m toward a friendly flag, prone, blow on capture
    C4Vehicle      = 6    // spec ops: sprint to an enemy vehicle near the flag, plant, sprint away, blow
};

inline const char* ambushName(int kind)
{
    static const char* const names[] = { "none", "road", "close", "claymore", "c4-bridge", "c4-flag", "c4-vehicle" };
    return kind >= 0 && kind <= 6 ? names[kind] : "none";
}

// Names of the plan's run to its first spot and its escape sprint.
inline const char* sprintToSpotReason(int kind)
{
    static const char* const names[] = { "mod: plan sprint to spot", "mod: AT mine road block, sprint to the spot",
                                         "mod: AT mine close attack, sprint to the vehicle", "mod: claymore ambush, sprint to the spot",
                                         "mod: C4 bridge, sprint to the bridge", "mod: C4 flag, sprint to the cap spot",
                                         "mod: C4 vehicle, sprint to the vehicle" };
    return kind >= 0 && kind <= 6 ? names[kind] : names[0];
}

inline const char* sprintEscapeReason(int kind)
{
    static const char* const names[] = { "mod: escape sprint", "mod: AT mine road block, sprint aside",
                                         "mod: AT mine close attack, sprint away", "mod: claymore ambush, sprint back toward the flag",
                                         "mod: C4 bridge, sprint away before detonating", "mod: C4 flag, sprint to the hide point",
                                         "mod: C4 vehicle, sprint away before detonating" };
    return kind >= 0 && kind <= 6 ? names[kind] : names[0];
}

struct AmbushPlan
{
    int          kind;          // AmbushKind
    int          weaponIndex;   // armament index of the mine
    unsigned int target;        // information handle of the vehicle / the closest soldier
    Vec3         runTo;         // road / claymore: where to throw from
    Vec3         look[3];       // road / claymore: where to look for each throw
    int          count;         // mines to throw
    Vec3         escape;        // road / claymore: where to sprint afterwards
    Vec3         stand[3];      // where to stand for each throw (claymore side steps, C4 points)
    Vec3         faceAt;        // C4 flag: what to look at after lying down
    bool         prone;         // lie down at the escape point
    bool         detonate;      // blow the C4 inside the plan (bridge at once, vehicle)
};

// A BAPAMoveToFinding that sprints for its whole length (the retail move sprints only out of an
// artillery zone). Same statement type, so the infantry interpreter runs it unchanged.
class SprintMoveToFinding : public BAPAMoveToFinding
{
public:
    // `reason` (a string literal) names the sprint; kept for readers of the plan, no log uses it.
    SprintMoveToFinding(Bot* bot, const Vec3& goal, float maxSpeed, float arriveSpeed, unsigned long long controls, int patternId,
                        const char* reason = "mod: plan sprint")
        : BAPAMoveToFinding(bot, goal, maxSpeed, arriveSpeed, 0, controls, patternId, 0.0f, 0.0f), m_sprinter(bot), m_goal(goal),
          m_reason(reason)
    {
    }

    virtual int update(Vec2& point, bool& reached, bool& done, float distance)
    {
        const int result = BAPAMoveToFinding::update(point, reached, done, distance);
        if (!done)
            setIsSprinting(m_sprinter, true, m_goal, 0xFFFFFFFFu);
        return result;
    }

private:
    Bot* m_sprinter;
    Vec3 m_goal;
    const char* m_reason;
};

} // namespace botmines
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_MAIN_BOTMINESAMBUSH_H
