// [TEMP] [CHOSEN, not recovered] Production collision prediction against x87 instruction stages.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BBAvoid.h"
namespace collision_fixture {
static __attribute__((noinline)) float reference(const Vec3& r,const Vec3& v,float limit,float radius,Vec3& point,float& time)
{
    volatile float factor=1.5f,one=1;volatile double minimum=.001;
    float radiusSq,speed;long double square,threshold,inverse,t;
    __asm__ volatile("flds %1; fmul %%st(0); fmuls %2; fstps %0"
        :"=m"(radiusSq):"m"(radius),"m"(factor):"st");
    __asm__ volatile("flds 0(%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fstpt %0"
        :"=m"(square):"r"(&v):"memory","st","st(1)");
    __asm__ volatile("fldl %1; fmul %%st(0); fstpt %0":"=m"(threshold):"m"(minimum):"st");
    if(threshold>square)return 0;
    __asm__ volatile("fldt %1; fsqrt; fstps %0":"=m"(speed):"m"(square):"st");
    __asm__ volatile("flds %1; fdivrs %2; fstpt %0":"=m"(inverse):"m"(speed),"m"(one):"st");
    // 001FCEE8 / 001FCF01 / 001FCF03 keep the three scaled directions live.
    __asm__ volatile("flds 4(%1); fldt %3; fmulp; flds 4(%2); fchs; fmulp; "
        "flds 0(%1); fldt %3; fmulp; flds 0(%2); fchs; fmulp; faddp; "
        "flds 8(%1); fldt %3; fmulp; flds 8(%2); fchs; fmulp; faddp; fdivs %4; fstpt %0"
        :"=m"(t):"r"(&v),"r"(&r),"m"(inverse),"m"(speed):"memory","st","st(1)","st(2)");
    if(0>t)return 0;
    long double closestSquare;
    __asm__ volatile("flds 4(%1); fldt %3; fmulp; fadds 4(%2); fmul %%st(0); "
        "flds 0(%1); fldt %3; fmulp; fadds 0(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fldt %3; fmulp; fadds 8(%2); fmul %%st(0); faddp; fstpt %0"
        :"=m"(closestSquare):"r"(&v),"r"(&r),"m"(t):"memory","st","st(1)","st(2)");
    if(closestSquare>=radiusSq)return 0;
    long double entry;
    __asm__ volatile("flds %4; fldt %3; .byte 0xde,0xe9; fabs; fsqrt; fdivs %5; "
        "fldt %2; .byte 0xde,0xe1; fsts %0; fstpt %1"
        :"=m"(time),"=m"(entry):"m"(t),"m"(closestSquare),"m"(radiusSq),"m"(speed)
        :"st","st(1)");
    if(entry>limit || 0>entry)return 0;
    __asm__ volatile("flds 0(%1); fldt %3; fmulp; fadds 0(%2); fstps 0(%4); "
        "flds 4(%1); fldt %3; fmulp; fadds 4(%2); fstps 4(%4); "
        "flds 8(%1); fldt %3; fmulp; fadds 8(%2); fstps 8(%4)"
        :"=m"(point):"r"(&v),"r"(&r),"m"(entry),"r"(&point):"memory","st","st(1)");
    return 1;
}
static void run(AISettings& settings)
{
    settings.setMaxNBots(2);BBAvoid behaviour(0,0,nullptr,nullptr,nullptr);
    for(unsigned i=0;i<128;++i){
        Vec3 relative={10.13f+i*.0137f,.37f,.91f},velocity={-3.13f,-.13f,-.37f};
        Vec3 expected={19,23,29},actual=expected;float expectedTime=17,actualTime=17;
        const float answer=reference(relative,velocity,10,.91f,expected,expectedTime);
        equal("001FD03D production collision result",behaviour.collisionPredicted(relative,velocity,2,10,.91f,actual,actualTime),answer);
        equal("001FCFBD production collision entry store",actualTime,expectedTime);
        equal("001FD02D production collision point X",actual.x,expected.x);
        equal("001FD037 production collision point Y",actual.y,expected.y);
        equal("001FD03A production collision point Z",actual.z,expected.z);
    }
}
}
