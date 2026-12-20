// [TEMP] [CHOSEN, not recovered] Strategic gravity return and call-argument stores.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/StrategicGravityArithmetic.h"
static void gravityCases()
{
    namespace gravity=dice::hfe::ai::strategic_gravity_arithmetic;
    unsigned differs=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            const float distance=static_cast<float>(i)/13,size=.37f;long double expected;
            if (distance<=1) expected=size;
            else {
                __asm__ volatile("flds %1; flds %2; fmul %%st(0); fdivrp; fstpt %0"
                    :"=m"(expected):"m"(size),"m"(distance):"st","st(1)");
            }
            const auto actual=gravity::gravity(distance,size);
            equal("0033AABB live gravity return",actual,expected);
            differs+=expected!=static_cast<float>(expected);
            const Vec2 position={sample(i),sample(i+1)},centre={.13f,.91f};float stored,scratch;
            __asm__ volatile("flds %2; fsubs %3; fsts %1; fmul %%st(0); "
                "flds %4; fsubs %5; fsts %1; fmul %%st(0); faddp; fsqrt; fstps %0"
                :"=m"(stored),"=m"(scratch):"m"(position.x),"m"(centre.x),"m"(position.y),"m"(centre.y):"st","st(1)");
            equal("0033AA4F distance argument",gravity::distance(position,centre),stored);
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("gravity return differs from binary32",differs>0,true);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    equal("0033AA9F unordered distance divides",std::isnan(gravity::gravity(nan,.37f)),true);
}
