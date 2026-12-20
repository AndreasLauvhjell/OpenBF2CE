#ifndef BF2_PLATFORM_FLOATPRECISION_H
#define BF2_PLATFORM_FLOATPRECISION_H
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <cstring>

namespace bf2fp24 {
// [CHOSEN, not recovered] Native numeric carriers, not retail ABI declarations.
inline double oddSum(double a, double b)
{
    volatile double sum = a + b;
    if (!(std::isfinite)(sum)) return sum;
    volatile double tail = sum - a;
    volatile double head = sum - tail;
    volatile double errorA = a - head;
    volatile double errorB = b - tail;
    const double error = errorA + errorB;
    double odd = sum;
    std::uint64_t bits;
    std::memcpy(&bits, &odd, sizeof(bits));
    if (error != 0.0 && (bits & 1u) == 0)
        odd = std::nextafter(odd, error > 0.0 ? INFINITY : -INFINITY);
    return odd;
}
inline double oddDifference(double a, double b)
{
    volatile double difference = a - b;
    if (!(std::isfinite)(difference)) return difference;
    volatile double virtualB = a - difference;
    volatile double virtualA = difference + virtualB;
    volatile double errorB = virtualB - b;
    volatile double errorA = a - virtualA;
    const double error = errorA + errorB;
    double odd = difference;
    std::uint64_t bits;
    std::memcpy(&bits, &odd, sizeof(bits));
    if (error != 0.0 && (bits & 1u) == 0)
        odd = std::nextafter(odd, error > 0.0 ? INFINITY : -INFINITY);
    return odd;
}
inline float storeRounded(double sum)
{
    if (!(std::isfinite)(sum))
        return static_cast<float>(sum);
    if (sum != 0.0 && std::fabs(sum) < FLT_MIN)
    {
        // PC24 rounds the operation before a subnormal float store rounds again.
        int exponent;
        std::frexp(sum,&exponent);
        const float rounded=static_cast<float>(std::ldexp(sum,-exponent));
        return static_cast<float>(std::ldexp(static_cast<double>(rounded),exponent));
    }
    return static_cast<float>(sum);
}
// [CHOSEN, not recovered] Native carrier for one PC24 addition of exact
// binary64 loads. TwoSum retains the rounding error; rounding the binary64
// sum to odd prevents a second ties-to-even rounding from changing the result.
// Requires round-to-nearest and gradual underflow, as on the retail main thread.
inline float add(double a, double b)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld qword ptr a
        fadd qword ptr b
        fstp dword ptr result
    }
    return result;
#else
    return storeRounded(oddSum(a,b));
#endif
}
inline float sub(double a, double b)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld qword ptr a
        fsub qword ptr b
        fstp dword ptr result
    }
    return result;
#else
    // FSUB propagates a NaN subtrahend with its own sign; FADD(a,-b) does not.
    // [CHOSEN, not recovered] When both operands are NaN this carrier can retain
    // the first payload; x87 selects the larger significand. NaN-bit parity is unverified.
    return storeRounded(oddDifference(a,b));
#endif
}

// A comparison consumes PC24 ST(0) without a float store. Retain its
// wider exponent range in a comparison carrier. Finite results outside double
// range are clipped beyond every finite float threshold, preserving ordering
// against float infinities as well.
inline double subRegister(double a, double b)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    double result;
    __asm {
        fld qword ptr a
        fsub qword ptr b
        fstp qword ptr result
    }
    return result;
#else
    const double odd=oddDifference(a,b);
    if (odd==0.0) return odd;
    if (!(std::isfinite)(odd)) {
        if (std::isinf(odd) && (std::isfinite)(a) && (std::isfinite)(b))
            return std::copysign(DBL_MAX,odd);
        return odd;
    }
    int exponent;
    std::frexp(odd,&exponent);
    const float rounded=static_cast<float>(std::ldexp(odd,-exponent));
    if (exponent==DBL_MAX_EXP && std::fabs(rounded)==1.0f)
        return std::copysign(DBL_MAX,rounded);
    return std::ldexp(static_cast<double>(rounded),exponent);
#endif
}
#if defined(_MSC_VER) && defined(_M_IX86)
inline bool greaterAfterSub(float threshold, double a, double b)
{
    unsigned short status;
    __asm {
        fld qword ptr a
        fsub qword ptr b
        fld dword ptr threshold
        fcompp
        fnstsw ax
        mov status, ax
    }
    return (status & 0x4500u)==0;
}
#endif
}
#endif
