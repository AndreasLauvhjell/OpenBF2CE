// [TEMP] [CHOSEN, not recovered] Soldier input merger stores from ELF 001D3F00.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/MergeInputArithmetic.h"
static float mergeControlInstructions(Vec2 axis,Vec2 move,float throttle)
{
    long double dot,root;float result;
    // ELF 001D46A4..001D46DE / 001D4760..001D4782: both products remain live.
    __asm__ volatile("flds %1; fmuls %2; flds %3; fmuls %4; faddp; fstpt %0"
        :"=m"(dot):"m"(axis.x),"m"(move.x),"m"(axis.y),"m"(move.y):"st","st(1)");
    const float sign=dot>0 ? 1 : 0>dot ? -1 : 0;
    dot=std::fabs(dot);
    // ELF 001D4710..001D4730 / 001D47B0..001D47BA, finite-root path.
    __asm__ volatile("fldt %1; fsqrt; fmuls %2; fstpt %0"
        :"=m"(root):"m"(dot),"m"(sign):"st");
    if (-1>root) root=-1;else if (root>1) root=1;
    throttle=std::fabs(throttle);
    __asm__ volatile("fldt %1; fmuls %2; fstps %0":"=m"(result):"m"(root),"m"(throttle):"st");
    return result;
}
static void mergeInputCases()
{
    namespace merge=dice::hfe::ai::merge_input_arithmetic;
    unsigned differs=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            Vec2 axis={sample(i)/65536,.13f},move={.37f,sample(i+1)/65536};
            const float throttle=.91f;
            const float expected=mergeControlInstructions(axis,move,throttle);
            equal("001D47E8/001D478A controls",merge::control(axis,move,throttle),expected);
            volatile float px=axis.x*move.x,py=axis.y*move.y,early=px+py;
            const float sign=early<=0 ? 0<=early ? 0 : -1 : 1;
            volatile float old=::sqrtf(std::fabs(early))*sign;
            if (old<-1) old=-1;else if (old>1) old=1;
            old=old*throttle;
            if (std::isfinite(expected)&&std::isfinite(old)) differs+=old!=expected;
            const float c=.91f,s=.37f,ns=-.37f;Vec2 rotated;
            __asm__ volatile("flds %2; fmuls %4; flds %3; fmuls %5; faddp; fstps %0; "
                "flds %2; fmuls %6; flds %3; fmuls %4; faddp; fstps %1"
                :"=m"(rotated.x),"=m"(rotated.y):"m"(axis.x),"m"(axis.y),"m"(c),"m"(s),"m"(ns):"st","st(1)");
            merge::rotate(axis,c,s,ns,c);
            equal("001D4A6A rotated X",axis.x,rotated.x);equal("001D4A62 rotated Y",axis.y,rotated.y);
            const Vec3 p={axis.x,.1f,axis.y},focus={move.x,.7f,move.y};
            float distance,scratch;const float zero=0;
            __asm__ volatile("flds %2; fsubs %3; fsts %1; fmul %%st(0); flds %6; fsub %%st(0); "
                "fmul %%st(0); faddp; flds %4; fsubs %5; fsts %1; fmul %%st(0); faddp; fstps %0"
                :"=m"(distance),"=m"(scratch):"m"(p.x),"m"(focus.x),"m"(p.z),"m"(focus.z),"m"(zero):"st","st(1)");
            equal("001D442D..001D4119 focus distance",merge::focusDistance(p,focus),distance);
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("soldier input discriminates binary32",differs>0,true);
    for (bool stored:{false,true}) {
        Vec2 axis={.13f,.37f};long double square,inverse;
        __asm__ volatile("flds %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; fstpt %0"
            :"=m"(square):"m"(axis.x),"m"(axis.y):"st","st(1)");
        __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0":"=m"(inverse):"m"(square):"st","st(1)");
        Vec2 expected;
        __asm__ volatile("flds %2; fldt %4; fmulp; fstps %0; flds %3; fldt %4; fmulp; fstps %1"
            :"=m"(expected.x),"=m"(expected.y):"m"(axis.x),"m"(axis.y),"m"(inverse):"st","st(1)");
        merge::normalize(axis,stored);
        equal("001D4B1A/001D4AD4 normalized X",axis.x,expected.x);
        equal("001D4B1C/001D4AD6 normalized Z",axis.y,expected.y);
    }
}
