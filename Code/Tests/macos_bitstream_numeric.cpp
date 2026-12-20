// [TEMP] [CHOSEN, not recovered] Numeric boundary fixture; links the real codec.
// No network, game content, or alternate production bodies.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma fenv_access(on)
#else
#pragma STDC FENV_ACCESS ON
#endif
#include "../BF2/IO/BitStream.h"
#include "../BF2/Platform/X87Compat.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#if defined(_MSC_VER)
#include <float.h>
#endif

#if !defined(_MSC_VER)
#include "ai_instruction_number.h"
#if DEDICATED && (defined(__i386__) || defined(__x86_64__))
#include "x87_reference/library_policy_oracle.h"
#endif
#else
// Build-only reference carrier. MSVC's binary64 long double cannot serve
// as an x87 oracle for exact-integer division followed by PC24 rounding.
namespace ai_fixture {
inline long double oracleRounded(long double value)
{
#if !DEDICATED || defined(BF2_TEST_CLIENT_FLOAT)
    volatile float result = static_cast<float>(value);
#else
    volatile double result = static_cast<double>(value);
#endif
    return result;
}
class InstructionNumber {
    long double value;
public:
    InstructionNumber(long double v = 0) : value(v) {}
    operator long double() const { return value; }
};
#define BITSTREAM_ORACLE_OP(op) \
inline InstructionNumber operator op(InstructionNumber a, InstructionNumber b) \
{ return oracleRounded(static_cast<long double>(a) op static_cast<long double>(b)); }
BITSTREAM_ORACLE_OP(+)
BITSTREAM_ORACLE_OP(-)
BITSTREAM_ORACLE_OP(*)
BITSTREAM_ORACLE_OP(/)
#undef BITSTREAM_ORACLE_OP
inline InstructionNumber operator-(InstructionNumber a) { return -static_cast<long double>(a); }
}
using ai_fixture::oracleRounded;
#endif

