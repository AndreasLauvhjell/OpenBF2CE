// [TEMP] [CHOSEN, not recovered] Software carrier against native x87 instructions.
#include <cstdio>
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include "../BF2/Platform/ExtendedFloat.h"
#include <initializer_list>

#pragma STDC FENV_ACCESS ON

namespace {
unsigned checks, failures;
// The x87 denormal-operand status bit has no portable <cfenv> exception.
constexpr int exceptions = FE_INVALID | FE_DIVBYZERO | FE_OVERFLOW | FE_UNDERFLOW | FE_INEXACT;
void check(bool value, const char* name) {
    ++checks;
    if (!value) { ++failures; if (failures < 20) std::fprintf(stderr, "FAIL %s\n", name); }
}
long double value(std::uint64_t sig, std::uint16_t se) {
    unsigned char bytes[sizeof(long double)] = {};
    std::memcpy(bytes, &sig, 8); std::memcpy(bytes + 8, &se, 2);
    long double result; std::memcpy(&result, bytes, sizeof result); return result;
}
bf2x87::ExtendedFloat extendedValue(long double input) {
    static_assert(std::numeric_limits<long double>::digits == 64, "binary80 oracle required");
    std::uint64_t sig; std::uint16_t se;
    std::memcpy(&sig, &input, 8);
    std::memcpy(&se, reinterpret_cast<const char*>(&input) + 8, 2);
    return bf2x87::ExtendedFloat::fromBinary80(sig, se);
}
void rootCase(long double input) {
    const auto soft = extendedValue(input);
    std::feclearexcept(FE_ALL_EXCEPT);
    long double expected;
    __asm__ volatile("fldt %1; fsqrt; fstpt %0" : "=m"(expected) : "m"(input) : "st");
    const int flags = std::fetestexcept(exceptions);
    std::feclearexcept(FE_ALL_EXCEPT);
    const auto actual = soft.squareRoot();
    const int actualFlags = std::fetestexcept(exceptions);
    if (actualFlags != flags && failures < 20)
        std::fprintf(stderr,"FSQRT input=%La flags=%x expected=%x\n",input,actualFlags,flags);
    check(actual == extendedValue(expected) || (actual.isNaN() && std::isnan(expected)), "FSQRT value");
    check(actualFlags == flags, "FSQRT exceptions");
    if (!input) check(std::signbit(static_cast<double>(actual)) == std::signbit(expected), "FSQRT signed zero");
}
template<class T> void narrowCase(long double input) {
    const auto soft = extendedValue(input);
    std::feclearexcept(FE_ALL_EXCEPT);
    T expected;
    if (sizeof(T) == 4)
        __asm__ volatile("fldt %1; fstps %0" : "=m"(expected) : "m"(input) : "st");
    else
        __asm__ volatile("fldt %1; fstpl %0" : "=m"(expected) : "m"(input) : "st");
    const int flags = std::fetestexcept(exceptions);
    std::feclearexcept(FE_ALL_EXCEPT);
    const T actual = static_cast<T>(soft);
    const int actualFlags = std::fetestexcept(exceptions);
    check(std::memcmp(&actual, &expected, sizeof(T)) == 0, "FSTP value");
    check(actualFlags == flags, "FSTP exceptions");
}
}
int main() {
    const int previous = std::fegetround();
    unsigned short control;
    __asm__ volatile("fnstcw %0" : "=m"(control));
    const unsigned short extended = (control & ~0x300) | 0x300;
    __asm__ volatile("fldcw %0" : : "m"(extended));
    std::uint64_t random = 0x619d73451b7adf13ULL;
    for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        // The carrier follows the C environment; match both hardware units.
        std::fesetround(mode);
        for (long double input : {0.L, -0.L, 1.L, 2.L, 4.L, -1.L,
                std::numeric_limits<long double>::infinity(),
                -std::numeric_limits<long double>::infinity(),
                std::numeric_limits<long double>::quiet_NaN(),
                std::numeric_limits<long double>::denorm_min(),
                std::numeric_limits<long double>::min(),
                std::numeric_limits<long double>::max()}) rootCase(input);
        for (unsigned i = 0; i < 20000; ++i) {
            random ^= random << 13; random ^= random >> 7; random ^= random << 17;
            rootCase(value(random | (1ULL << 63), static_cast<std::uint16_t>(1 + i % 32766)));
        }
        for (int exponent : {0, 1, 16230, 16256, 16382, 16383, 16510, 16511, 17406, 17407, 32766})
            for (auto sig : {0x8000000000000000ULL, 0x8000000000000001ULL,
                             0xfffffffffffffffeULL, 0xffffffffffffffffULL})
                for (unsigned sign : {0u, 0x8000u}) {
                    const auto input = value(sig, static_cast<std::uint16_t>(exponent | sign));
                    narrowCase<float>(input); narrowCase<double>(input);
                }
    }
    __asm__ volatile("fldcw %0" : : "m"(control));
    std::fesetround(previous);
    std::printf("extended carrier: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
#else
int main() { std::fputs("extended carrier oracle requires native x87\n", stderr); return 77; }
#endif
