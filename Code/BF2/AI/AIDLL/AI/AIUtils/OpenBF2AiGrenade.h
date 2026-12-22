// [CHOSEN, not recovered] Personal mod: AIDLL access to the openbf2.sv.ai.bot.grenade* switches
// (AIInterface/OpenBF2AiGrenadeSettings.h). Header only, so no new AIDLL translation unit.

#ifndef AI_AIDLL_AI_AIUTILS_OPENBF2AIGRENADE_H
#define AI_AIDLL_AI_AIUTILS_OPENBF2AIGRENADE_H

#include "../../../AIInterface/OpenBF2AiGrenadeSettings.h"
#include "../../../../Core/ClassManager.h"

#include "../../../../Math/Vec3.h"

#include <map>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {

class Bot;
class Information;
class WeaponInfo;

namespace openbf2grenade {

/// The published grenade settings block, or null while no grenade switch has been set (vanilla).
inline const OpenBF2AiGrenadeSettings* settings()
{
    static const OpenBF2AiGrenadeSettings* cached = 0;
    if (!cached && classManager)
        cached = static_cast<const OpenBF2AiGrenadeSettings*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiGrenadeSettingsName)));
    return cached;
}

/// grenadeMinRange for the side, or 0 (vanilla) when the switches are not published.
inline float minRange(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    return s ? s->effective(OpenBF2AiGrenadeSettings::kMinRange, side) : 0.0f;
}

/// True when grenadeLog is 1 for the side (the [AI grenade] lines are written for its bots).
inline bool logEnabled(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    return s && s->effective(OpenBF2AiGrenadeSettings::kLog, side) == 1.0f;
}

/// grenadeWarnRadius for the side when grenadeWarnFriendlies is 1 there, else 0 (vanilla: no warning).
inline float warnRadius(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    if (!s || s->effective(OpenBF2AiGrenadeSettings::kWarnFriendlies, side) != 1.0f)
        return 0.0f;
    return s->effective(OpenBF2AiGrenadeSettings::kWarnRadius, side);
}

/// True when grenadeCheckAllThrows is 1 for the side (every hand-grenade throw gets the friendly check).
inline bool checkAllThrows(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    return s && s->effective(OpenBF2AiGrenadeSettings::kCheckAllThrows, side) == 1.0f;
}

/// True when grenadeShiftAim is 1 for the side.
inline bool shiftAimEnabled(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    return s && s->effective(OpenBF2AiGrenadeSettings::kShiftAim, side) == 1.0f;
}

/// True when grenadeTraceAllThrows is 1 for the side.
inline bool traceAllThrows(int side)
{
    const OpenBF2AiGrenadeSettings* const s = settings();
    return s && s->effective(OpenBF2AiGrenadeSettings::kTraceAllThrows, side) == 1.0f;
}

/// The last grenadeShiftAim scoring of a bot (BAPWrapperAiming, every aiming tick).
struct ShiftRecord
{
    double time;
    bool ok;           // best score >= +1: the throw may go
    float shift;       // metres the aim point moved
    int score;         // enemies hit minus friendlies hit at the chosen point
    int enemyHits;
    int friendHits;
};

inline std::map<unsigned int, ShiftRecord>& shiftRecords()
{
    static std::map<unsigned int, ShiftRecord> records;
    return records;
}

/// Which fire plan a checked throw came from (the path= log field).
enum ThrowPath { kPathStatic = 0, kPathNormal = 1 };

/// The aim point a bot's last passed grenade check used (throw log and friendly warning), with the
/// throw context the ev=detonate line reports. The context fields are filled only with grenadeLog 1.
struct AimRecord
{
    Vec3 aim;
    double time;
    int path;          // ThrowPath
    int targetPid;     // target player id, -1 when the target is not a player
    float targetDy;    // target height minus thrower height
    int seen;          // 0 direct, 1 indirect (seen, not directly), 2 heard only, -1 not sensed
    float targetMove;  // target speed (m/s)
    float friendMin;   // nearest friendly soldier (not the thrower) to the aim point, -1 when none
    int friendClose;   // friendly soldiers within 20 m of the aim point closing on it at more than 1 m/s
    float delay;       // seconds the throw was held back by the switch checks before it passed
    float shift;       // grenadeShiftAim: metres the aim point moved, -1 when the shift is off
    int score;         // grenadeShiftAim: enemy hits minus friendly hits at the aim point
    int enemyHits;
    int friendHits;
};

inline std::map<unsigned int, AimRecord>& lastAims()
{
    static std::map<unsigned int, AimRecord> aims;
    return aims;
}

/// grenadeShiftAim: the best aim point within grenadeShiftMax of `point` (enemies in the lethal radius
/// minus friendlies in the blast radius); records the result in shiftRecords(). Returns `point` when no
/// candidate scores higher. Defined in AIBotActionPlan/BAPConOkToThrowGrenade.cpp.
Vec3 shiftGrenadeAim(Bot* bot, Information* self, WeaponInfo* weapon, const Vec3& point);

} // namespace openbf2grenade
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIUTILS_OPENBF2AIGRENADE_H
