// [TEMP] [CHOSEN, not recovered] The shared live magnitude-root expression.
static long double magnitudeOracle(const Vec3& speed)
{
    // ELF 002EEF97..002EEFC3 / 002EF26F..002EF297 / 002EFAAF..002EFAD7.
    long double sum,result;
    __asm__ volatile("flds 0(%2); fmul %%st(0); flds 4(%2); fmul %%st(0); faddp; "
                     "flds 8(%2); fmul %%st(0); faddp; fstpt %0; fldt %0; fsqrt; fstpt %1"
        :"=m"(sum),"=m"(result):"r"(&speed):"memory","st","st(1)");
    // Only an unordered root takes the library arm; its argument stores to binary32.
    if (std::isnan(result)) result=::sqrtf(static_cast<float>(sum));
    return result;
}
static void rootCases()
{
    unsigned liveResults=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<12000;++i) {
            const Vec3 speed={sample(i),sample(i+1),sample(i+2)};
            const long double expected=magnitudeOracle(speed);
            equal("002EEFB3/002EF287/002EFAC7",bf2x87::rootFloat(t::forward(speed,speed)),expected);
            if (std::isfinite(expected)&&expected!=static_cast<float>(expected)) ++liveResults;
        }
    }
    equal("002EEFBD/002EF291/002EFAD1 live return",liveResults>0,true);
}
