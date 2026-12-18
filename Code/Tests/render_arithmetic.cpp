// [TEMP] [CHOSEN, not recovered] Device-free fixtures for retail render arithmetic.
// Expected words use the cited instruction orders with a binary32 rounding after each operation.
#include "../BF2/Math/Mat3.h"
#include "../BF2/Math/Mat4.h"
#include "../BF2/Math/Quat.h"
#include "../BF2/Math/PortableX87.h"
#include "../BF2/Geom/TerrainArithmetic.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <type_traits>
#include <cmath>
#include <limits>
#include <initializer_list>

#if defined(_MSC_VER) && defined(_M_IX86)
#include <float.h>
static_assert(sizeof(bf2x87::Real) == sizeof(double) && std::numeric_limits<bf2x87::Real>::digits == 53,
              "legacy binary64 carrier with native x87 operations");
#else
static_assert(std::is_same<bf2x87::Real, float>::value, "render fixtures require the native binary32 client policy");
#endif

#if defined(_MSC_VER) && defined(_M_X64)
extern "C" float render_reference_tangent_reciprocal(float angle);
extern "C" float render_reference_sincos_reciprocal(float angle);
extern "C" double render_reference_inverse_trig(float value, int sine);
#endif

namespace {
int failures = 0;
int checks = 0;
unsigned int bits(float value)
{
    unsigned int result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}
float value(unsigned int word)
{
    float result;
    std::memcpy(&result, &word, sizeof(result));
    return result;
}
void expect(float actual, unsigned int expected, const char* name)
{
    ++checks;
    if (bits(actual) != expected)
    {
        std::fprintf(stderr, "%s: got %08x, expected %08x\n", name, bits(actual), expected);
        ++failures;
    }
}
void expectDouble(double actual, std::uint64_t expected, const char* name)
{
    ++checks;
    std::uint64_t actualWord;
    std::memcpy(&actualWord, &actual, sizeof(actualWord));
    if (actualWord != expected)
    {
        std::fprintf(stderr, "%s: got %016llx, expected %016llx\n", name,
            static_cast<unsigned long long>(actualWord), static_cast<unsigned long long>(expected));
        ++failures;
    }
}

// [TEMP] Independent transcendental operands. FSIN/FCOS/FPTAN ignore precision control;
// division below narrows only its result. These use this processor's approximation instead
// of treating one Intel processor's final bit as a portable reference.
float tangentReciprocalReference(float angle)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld angle
        fptan
        fstp st(0)
        fld1
        fdivrp st(1), st(0)
        fstp result
    }
    return result;
#elif defined(_MSC_VER)
    return render_reference_tangent_reciprocal(angle);
#elif defined(__i386__) || defined(__x86_64__)
    long double result;
    __asm__ volatile("flds %1; fptan; fstp %%st(0); fstpt %0"
                     : "=m"(result) : "m"(angle) : "st", "st(1)");
    return static_cast<float>(1.0L / result);
#else
    return static_cast<float>(1.0 / std::tan(static_cast<double>(angle)));
#endif
}
float cotangentReference(float angle)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld angle
        fsincos
        fdiv st(0), st(1)
        fstp result
        fstp st(0)
    }
    return result;
#elif defined(_MSC_VER)
    return render_reference_sincos_reciprocal(angle);
#elif defined(__i386__) || defined(__x86_64__)
    long double cosine, sine;
    __asm__ volatile("flds %2; fcos; fstpt %0; flds %2; fsin; fstpt %1"
                     : "=m"(cosine), "=m"(sine) : "m"(angle) : "st");
    return static_cast<float>(cosine / sine);
#else
    return static_cast<float>(std::cos(static_cast<double>(angle)) /
                              std::sin(static_cast<double>(angle)));