namespace {
unsigned checks;
void check(bool condition, int line)
{
    ++checks;
    if (!condition) { std::fprintf(stderr, "macos_bitstream_numeric.cpp:%d failed\n", line); std::exit(1); }
}
#define CHECK(x) check((x), __LINE__)

struct DecoderCase {
    const char* name;
    int kind, width; // normal, four-component quaternion, three-component quaternion
    std::uint32_t payload[4]; // wire integers, or raw float bits at width 32
};
const DecoderCase decoderCases[] = {
    {"normal negative Y", 0, 8, {63,191}},
    {"normal positive X", 0, 8, {127,191}},
    {"normal zero elevation", 0, 12, {4095,2047}},
    {"normal exact integer load", 0, 31, {0x40000040,0x60000000}},
    {"normal quotient midpoint", 0, 31, {0x7fffffbf,0x60000000}},
    {"quaternion identity", 1, 8, {255,127,127,127}},
    {"quaternion asymmetric", 1, 8, {83,201,17,151}},
    {"projectile quaternion width", 1, 12, {0x123,0xabc,0x345,0xcde}},
    {"object quaternion width", 1, 14, {0x1234,0x2345,0x3456,0x123}},
    {"camera quaternion width", 1, 16, {0xabcd,0x1234,0xcdef,0x3456}},
    {"quaternion raw", 1, 32, {0x3f333333,0x3e4ccccd,0xbf000000,0x3e99999a}},
    {"quaternion unordered length", 1, 32, {0x3f800000,0x7fc12345,0,0}},
    {"quaternion unsigned width", 1, 31, {0x5fffffff,0x3fffffff,0x12345678,0x7ffffffe}},
    {"quaternion quotient midpoint", 1, 31, {0x7fffffbf,0x5fffffff,0x3fffffff,0x3fffffff}},
    {"quaternion integer endpoints", 1, 31, {0x7fffffff,1,0,0x40000000}},
    {"three-component negative root", 2, 8, {164,7,142,1}},
    {"three-component 12 bits", 2, 12, {3130,613,1098,0}},
    {"three-component quotient midpoint", 2, 31, {0x7fffffbf,0x3fffffff,0x3fffffff,0}},
    {"three-component cancellation", 2, 32, {0x3f3504f3,0x3f3504f3,0x38d1b717,1}},
    {"three-component signed overshoot", 2, 8, {0,0,255,1}},
    {"three-component zero snap", 2, 8, {127,128,129,0}},
    {"three-component unordered clamp", 2, 32, {0x7fc12345,0,0,1}}
};

// Explicit instruction oracle: binary80 scratch stores never narrow an x87
// register. The operators in ai_instruction_number.h use DE E9 (lhs-rhs)
// and DE F9 (lhs/rhs), independent of assembler mnemonic spelling.
using Number = ai_fixture::InstructionNumber;
float roundedFloat(Number value) { volatile float result = static_cast<long double>(value); return result; }
Number root(Number value)
{
    const long double input = value;
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    long double result;
    asm volatile("fldt %1; fsqrt; fstpt %0" : "=m"(result) : "m"(input) : "st");
    return result;
#elif defined(_MSC_VER)
    // MSVC has a binary64 long double. The client oracle rounds every
    // arithmetic result separately; actual x87 reference runs are on x86 POSIX.
    return oracleRounded(std::sqrt(input));
#else
    return std::sqrt(input);
#endif
}
Number unsignedPE(std::uint32_t value)
{
    return value > 0x7fffffffU ? Number(static_cast<std::int32_t>(value)) + Number(4294967296.0L)
                              : Number(value);
}
Number trigonometric(Number value, bool cosine)
{
    const long double input = value;
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    long double result;
    if (cosine) asm volatile("fldt %1; fcos; fstpt %0" : "=m"(result) : "m"(input) : "st");
    else asm volatile("fldt %1; fsin; fstpt %0" : "=m"(result) : "m"(input) : "st");
    return result;
#else
    return cosine ? std::cos(input) : std::sin(input);
#endif
}
Number mapped(std::uint32_t wire, int width, bool pe, bool snap, bool reload = false)
{
    const std::uint32_t mask = width == 32 ? 0xffffffffU : (1U << width) - 1U;
    Number value;
    if (width == 32) {
        float raw; std::memcpy(&raw, &wire, sizeof raw); value = Number(raw);
    } else {
        Number ratio = pe ? unsignedPE(wire) / unsignedPE(mask) : Number(wire) / Number(mask);
        if (!pe) ratio = Number(roundedFloat(ratio)); // ELF FSTPS/FLDS quotient
        value = (ratio + ratio) - Number(1);
    }
    if (snap) {
        const Number quantum = Number(2) / (pe ? unsignedPE(mask) : Number(mask));
        const long double magnitude = std::fabs(static_cast<long double>(pe ? value : Number(roundedFloat(value))));
        if (static_cast<long double>(quantum) >= magnitude) value = Number(0);
        else if (reload) value = Number(roundedFloat(value));
    }
    return value;
}

// Main's client normal and three-component readers are retained: no matching
// BF2.exe bodies have been identified. These two paths check their existing
// binary32 expressions, and make no new client reconstruction claim.
float retainedClientComponent(std::uint32_t wire, int width, bool snap)
{
    float value;
    const std::uint32_t mask = width == 32 ? 0xffffffffU : (1U << width) - 1U;
    if (width == 32) std::memcpy(&value, &wire, sizeof value);
    else {
        volatile float ratio = static_cast<float>(wire) / static_cast<float>(mask);
        volatile float doubled = ratio * 2.0f;
        value = doubled - 1.0f;
    }
    if (snap && 2.0f / static_cast<float>(mask) >= std::fabs(value)) value = 0;
    return value;
}
void reference(const DecoderCase& sample, float (&out)[4])
{
#if !DEDICATED || defined(_MSC_VER) || defined(BF2_TEST_BITSTREAM_PE)
    const bool pe = true;
#else
    const bool pe = false;
#endif
    if (sample.kind == 0) {
#if !DEDICATED
        const float a = retainedClientComponent(sample.payload[0], sample.width, true) * 3.1415927410125732f;
        const float e = retainedClientComponent(sample.payload[1], sample.width, true) * 3.1415927410125732f;
        out[0] = cosf(a) * sinf(e); out[1] = sinf(a) * sinf(e); out[2] = cosf(e);
#else
        // ELF 08430D34 / 08430DE2..08430DEB and PE 006626C9:
        // only the ELF reloads/stores elevation before its trigonometry.
        const float a = roundedFloat(mapped(sample.payload[0], sample.width, pe, true) * Number(3.1415927410125732f));
        Number e = mapped(sample.payload[1], sample.width, pe, true, !pe) * Number(3.1415927410125732f);
        if (pe) {
            const Number sine = trigonometric(e, false);
            out[0] = roundedFloat(trigonometric(Number(a), true) * sine);
            out[1] = roundedFloat(trigonometric(Number(a), false) * sine);
            out[2] = roundedFloat(trigonometric(e, true));
        } else {
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
            const float elevation = roundedFloat(e);
            const float sine = library_policy_oracle::stored(x87ref::Op::ScalarSin, elevation);
            out[0] = roundedFloat(Number(library_policy_oracle::extended(x87ref::Op::ScalarCos, a)) * Number(sine));
            out[1] = roundedFloat(Number(library_policy_oracle::extended(x87ref::Op::ScalarSin, a)) * Number(sine));
            out[2] = library_policy_oracle::stored(x87ref::Op::ScalarCos, elevation);
#endif
        }
#endif
        return;
    }
    if (sample.kind == 2) {
#if !DEDICATED
        for (unsigned i = 0; i < 3; ++i) out[i] = retainedClientComponent(sample.payload[i], sample.width, true);
        volatile float xx = out[0]*out[0], yy = out[1]*out[1], zz = out[2]*out[2];
        volatile float first = xx + yy;
        float sum = first + zz;
        if (1 <= sum) sum = 1;
        out[3] = sqrtf(1.0f - sum);
        if (sample.payload[3]) out[3] = -out[3];
#else
        Number z;
        for (unsigned i = 0; i < 3; ++i) {
            z = mapped(sample.payload[i], sample.width, pe, true);
            if (i < 2 || !pe) out[i] = roundedFloat(z);
        }
        if (!pe) z = Number(out[2]); // ELF 0843295F reloads Z
        const Number xx = Number(out[0])*Number(out[0]), yy = Number(out[1])*Number(out[1]), zz = z*z;
        Number sum = pe ? (xx + zz) + yy : (xx + yy) + zz;
        if (!(static_cast<long double>(sum) < 1)) sum = Number(1);
        Number missing = root(Number(1) - sum); // ELF DE E9 0843296E / PE D8 2D 0066276E
        if (sample.payload[3] && static_cast<long double>(missing) > 0) missing = -missing;
        if (pe) out[2] = roundedFloat(z); // PE 0066279C
        out[3] = roundedFloat(missing);
#endif
        return;
    }
    // ELF 08431D60 / PE 00662420 / BF2.exe 006B7270: W/X/Y/Z wire order.
    float values[4];
    for (unsigned i = 0; i < 4; ++i) values[i] = roundedFloat(mapped(sample.payload[i], sample.width, pe, false));
    const Number ww = Number(values[0])*Number(values[0]), xx = Number(values[1])*Number(values[1]);
    const Number yy = Number(values[2])*Number(values[2]), zz = Number(values[3])*Number(values[3]);
    const Number length = root(pe ? ((xx + yy) + zz) + ww : ((ww + xx) + yy) + zz);
    if (!(static_cast<long double>(length) < 1.1920928955078125e-07L)) {
        const Number reciprocal = Number(1) / length;
        for (unsigned i = 0; i < 4; ++i) values[i] = roundedFloat(pe ? Number(values[i])*reciprocal : Number(values[i])/length);
    } else { values[0] = 1; values[1] = values[2] = values[3] = 0; }
    out[0] = values[1]; out[1] = values[2]; out[2] = values[3]; out[3] = values[0];
}
void checkDecoders(int selected)
{
    using namespace dice::hfe;
    for (const DecoderCase& sample : decoderCases) {
        if (selected >= 0 && selected != sample.kind) continue;
#if DEDICATED && defined(BF2_TEST_BITSTREAM_PE) && !defined(BF2X87_NATIVE_EXTENDED)
        // The non-native PE arm (including PC24) uses long-double libm for
        // normal-vector trigonometry, whose last bits can differ from FSIN/FCOS.
        // Omit that instruction comparison here; both quaternion readers still
        // use the instruction oracle. Native extended keeps all three readers.
        if (sample.kind == 0) continue;
#endif
        unsigned char buffer[32] = {};
        io::BitStream stream(buffer, sizeof buffer);
        if (sample.kind == 2) CHECK(stream.writeBits(&sample.payload[3], 1));
        const unsigned count = sample.kind == 0 ? 2 : sample.kind == 1 ? 4 : 3;
        for (unsigned c = 0; c < count; ++c) CHECK(stream.writeBits(&sample.payload[c], sample.width));
        float expectedBits[4] = {}, actual[4] = {};
        reference(sample, expectedBits);
        std::feclearexcept(FE_ALL_EXCEPT);
        if (sample.kind == 0) {
            const Vec3 v = stream.readNormalVector(sample.width);
            actual[0] = v.x; actual[1] = v.y; actual[2] = v.z;
        } else {
            const Quat q = sample.kind == 1 ? stream.readUnitQuaternion(sample.width) : stream.readUnitQuaternion3Comp(sample.width);
            actual[0] = q.x; actual[1] = q.y; actual[2] = q.z; actual[3] = q.w;
        }
        for (unsigned c = 0; c < (sample.kind == 0 ? 3u : 4u); ++c) {
            std::uint32_t bits, expected;
            std::memcpy(&bits, &actual[c], sizeof bits);
            std::memcpy(&expected, &expectedBits[c], sizeof expected);
            if (bits != expected) std::fprintf(stderr, "%s component %u: got %08x expected %08x\n", sample.name, c, bits, expected);
            CHECK(bits == expected);
        }
        CHECK(!stream.m_error);
        CHECK(stream.m_readBitPos == stream.getWriteBitPosition());
        if (sample.kind == 1 && sample.payload[1] == 0x7fc12345) {
            // PE FCOM signals invalid; ELF FUCOM keeps a quiet NaN quiet.
#if !DEDICATED || defined(_MSC_VER) || defined(BF2_TEST_BITSTREAM_PE)
            CHECK(std::fetestexcept(FE_INVALID));
#else
            CHECK(!std::fetestexcept(FE_INVALID));
#endif
        }
    }
}

#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
struct ScopedPrecision {
    unsigned short saved;
    explicit ScopedPrecision(unsigned short precision) {
        asm volatile("fnstcw %0" : "=m"(saved));
        const unsigned short word = static_cast<unsigned short>((saved & ~0x300) | precision);
        asm volatile("fldcw %0" : : "m"(word));
    }
    ~ScopedPrecision() { asm volatile("fldcw %0" : : "m"(saved)); }
};
#endif

void checkSquareRoot()
{
#if defined(BF2X87_SOFT_EXTENDED)
    // sqrt(2)'s 64-bit significand, independently of the host long-double format.
    const auto exact = bf2x87::div(bf2x87::wide(0xb504f333f9de6484ULL),
                                   bf2x87::wide(0x8000000000000000ULL));
    CHECK(bf2x87::squareRoot(bf2x87::wide(2)) == exact);
    CHECK(bf2x87::squareRoot(bf2x87::wide(4)) == bf2x87::wide(2));
    const float negativeZero = bf2x87::store(bf2x87::squareRoot(bf2x87::wide(-0.0f)));
    CHECK(negativeZero == 0.0f && std::signbit(negativeZero));
    const auto infinity = bf2x87::wide(std::numeric_limits<float>::infinity());
    CHECK(bf2x87::squareRoot(infinity) == infinity);
    std::feclearexcept(FE_ALL_EXCEPT);
    CHECK(bf2x87::isNaN(bf2x87::squareRoot(bf2x87::wide(-1))));
    CHECK(std::fetestexcept(FE_INVALID));
    std::feclearexcept(FE_ALL_EXCEPT);
    CHECK(bf2x87::isNaN(bf2x87::squareRoot(
        bf2x87::wide(std::numeric_limits<float>::quiet_NaN()))));
    CHECK(!std::fetestexcept(FE_INVALID));
#if defined(__x86_64__)
    // Exercise every rounding direction, odd/negative exponents and significands
    // against hardware FSQRT at PC64. No engine services or devices are involved.
    const int savedRound = std::fegetround();
    unsigned short saved;
    asm volatile("fnstcw %0" : "=m"(saved));
    std::uint64_t state = 0x82503cadabdecafeULL;
    for (int mode : {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO}) {
        CHECK(std::fesetround(mode) == 0);
        unsigned short word;
        asm volatile("fnstcw %0" : "=m"(word));
        word |= 0x300;
        asm volatile("fldcw %0" : : "m"(word));
        for (unsigned i = 0; i < 1024; ++i) {
            state = state * 6364136223846793005ULL + 1;
            const long double operand = std::ldexp(static_cast<long double>(state | (1ULL << 63)),
                                                   static_cast<int>(i % 1024) - 575);
            long double hardware;
            asm volatile("fldt %1; fsqrt; fstpt %0" : "=m"(hardware) : "m"(operand) : "st");
            CHECK(bf2x87::squareRoot(bf2x87::wide(operand)) == bf2x87::wide(hardware));
        }
    }
    CHECK(std::fesetround(savedRound) == 0);
    asm volatile("fldcw %0" : : "m"(saved));
#endif
#endif
}
}
int main(int argc, char** argv)
{
#if !defined(_MSC_VER) && !defined(__i386__) && !defined(__x86_64__)
    std::puts("BitStream instruction oracle requires x87; skipped");
    return 77;
#endif
    using namespace dice::hfe;
    unsigned char storage[128] = {};
    io::BitStream stream(storage, sizeof storage);
    Quat q;
    q.w = 1; q.x = 0; q.y = 0.5f; q.z = -0.5f;
    stream.writeUnitQuaternion(q, 8);
    CHECK(stream.getWriteBitPosition() == 32);
    CHECK(storage[0] == 255 && storage[1] == 127 && storage[2] == 191 && storage[3] == 63);
    CHECK(!stream.m_error);

    // The wire width masks the invalid dword's high bit; NaN is not rejected
    // by these shipped codecs. Preserve that behavior rather than adding a guard.
    q.x = std::numeric_limits<float>::quiet_NaN();
    std::feclearexcept(FE_ALL_EXCEPT);
    stream.clear(); stream.writeUnitQuaternion(q, 8);
    CHECK(storage[1] == 0 && !stream.m_error);
    CHECK(std::fetestexcept(FE_INVALID));
    stream.clear(); stream.writeUnitQuaternion3Comp(q, 8);
    unsigned sign = 99, component = 99;
    CHECK(stream.readBits(&sign, 1) && sign == 0);
    CHECK(stream.readBits(&component, 8) && component == 0);

    // Width 32 bypasses conversion and keeps the raw NaN payload.
    stream.clear(); stream.writeUnitQuaternion(q, 32);
    float raw[4] = {};
    CHECK(stream.readBits(raw, 128));
    CHECK(raw[0] == 1 && std::isnan(raw[1]) && raw[2] == 0.5f && raw[3] == -0.5f);

    // Truncated/malformed payloads still take the codec's read-overrun path.
    stream.clear();
    CHECK(!stream.readBits(raw, 1) && stream.m_error && stream.m_errorCode == 2);
    stream.clear();
    CHECK(!stream.writeBits(raw, sizeof(storage) * 8 + 1) && stream.m_error && stream.m_errorCode == 1);

    // Exercise overrun through each production reader, including a valid
    // three-component sign bit followed by a missing component payload.
    for (int kind = 0; kind != 3; ++kind) {
        stream.clear();
        const unsigned zero = 0;
        CHECK(stream.writeBits(&zero, 1));
        if (kind == 0) stream.readNormalVector(8);
        else if (kind == 1) stream.readUnitQuaternion(8);
        else stream.readUnitQuaternion3Comp(8);
        CHECK(stream.m_error && stream.m_errorCode == 2);
        CHECK(stream.m_readBitPos == (kind == 2 ? 1u : 0u));
    }

#if defined(_MSC_VER)
    std::printf("production BitStream invariants: %u checks passed; x87 instruction oracle unavailable; skipped\n", checks);
    return 77;
#else
    checkSquareRoot();
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#if defined(BF2X87_CLIENT_FLOAT)
    ScopedPrecision precision(0x000);
#elif defined(BF2_TEST_BITSTREAM_PE)
    ScopedPrecision precision(0x200);
#else
    ScopedPrecision precision(0x300);
#endif
#endif
#if defined(_MSC_VER) && defined(_M_IX86)
    unsigned int previousControl, currentControl;
    _controlfp_s(&previousControl, 0, 0);
#if !DEDICATED || defined(BF2_TEST_CLIENT_FLOAT)
    _controlfp_s(&currentControl, _PC_24, _MCW_PC);
#endif
#endif
    const int selected = argc == 2 ? std::atoi(argv[1]) : -1;
    checkDecoders(selected);
#if defined(BF2X87_CLIENT_FLOAT)
    // FDIV's exact integer loads and direct binary32 rounding also apply
    // when the caller changes rounding direction. No trigonometry here.
    const int savedDirection = std::fegetround();
    if (selected < 0 || selected == 1)
        for (int direction : {FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO}) {
            CHECK(std::fesetround(direction) == 0);
            checkDecoders(1);
        }
    CHECK(std::fesetround(savedDirection) == 0);
#endif
#if defined(_MSC_VER) && defined(_M_IX86)
    _controlfp_s(&currentControl, previousControl, _MCW_PC);
#endif
    std::printf("production BitStream numeric boundaries: %u checks passed\n", checks);
#endif
}
