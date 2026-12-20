// [TEMP] [CHOSEN, not recovered] Engine AI event instructions with relocated operands.
#pragma once
#include "../../BF2/AI/AIInterface/BFKnowledge/AdapterEventArithmetic.h"

static float rotationDegreeInstructions(float degrees)
{
    const float conversion=.017453292f,low=-3.1415927f,high=3.1415927f;
    float result;
    // bf2 0841512C..08415152 / 084151CC..084151F2: equivalent relocated
    // stack selection, retaining unordered products instead of selecting pi.
    __asm__ volatile("flds %1; fmuls %2; flds %3; fucomip %%st(1),%%st; ja 1f; "
                     "flds %4; fxch; fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; "
                     "fstp %%st(1); jmp 2f; 1: fstp %%st(0); flds %3; 2: fstps %0"
        :"=m"(result):"m"(degrees),"m"(conversion),"m"(low),"m"(high):"cc","st","st(1)");
    return result;
}

static float botDeviationInstructions(double now,double since,float correction,
                                      float skill,float deviation,float scale)
{
    float elapsed,result;const float half=.5f;
    // bf2 084231CF..0842320E, including the non-associative final product order.
    __asm__ volatile("fldl %[now]; fld1; fxch; fsubl %[since]; fstps %[age]; "
        "flds %[age]; fmuls %[correction]; fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; "
        "fsubr %%st(1),%%st; fxch; fsubs %[skill]; fxch; fmuls %[half]; "
        "fxch; fmuls %[deviation]; fxch; fadds %[half]; fxch; fmuls %[scale]; fmulp; fstps %[out]"
        :[age]"=m"(elapsed),[out]"=m"(result)
        :[now]"m"(now),[since]"m"(since),[correction]"m"(correction),[skill]"m"(skill),
         [half]"m"(half),[deviation]"m"(deviation),[scale]"m"(scale):"cc","st","st(1)");
    return result;
}

static float teamRatioInstructions(float percent)
{
    float result;const float fraction=.0099999998f,one=1,hundred=100;
    // bf2 0842F6BF..0842F6D6: one final store, after reciprocal and scaling.
    __asm__ volatile("flds %1; fmuls %2; fdivrs %3; fmuls %4; fstps %0"
        :"=m"(result):"m"(percent),"m"(fraction),"m"(one),"m"(hundred):"st");
    return result;
}

static void adapterEventCases()
{
    namespace a=dice::hfe::ai::adapter_event_arithmetic;
    unsigned deviationDifferences=0,ratioDifferences=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<8192;++i) {
            const float scalar=sample(i+40)/65536;
            const float degrees=scalar*720+.13f;
            equal("08415110/084151B0 live rotation clamp",a::rotationDegrees(degrees),rotationDegreeInstructions(degrees));
            const double now=.13+static_cast<double>(scalar)*.01,since=.1;
            const float correction=.37f,skill=.13f+std::fabs(scalar),deviation=1.37f,scale=.91f;
            const float expected=botDeviationInstructions(now,since,correction,skill,deviation,scale);
            equal("0842320E skill deviation store",a::botDeviation(now,since,correction,skill,deviation,scale),expected);
            volatile double rate=(now-since)*static_cast<double>(correction);
            if (rate>1) rate=1;
            volatile double old=(((1-rate)+1)*.5)*(1-static_cast<double>(skill));
            old=old*deviation;old=old*scale;
            if (expected!=static_cast<float>(old)) ++deviationDifferences;
            const float percent=std::fabs(scalar)*200+.13f;
            const float expectedRatio=teamRatioInstructions(percent);
            equal("0842F6D6 team ratio store",a::switchTeamRatio(percent),expectedRatio);
            volatile float oldProduct=percent*.0099999998f,oldInverse=1/oldProduct,oldRatio=oldInverse*100;
            if (expectedRatio!=oldRatio) ++ratioDifferences;
        }
        const float nan=std::numeric_limits<float>::quiet_NaN();
        equal("0841514A/084151EA unordered degree product",a::rotationDegrees(nan),rotationDegreeInstructions(nan));
        equal("084231E4 unordered correction",a::botDeviation(.13,.1,nan,.13f,1.37f,.91f),
              botDeviationInstructions(.13,.1,nan,.13f,1.37f,.91f));
        // A product clamped before any store is exact at x87 width. The old
        // binary32 multiply raises inexact even though both final values are pi.
        volatile float degrees=181.13f;
        std::feclearexcept(FE_ALL_EXCEPT);
        const float expected=rotationDegreeInstructions(degrees);
        const int expectedInexact=std::fetestexcept(FE_INEXACT);
        std::feclearexcept(FE_ALL_EXCEPT);
        const float actual=a::rotationDegrees(degrees);
        const int actualInexact=std::fetestexcept(FE_INEXACT);
        equal("08415152 clamped degree result",actual,expected);
        equal("08415152 no early product store",actualInexact,expectedInexact);
        std::feclearexcept(FE_ALL_EXCEPT);
        volatile float early=degrees*.017453292f;
        (void)early;
        equal("08415152 distinguishes early binary32 product",std::fetestexcept(FE_INEXACT)!=expectedInexact,true);
    }
    std::fesetround(FE_TONEAREST);
    equal("0842320E distinguishes elapsed store and product order",deviationDifferences>0,true);
    equal("0842F6D6 distinguishes early ratio stores",ratioDifferences>0,true);
}
