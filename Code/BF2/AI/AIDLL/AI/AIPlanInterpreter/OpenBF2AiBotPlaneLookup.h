// [CHOSEN, not recovered] Personal mod: AIDLL-side lookup of the two class-manager blocks the dedicated
// server publishes for bot jets: OpenBF2AiBotPlaneSettings (openbf2.sv.ai.bot.plane* flight switches)
// and OpenBF2AiPlaneSortieStats (sortie log counters). No retail image has them.
//
// PlaneControl calls these every control tick, so a block that is not published yet is looked up again
// only every kRetryInterval calls (a string + map lookup each time). The settings block appears the
// first time any flight switch is set; until then every switch reads as 0 (vanilla).

#ifndef AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTPLANELOOKUP_H
#define AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTPLANELOOKUP_H

#include "../../../AIInterface/OpenBF2AiBotPlaneSettings.h"
#include "../../../AIInterface/OpenBF2AiPlaneSortieStats.h"
#include "../../../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace openbf2plane {

enum { kRetryInterval = 256 };

/// The published block called `name`, or null. A miss is retried every kRetryInterval calls.
inline void* findBlock(const char* name, void*& cached, int& countdown)
{
    if (cached || !classManager)
        return cached;
    if (countdown > 0)
    {
        --countdown;
        return 0;
    }
    countdown = kRetryInterval;
    cached = classManager->getSimpleSingleton(std::string(name));
    return cached;
}

/// The bot jet flight switches, or null while none was set.
inline const OpenBF2AiBotPlaneSettings* settings()
{
    static void* cached = 0;
    static int countdown = 0;
    return static_cast<const OpenBF2AiBotPlaneSettings*>(
        findBlock(kOpenBF2AiBotPlaneSettingsName, cached, countdown));
}

/// The sortie log counters, or null in any image but the dedicated server.
inline OpenBF2AiPlaneSortieStats* sortieStats()
{
    static void* cached = 0;
    static int countdown = 0;
    return static_cast<OpenBF2AiPlaneSortieStats*>(findBlock(kOpenBF2AiPlaneSortieStatsName, cached, countdown));
}

/// The value of one flight switch for `side` (0 = vanilla while the block is not published).
inline float effective(int kind, int side)
{
    const OpenBF2AiBotPlaneSettings* const block = settings();
    return block ? block->effective(kind, side) : 0.0f;
}

} // namespace openbf2plane
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIPLANINTERPRETER_OPENBF2AIBOTPLANELOOKUP_H
