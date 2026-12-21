// [CHOSEN, not recovered] Personal mod: AIDLL side of bot gunners with TV-guided launchers
// (AI/AIInterface/OpenBF2AiTvMissileSettings.h, console openbf2.sv.ai.bot.tvMissile*). No retail image
// has this condition or these helpers. Everything answers "vanilla" while the server has not published
// the settings block or the side's tvMissile switch is 0.

#ifndef AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONTVLINEOFFIRE_H
#define AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONTVLINEOFFIRE_H

#include "BAPCondition.h"
#include "BAPTypes.h"

namespace dice {
namespace hfe {

struct OpenBF2AiTvMissileSettings;

namespace ai {

class Bot;
class Information;
class WeaponInfo;

namespace tvmissile {

/// The published settings block, or null (vanilla).
const OpenBF2AiTvMissileSettings* settings();

/// True when the side's tvMissile switch is on.
bool on(int side);

/// True when the side's tvMissile.lineOfFire gate is on (implies on(side)).
bool lineOfFireGate(int side);

/// True when the TV-guided weapon has a clear line (terrain and objects, the shooter's own vehicle and
/// the target ignored) from its projectile origin to the target's position raised by tvMissile.aimUp.
bool clearLine(Bot* bot, WeaponInfo* weapon, Information* self, Information* target);

/// True when a TV-guided weapon must stay invisible to a side whose tvMissile switch is 0 while the
/// engine has made code AI templates (the side keeps vanilla weapon choices). Data templates from an
/// aiTemplate line are hidden too in that case (the block cannot tell them apart).
bool hiddenFromSide(WeaponInfo* weapon, int side);

/// Hands the AI target of the bot's guided fire plan to the engine steering (null = no object).
void setTarget(Bot* bot, Information* target);

/// Logs (rate-limited) that chooseWeapon skipped the TV weapon for lack of a clear line.
void logGun(Bot* bot, Information* target, float distance);

/// One "[tvbot] <text>" line through the engine's log gate for the bot's side.
void log(Bot* bot, const char* format, ...);

} // namespace tvmissile

/// True while the bot's active TV-guided weapon has a clear line to the target (tvmissile::clearLine).
/// Re-tested at most every 0.25 s per bot; logs ev=hold when a clear line is lost while the bot aims.
class BAPConTvLineOfFire : public BAPCondition
{
public:
    explicit BAPConTvLineOfFire(unsigned int target);
    virtual ~BAPConTvLineOfFire();

    virtual bool evaluate(Bot* bot);
    virtual BAPConditionType getConditionType() const;   // BAPCTObjectLineOfFire (a line-of-fire test)

private:
    unsigned int m_target;     // the target's information handle
    double m_nextTest;         // game time of the next ray test
    bool m_clear;              // the last result
    unsigned int m_holds;      // ev=hold lines written by this condition (rate limit)
};

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTACTIONPLAN_BAPCONTVLINEOFFIRE_H
