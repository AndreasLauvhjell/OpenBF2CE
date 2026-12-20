// [TEMP] [CHOSEN, not recovered] The lying-pose cross product's two product spills.
#pragma once
static Vec3 lyingCrossInstructions(const Vec3& a,const Vec3& b)
{
    float copy;Vec3 result;long double y,sum;
    // ELF 002BCACA..002BCAF6: first product spills, second remains live at FSUBRP.
    __asm__ volatile("flds %2; fmuls %3; fstps %1; flds %4; fmuls %5; flds %1; "
        "fsubp; fstps %0"
        :"=m"(result.x),"=m"(copy):"m"(a.y),"m"(b.z),"m"(a.z),"m"(b.y):"st","st(1)");
    // ELF 002BCAF0..002BCB38: Y stores without popping, then its live value squares.
    __asm__ volatile("flds %3; fmuls %4; fstps %2; flds %5; fmuls %6; flds %2; "
        "fsubp; fsts %0; fstpt %1"
        :"=m"(result.y),"=m"(y),"=m"(copy):"m"(a.z),"m"(b.x),"m"(a.x),"m"(b.z):"st","st(1)");
    // ELF 002BCB22..002BCB44: Z has no product spill and stores before its square.
    __asm__ volatile("flds %1; fmuls %2; flds %3; fmuls %4; fsubrp; fstps %0"
        :"=m"(result.z):"m"(a.x),"m"(b.y),"m"(a.y),"m"(b.x):"st","st(1)");
    // ELF 002BCB38..002BCB96: (Y^2 + stored-X^2) + stored-Z^2.
    __asm__ volatile("fldt %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; "
        "flds %3; fmul %%st(0); faddp; fstpt %0"
        :"=m"(sum):"m"(y),"m"(result.x),"m"(result.z):"st","st(1)");
    if(static_cast<long double>(1.1920929e-07f)>std::fabs(sum-1)) return result;
    if(static_cast<long double>(1.1920929e-07f)>std::fabs(sum)) return {0,0,0};
    long double inverse;
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0":"=m"(inverse):"m"(sum):"st","st(1)");
    for(float* component:{&result.x,&result.y,&result.z}) {
        float scaled;
        __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0":"=m"(scaled):"m"(*component),"m"(inverse):"st","st(1)");
        *component=scaled;
    }
    return result;
}
static void lyingCases()
{
    namespace m=dice::hfe::ai::medium_arithmetic;
    unsigned differs=0;
    for(int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for(unsigned i=0;i<4096;++i) {
            const Vec3 a={sample(i)/32768,sample(i+1)/32768,sample(i+2)/32768};
            const Vec3 b={sample(i+3)/32768,sample(i+4)/32768,sample(i+5)/32768};
            const Vec3 expected=lyingCrossInstructions(a,b);
            const Vec3 actual=m::crossNormal(a,b,false,5,false,true);
            equal("002BCAD8/002BCAF6 lying X",actual.x,expected.x);
            equal("002BCB06/002BCB32 lying Y",actual.y,expected.y);
            equal("002BCB44 lying Z",actual.z,expected.z);
            const Vec3 old=m::crossNormal(a,b,false,5);
            differs+=old.x!=actual.x || old.y!=actual.y || old.z!=actual.z;
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("lying products distinguish early stores",differs>0,true);
}
