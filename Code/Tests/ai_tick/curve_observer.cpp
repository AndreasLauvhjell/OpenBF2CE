// [TEMP] [CHOSEN, not recovered] Observe only the curve boundary of the cover TU.
#include "../../BF2/AI/AIDLL/AI/AIUtils/SCurve.h"
#undef AI_AIDLL_AI_AIUTILS_SCURVE_H
#define SCurve ObservedSCurve
#include "../../BF2/AI/AIDLL/AI/AIUtils/SCurve.h"
#undef SCurve
namespace retail_seam { namespace ai_tick {
float coverCurveArgument=0;
unsigned coverCurveCalls=0;
}}
namespace dice { namespace hfe { namespace ai {
float ObservedSCurve::calculate(float x)
{
    retail_seam::ai_tick::coverCurveArgument=x;
    ++retail_seam::ai_tick::coverCurveCalls;
    return SCurve::calculate(x);
}
bf2x87::Real ObservedSCurve::calculateExtended(float x)
{
    retail_seam::ai_tick::coverCurveArgument=x;
    ++retail_seam::ai_tick::coverCurveCalls;
    return SCurve::calculateExtended(x);
}
}}}
