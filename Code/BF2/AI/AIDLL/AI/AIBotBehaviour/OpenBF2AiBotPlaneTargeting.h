// [CHOSEN, not recovered] Personal mod: jet ground-target selection helpers (openbf2.sv.ai.bot.planeTarget*
// switches). Defined in BBFire3d.cpp; used by BBFire3d (target score, target-pick log) and
// BAPCConBombPrecision3d (bomb-release veto). No retail image has them. Every switch defaults to off, and
// then nothing here changes a score or a release.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_OPENBF2AIBOTPLANETARGETING_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_OPENBF2AIBOTPLANETARGETING_H

#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

class Bot;
class BotMain;
class Information;

namespace openbf2plane {

/// Bodies around one point, as one jet bot knows them.
struct CrowdCount
{
    int enemies;      // enemy soldiers on foot and occupied enemy vehicles the bot senses (plus the target)
    int friends;      // own-team soldiers on foot and occupied own-team vehicles (information grid)
    int losChecked;   // lines tested (planeTargetCrowdLos, at most kMaxLosChecks)
    int losBlocked;   // enemies not counted because their line was blocked
};

enum { kMaxLosChecks = 8 };

/// True when `equipment` is a jet: an air vehicle that is not a helicopter.
bool isJet(Information* equipment);

/// Counts the bodies within `radius` metres (3D) of `centre`. Enemies come only from the bot's sensed
/// objects; `target` (or -1) counts as one enemy when the sensed set did not already count it. With
/// `lineOfSight`, an enemy other than the target counts only when the line from centre + 1 m to it is
/// clear (at most kMaxLosChecks lines; enemies beyond that count unchecked).
void countCrowd(Bot* bot, const Vec3& centre, float radius, unsigned int target, bool lineOfSight,
                CrowdCount& out);

/// The jet ground-target factors applied to a vanilla candidate score (see the console file). Returns
/// `score` unchanged for a bot that is not in a jet, for an air target and while every switch is off.
float adjustGroundTargetScore(BotMain* bot, unsigned int target, Information* primary, Information* equipment,
                              const Vec3& targetPosition, double now, float score);

/// Logs ev=tgtPick when the jet's chosen ground target differs from its previous pick.
void noteTargetPick(BotMain* bot, Information* equipment, unsigned int target, double now);

/// True when the bomb drop of a jet must be held (planeTargetFriendlyVeto): friends within the crowd radius
/// of `impact` are > 0 and >= the enemies there. Logs ev=bombVeto (at most once a second per player).
bool bombReleaseVetoed(Bot* bot, const Vec3& impact);

} // namespace openbf2plane
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_OPENBF2AIBOTPLANETARGETING_H
