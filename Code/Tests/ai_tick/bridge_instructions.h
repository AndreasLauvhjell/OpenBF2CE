// [TEMP] [CHOSEN, not recovered] Bridge reset expressions from ELF 00349B78..00349DD0.
#pragma once
static float bridgeBoundInstructions(float radius)
{
    float result;const float five=5;
    __asm__ volatile("flds %1; fld %%st(0); faddp; fadds %2; fmul %%st(0); fstps %0"
        :"=m"(result):"m"(radius),"m"(five):"st","st(1)");
    return result;
}
static Vec3 bridgeDirectionInstructions(const Vec3& q,const Vec3& p,long double& sum)
{
    Vec3 result;
    // The three non-popping stores preserve live differences for (X^2 + Y^2) + Z^2.
    __asm__ volatile("flds 0(%2); fsubs 0(%3); fsts 0(%1); fmul %%st(0); "
        "flds 4(%2); fsubs 4(%3); fsts 4(%1); fmul %%st(0); faddp; "
        "flds 8(%2); fsubs 8(%3); fsts 8(%1); fmul %%st(0); faddp; fstpt %0"
        :"=m"(sum):"r"(&result),"r"(&q),"r"(&p):"memory","st","st(1)");
    const float epsilon=1.1920928955078125e-7f;
    if (static_cast<long double>(epsilon)>std::fabs(sum-1)) return result;
    if (epsilon>std::fabs(static_cast<float>(sum))) return {0,0,0};
    long double inverse;
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0"
        :"=m"(inverse):"m"(sum):"st","st(1)");
    for (float* lane:{&result.x,&result.y,&result.z}) {
        __asm__ volatile("flds %0; fldt %1; fmulp; fstps %0"
            :"+m"(*lane):"m"(inverse):"st","st(1)");
    }
    return result;
}
