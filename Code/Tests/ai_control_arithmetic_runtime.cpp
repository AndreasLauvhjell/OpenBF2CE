// [TEMP] [CHOSEN, not recovered] Numeric access to the native AI control arithmetic.
// Each block owns its initial state; no game, timer singleton, sockets or content are used.
#include "../BF2/AI/AIDLL/AI/AIPlanInterpreter/ControlArithmetic.h"
#include "ai_control_instruction_oracles.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <cstdlib>
#include <cfenv>
#include <initializer_list>

#if defined(__x86_64__) && !defined(_MSC_VER)
namespace c = dice::hfe::ai::control_arithmetic;
static unsigned cases;
static unsigned bits(float value) { unsigned result; std::memcpy(&result, &value, 4); return result; }
static void equal(float actual, float expected, const char* name, unsigned seed)
{
    ++cases;
    if (bits(actual) == bits(expected) || (std::isnan(actual) && std::isnan(expected))) return;
    std::fprintf(stderr, "%s seed %u: actual %08x expected %08x\n", name, seed, bits(actual), bits(expected));
    std::abort();
}
static unsigned randomState = 0x81a53d7u;
static float sample()
{
    randomState = randomState * 1664525u + 1013904223u;
    return static_cast<float>(static_cast<int>(randomState)) * (1.0f / 134217728.0f);
}
// ELF 002B5240..002B5282 and 002C5D0D..002C5D47.
static float dotOracle(const float* args)
{
    float result;
    __asm__ volatile("flds 0(%1); flds 4(%1); fmuls 16(%1); fxch %%st(1); fmuls 12(%1); "
                     "faddp; flds 8(%1); fmuls 20(%1); faddp; fstps %0"
                     : "=m"(result) : "r"(args) : "memory", "st", "st(1)");
    return result;
}
// ELF 002C90CB..002C9117: differences survive the incidental vector stores.
static float liveDotOracle(const float* args)
{
    float result;
    __asm__ volatile("flds 0(%1); fsubs 12(%1); flds 4(%1); fsubs 16(%1); fmuls 28(%1); "
                     "fxch %%st(1); fmuls 24(%1); faddp; flds 8(%1); fsubs 20(%1); fmuls 32(%1); faddp; fstps %0"
                     : "=m"(result) : "r"(args) : "memory", "st", "st(1)");
    return result;
}
static float aheadOracle(const float* args)
{
    const float scale = 100.0f;
    float result;
    __asm__ volatile("flds 0(%1); fmuls %2; fadds 4(%1); fstps %0"
                     : "=m"(result) : "r"(args), "m"(scale) : "memory", "st");
    return result;
}
static bool outsideOracle(const float* args)
{
    const float zero = 0;
    unsigned char result;
    __asm__ volatile("flds 0(%1); fsubs 8(%1); flds 4(%1); fsubs 12(%1); "
                     "flds %2; fsubs %2; fmul %%st(0); fxch %%st(2); fmul %%st(0); "
                     "faddp %%st, %%st(2); fmul %%st(0); faddp; flds 16(%1); fmul %%st(0); "
                     "fxch %%st(1); fucomip %%st(1); fstp %%st(0); seta %0"
                     : "=qm"(result) : "r"(args), "m"(zero) : "cc", "memory", "st", "st(1)", "st(2)");
    return result != 0;
}
// ELF 002C8B50..002C8BC9, with the original static tuning words.
static float quickPitchOracle(float height)
{
    const float one = 1, low = -1, half = 0.5f, maximum = 10, nearPitch = -0.1f, farPitch = -0.45f;
    float result;
    __asm__ volatile("flds %1; fdivs %2; flds %3; fucomi %%st(1); ja 1f; fstp %%st(0); "
                     "flds %4; fxch %%st(1); fucomi %%st(1); fcmovnbe %%st(1), %%st; "
                     "1: fstp %%st(1); fadds %4; fmuls %5; fsubrs %4; "
                     "flds %6; flds %7; fsub %%st(1), %%st; fmulp %%st, %%st(2); faddp; fstps %0"
                     : "=m"(result) : "m"(height), "m"(maximum), "m"(low), "m"(one), "m"(half), "m"(nearPitch), "m"(farPitch)
                     : "cc", "memory", "st", "st(1)", "st(2)");
    return result;
}
// ELF 002C9345..002C93B9; the first clamp and sign do not store.
static float attitudeOracle(const float* args, int axis)
{
    const float one = 1, low = -1, difference = 0.02f, rate = 0.1f, direction = axis == 0 ? -1.0f : 1.0f;
    float result;
    __asm__ volatile("flds 0(%1); fsubs 4(%1); fdivs %2; flds %3; fucomi %%st(1); ja 1f; "
                     "fstp %%st(0); flds %4; fxch %%st(1); fucomi %%st(1); fcmovnbe %%st(1), %%st; "
                     "1: fstp %%st(1); fmuls %5; fmuls 8(%1); fsubs 12(%1); fsubs 16(%1); fdivs %6; "
                     "flds %3; fucomi %%st(1); ja 2f; fstp %%st(0); flds %4; fxch %%st(1); "
                     "fucomi %%st(1); fcmovnbe %%st(1), %%st; 2: fstp %%st(1); fmuls 20(%1); fstps %0"
                     : "=m"(result) : "r"(args), "m"(difference), "m"(low), "m"(one), "m"(direction), "m"(rate)
                     : "cc", "memory", "st", "st(1)");
    return axis == 2 ? -result : result;
}
// ELF 002C9504..002C9568: upper-only cap, square, selected pitch and sign.
static float speedPitchOracle(float speed, float limit)
{
    const float five = 5, one = 1, zero = 0, gain = limit == 0 ? 0.5f : 0.3f;
    const float direction = speed > 0 ? 1.0f : speed < 0 ? -1.0f : 0.0f;
    float result;
    __asm__ volatile("flds %1; fabs; fsubs %2; fdivs %3; flds %4; fxch %%st(1); "
                     "fucomi %%st(1); fcmovnbe %%st(1), %%st; fstp %%st(1); fmul %%st(0); "
                     "fmuls %5; fmuls %6; fadds %7; fstps %0"
                     : "=m"(result) : "m"(speed), "m"(limit), "m"(five), "m"(one), "m"(gain), "m"(direction), "m"(zero)
                     : "cc", "memory", "st", "st(1)");
    return result;
}
#endif
int main()
{
#if defined(__x86_64__) && !defined(_MSC_VER)
    unsigned short saved;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    const unsigned short extended = static_cast<unsigned short>((saved & ~0x300u) | 0x300u);
    __asm__ volatile("fldcw %0" : : "m"(extended));
    const int savedRounding = std::fegetround();
    const int modes[] = {FE_TONEAREST};
    for (int mode : modes)
    {
    std::fesetround(mode);
    volatile float height=10.0f,change=0.02f,speed=20,unordered=std::numeric_limits<float>::quiet_NaN();
    equal(c::quickPitch(height, 10.0f, -0.45f, -0.1f), -0.1f, "quick pitch upper", mode);
    equal(c::attitude(0, change, 0, 0, 0.75f, 1, 0, 0.02f, 0.1f), -0.75f, "pitch saturation", mode);
    equal(c::attitude(2, change, 0, 0, 0.75f, 1, 0, 0.02f, 0.1f), -0.75f, "roll stored sign", mode);
    equal(c::speedPitch(speed, 0, 0, 0.3f, 0.5f), 0.5f, "speed upper", mode);
    equal(c::speedPitch(-speed, 0, 0, 0.3f, 0.5f), -0.5f, "speed lower", mode);
    equal(static_cast<float>(c::sign(c::wide(unordered))), 0.0f, "throttle unordered", mode);
    for (unsigned seed = 0; seed < 30000; ++seed)
    {
        float args[17];
        for (float& value : args) value = sample();
        args[16] = seed % 23 == 0 ? 0.0f : 0.0166666675f;
        if (seed % 13 == 0) args[0] = 0.0f;
        if (seed % 17 == 0) args[1] = std::numeric_limits<float>::quiet_NaN();
        if (seed % 19 == 0) args[0] = std::numeric_limits<float>::infinity();
        if (seed % 29 == 0) args[0] = -std::numeric_limits<float>::infinity();
        {
            const float actual = static_cast<float>(c::dotYXZ(c::wide(args[0]), c::wide(args[1]), c::wide(args[2]), args[3], args[4], args[5]));
            equal(actual, dotOracle(args), "reset forward speed", seed);
            const auto x = c::wide(args[0]) - c::wide(args[3]);
            const auto y = c::wide(args[1]) - c::wide(args[4]);
            const auto z = c::wide(args[2]) - c::wide(args[5]);
            equal(static_cast<float>(c::dotYXZ(x, y, z, args[6], args[7], args[8])), liveDotOracle(args), "strafe live dot", seed);
            equal(c::ahead(args[0], args[1]), aheadOracle(args), "away point", seed);
            equal(static_cast<float>(c::outside(args[0], args[1], args[2], args[3], args[4])),
                  static_cast<float>(outsideOracle(args)), "away distance", seed);
            equal(c::quickPitch(args[0], 10, -0.45f, -0.1f), quickPitchOracle(args[0]), "quick pitch live", seed);
            equal(c::speedPitch(args[0], args[1], 0, 0.3f, 0.5f), speedPitchOracle(args[0], args[1]), "speed pitch live", seed);
            for (int axis : {0, 2})
                equal(c::attitude(axis, args[0], args[1], args[4], args[5], args[2], args[3], 0.02f, 0.1f),
                      attitudeOracle(args, axis), "attitude live", seed);
        }
        {
            float box[17]; std::memcpy(box, args, sizeof box);
            if (seed % 3 == 0) {
                box[0] = -std::fabs(args[9]); box[1] = -std::fabs(args[10]);
                box[2] = std::fabs(args[11]); box[3] = std::fabs(args[12]);
                box[6] = box[7] = 0;
            }
            if (seed % 31 == 0) box[4] = 0;
            if (seed % 37 == 0) box[5] = 0;
            if (seed % 41 == 0) box[5] = std::numeric_limits<float>::quiet_NaN();
            float actualX = 71.0f, actualY = -29.0f, expected[] = {actualX, actualY, 0};
            const int success = c::intersection(box[0], box[1], box[2], box[3], box[4], box[5],
                                                 box[6], box[7], actualX, actualY);
            ai_control_oracle::intersection(box, expected);
            equal(static_cast<float>(success), static_cast<float>(bits(expected[2])), "intersection return", seed);
            equal(actualX, expected[0], "intersection X", seed);
            equal(actualY, expected[1], "intersection Y", seed);
        }
        {
            const auto actual = c::acceleration(args[0], args[1], args[2], args[16]);
            float expected[3];
            ai_control_oracle::entryAcceleration(args, expected);
            equal(actual.x, expected[0], "entry acceleration X", seed);
            equal(actual.y, expected[1], "entry acceleration Y", seed);
            equal(actual.z, expected[2], "entry acceleration Z", seed);
        }
        {
            const float initial = sample();
            float actual = initial, expected = initial, debug = initial;
            c::linear(args[0], args[1], args[2], actual, args[4], args[5], args[6], args[16]);
            ai_control_oracle::linear(args, &expected);
            ai_control_oracle::linearDebug(args, &debug);
            equal(actual, expected, "linear", seed);
            equal(actual, debug, "linearDebug", seed);
        }
        {
            const float initial = sample();
            float actual = initial, expected = initial, debug = initial;
            c::angle(args[0], args[1], actual, args[3], args[4], args[5], args[16]);
            ai_control_oracle::angle(args, &expected);
            ai_control_oracle::angleDebug(args, &debug);
            equal(actual, expected, "angle", seed);
            equal(actual, debug, "angleDebug", seed);
        }
        {
            float actual = sample(), expected = actual;
            c::internal(args[0], args[1], args[2], args[3], actual);
            ai_control_oracle::internal(args, &expected);
            equal(actual, expected, "internal", seed);
        }
        {
            float actual = static_cast<float>(c::clamp(c::wide(args[0]) - c::wide(args[1]))), expected = 0;
            ai_control_oracle::simple(args, &expected);
            equal(actual, expected, "simple", seed);
        }
        for (unsigned limitedKind = 0; limitedKind < 2; ++limitedKind)
        {
            const bool acceleration = limitedKind != 0;
            const auto actual = c::limited(args[0], args[1], args[3], args[4], args[5], args[6],
                                           args[acceleration ? 6 : 7], args[16], acceleration);
            float expected[5] = {}, debug[5] = {};
            if (acceleration) {
                ai_control_oracle::acceleration(args, expected);
                ai_control_oracle::accelerationDebug(args, debug);
            } else {
                ai_control_oracle::outer(args, expected);
                ai_control_oracle::outerDebug(args, debug);
            }
            const float values[] = {actual.error, actual.level, actual.factor, actual.rate};
            for (unsigned i = 0; i < 4; ++i) {
                equal(values[i], expected[i], acceleration ? "acceleration" : "outer", seed);
                equal(values[i], debug[i], acceleration ? "accelerationDebug" : "outerDebug", seed);
            }
        }
        {
            float actual[5], expected[5];
            for (unsigned i = 0; i < 5; ++i) actual[i] = expected[i] = sample();
            if (seed % 7 == 0) actual[2] = expected[2] = 0.0f;
            c::adaptive(args[0], args[1], actual[0], actual[1], actual[2], actual[3], args[6], actual[4], args[16]);
            ai_control_oracle::adaptive(args, expected);
            for (unsigned i = 0; i < 5; ++i) equal(actual[i], expected[i], "adaptive", seed);
        }
    }
    }
    std::fesetround(savedRounding);
    __asm__ volatile("fldcw %0" : : "m"(saved));
    std::printf("AI control arithmetic: %u instruction comparisons passed\n", cases);
#else
    std::fprintf(stderr, "AI control instruction replay requires native x86-64 x87\n");
    return 77;
#endif
}
