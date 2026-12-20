// [TEMP] [CHOSEN, not recovered] Instruction expectations for production call-site checks.
#pragma once
#include "../../BF2/Math/Vec3.h"
#include <initializer_list>
#if defined(__x86_64__)
static bool friendsInLineRecentInstructions(double now,double previous)
{
    // ELF 00189292..001892B3: FSUBR after the previous-time getter, double
    // elapsed store, then FUCOMIP with one on top; JBE includes unordered.
    double elapsed;
    unsigned char recent;
    __asm__ volatile("fldl %2; fsubl %3; fstpl %1; fldl %1; fld1; "
                     "fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        :"=qm"(recent),"=m"(elapsed):"m"(now),"m"(previous):"cc","st","st(1)");
    return recent!=0;
}

static double repairDeadlineInstructions(double time)
{
    // ELF 001A499E..001A49AE: timer ST0, float 60 addition, double deadline store.
    const float interval=60;
    double result;
    __asm__ volatile("fldl %1; fadds %2; fstpl %0"
        :"=m"(result):"m"(time),"m"(interval):"st");
    return result;
}

static dice::hfe::Vec3 takeoffPositionInstructions(dice::hfe::Vec3 facing,
                                                 const dice::hfe::Vec3& position)
{
    // ELF 002CE086..002CE2AA, nonzero/nonunit horizontal-facing path.
    // The reciprocal remains live until each normalized component's float store.
    facing.y=0;
    long double inverse;
    __asm__ volatile("flds %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; "
        "flds %3; fmul %%st(0); faddp; fsqrt; fld1; fdivp; fstpt %0"
        :"=m"(inverse):"m"(facing.y),"m"(facing.x),"m"(facing.z):"st","st(1)");
    for (float* lane:{&facing.x,&facing.y,&facing.z}) {
        float stored;
        __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0"
            :"=m"(stored):"m"(*lane),"m"(inverse):"st","st(1)");
        *lane=stored;
    }
    const float distance=500,height=200;
    dice::hfe::Vec3 target;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(target.x):"m"(facing.x),"m"(distance),"m"(position.x):"st");
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fadds %4; fstps %0"
        :"=m"(target.y):"m"(facing.y),"m"(distance),"m"(position.y),"m"(height):"st");
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(target.z):"m"(distance),"m"(facing.z),"m"(position.z):"st");
    return target;
}
#endif
