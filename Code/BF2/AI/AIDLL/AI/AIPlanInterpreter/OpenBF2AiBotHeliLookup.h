// [CHOSEN, not recovered] Personal mod: AIDLL-side lookup of the OpenBF2AiBotHeliSettings block the
// dedicated server publishes for the openbf2.sv.ai.bot.heli* switches. No retail image has it.
//
// HeliControl calls this every control tick, so a block that is not published yet is looked up again only
// every openbf2plane::kRetryInterval calls (the shared retry helper of the jet switches).

#ifndef AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTHELILOOKUP_H
#define AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTHELILOOKUP_H

#include "OpenBF2AiBotPlaneLookup.h"
#include "../../../AIInterface/OpenBF2AiBotHeliSettings.h"

namespace dice {
namespace hfe {
namespace ai {
namespace openbf2heli {

/// The bot helicopter switches, or null while none was set.
inline const OpenBF2AiBotHeliSettings* settings()
{
    static void* cached = 0;
    static int countdown = 0;
    return static_cast<const OpenBF2AiBotHeliSettings*>(
        openbf2plane::findBlock(kOpenBF2AiBotHeliSettingsName, cached, countdown));
}

/// The value of one helicopter switch for `side`, or `retail` while the block is not published.
inline float effective(int kind, int side, float retail)
{
    const OpenBF2AiBotHeliSettings* const block = settings();
    return block ? block->effective(kind, side) : retail;
}

} // namespace openbf2heli
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTHELILOOKUP_H
