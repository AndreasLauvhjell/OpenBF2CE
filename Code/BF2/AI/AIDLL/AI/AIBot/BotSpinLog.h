// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.spinLog. Read only: no random draws,
// no input is written, and nothing is queried while the switch is off for the bot's team.
// [RETIRE-WHEN: bot-spin-cause-found] test tree only.

#ifndef AI_AIDLL_AI_AIBOT_BOTSPINLOG_H
#define AI_AIDLL_AI_AIBOT_BOTSPINLOG_H

#include "../../../../Math/Vec3.h"   // Vec3 is a typedef of Math::Vec3, so it cannot be forward-declared

namespace dice {
namespace hfe {

namespace ai {

class Bot;
class BotMain;

namespace spinlog {

/// One look step of the mouse-look control (source 1: the sensing agent's look plan in
/// EntryMouseTurretLookAt; source 2: the sprint/swim branch of BAPAMergeSoldierInputs). The values are
/// the ones mouseControlLookAtDirection just produced.
void look(Bot* bot, int source, const Vec3& direction, float yawError, float pitchError);

/// The urgency merger picked behaviour `index` for the bot (BotMain::decisionMaking).
void decided(BotMain* bot, unsigned int index);

/// Called once per BotMain::planExecution, after the plan and the sensing agent ran.
void update(BotMain* bot);

} // namespace spinlog
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOT_BOTSPINLOG_H
