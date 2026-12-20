// [TEMP] [CHOSEN, not recovered] Original codec instructions, without engine services.
#include "../BF2/IO/NormalVectorArithmetic.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
#include <xmmintrin.h>
namespace a = dice::hfe::io::normal_vector_arithmetic;
namespace {
float oracle(long double radians, int bits)
{
    const float pi = 3.1415927410125732f, low = -1, half = 0.5f;
    long double unit;
    // 08430ED6..08430F1E, including both compare/select/pop sequences.
    __asm__ volatile(
        "fldt %[radians]; flds %[pi]; fld1; flds %[low]; fxch %%st(3); "
        "fdiv %%st(2),%%st; fxch %%st(3); fucomi %%st(3),%%st; fld %%st(0); ja 1f; "
        "fstp %%st(0); fxch %%st(3); fucomi %%st(1),%%st; fld %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fxch %%st(3); jmp 2f; "
        "1: fstp %%st(4); 2: fxch %%st(3); fadd %%st(1),%%st; fldz; fxch %%st(1); "
        "fmuls %[half]; fxch %%st(1); fucomi %%st(1),%%st; ja 3f; "
        "fstp %%st(0); fucomi %%st(1),%%st; fld %%st(1); fcmovbe %%st(1),%%st; "
        "3: fstp %%st(1); fstpt %[unit]; fstp %%st(0); fstp %%st(0); fstp %%st(0)"
        : [unit] "=m"(unit)
        : [radians] "m"(radians), [pi] "m"(pi), [low] "m"(low), [half] "m"(half)
        : "st", "st(1)", "st(2)", "st(3)", "st(4)", "cc");
    const std::uint32_t mask = bits == 32 ? 0xffffffffU : (1U << (unsigned(bits) & 31)) - 1U;
    const std::int64_t denominator = mask;
    std::int64_t integer;
    unsigned short cw, truncate;
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    truncate = cw | 0xc00;
    // 08430F3F..08430F74: FISTPLL then its unsigned low-word reload.
    __asm__ volatile("fldt %1; fildll %2; fmulp; fldcw %3; fistpll %0; fldcw %4"
        : "=m"(integer) : "m"(unit), "m"(denominator), "m"(truncate), "m"(cw) : "st", "st(1)");
    const std::int64_t numerator = std::uint32_t(integer);
    float q, result;
    const float one = 1;
    __asm__ volatile("fildll %2; fildll %3; fdivrp; fstps %1; flds %1; fadd %%st(0),%%st; "
        "fsubs %4; fmuls %5; fstps %0"
        : "=m"(result), "=m"(q) : "m"(numerator), "m"(denominator), "m"(one), "m"(pi) : "st", "st(1)");
    return result;
}
bool same(float x, float y)
{
    return (std::isnan(x) && std::isnan(y)) || std::memcmp(&x, &y, sizeof(x)) == 0;
}
}
int main()
{
    const int savedRound = std::fegetround();
    const unsigned savedMxcsr = _mm_getcsr();
    unsigned checks = 0, failures = 0;
    std::uint64_t seed = 0x812d7ea942b51f03ULL;
    for (int rounding : {FE_TONEAREST})
        for (unsigned sse : {0u})
        {
            std::fesetround(rounding);
            _mm_setcsr((_mm_getcsr() & ~0x6000u) | sse);
            for (unsigned i = 0; i < 256; ++i)
            {
                seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17;
                const long double value = i == 0 ? NAN : i == 1 ? INFINITY : i == 2 ? -INFINITY
                    : static_cast<long double>(std::int32_t(seed)) / 1000000000.0L;
                const bf2x87::Real input = bf2x87::wide(value);
                for (int bits : {0, 1, 7, 16, 24, 31, 32})
                {
                    ++checks;
                    const float actual = a::shrinkAngle(input, bits);
                    const float expected = oracle(value, bits);
                    if (!same(actual, expected) && failures++ < 8)
                        std::fprintf(stderr, "FAIL 08430ED6 codec value=%La bits=%d actual=%a expected=%a\n",
                                     value, bits, double(actual), double(expected));
                }
            }
        }
    std::fesetround(savedRound); _mm_setcsr(savedMxcsr);
    std::printf("normal vector arithmetic: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
#else
int main() { return 77; }
#endif
