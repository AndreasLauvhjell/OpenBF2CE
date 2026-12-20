// [TEMP] [CHOSEN, not recovered] Position and deadline decisions from ELF instructions.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/EventArithmetic.h"

static bool squadPositionInstructions(const Vec3& value)
{
    volatile float zero=0,threshold=.001f;unsigned char result;
    // 001A696C..001A699D: (dy*dy+dx*dx)+dz*dz stays live.
    // 001A69A5..001A69AB: threshold <= sum or unordered keeps the initial true.
    __asm__ volatile("flds %2; fsubs 4(%1); fmul %%st(0); "
        "flds %2; fsubs 0(%1); fmul %%st(0); faddp; "
        "flds %2; fsubs 8(%1); fmul %%st(0); faddp; "
        "flds %3; fucomip %%st(1); fstp %%st(0); setbe %0"
        :"=qm"(result):"r"(&value),"m"(zero),"m"(threshold)
        :"memory","cc","st","st(1)");
    return result!=0;
}

static void positionTimeCases()
{
    namespace e=dice::hfe::ai::event_arithmetic;
    std::fesetround(FE_TONEAREST);
    unsigned positionDifferent=0;
    for (unsigned i=0;i<4096;++i) {
        volatile float x=(i+1)*(.03f/4096),y=std::sqrt(.001f-x*x),z=0;
        const Vec3 value={x,y,z};
        const bool expected=squadPositionInstructions(value);
        equal("001A69A9 squad position",e::squadHasPosition(value),expected);
        volatile float xx=x*x,yy=y*y,zz=z*z,zy=zz+yy,sum=zy+xx;
        positionDifferent+=expected!=!(sum<.001f);
    }
    equal("001A699D live squad sum discriminator",positionDifferent>0,true);
    volatile float nan=std::numeric_limits<float>::quiet_NaN(),zero=0;
    equal("001A69A9 unordered squad position",e::squadHasPosition({nan,zero,zero}),true);
    equal("001A69AB zero squad position",e::squadHasPosition({zero,zero,zero}),false);

    volatile double now=3,previous=0x1.fffffffffffffp-1,threshold=2;
    unsigned char horn;
    // 001C5438..001C543F: no double store between subtraction and strict compare.
    // 3 - (1 - 2^-53) is above two live, but rounds to two in binary64.
    __asm__ volatile("fldl %3; fldl %1; fsubl %2; fucomip %%st(1); "
        "fstp %%st(0); seta %0"
        :"=qm"(horn):"m"(now),"m"(previous),"m"(threshold):"cc","st","st(1)");
    equal("001C543F live horn expiry",e::hornExpired(now,previous),horn!=0);
    equal("001C543F horn expiry is above two",horn!=0,true);
    equal("001C543F horn equality refuses",e::hornExpired(now,now-threshold),false);
    volatile double unordered=std::numeric_limits<double>::quiet_NaN();
    equal("001C543F unordered horn expiry refuses",e::hornExpired(unordered,previous),false);

    now=15;previous=0x1.0000000000001p-50;
    double age;
    // 00202E72..00202E7A: FSUB then FSTP binary64; its double rounding is observable.
    __asm__ volatile("fldl %1; fsubl %2; fstpl %0"
        :"=m"(age):"m"(now),"m"(previous):"st");
    equal("00202E7A driver age",e::driverAge(now,previous),age);
    equal("00202E7A driver age rounds to fifteen",age,15);
    volatile double narrow=now-previous;
    equal("00202E7A driver age differs from binary64 subtraction",age!=narrow,true);
}
