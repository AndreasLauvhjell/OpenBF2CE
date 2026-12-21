// [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, "A bot does not climb straight back into
// the seat it left"). Remembers, per bot, the object it last chose to get out of. Used by
// BBChange::calculateUrgency only.

#ifndef AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTREENTERDELAY_H
#define AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTREENTERDELAY_H

#include "../Main/CommonSingletonServer.h"
#include "../Main/TempReenterLog.h"        // [TEMP] re-enter log
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/OpenBF2AiReenterDelay.h"
#include "../../../../Core/ClassManager.h"

#include <map>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace botreenter {

struct Left
{
    unsigned int object;    // information handle of the vehicle or emplacement (primary object)
    double time;            // game time of the latest decision to get out of it
};

inline std::map<unsigned int, Left>& records()
{
    static std::map<unsigned int, Left> value;
    return value;
}

inline double now()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

inline float delaySeconds()
{
    static const OpenBF2AiReenterDelay* block = 0;
    if (!block && classManager)
        block = static_cast<const OpenBF2AiReenterDelay*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiReenterDelayName)));
    return block ? block->seconds : kOpenBF2AiReenterDelayDefault;
}

/// The bot has chosen to get out of `object` (a primary object handle).
inline void left(unsigned int bot, unsigned int object)
{
    Left& record = records()[bot];
    record.object = object;
    record.time = now();
    static unsigned int hits = 0;                                   // [TEMP] re-enter log
    tempreenter::write("left", hits, bot, object, record.time, 0.0);
}

/// True while the bot may not pick `object` again.
inline bool blocked(unsigned int bot, unsigned int object)
{
    std::map<unsigned int, Left>::const_iterator const it = records().find(bot);
    if (it == records().end() || it->second.object != object)
        return false;
    const double time = now();
    const double age = time - it->second.time;
    if (age < 0.0 || !(age < delaySeconds()))     // age < 0: the game clock restarted
        return false;
    static unsigned int hits = 0;                                   // [TEMP] re-enter log
    tempreenter::write("blocked", hits, bot, object, time, age);
    return true;
}

} // namespace botreenter
} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTBEHAVIOUR_BOTREENTERDELAY_H
