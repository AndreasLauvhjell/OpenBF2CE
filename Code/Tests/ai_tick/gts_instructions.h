// [TEMP] [CHOSEN, not recovered] GTS normal stores against the original x87 operations.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavMeshArithmetic.h"
static Vec3 gtsFloatInstructions(Vec3 value)
{
    long double sum,inverse;
    // ELF 0030256D..003025A4 / 0030387E..003038BA: (Y^2 + X^2) + Z^2.
    __asm__ volatile("flds %2; fmul %%st(0); flds %1; fmul %%st(0); faddp; "
        "flds %3; fmul %%st(0); faddp; fstpt %0"
        :"=m"(sum):"m"(value.x),"m"(value.y),"m"(value.z):"st","st(1)");
    if (static_cast<long double>(1.1920928955078125e-7f)>std::fabs(sum-1)) return value;
    const float copy=static_cast<float>(sum);
    if (1.1920928955078125e-7f>std::fabs(copy)) return {0,0,0};
    // ELF 00302B50..00302B78 / 003039B0..003039D8, finite-root path.
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0"
        :"=m"(inverse):"m"(sum):"st","st(1)");
    Vec3 result;
    __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0":"=m"(result.y):"m"(value.y),"m"(inverse):"st","st(1)");
    __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0":"=m"(result.z):"m"(value.z),"m"(inverse):"st","st(1)");
    __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0":"=m"(result.x):"m"(value.x),"m"(inverse):"st","st(1)");
    return result;
}
static DoubleVec3 gtsDoubleInstructions(DoubleVec3 value)
{
    long double sum,inverse;
    // ELF 003037CF..00303809: (X^2 + Y^2) + Z^2, both tests live.
    __asm__ volatile("fldl %1; fmul %%st(0); fldl %2; fmul %%st(0); faddp; "
        "fldl %3; fmul %%st(0); faddp; fstpt %0"
        :"=m"(sum):"m"(value.x),"m"(value.y),"m"(value.z):"st","st(1)");
    if (static_cast<long double>(1.1920928955078125e-7f)>std::fabs(sum-1)) return value;
    if (static_cast<long double>(1.1920928955078125e-7f)>std::fabs(sum)) return {0,0,0};
    // ELF 00303A02..00303A28, finite-root path.
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0"
        :"=m"(inverse):"m"(sum):"st","st(1)");
    DoubleVec3 result;
    __asm__ volatile("fldl %1; fldt %2; fmulp; fstpl %0":"=m"(result.y):"m"(value.y),"m"(inverse):"st","st(1)");
    __asm__ volatile("fldl %1; fldt %2; fmulp; fstpl %0":"=m"(result.z):"m"(value.z),"m"(inverse):"st","st(1)");
    __asm__ volatile("fldl %1; fldt %2; fmulp; fstpl %0":"=m"(result.x):"m"(value.x),"m"(inverse):"st","st(1)");
    return result;
}
