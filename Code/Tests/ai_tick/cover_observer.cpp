// [TEMP] [CHOSEN, not recovered] All observed arithmetic delegates to production.
#include "cover_observer.h"
namespace retail_seam { namespace ai_tick {
CoverArithmeticCalls coverArithmeticCalls;
}}
namespace dice { namespace hfe { namespace ai { namespace observed_cover_tick_arithmetic {
void quadrants(const Vec3& self,const Vec3& threat,bool fire,int& first,int& second)
{
    auto& calls=retail_seam::ai_tick::coverArithmeticCalls;++calls.quadrants;
    cover_tick_arithmetic::quadrants(self,threat,fire,first,second);
    calls.first=first;calls.second=second;calls.fire=fire;
}
float dimensionFactor(float cw,float w,float ch,float h)
{
    auto& calls=retail_seam::ai_tick::coverArithmeticCalls;++calls.factors;
    return calls.factor=cover_tick_arithmetic::dimensionFactor(cw,w,ch,h);
}
float denominator(const Vec3& self,const Vec3& cover,float factor)
{
    auto& calls=retail_seam::ai_tick::coverArithmeticCalls;++calls.denominators;
    return calls.denominator=cover_tick_arithmetic::denominator(self,cover,factor);
}
float multiplier(float previous,float rating,float best)
{
    auto& calls=retail_seam::ai_tick::coverArithmeticCalls;++calls.multipliers;
    calls.previous=previous;calls.rating=rating;calls.best=best;
    return calls.multiplier=cover_tick_arithmetic::multiplier(previous,rating,best);
}
}}}}
