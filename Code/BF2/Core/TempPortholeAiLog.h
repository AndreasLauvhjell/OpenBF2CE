// [TEMP] [CHOSEN, not recovered] Why does a bot in a porthole seat not shoot? Counts, per bot and
// seat, how far enemies get through BBFire::calculateUrgency and what the aim conditions answer.
// Read-only. Writes into the porthole server log (Core/TempPortholeLog.h) from the AI module.
// One "ai fire" line per bot every kReportMs of evaluation; the counters restart after each line.
//
// [RETIRE-WHEN: porthole-seats-tested] test tree only.

#ifndef CORE_TEMPPORTHOLEAILOG_H
#define CORE_TEMPPORTHOLEAILOG_H

#include "TempPortholeLog.h"

#include <cmath>
#include <map>
#include <string>

namespace dice {
namespace hfe {
namespace tempporthole {

struct FireProbe
{
    std::string seat;
    long long since;
    unsigned int evals;             // full evaluations
    unsigned int poseBlocked;       // left early: passenger seat with soldier pose 4
    unsigned int noPlugIn;          // left early: unit, physical, armament or control info missing
    unsigned int mobileSeat;        // the equipment has a mobile part: no static camera check
    unsigned int sensed;            // sensed objects walked
    unsigned int enemies;           // seen, living enemies
    unsigned int feedback;          // skipped: recent fire feedback
    unsigned int indirect;          // not seen directly
    unsigned int camRejected;       // outside the seat's camera directions
    unsigned int camPassed;
    unsigned int noWeapon;          // no weapon has strength against it, or no ammunition
    unsigned int outOfRange;
    unsigned int unoccupied;
    unsigned int scored;            // reached the score
    unsigned int chosen;            // evaluations that ended with a target
    unsigned int aimYes[3];         // aim conditions: whole direction, pitch, yaw
    unsigned int aimNo[3];
    float urgency;                  // of the last evaluation with a target
    int weapons;                    // size of the armament's weapon list
    float rejYaw, rejPitch, rejDistance, rejOffset;   // last rejected enemy, degrees and metres,
                                                      // in the seat object's own frame
};

inline bool isPortholeSeatName(const std::string& name)
{
    return name.find("assenger") != std::string::npos && name.find("apc_") != std::string::npos;
}

inline std::map<int, FireProbe>& fireProbes()
{
    static std::map<int, FireProbe> map;
    return map;
}

inline void reportFire(int bot, FireProbe& p)
{
    line("ai fire bot=%d seat=%s evals=%u pose=%u noPlugIn=%u mobile=%u weapons=%d sensed=%u "
         "enemies=%u feedback=%u indirect=%u camRej=%u camPass=%u noWeapon=%u outOfRange=%u "
         "unoccupied=%u scored=%u chosen=%u urgency=%.3f aim=%u/%u pitch=%u/%u yaw=%u/%u "
         "rej(yaw=%.0f pitch=%.0f dist=%.0f offset=%.0f)",
         bot, p.seat.c_str(), p.evals, p.poseBlocked, p.noPlugIn, p.mobileSeat, p.weapons, p.sensed,
         p.enemies, p.feedback, p.indirect, p.camRejected, p.camPassed, p.noWeapon, p.outOfRange,
         p.unoccupied, p.scored, p.chosen, p.urgency, p.aimYes[0], p.aimNo[0], p.aimYes[1],
         p.aimNo[1], p.aimYes[2], p.aimNo[2], p.rejYaw, p.rejPitch, p.rejDistance, p.rejOffset);
}

// The probe of a bot's porthole seat, or null for any other equipment or with the log off.
inline FireProbe* fireProbe(int bot, const std::string& equipment)
{
    if (!enabled() || !isPortholeSeatName(equipment))
        return 0;
    FireProbe& p = fireProbes()[bot];
    const long long now = nowMs();
    const bool moved = p.seat != equipment;
    if (!moved && p.since && now - p.since >= kReportMs)
        reportFire(bot, p);
    if (moved || !p.since || now - p.since >= kReportMs)
    {
        p = FireProbe();
        p.seat = equipment;
        p.since = now;
    }
    return &p;
}

inline void aimAnswer(int bot, const std::string& equipment, int which, bool yes)
{
    FireProbe* const p = fireProbe(bot, equipment);
    if (p)
        ++(yes ? p->aimYes : p->aimNo)[which];
}

// One "ai aim" line per bot at most every 2 s: the answer of BAPConObjectValidAiming. `seat` is the
// seat's absolute transformation, (x, y, z) the solved firing direction. seatYaw is that direction's
// yaw in the seat's own frame in degrees (stern seat: near 180), solved whether the aim was solved,
// camera whether the seat's camera check accepted the direction.
inline void aimSample(int bot, const std::string& equipment, const float* seat, float x, float y,
                      float z, bool solved, bool camera)
{
    if (!enabled() || !isPortholeSeatName(equipment))
        return;
    static std::map<int, long long> last;
    const long long now = nowMs();
    long long& at = last[bot];
    if (at && now - at < 2000)
        return;
    at = now;
    const float right = x * seat[0] + y * seat[1] + z * seat[2];
    const float forward = x * seat[8] + y * seat[9] + z * seat[10];
    line("ai aim bot=%d seat=%s solved=%d camera=%d dir=(%.2f %.2f %.2f) seatYaw=%.0f",
         bot, equipment.c_str(), solved ? 1 : 0, camera ? 1 : 0, x, y, z,
         std::atan2(right, forward) * 57.29578f);
}

// `m` is the seat object's transformation (rows right, up, forward, position).
inline void rejected(FireProbe& p, const float* m, float x, float y, float z, float offsetRadians)
{
    const float dx = x - m[12], dy = y - m[13], dz = z - m[14];
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float right = dx * m[0] + dy * m[1] + dz * m[2];
    const float up = dx * m[4] + dy * m[5] + dz * m[6];
    const float forward = dx * m[8] + dy * m[9] + dz * m[10];
    p.rejYaw = std::atan2(right, forward) * 57.29578f;
    p.rejPitch = distance > 0.001f ? std::asin(up / distance) * 57.29578f : 0.0f;
    p.rejDistance = distance;
    p.rejOffset = offsetRadians * 57.29578f;
}

} // namespace tempporthole
} // namespace hfe
} // namespace dice

#endif // CORE_TEMPPORTHOLEAILOG_H
