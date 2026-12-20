// [TEMP] [CHOSEN, not recovered] Instruction reference for cover quadrant tests.
#pragma once
#include "../../BF2/Math/Vec3.h"
#include <cmath>
namespace cover_reference {
using dice::hfe::Vec3;
__attribute__((noinline)) inline void quadrants(const Vec3& self,const Vec3& threat,
    bool fire,int& first,int& second)
{
    struct alignas(16) Lane { long double value; };
    static_assert(sizeof(Lane)==16,"Instruction lanes need a sixteen-byte stride");
    Lane delta[3];
    volatile float axes[]={1,0,.70710677f,-.70710677f};
    // 0021E4B4 / 0021F87A: the live self lanes enter as [z,x,y].
    // The explicit bytes avoid the AT&T popping-subtract mnemonic reversal:
    // DE E4 is ST(4)=ST(0)-ST(4), followed by a pop, not the reverse.
    if(fire) {
        __asm__ volatile("flds 4(%1); flds 0(%1); flds 8(%1); "
            "flds 0(%2); flds 4(%2); flds 8(%2); fxch %%st(2); "
            ".byte 0xde,0xe4; .byte 0xde,0xe4; .byte 0xde,0xe1; "
            "fxch %%st(1); fstpt 0(%0); fxch %%st(1); fstpt 16(%0); fstpt 32(%0)"
            ::"r"(delta),"r"(&self),"r"(&threat)
            :"memory","st","st(1)","st(2)","st(3)","st(4)","st(5)");
    } else {
        // 0021F891..0021F8BB: the third difference uses DE E3 after
        // loading two axis lanes and forming the first two dot products.
        __asm__ volatile("flds 4(%1); flds 0(%1); flds 8(%1); "
            "flds 0(%2); flds 4(%2); flds 8(%2); fxch %%st(2); "
            ".byte 0xde,0xe4; .byte 0xde,0xe4; "
            "flds 4(%3); flds 0(%3); fxch %%st(2); "
            "fxch %%st(1); fmul %%st(5); fxch %%st(2); fmul %%st(4); "
            "fxch %%st(5); fxch %%st(1); .byte 0xde,0xe3; "
            "fstpt 16(%0); fstp %%st; fstpt 32(%0); fstpt 0(%0); fstp %%st"
            ::"r"(delta),"r"(&self),"r"(&threat),"r"(axes)
            :"memory","st","st(1)","st(2)","st(3)","st(4)","st(5)");
    }
    // The stores above write x,y,z in that order; native long double lanes
    // have a sixteen-byte stride. Float copies feed the diagonal products.
    const Vec3 stored={static_cast<float>(delta[0].value),static_cast<float>(delta[1].value),
        static_cast<float>(delta[2].value)};
    long double x=delta[0].value,z=delta[2].value,plus,minus;
    if(!fire) {
        __asm__ volatile("fldt 0(%2); fmuls 0(%3); fldt 16(%2); fmuls 4(%3); faddp; "
            "fldt 32(%2); fmuls 4(%3); faddp; fstpt %0; "
            "fldt 0(%2); fmuls 4(%3); fldt 16(%2); fmuls 4(%3); faddp; "
            "fldt 32(%2); fmuls 0(%3); faddp; fstpt %1"
            :"=m"(x),"=m"(z):"r"(delta),"r"(axes)
            :"memory","st","st(1)");
    }
    __asm__ volatile("flds 0(%2); fmuls 8(%3); flds 4(%2); fmuls 4(%3); faddp; "
        "flds 8(%2); fmuls 8(%3); faddp; fstpt %0; "
        "flds 0(%2); fmuls 8(%3); flds 4(%2); fmuls 4(%3); faddp; "
        "flds 8(%2); fmuls 12(%3); faddp; fstpt %1"
        :"=m"(plus),"=m"(minus):"r"(&stored),"r"(axes)
        :"memory","st","st(1)");
    // FUCOMI 0,z; JBE includes unordered. SETA gives ordered 0>x;
    // the other arm uses SETBE, including unordered and equality.
    first=(0>z) ? 2+int(0>x) : int(!(0>x));
    second=(0>plus) ? 6+int(0>minus) : 4+int(!(0>minus));
}
}