#endif
}
float inverseTrigLiteralReference(float input, bool degrees)
{
    // Words from a PC24 x87 replay: FLD1/FADD, FLD1/FSUB, FMULP, FSQRT,
    // [FXCH for acos], FPATAN, [FMUL m32 57.2957764 for degrees], FSTP m32.
    // The degree multiply consumes live T. No production helper or libm result
    // supplies these expectations. Each column corresponds to the input word.
    const unsigned int inputs[] = {0x3f466d94, 0xbe99999a, 0, 0x3f666666, 0xbf7fbe77};
    const unsigned int acosWords[] = {0x3f2f1496, 0x3ff01006, 0x3fc90fdb, 0x3ee6ecfe, 0x40463315};
    const unsigned int asinDegreeWords[] = {0x424b4285, 0xc18ba92c, 0, 0x428050ed, 0xc2aedffa};
    for (int i = 0; i < 5; ++i)
        if (bits(input) == inputs[i]) return value(degrees ? asinDegreeWords[i] : acosWords[i]);
    std::fprintf(stderr, "inverse trig reference input has no literal oracle\n");
    std::abort();
}
double inverseTrigReference(float input, bool sine, bool degrees = false)
{
    const float factor = 57.2957764f;
#if defined(_MSC_VER) && defined(_M_IX86)
    double result;
    __asm {
        fld input
        fld1
        fadd st(0), st(1)
        fld1
        fsub st(0), st(2)
        fmulp st(1), st(0)
        fsqrt
        cmp sine, 0
        jne sineResult
        fxch st(1)
    sineResult:
        fpatan
        cmp degrees, 0
        je storeResult
        fmul factor
    storeResult:
        fstp result
    }
    return result;
#elif defined(_MSC_VER)
    return render_reference_inverse_trig(input, degrees ? 2 : sine ? 1 : 0);
#elif defined(__i386__) || defined(__x86_64__)
    unsigned short saved, control;
    double result;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    control = static_cast<unsigned short>((saved & ~0x0f00u) | 0x3fu);
    if (degrees)
        __asm__ volatile("fldcw %2; flds %1; fld1; fadd %%st(1), %%st; fld1; "
            "fsub %%st(2), %%st; fmulp %%st, %%st(1); fsqrt; fpatan; fmuls %4; fstpl %0; fldcw %3"
            : "=m"(result) : "m"(input), "m"(control), "m"(saved), "m"(factor) : "st", "st(1)", "st(2)");
    else if (sine)
        __asm__ volatile("fldcw %2; flds %1; fld1; fadd %%st(1), %%st; fld1; "
            "fsub %%st(2), %%st; fmulp %%st, %%st(1); fsqrt; fpatan; fstpl %0; fldcw %3"
            : "=m"(result) : "m"(input), "m"(control), "m"(saved) : "st", "st(1)", "st(2)");
    else
        __asm__ volatile("fldcw %2; flds %1; fld1; fadd %%st(1), %%st; fld1; "
            "fsub %%st(2), %%st; fmulp %%st, %%st(1); fsqrt; fxch %%st(1); fpatan; fstpl %0; fldcw %3"
            : "=m"(result) : "m"(input), "m"(control), "m"(saved) : "st", "st(1)", "st(2)");
    return result;
#else
    return inverseTrigLiteralReference(input, degrees);
#endif
}
void expectTranscendental(float actual, float reference, const char* name)
{
    // Exact on MSVC too: the independent test-only MASM oracle uses this CPU's x87.
    expect(actual, bits(reference), name);
}
template<unsigned int Size>
void expectArray(const float* actual, const float (&expected)[Size], const char* name)
{
    for (unsigned int i = 0; i < Size; ++i)
        expect(actual[i], bits(expected[i]), name);
}
}

