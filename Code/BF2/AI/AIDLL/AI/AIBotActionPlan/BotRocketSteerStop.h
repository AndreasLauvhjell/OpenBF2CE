// [CHOSEN, not recovered] Retail fix (docs/retail-fixes.md, "A bot stops steering a wire-guided rocket
// that has passed its target"). Used by BAPWrapperLookAt::execute only.

#ifndef AI_AIDLL_AI_AIBOTACTIONPLAN_BOTROCKETSTEERSTOP_H
#define AI_AIDLL_AI_AIBOTACTIONPLAN_BOTROCKETSTEERSTOP_H

#include "../../../AIInterface/OpenBF2AiRocketSteerStop.h"
#include "../../../../Core/ClassManager.h"

#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {

inline bool rocketSteerStopOn()
{
    static const OpenBF2AiRocketSteerStop* block = 0;
    if (!block && classManager)
        block = static_cast<const OpenBF2AiRocketSteerStop*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiRocketSteerStopName)));
    return !block || block->on != 0.0f;
}

} // namespace ai
} // namespace hfe
} // namespace dice

#endif // AI_AIDLL_AI_AIBOTACTIONPLAN_BOTROCKETSTEERSTOP_H