int main()
{
#if defined(_MSC_VER) && defined(_M_IX86)
    unsigned int savedControl, ignoredControl;
    _controlfp_s(&savedControl, 0, 0);
    _controlfp_s(&ignoredControl, _PC_24 | _RC_NEAR, _MCW_PC | _MCW_RC);
#endif
    using namespace dice::hfe;
    // RendDX9 0x100E0A28..0x100E0A44. The former binary64 expression gave ...6d / ...f1.
    expect(terrainarith::shadowExtrusion(-0.3f, 1.0f), 0x3fabe76cu, "shadow extrusion rounds each instruction");
    expect(terrainarith::shadowExtrusion(-0.3f, 0.1f), 0x3e0985f0u, "shadow extrusion final multiply");
    // RendDX9 0x10077A30 / BF2.exe 0x006D9620: 2^24 + 1 loses 1; 2^24 - 2^24 + 1 keeps it.
    const Mat4 left = {{16777216,1,-16777216,3, 1,16777216,-16777216,3,
                       1,-16777216,16777216,3, -16777216,1,16777216,3}};
    const Mat4 right = {{1,1,1,1, 1,1,1,1, 1,1,1,1, 1,1,1,1}};
    Mat4 result;
    result.fullMult(left, right);
    const float full[] = {4,4,4,5, 4,4,4,4, 4,4,4,4, 4,4,4,4};
    expectArray(result.m, full, "Mat4::fullMult");
    result = left;
    result.fullMult(result, right);
    const float aliased[] = {4,-16777208,-33554416,-50331616, 4,8,-16777201,-16777186,
                            4,7,16777230,16777244, 4,16777224,33554448,50331680};
    expectArray(result.m, aliased, "Mat4::fullMult sequential alias stores");
    // The former 0,1,2,3 order gave 3 in the first row, including the returned product.
    result = left * right;
    const float returned[] = {4,4,4,4, 4,4,4,4, 4,4,4,4, 4,4,4,4};
    expectArray(result.m, returned, "Mat4::operator*");
    const Mat4 numbered = {{1,2,3,4, 5,6,7,8, 9,10,11,12, 13,14,15,16}};
    result = Mat4::getIdentity() * numbered;
    const float transposed[] = {1,5,9,13, 2,6,10,14, 3,7,11,15, 4,8,12,16};
    expectArray(result.m, transposed, "Mat4::operator* transpose");

    // RendDX9 0x10077C50 / 0x10078180; BF2.exe 0x006D9840 / 0x006D9CC0.
    result.mult(left, right);
    const float affine[] = {0,0,1,0, 1,1,1,0, 1,1,0,0, 1,1,2,1};
    expectArray(result.m, affine, "Mat4::mult");
    for (float& component : result.m) component = 99.0f;
    result.rotMult(left, right);
    const float rotation[] = {0,0,0,99, 1,1,1,99, 1,1,1,99, 99,99,99,99};
    expectArray(result.m, rotation, "Mat4::rotMult");

    // RendDX9 0x10077980 / BF2.exe 0x006D9570: translation rows sum 0,1,2 / 2,1,0 / 2,1,0.
    Mat4 source = left;
    source.m[12] = source.m[13] = source.m[14] = 1.0f;
    result.setInverse(source);
    expect(result.m[12], 0x80000000u, "Mat4::setInverse x");
    expect(result.m[13], 0xbf800000u, "Mat4::setInverse y");
    expect(result.m[14], 0xbf800000u, "Mat4::setInverse z");

    // RendDX9 0x1007C180 / 0x1007C2C0; BF2.exe by-value copy 0x006DD900.
    const Mat3 left3 = {{16777216,1,-16777216, 1,16777216,-16777216, -16777216,1,16777216}};
    const Mat3 right3 = {{1,1,1, 1,1,1, 1,1,1}};
    Mat3 result3;
    result3.fullMult(left3, right3);
    const float full3[] = {0,1,0, 0,1,1, 1,0,0};
    expectArray(result3.m, full3, "Mat3::fullMult");
    result3 = left3 * right3;
    const float returned3[] = {1,1,1, 1,1,1, 0,1,0};
    expectArray(result3.m, returned3, "Mat3::operator*");

    // RendDX9 0x101C292B..0x101C2937. The old double cotangent/aspect gave x=0x403bfbb5.
    float x, y;
    bf2x87::perspectiveScales(0.5f, 0.75f, x, y);
    float cotangent = tangentReciprocalReference(0.25f);
    expectTranscendental(y, cotangent, "projection: FPTAN reciprocal");
    expect(x, bits(static_cast<float>(static_cast<double>(y) * 0.75f)),
           "projection: cotangent rounds before aspect");
    // Narrowing FPTAN to float before the reciprocal would instead give y=0x407a9d26.
    bf2x87::perspectiveScales(value(0x3f0003d1u), 0.75f, x, y);
    cotangent = tangentReciprocalReference(value(0x3e8003d1u));
    expectTranscendental(y, cotangent, "projection: retained tangent y");
    expect(x, bits(static_cast<float>(static_cast<double>(y) * 0.75f)),
           "projection: retained tangent x");

    // RendDX9 0x101C2545..0x101C2583. Rounding cosine and sine first gave zoom=0x4010a3a7.
    float zoom, inverse;
    bf2x87::zoom(value(0x3f000f44u), 0.5f, 1.04719758f, zoom, inverse);
    const float zoomReference = static_cast<float>(static_cast<double>(cotangentReference(value(0x3e800f44u))) /
                                                   cotangentReference(1.04719758f * 0.5f));
    expectTranscendental(zoom, zoomReference, "zoom: divide unrounded cosine and sine");
    expect(inverse, bits(static_cast<float>(1.0 / static_cast<double>(zoom))), "inverse zoom");
    bf2x87::zoom(1.04719758f, 0.5f, 1.04719758f, zoom, inverse);
    expect(zoom, 0x3f800000u, "reference zoom");
    expect(inverse, 0x3f800000u, "reference inverse zoom");

    // D3DX9_25 0x00440609..0x0044069C: half-FOV 0x3e87223b, stored sine/cosine,
    // rounded cotangent, aspect division, depth division, then depth * near.
    bf2x87::storedTrigPerspective(value(0x3f07223bu), 0.75f, 0.1f, 1000.0f, result.m);
    const unsigned int perspectiveWords[16] = {
        0x409de2cbu, 0, 0, 0, 0, 0x406cd430u, 0, 0,
        0, 0, 0x3f800347u, 0x3f800000u, 0, 0, 0xbdccd20bu, 0
    };
    for (int i = 0; i < 16; ++i)
        expect(result.m[i], perspectiveWords[i], "stored-trig light projection");

    // BF2.exe 0x006DA4EE/0x006DA56F/0x006DA5E8; radians 0x3e87223b.
    // FSINCOS + two float stores gives these words; cosf instead gives 0x3f772295.
    const float degrees = value(0x4171f4bcu);
    setRotationZXY(result, degrees, 0, 0);
    expect(result.m[0], 0x3f772294u, "Euler Z cosine");
    expect(result.m[1], 0xbe8591fcu, "Euler Z negative sine");
    expect(result.m[4], 0x3e8591fcu, "Euler Z sine");
    setRotationZXY(result, 0, degrees, 0);
    expect(result.m[5], 0x3f772294u, "Euler X cosine");
    expect(result.m[9], 0x3e8591fcu, "Euler X sine");
    setRotationZXY(result, 0, 0, degrees);
    expect(result.m[0], 0x3f772294u, "Euler Y cosine");
    expect(result.m[2], 0x3e8591fcu, "Euler Y sine");
    setRotateXDeg(result, degrees);
    expect(result.m[5], 0x3f772294u, "axis X cosine");
    setRotateYDeg(result, degrees);
    expect(result.m[0], 0x3f772294u, "axis Y cosine");
    setRotateZDeg(result, degrees);
    expect(result.m[0], 0x3f772294u, "axis Z cosine");

    // BF2.exe 0x005A1A64..0x005A1A6E and 0x00627A4D..0x00627A8A:
    // transcendental results are operands of the first rounded multiply, not float locals.
    expect(bf2x87::sineProduct(value(0x403b7a1du), value(0x408ed2f7u), value(0x3f59309au)),
           0x3f4c38c7u, "retained sine then two multiplies");
    const float roundedSine = static_cast<float>(std::sin(static_cast<double>(value(0x403b7a1du))));
    expect(bf2x87::store(bf2x87::mul(bf2x87::mul(roundedSine, value(0x408ed2f7u)), value(0x3f59309au))),
           0x3f4c38c6u, "negative control: prematurely rounded sine differs by one step");
    // RendDX9 0x101BA97C..0x101BA981: rounding FCOS before FMUL gives 0x4165c663.
    expect(bf2x87::cosineProduct(value(0x3fb0b9cdu), value(0x4297fb3fu)),
           0x4165c664u, "retained cosine then multiply");
    short packedSine, packedCosine;
    bf2x87::tableRotation(533, packedSine, packedCosine);
    expect(static_cast<float>(packedSine), bits(23904.0f), "particle table sine quantization");
    expect(static_cast<float>(packedCosine), bits(22411.0f), "particle table cosine quantization");
    bf2x87::packedRotation(value(0xc053d674u), packedSine, packedCosine);
    expect(static_cast<float>(packedSine), bits(5490.0f), "particle packed sine quantization");
    expect(static_cast<float>(packedCosine), bits(-32303.0f), "particle packed cosine quantization");
    // BF2.exe 0x006D937C..0x006D93C9: rounded reciprocal, then multiply the retained sines.
    const Quat qa = {0, 0, 0, 1};
    const Quat qb = {value(0x3f7ff1b6u), 0, 0, value(0x3cab0ecbu)};
    Quat qr;
    qr.slerp(qa, qb, value(0x3d9fb48au));
    expect(qr.x, 0x3df6ed58u, "slerp x");
    expect(qr.w, 0x3f7e21e7u, "slerp reciprocal order");
    const Quat negative = {-qb.x, 0, 0, -qb.w};
    qr.slerp(qa, negative, value(0x3d9fb48au));
    expect(qr.x, 0x3df6ed58u, "negative-dot slerp x");
    expect(qr.w, 0x3f7e21e7u, "negative-dot slerp reciprocal order");
    const Quat discriminating = {value(0x3f21bf68u), 0, 0, value(0x3f466d94u)};
    qr.slerp(qa, discriminating, value(0x3eb2c60bu));
    expect(qr.x, 0x3e723641u, "slerp runtime acos root sequence"); // libm acos gives 0x3e723643
    expect(qr.w, 0x3f78bc48u, "slerp runtime acos w");
    for (float c : {value(0x3f466d94u), -0.3f, 0.0f, 0.9f, -0.999f})
    {
        expect(bf2x87::store(bf2x87::runtimeArcCosine(c)),
               bits(static_cast<float>(inverseTrigReference(c, false))), "runtime acos independent x87 oracle");
        expect(bf2x87::store(bf2x87::mul(bf2x87::runtimeArcSine(c), 57.2957764f)),
               bits(static_cast<float>(inverseTrigReference(c, true, true))),
               "runtime asin retained through degree multiply");
        expect(bf2x87::store(bf2x87::runtimeArcCosine(c)),
               bits(inverseTrigLiteralReference(c, false)), "runtime acos literal replay word");
        expect(bf2x87::store(bf2x87::mul(bf2x87::runtimeArcSine(c), 57.2957764f)),
               bits(inverseTrigLiteralReference(c, true)), "runtime asin-degree literal replay word");
    }
    expect(bf2x87::store(bf2x87::runtimeArcCosine(1.0f)), 0, "runtime acos +1");
    expect(bf2x87::store(bf2x87::runtimeArcCosine(-1.0f)), 0x40490fdbu, "runtime acos -1");
    expect(bf2x87::store(bf2x87::runtimeArcCosine(2.0f)), 0xffc00000u, "runtime acos domain");
    expect(bf2x87::store(bf2x87::runtimeArcSine(1.0f)), 0x3fc90fdbu, "runtime asin +1");
    expect(bf2x87::store(bf2x87::runtimeArcSine(-1.0f)), 0xbfc90fdbu, "runtime asin -1");
    // Binary64 Operand-carrier words of the endpoint constants. FLDPI and the extended pi/2
    // stored as binary64 are exactly the double constants, so these checks catch a float-constant
    // substitute but cannot tell FLDPI or the extended pi/2 from a double constant. Only the x86
    // live comparison below does, for acos(-1). No live check for asin(+-1): its two consumers
    // (BF2.exe 0x006D9BC5; RendDX9 0x10077FD5, never called in 1.50) are reached only for -1 < x < 1 (branches at
    // BF2.exe 0x006D9B47..0x006D9B69, RendDX9 0x10077F57..0x10077F79), and the degree multiply
    // rounds the extended and the double pi/2 to the same word (0x42b3ffff for +1).
    expectDouble(static_cast<double>(bf2x87::runtimeArcCosine(-1.0f)),
                 0x400921fb54442d18ULL, "runtime acos -1 wider constant");
    expectDouble(static_cast<double>(bf2x87::runtimeArcSine(1.0f)),
                 0x3ff921fb54442d18ULL, "runtime asin +1 wider constant");
    expectDouble(static_cast<double>(bf2x87::runtimeArcSine(-1.0f)),
                 0xbff921fb54442d18ULL, "runtime asin -1 wider constant");
    const float decalRadians = 0.01745329238474369f;
    expect(bf2x87::clampedArcCosineExceeds(0, 80, &decalRadians) ? 1.0f : 0.0f,
           0x3f800000, "decal limit product follows the live acos");
    expect(bf2x87::clampedArcCosineExceeds(0, 100, &decalRadians) ? 1.0f : 0.0f,
           0, "decal limit above right angle");
#if defined(_MSC_VER) && defined(_M_IX86)
    // An x87 PC24 replay of the acos root/FPATAN, DUP/FSTP m32, FSUB m32,
    // FABS/FSTP m32 yields 2fd9cf3e. Spilling T to binary64 first gives 2fd9cf40.
    float topAngle;
    expect(bf2x87::clampedArcCosineSpan(value(0x3efed8e9), value(0x3f865fb1), topAngle),
           0x2fd9cf3e, "limitExtents keeps extended angle through subtraction");
    expect(topAngle, 0x3f865fb1, "limitExtents also publishes the rounded top");
    // Replay's FPATAN is 0xb.3ec1bbe4358b266p-3, above its nearest binary64.
    const std::uint64_t thresholdWord = 0x3ff67d8377c86b16ULL;
    double threshold;
    std::memcpy(&threshold, &thresholdWord, sizeof(threshold));
    expect(bf2x87::clampedArcCosineExceeds(value(0x3e28596c), threshold) ? 1.0f : 0.0f,
           0x3f800000, "decal compare keeps extended angle above its binary64 rounding");
    // FLDPI retains bits below binary64; a double-constant substitute fails this comparison.
    expect(bf2x87::clampedArcCosineExceeds(-1.0f, 3.14159265358979323846) ? 1.0f : 0.0f,
           0x3f800000, "clamped acos endpoint keeps FLDPI through comparison");
#endif
    expect(bf2x87::store(bf2x87::runtimeArcSine(-0.0f)), 0x80000000u, "runtime asin negative zero");
    expect(bf2x87::advancePhase(value(0x425def27u), value(0x40e20199u), value(0x40c30a1cu)),
           0x400787b6u, "particle phase rounds multiply and add before runtime fmod");
    const Quat unorderedQuat = {1, 0, 0, std::numeric_limits<float>::quiet_NaN()};
    qr.slerp(qa, unorderedQuat, 0.25f);
    expect(qr.x, 0x3e800000u, "unordered slerp takes linear branch");
    expect(qr.y, 0, "unordered slerp keeps finite linear components");

    // RendDX9 0x101C5ED7..0x101C5EE5 vs 0x101C5F74..0x101C5F82.
    expect(terrainarith::boxCornerSquared(4096, 1, 1, false), 0x4b800000u, "box corner order");
    expect(terrainarith::boxCornerSquared(4096, 1, 1, true), 0x4b800001u, "box radius order");
    const float plane[] = {1, 1, 1, 0};
    expect(terrainarith::cornerPlane(-16777216, 1, 16777216, plane, 0), 0x3f800000u,
           "mode-3 first corner order");
    expect(terrainarith::cornerPlane(-16777216, 1, 16777216, plane, 2), 0,
           "mode-3 third corner order");
    const float camera[] = {-300, 0, -0.01f}, lower[] = {0, 0, 0}, upper[] = {1, 1, 1};
    const float distance = terrainarith::lodDistanceToBox(camera, lower, upper, 0);
    expect(distance, 0x43960000u, "LOD distance rounds square sum before root");
    const float unorderedCamera[] = {std::numeric_limits<float>::quiet_NaN(), 0,
                                     std::numeric_limits<float>::quiet_NaN()};
    expect(terrainarith::lodDistanceToBox(unorderedCamera, lower, upper, 0.5f),
           0x3f000000u, "unordered box comparisons keep zero deltas");
    expect(static_cast<float>(terrainarith::selectLod(distance, 300, 3)), 0, "LOD near equality");
    expect(static_cast<float>(terrainarith::selectLod(900, 300, 3)), 0x3f800000u, "LOD far equality");
    expect(static_cast<float>(terrainarith::selectLod(std::nextafter(900.0f, 1000.0f), 300, 3)),
           0x40000000u, "LOD above far threshold");
    expect(static_cast<float>(terrainarith::selectLod(std::numeric_limits<float>::quiet_NaN(), 300, 3)),
           0x40000000u, "LOD unordered takes far branch");
    // FILD threshold does not round 16777219 up before comparison.
    expect(static_cast<float>(terrainarith::selectLod(16777220.0f, 16777219, 3)),
           0x3f800000u, "LOD exact integer threshold");
    expect(static_cast<float>(terrainarith::frameLodDistance(value(0x40b67d76u), 8087)),
           bits(34589.0f), "frame LOD two rounded multiplies before truncation");
    expect(terrainarith::fp::store(terrainarith::patchCoordinate(16777217, 3)),
           0x4c400001u, "patch coordinate exact integer load");
    expect(terrainarith::patchCentre(2497, value(0x4043e2c5u), value(0xc2d6093du)),
           0x45682492u, "patch centre rounds before translation");
    float roadFade[2];
    expect(terrainarith::fp::store(terrainarith::roadDistanceLimit(16777217, 3, 0)),
           0x4c400001u, "road cull exact FILD before scale");
    terrainarith::roadFade(16777217, 3, 0.5f, roadFade);
    expect(roadFade[0], 0x332aaaaau, "road fade exact FILD and rounded reciprocal");
    expect(roadFade[1], 0x3f800000u, "road fade offset");

    // RendDX9 0x100D9A1E..0x100D9A88. The old double arm gave 64/49/DC/64 in the low bytes.
    float limits[6];
    terrainarith::morphLimits(limits, 301, .14f, .24f, .54f, .97f, true);
    const unsigned int squared[] = {0x3a90ab65u,0x3ffae14au,0x387a5fdeu,0x3fc9dd66u,0,0};
    for (unsigned int i = 0; i < 6; ++i) expect(limits[i], squared[i], "terrain morph limits");
    terrainarith::morphLimits(limits, 301, .14f, .24f, .54f, .97f, false);
    const unsigned int linear[] = {0x3d08146au,0x3fb33334u,0x3bfd2befu,0x3fa0be84u};
    for (unsigned int i = 0; i < 4; ++i) expect(limits[i], linear[i], "linear terrain morph limits");
    expect(limits[4], 0xbf800000u, "linear morph sentinel");
    expect(limits[5], 0xbf800000u, "linear morph sentinel");

    // RendDX9 0x100D9DF5..0x100D9E83: previous double results ended CE/DA and E9/EE.
    float constants[4];
    terrainarith::surroundingTextureScale(219, value(0x40fe1fefu), value(0x40c38349u), constants);
    expect(constants[0], 0x3a16bacdu, "surrounding texture x");
    expect(constants[1], 0x3d19f1dbu, "surrounding texture y");
    expect(constants[2], 0x3a16bacdu, "surrounding texture z");
    expect(constants[3], 0, "surrounding texture w");
    terrainarith::surroundingFarTiling(22, value(0x3f0f34aeu), value(0x3e392f8du), .2f,
                                      value(0x3f46abf7u), .3f, constants);
    expect(constants[0], 0x41e397eau, "surrounding far x");
    expect(constants[2], 0x42f42aefu, "surrounding far z");

    // RendDX9 0x100D9C9D..0x100D9CCB. FILD remains exact until the first arithmetic op.
    terrainarith::textureScaleOffset(16777218u, constants);
    expect(constants[0], 0x3f7ffffeu, "texture numerator rounds before division");
    expect(constants[1], 0x32fffffeu, "half texel");
    terrainarith::textureScaleOffset(0x80000080u, constants);
    expect(constants[0], 0x3f800000u, "unsigned FILD correction rounds before subtraction");
    expect(constants[1], 0x2f800000u, "unsigned FILD half texel");
    terrainarith::cameraHeight(16777216.0f, -1.0, x, y);
    expect(x, 0x4b800000u, "camera height");
    expect(y, 0x4b800000u, "camera height rounds before +1"); // double arm gave 0x4b800001
    expect(terrainarith::waterAlpha(value(0x423dbe89u), value(0xc03ea1e3u),
        value(0x3f2591e4u), value(0x3dfbe476u)), 0xbf5c4d26u, "water alpha"); // formerly 0xbf5c4d27

    std::printf("render arithmetic: %d checks, %d failures%s\n", checks, failures, failures ? "" : " PASS");
#if defined(_MSC_VER) && defined(_M_IX86)
    _controlfp_s(&ignoredControl, savedControl, _MCW_PC | _MCW_RC);
#endif
    return failures ? 1 : 0;
}
