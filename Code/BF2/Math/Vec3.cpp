// Shared vectors, basis construction, coordinate helpers, and text serialization.

#include "Vec3.h"
#include "../Platform/X87Compat.h"
#include <cstdint>
#include <cstring>
#include <cmath>        // makeOrthonormalBasis
#include <istream>      // the console Vec3 text form below
#include <ostream>
#include <ios>

namespace dice {
namespace hfe {

namespace {
// [CHOSEN, not recovered] Explicit Init objects package the three original TUs in this merged file.
// static init: ELF 0x367450 / 0x3674B0 / 0x3674E0; engine 0x83F8170 / 0x83F81C0 / 0x83F81D0.
std::ios_base::Init boxStreamInit;
// static init: ELF 0x36C860 / 0x36C8C0 / 0x36C8F0; engine 0x83FB9E0 / 0x83FBA30 / 0x83FBA40.
std::ios_base::Init coordinateStreamInit;
// static init: ELF 0x49C8D0 / 0x49C930 / 0x49C960; engine 0x83B9DD0 / 0x83B9E20 / 0x83B9E30.
std::ios_base::Init basisStreamInit;
#if DEDICATED && !defined(_MSC_VER)
// ELF 083FB1D0/083FB240/083FB2B0 and AI 0036BF10/0036BF90/0036C010.
bf2x87::Real coordinateSquare(float a,float b,float c,float d)
{
    using namespace bf2x87;
    const Real first=sub(wide(a),wide(b)),second=sub(wide(c),wide(d));
    return add(mul(first,first),mul(second,second));
}
// ELF 083FB310/083FB360/083FB3B0 and AI 0036C080/0036C0E0/0036C140.
bf2x87::Real coordinateMagnitudeSquare(float a,float b)
{ return bf2x87::add(bf2x87::mul(bf2x87::wide(a),bf2x87::wide(a)),bf2x87::mul(bf2x87::wide(b),bf2x87::wide(b))); }
// ELF 083FB190/083FB200/083FB270/083FB2E0/083FB330/083FB380;
// AI 0036BEC0/0036BF40/0036BFC0/0036C040/0036C0A0/0036C100.
bf2x87::Real coordinateRoot(bf2x87::Real value)
{
    const auto root=bf2x87::squareRoot(value);
    return bf2x87::isNaN(root) ? bf2x87::wide(::sqrtf(bf2x87::store(value))) : root;
}
// [INFERRED] Factoring of the inlined line-query arithmetic. Stores precede
// normalization; its first squared length can still consume live differences.
struct LineVector { bf2x87::Real x,y,z; };
LineVector lineDifference(const Vec3& to,const Vec3& from)
{ using namespace bf2x87; return {sub(wide(to.x),wide(from.x)),sub(wide(to.y),wide(from.y)),sub(wide(to.z),wide(from.z))}; }
LineVector lineLoad(const Vec3& v)
{ return {bf2x87::wide(v.x),bf2x87::wide(v.y),bf2x87::wide(v.z)}; }
Vec3 lineStore(const LineVector& v)
{ return {bf2x87::store(v.x),bf2x87::store(v.y),bf2x87::store(v.z)}; }
bf2x87::Real lineDot(const LineVector& a,const LineVector& b)
{ using namespace bf2x87; return add(add(mul(a.x,b.x),mul(a.y,b.y)),mul(a.z,b.z)); }
Vec3 lineUnit(const LineVector& live,bool storedUnit=false,bool storedZero=false)
{
    using namespace bf2x87;
    Vec3 result=lineStore(live);
    const Real square=lineDot(live,live);
    Real difference=sub(square,wide(1));
    if (storedUnit) difference=wide(store(difference));
    if (less(bf2x87::abs(difference),wide(0x1p-23f))) return result;
    if (less(bf2x87::abs(storedZero?wide(store(square)):square),wide(0x1p-23f))) return {0,0,0};
    const Real inverse=div(wide(1),coordinateRoot(square));
    result.x=store(mul(wide(result.x),inverse));
    result.y=store(mul(wide(result.y),inverse));
    result.z=store(mul(inverse,wide(result.z)));
    return result;
}
#endif
}

namespace Math {

#if !DEDICATED
// [INFERRED] Factoring of the client vector helpers' x87 operand handling.
namespace {
#if defined(BF2X87_CLIENT_FLOAT)
// The vector helpers use x87 NaN selection even when finite client arithmetic is binary32.
bf2x87::Real vectorNaN(bf2x87::Operand stack, bf2x87::Operand other)
{
    if (!bf2x87::isNaN(stack)) return static_cast<bf2x87::Real>(other);
    if (!bf2x87::isNaN(other)) return static_cast<bf2x87::Real>(stack);
    std::uint64_t a, b;
    std::memcpy(&a, &stack, sizeof(a));
    std::memcpy(&b, &other, sizeof(b));
    const std::uint64_t magnitude = 0x7fffffffffffffffULL;
    return static_cast<bf2x87::Real>((a & magnitude) > (b & magnitude) ||
        ((a & magnitude) == (b & magnitude) && !(a >> 63)) ? stack : other);
}

// A signaling memory operand loses to an already quiet stack NaN. FLD would quiet
// it first and change that selection, so retain its original classification.
bf2x87::Operand vectorMemoryOperand(bf2x87::Operand stack, float memory)
{
    std::uint32_t bits;
    std::memcpy(&bits, &memory, sizeof(bits));
    const bool signaling = (bits & 0x7fffffffU) - 0x7f800001U < 0x003fffffU;
    const bf2x87::Operand loaded = bf2x87::wideQuiet(memory);
    return signaling && bf2x87::isNaN(stack) ? stack : loaded;
}
#endif

bf2x87::Real vectorStackAdd(bf2x87::Operand stack, bf2x87::Operand other)
{
#if defined(BF2X87_CLIENT_FLOAT)
    if (bf2x87::isNaN(stack) || bf2x87::isNaN(other)) return vectorNaN(stack, other);
#endif
    return bf2x87::add(stack, other);
}

bf2x87::Real vectorMemoryAdd(bf2x87::Operand stack, float memory)
{
#if defined(BF2X87_CLIENT_FLOAT)
    return vectorStackAdd(stack, vectorMemoryOperand(stack, memory));
#else
    return bf2x87::add(stack, bf2x87::wideQuiet(memory));
#endif
}

bf2x87::Real vectorMemoryMultiply(bf2x87::Operand stack, float memory)
{
#if defined(BF2X87_CLIENT_FLOAT)
    const bf2x87::Operand other = vectorMemoryOperand(stack, memory);
    if (bf2x87::isNaN(stack) || bf2x87::isNaN(other)) return vectorNaN(stack, other);
    return bf2x87::mul(stack, other);
#else
    return bf2x87::mul(stack, bf2x87::wide(memory));
#endif
}
}

// BF2.exe 0x007CBC10; compares x before loading y. FUCOMPP stays quiet for qNaNs.
// Method name and placement [INFERRED] from the two-float pointer-position caller.
bool Vec2::operator==(const Vec2& other) const
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand firstX = bf2x87::wideQuiet(x);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand secondX = bf2x87::wideQuiet(other.x);
    if (!(firstX == secondX)) return false;
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand firstY = bf2x87::wideQuiet(y);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand secondY = bf2x87::wideQuiet(other.y);
    return firstY == secondY;
}

// BF2.exe 0x005EA630. FCOMP makes unordered sums unequal as well.
bool Vec2::differsBeyondEpsilon(const Vec2& other) const
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Real differenceY = bf2x87::abs(bf2x87::sub(
        bf2x87::wideQuiet(y), bf2x87::wideQuiet(other.y)));
    const bf2x87::Real differenceX = bf2x87::abs(bf2x87::sub(
        bf2x87::wideQuiet(x), bf2x87::wideQuiet(other.x)));
    return !bf2x87::lessEqual(bf2x87::add(differenceY, differenceX),
        bf2x87::wide(0.00000011920928955078125f));
}

// BF2.exe 0x00647CC0. [INFERRED] helper name; 0x006482EF discards its result.
void Vec3::setScaledSum(const Vec3& a, const Vec3& b, float scale)
{
    // Keep the two FLDs before the prefill, including their NaN effects.
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand az = bf2x87::wideQuiet(a.z);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand ay = bf2x87::wideQuiet(a.y);
    std::uint32_t ax;
    std::memcpy(&ax, &a.x, sizeof(ax));
    y = bf2x87::store(ay);
    std::memcpy(&x, &ax, sizeof(ax));
    z = bf2x87::store(az);
    const bf2x87::Real px = vectorMemoryMultiply(bf2x87::wideQuiet(scale), b.x);
    const float py = bf2x87::store(vectorMemoryMultiply(bf2x87::wideQuiet(scale), b.y));
    const float pz = bf2x87::store(vectorMemoryMultiply(bf2x87::wideQuiet(scale), b.z));
    x = bf2x87::store(vectorMemoryAdd(px, x));
    y = bf2x87::store(vectorMemoryAdd(ay, py));
    z = bf2x87::store(vectorStackAdd(bf2x87::wide(pz), az));
}

// BF2.exe 0x008007C0. [INFERRED] method name; hidden result, t, then four value words.
Vec4 Vec4::lerp(float t, Vec4 other) const
{
    const bf2x87::Real scale = bf2x87::sub(bf2x87::wide(1.0f), bf2x87::wide(t));
    Vec4 result;
    result.x = bf2x87::store(vectorStackAdd(vectorMemoryMultiply(scale, x),
        vectorMemoryMultiply(bf2x87::wideQuiet(t), other.x)));
    result.y = bf2x87::store(vectorStackAdd(vectorMemoryMultiply(scale, y),
        vectorMemoryMultiply(bf2x87::wideQuiet(t), other.y)));
    result.z = bf2x87::store(vectorStackAdd(vectorMemoryMultiply(scale, z),
        vectorMemoryMultiply(bf2x87::wideQuiet(t), other.z)));
    result.w = bf2x87::store(vectorStackAdd(vectorMemoryMultiply(scale, w),
        vectorMemoryMultiply(bf2x87::wideQuiet(t), other.w)));
    return result;
}
#endif


// [CHOSEN, not recovered] Stable zero-vector storage for reference-returning accessors.

namespace {
const Vec3 s_zero = { 0.0f, 0.0f, 0.0f };
const Vec3 s_identity = { 1.0f, 1.0f, 1.0f };
}

const Vec3& Vec3::getZero()
{
    return s_zero;
}


// Basis construction uses FLT_EPSILON for each normalization.

namespace {

const float BASIS_EPS = 1.19209290e-7f;                  // FLT_EPSILON, as the body spells it

// The inlined "normalise unless it already is" step. False = degenerate; the caller zeroes.
bool normaliseIfNeeded(Vec3& v)
{
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (std::fabs(lenSq - 1.0f) < BASIS_EPS)
        return true;                                     // already unit - untouched
    if (std::fabs(lenSq) < BASIS_EPS)
        return false;
    const float inv = 1.0f / std::sqrt(lenSq);
    v.x *= inv; v.y *= inv; v.z *= inv;
    return true;
}

void zero(Vec3& v) { v.x = 0.0f; v.y = 0.0f; v.z = 0.0f; }

void cross(Vec3& out, const Vec3& a, const Vec3& b)
{
    out.x = a.y * b.z - a.z * b.y;
    out.y = a.z * b.x - a.x * b.z;
    out.z = a.x * b.y - a.y * b.x;
}

void snapSmall(Vec3& v)
{
    if (std::fabs(v.x) < BASIS_EPS) v.x = 0.0f;
    if (std::fabs(v.y) < BASIS_EPS) v.y = 0.0f;
    if (std::fabs(v.z) < BASIS_EPS) v.z = 0.0f;
}

} // namespace

int Vec3::makeOrthonormalBasis(Vec3& forward, Vec3& up)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083B9840..0x083B9D69. Cross-product stores leave their values live for squared lengths.
    using namespace bf2x87;
    const auto squared=[](Real x,Real y,Real z) { return add(add(mul(x,x),mul(y,y)),mul(z,z)); };
    const auto length=[&](const Vec3& v) { return squared(wide(v.x),wide(v.y),wide(v.z)); };
    const auto crossLength=[&](Vec3& out,const Vec3& a,const Vec3& b) {
        const Real x=sub(mul(wide(b.z),wide(a.y)),mul(wide(b.y),wide(a.z))); out.x=store(x);
        const Real y=sub(mul(wide(b.x),wide(a.z)),mul(wide(b.z),wide(a.x))); out.y=store(y);
        const Real z=sub(mul(wide(b.y),wide(a.x)),mul(wide(b.x),wide(a.y))); out.z=store(z);
        return squared(x,y,z);
    };
    const auto normalize=[&](Vec3& v,Real sq,bool liveDifference) {
        Real difference=sub(sq,wide(1));
#if !defined(BF2_IMAGE_AIDLL)
        if (!liveDifference) difference=wide(store(difference));
#endif
        if (less(bf2x87::abs(difference),wide(BASIS_EPS))) return true;
#if defined(BF2_IMAGE_AIDLL)
        // libaidll.so 0x0049C2D1/361/43E/598 keeps sq-1 live, but tests
        // the magnitude of a binary32 sq copy. The up rebuild at 0049C51A
        // keeps both tests live, as does the server's up rebuild.
        const Real magnitude=liveDifference ? sq : wide(store(sq));
#else
        const Real magnitude=sq;
#endif
        if (less(bf2x87::abs(magnitude),wide(BASIS_EPS))) return false;
        Real root=squareRoot(sq);
        if (isNaN(root)) root=wide(std::sqrt(store(sq)));
        const Real inv=div(wide(1),root);
        v.x=store(mul(wide(v.x),inv));
        v.y=store(mul(wide(v.y),inv));
        v.z=store(mul(inv,wide(v.z)));
        return true;
    };
    if (!normalize(forward,length(forward),false)) { zero(forward); return -20003; }
    if (!normalize(up,length(up),false)) { zero(up); return -20003; }
    if (!normalize(*this,crossLength(*this,forward,up),false)) { zero(*this); return -20003; }
    if (!normalize(up,crossLength(up,*this,forward),true)) zero(up);
    if (!normalize(forward,crossLength(forward,up,*this),false)) { zero(forward); return -20003; }
    snapSmall(*this); snapSmall(forward); snapSmall(up);
    return 0;
#else
    if (!normaliseIfNeeded(forward)) { zero(forward); return -20003; }
    if (!normaliseIfNeeded(up))      { zero(up);      return -20003; }

    cross(*this, forward, up);
    if (!normaliseIfNeeded(*this))   { zero(*this);   return -20003; }

    // The one step that does not abandon the basis on failure - see the header.
    cross(up, *this, forward);
    if (!normaliseIfNeeded(up))
        zero(up);

    cross(forward, up, *this);
    if (!normaliseIfNeeded(forward)) { zero(forward); return -20003; }

    snapSmall(*this);
    snapSmall(forward);
    snapSmall(up);
    return 0;
#endif
}

const Vec3& Vec3::getIdentity()
{
    return s_identity;
}

// [CHOSEN] Stream operators for slash-separated vector coordinates.
// BF2.exe 0x0043A3C4.
std::istream& operator>>(std::istream& in, Vec3& v)
{
    float f = 0.0f;
    char sep = 0;
    in >> f;                // istream::operator>>(float&)
    in >> sep;              // one plain char - the '/' (any single char accepted)
    v.x = f;
    in >> f;
    in >> sep;
    v.y = f;
    in >> f;                // no separator after the last component
    v.z = f;
    return in;
}

// PE 0x100277C0: fastcall, receiver ecx and vector edx; float, then each '/' separator and float, stream returned by the last insertion.
// BF2.exe 0x0043B175.
std::ostream& operator<<(std::ostream& out, const Vec3& v)
{
    out << v.x << '/' << v.y << '/' << v.z;    // default precision, '/' separators
    return out;
}

// The Vec2 form: float >> char >> float / x '/' y (the hoistMinMax pair, ConsoleClass1259).
std::istream& operator>>(std::istream& in, Vec2& v)
{
    float f = 0.0f;
    char sep = 0;
    in >> f;
    in >> sep;
    v.x = f;
    in >> f;
    v.y = f;
    return in;
}

// PE 0x1005BD40: fastcall, receiver ecx and vector edx; float, then each '/' separator and float, stream returned by the last insertion.
// BF2.exe 0x0043D5D0.
std::ostream& operator<<(std::ostream& out, const Vec2& v)
{
    out << v.x << '/' << v.y;
    return out;
}

// Parses/prints four slash-separated components; separators are consumed without validation.
// BF2.exe 0x0043F953.
std::istream& operator>>(std::istream& in, Vec4& v)
{
    float f = 0.0f;
    char sep = 0;
    in >> f;
    in >> sep;
    v.x = f;
    in >> f;
    in >> sep;
    v.y = f;
    in >> f;
    in >> sep;
    v.z = f;
    in >> f;                // no separator after the last component
    v.w = f;
    return in;
}

// PE 0x100584B0: fastcall, receiver ecx and vector edx; float, then each '/' separator and float, stream returned by the last insertion.
// BF2.exe 0x0043F879.
std::ostream& operator<<(std::ostream& out, const Vec4& v)
{
    out << v.x << '/' << v.y << '/' << v.z << '/' << v.w;
    return out;
}

}
// Projects x/z into Vec2, discarding height.

void vec3ToVec2XZ(const Vec3& in, Vec2& out)
{
    out.x = in.x;
    out.y = in.z;
}


// Maps Vec2 x/y to Vec3 x/z and explicitly clears height.

void vec2ToVec3XZ(const Vec2& in, Vec3& out)
{
    out.x = in.x;
    out.y = 0.0f;
    out.z = in.y;
}

// ELF libaidll 0x36AE40 (bf2 0x83FA260).
void vec3ToVec2XY(const Vec3& in, Vec2& out)
{
    out.x = in.x;
    out.y = in.y;
}

// ELF libaidll 0x36AE60 (bf2 0x83FA280): z cleared last.
void vec2ToVec3XY(const Vec2& in, Vec3& out)
{
    out.x = in.x;
    out.y = in.y;
    out.z = 0.0f;
}

// ELF libaidll 0x36AEE0 (bf2 0x83FA2E0).
void vec3ToVec2YZ(const Vec3& in, Vec2& out)
{
    out.x = in.y;
    out.y = in.z;
}

// ELF libaidll 0x36AF00 (bf2 0x83FA300): x cleared first.
void vec2ToVec3YZ(const Vec2& in, Vec3& out)
{
    out.x = 0.0f;
    out.y = in.x;
    out.z = in.y;
}

// ELF libaidll 0x36AFB0 (bf2 0x83FA380).
void addVec3ToVec2XZ(const Vec3& in, Vec2& out)
{
    out.x = in.x + out.x;
    out.y = in.z + out.y;
}

// ELF libaidll 0x36AFD0.
void subVec3ToVec2XZ(const Vec3& in, Vec2& out)
{
    out.x = out.x - in.x;
    out.y = out.y - in.z;
}

// ELF libaidll 0x36AFF0 (bf2 0x83FA3C0).
void addVec2ToVec3XZ(const Vec2& in, Vec3& out)
{
    out.x = in.x + out.x;
    out.z = in.y + out.z;
}

// ELF libaidll 0x36B010 (bf2 0x83FA3E0).
void subVec2ToVec3XZ(const Vec2& in, Vec3& out)
{
    out.x = out.x - in.x;
    out.z = out.z - in.y;
}

// ELF libaidll 0x36C1E0: out.y is cleared first; x' = x cos - z sin, z' = sin x + cos z.
void rotateXZ(const Vec3& in, Vec3& out, float radians)
{
    out.y = 0.0f;
    const float c =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libCosfStored // ELF calls 0036C215 / 083FB463
#else
std::cos
#endif
(radians);
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083FB440..083FB4A1; libaidll 0036C1E0..0036C256.
    using namespace bf2x87;
    const Real s=wide(bf2x87::libSinf(radians)); // ELF calls 0036C220 / 083FB46E
    out.x=store(sub(mul(wide(in.x),wide(c)),mul(wide(in.z),s)));
    out.z=store(add(mul(s,wide(in.x)),mul(wide(c),wide(in.z))));
#else
    const float s = std::sin(radians);
    out.x = in.x * c - in.z * s;
    out.z = s * in.x + c * in.z;
#endif
}

// ELF 0x36BF10; engine ELF 0x83FB1D0. Float arithmetic is explicit in the amd-64 SSE body.
CoordinateScalar distXZSqr(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateSquare(a.x,b.x,a.z,b.z));
#else
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return dx * dx + dz * dz;
#endif
}

// libaidll.so 0x36AF30 (the engine's Math TU, beside vec3ToVec2XZ).
void getNormal(const Vec2& in, Vec2& out)
{
    const float x = in.x;
    const float y = in.y;
    out.x = y;
    out.y = -x;
}

// libaidll.so 0x36AF70 (FireObject::isWithinRadius's caller): `mov 8(in),out.x`, then in.x with
// the sign bit flipped (`xor $0x80000000`) to out.y.
void getVec2NormalFromVec3XZ(const Vec3& in, Vec2& out)
{
    out.x = in.z;
    out.y = -in.x;
}

// libaidll.so 0x36C2E0.
bool lineIntersect(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d, float& t, float& s)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083FB533..083FB5DC; AI 0036C2FF..0036C3AC: denominator remains live
    // across t's store; s then reloads its inputs, including any alias of t.
    using namespace bf2x87;
    const Real denominator=sub(mul(sub(wide(b.x),wide(a.x)),sub(wide(d.y),wide(c.y))),
        mul(sub(wide(d.x),wide(c.x)),sub(wide(b.y),wide(a.y))));
    if (!isNaN(denominator) && denominator==wide(0)) return false;
    const Real first=mul(sub(wide(a.y),wide(c.y)),sub(wide(d.x),wide(c.x)));
    const Real second=mul(sub(wide(d.y),wide(c.y)),sub(wide(a.x),wide(c.x)));
    const Real numerator=sub(first,second);
    store(second);
    t=store(div(numerator,denominator));
    s=store(div(sub(mul(sub(wide(a.y),wide(c.y)),sub(wide(b.x),wide(a.x))),
        mul(sub(wide(a.x),wide(c.x)),sub(wide(b.y),wide(a.y)))),denominator));
    return true;
#else
    const float denominator = (b.x - a.x) * (d.y - c.y) - (b.y - a.y) * (d.x - c.x);
    if (denominator == 0.0f)
        return false;
    t = ((a.y - c.y) * (d.x - c.x) - (d.y - c.y) * (a.x - c.x)) / denominator;
    s = ((a.y - c.y) * (b.x - a.x) - (a.x - c.x) * (b.y - a.y)) / denominator;
    return true;
#endif
}

// ELF libaidll 0x36B0F0; engine bf2 0x83FA4C0. The temporary output is stored before the
// origin is reread, so output aliasing a retains the shipped double-add behavior.
bool lineIntersect(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, Vec3& output)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 083FA4C0..083FA926; AI 0036B0F0..0036B5FE.
    const LineVector firstLive=lineDifference(b,a);
    const Vec3 first=lineStore(firstLive),firstUnit=lineUnit(firstLive);
    const LineVector secondLive=lineDifference(d,c);
    const Vec3 second=lineStore(secondLive),secondUnit=lineUnit(secondLive);
    const Real parallel=wide(store(sub(bf2x87::abs(lineDot(lineLoad(firstUnit),lineLoad(secondUnit))),wide(1))));
    if (less(bf2x87::abs(parallel),wide(0.001f))) return false;
    const Vec3 origin=a;
    const LineVector offsetLive=lineDifference(c,a);
    const Real ox=wide(store(offsetLive.x)),oy=wide(store(offsetLive.y)),oz=offsetLive.z;
    const Real cx=sub(mul(wide(first.y),wide(second.z)),mul(wide(first.z),wide(second.y)));
    const Real cy=sub(mul(wide(first.z),wide(second.x)),mul(wide(first.x),wide(second.z)));
    const Real cz=sub(mul(wide(first.x),wide(second.y)),mul(wide(first.y),wide(second.x)));
    const Real tx=sub(mul(oy,wide(second.z)),mul(wide(second.y),oz));
    const Real ty=sub(mul(oz,wide(second.x)),mul(wide(second.z),ox));
    const Real tz=sub(mul(ox,wide(second.y)),mul(wide(second.x),oy));
#if defined(BF2_IMAGE_AIDLL)
    const Real denominator=add(mul(cz,cz),add(mul(cy,cy),mul(cx,cx)));
#else
    const Real denominator=add(add(mul(cx,cx),mul(cy,cy)),mul(cz,cz));
#endif
    if (denominator==wide(0)) {
        if (add(add(mul(ty,ty),mul(tx,tx)),mul(tz,tz))!=wide(0)) return false;
        output=origin;
        return true;
    }
    const Real parameter=div(add(mul(tz,cz),add(mul(ty,cy),mul(tx,cx))),denominator);
    const Real x=mul(wide(first.x),parameter),y=mul(wide(first.y),parameter),z=mul(parameter,wide(first.z));
    output={store(x),store(y),store(z)};
    output.x=store(add(x,wide(a.x)));
    output.y=store(add(y,wide(a.y)));
    output.z=store(add(z,wide(a.z)));
    return true;
#else
    const Vec3 first = {b.x - a.x, b.y - a.y, b.z - a.z};
    Vec3 firstUnit = first;
    if (!Math::normaliseIfNeeded(firstUnit))
        Math::zero(firstUnit);
    const Vec3 second = {d.x - c.x, d.y - c.y, d.z - c.z};
    Vec3 secondUnit = second;
    if (!Math::normaliseIfNeeded(secondUnit))
        Math::zero(secondUnit);
    const float dot = firstUnit.x * secondUnit.x + firstUnit.y * secondUnit.y +
                      firstUnit.z * secondUnit.z;
    if (std::fabs(std::fabs(dot) - 1.0f) < 0.001f)
        return false;
    const Vec3 offset = {c.x - a.x, c.y - a.y, c.z - a.z};
    Vec3 cross;
    Math::cross(cross, first, second);
    Vec3 offsetCross;
    Math::cross(offsetCross, offset, second);
    const float denominator = cross.x * cross.x + cross.y * cross.y + cross.z * cross.z;
    if (denominator == 0.0f)
    {
        if (offsetCross.x * offsetCross.x + offsetCross.y * offsetCross.y +
            offsetCross.z * offsetCross.z != 0.0f)
            return false;
        output = a;
        return true;
    }
    const float parameter = (cross.x * offsetCross.x + cross.y * offsetCross.y +
                             cross.z * offsetCross.z) / denominator;
    output.x = first.x * parameter;
    output.y = first.y * parameter;
    output.z = first.z * parameter;
    output.x += a.x;
    output.y += a.y;
    output.z += a.z;
    return true;
#endif
}

// ELF libaidll 0x36B6C0; engine bf2 0x83FAA20.
bool linePointOnSegment(const Vec3& point, const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 083FAA20..083FAE27; AI 0036B6C0..0036BB0F.
    const LineVector live=lineDifference(b,a);
    const Vec3 direction=lineStore(live),offset=lineStore(lineDifference(point,a));
    const Vec3 unitDirection=lineUnit(live);
#if defined(BF2_IMAGE_AIDLL)
    const Vec3 unitOffset=lineUnit(lineLoad(offset),false,true);
    const Real nearDistance=coordinateRoot(lineDot(lineLoad(offset),lineLoad(offset)));
#else
    const Vec3 unitOffset=lineUnit(lineLoad(offset),true,false);
    const Real nearDistance=wide(store(coordinateRoot(lineDot(lineLoad(offset),lineLoad(offset)))));
#endif
    if (less(bf2x87::abs(nearDistance),wide(0.001f))) return true;
    Real dotDifference=sub(lineDot(lineLoad(unitOffset),lineLoad(unitDirection)),wide(1));
#if defined(BF2_IMAGE_AIDLL)
    dotDifference=wide(store(dotDifference));
#endif
    if (greater(bf2x87::abs(dotDifference),wide(0.001f))) return false;
    const Real segmentLength=coordinateRoot(lineDot(lineLoad(direction),lineLoad(direction)));
    const Real offsetLength=coordinateRoot(lineDot(lineLoad(offset),lineLoad(offset)));
    const Real difference=sub(segmentLength,offsetLength);
#if defined(BF2_IMAGE_AIDLL)
    const Real differenceTest=difference;
#else
    const Real differenceTest=wide(store(difference));
#endif
    if (greater(bf2x87::abs(differenceTest),wide(0.001f)) && less(difference,wide(0))) return false;
    const Real scale=div(segmentLength,offsetLength);
    const LineVector error={sub(mul(wide(offset.x),scale),wide(direction.x)),
        sub(mul(wide(offset.y),scale),wide(direction.y)),sub(mul(scale,wide(offset.z)),wide(direction.z))};
    Real square=lineDot(error,error);
#if defined(BF2_IMAGE_AIDLL)
    square=wide(store(square));
#endif
    return less(bf2x87::abs(square),wide(0.001f));
#else
    const Vec3 direction = {b.x - a.x, b.y - a.y, b.z - a.z};
    const Vec3 offset = {point.x - a.x, point.y - a.y, point.z - a.z};
    Vec3 unitDirection = direction;
    if (!Math::normaliseIfNeeded(unitDirection))
        Math::zero(unitDirection);
    Vec3 unitOffset = offset;
    if (!Math::normaliseIfNeeded(unitOffset))
        Math::zero(unitOffset);
    if (std::fabs(std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z)) <
        0.001f)
        return true;
    const float dot = unitOffset.x * unitDirection.x + unitOffset.y * unitDirection.y +
                      unitOffset.z * unitDirection.z;
    if (std::fabs(dot - 1.0f) > 0.001f)
        return false;
    const float segmentLength = std::sqrt(direction.x * direction.x + direction.y * direction.y +
                                          direction.z * direction.z);
    const float offsetLength = std::sqrt(offset.x * offset.x + offset.y * offset.y +
                                         offset.z * offset.z);
    const float difference = segmentLength - offsetLength;
    if (std::fabs(difference) > 0.001f && difference < 0.0f)
        return false;
    const float scale = segmentLength / offsetLength;
    const Vec3 projected = {offset.x * scale, offset.y * scale, offset.z * scale};
    const Vec3 error = {projected.x - direction.x, projected.y - direction.y,
                         projected.z - direction.z};
    return std::fabs(error.x * error.x + error.y * error.y + error.z * error.z) < 0.001f;
#endif
}

// ELF libaidll 0x36B610; engine bf2 0x83FA980.
bool lineSegmentIntersect(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, Vec3& output)
{
    // shipped defect: a failed line calculation still tests the unchanged output.
    lineIntersect(a, b, c, d, output);
    return linePointOnSegment(output, a, b) && linePointOnSegment(output, c, d);
}

// ELF libaidll 0x36B5B0; engine bf2 0x83FA930.
bool lineSegmentIntersect(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d)
{
    Vec3 output = {};
    return lineSegmentIntersect(a, b, c, d, output);
}

// libaidll.so 0x36C650. Each pass projects the edge's endpoints and the point (three
// vec3ToVec2XZ calls, point last), takes getNormal of the edge inline, and rejects on
// `0 > dot` (ja: an unordered dot does not reject). An empty polygon is inside.
bool pointWithinPolygon2d(const Vec3& point, Vec3* polygon, int count)
{
    for (int i = 0; i < count;)
    {
        Vec2 a = { 0.0f, 0.0f };
        vec3ToVec2XZ(polygon[i], a);
        ++i;
        Vec2 b = { 0.0f, 0.0f };
        vec3ToVec2XZ(polygon[i % count], b);
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083FB882..083FB8B9 / AI 0036C6E6..0036C724: FCHS before the normal store.
        using namespace bf2x87;
        const Vec2 normal{store(sub(wide(b.y),wide(a.y))),store(-sub(wide(b.x),wide(a.x)))};
#else
        Vec2 edge;
        edge.x = b.x - a.x;
        edge.y = b.y - a.y;
        Vec2 normal;
        getNormal(edge, normal);
#endif
        Vec2 p = { 0.0f, 0.0f };
        vec3ToVec2XZ(point, p);
#if DEDICATED && !defined(_MSC_VER)
        // ELF 083FB8D2..083FB900 / AI 0036C739..0036C767: offsets and dot stay live.
        const Real dot=add(mul(sub(wide(p.x),wide(a.x)),wide(normal.x)),
            mul(sub(wide(p.y),wide(a.y)),wide(normal.y)));
        if (greater(wide(0),dot)) return false;
#else
        const float dot = (p.x - a.x) * normal.x + (p.y - a.y) * normal.y;
        if (0.0f > dot)
            return false;
#endif
    }
    return true;
}

// libaidll.so 0x36C790. The same test on 2D vertices; the point is read once.
bool pointWithinPolygon2d(const Vec2& point, Vec2* polygon, int count)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083FB946..083FB9D2 / AI 0036C7BC..0036C858: no normal or offset spill
    // before either product; the point is captured before the first edge.
    using namespace bf2x87;
    const Real px=wide(point.x),py=wide(point.y);
    for (int i=0;i<count;) {
        const Vec2& a=polygon[i++];
        const Vec2& b=polygon[i%count];
        const Real dx=sub(wide(b.x),wide(a.x)),dy=sub(wide(b.y),wide(a.y));
        const Real dot=add(mul(sub(px,wide(a.x)),dy),mul(-dx,sub(py,wide(a.y))));
        if (greater(wide(0),dot)) return false;
    }
    return true;
#else
    for (int i = 0; i < count;)
    {
        const Vec2& a = polygon[i];
        ++i;
        const Vec2& b = polygon[i % count];
        Vec2 edge;
        edge.x = b.x - a.x;
        edge.y = b.y - a.y;
        Vec2 normal;
        getNormal(edge, normal);
        const float dot = (point.x - a.x) * normal.x + (point.y - a.y) * normal.y;
        if (0.0f > dot)
            return false;
    }
    return true;
#endif
}

// Computes (centre - minimum) + centre before each float store.
// Stores x before reading y; output may alias either input. Returns output.
Vec2& getBoxMaxCorner(const Vec2& minimum, const Vec2& centre, Vec2& output)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083F7AFC..083F7B10 / AI 00366D8C..00366DA0: no intermediate store.
    using namespace bf2x87;
    output.x=store(add(sub(wide(centre.x),wide(minimum.x)),wide(centre.x)));
    output.y=store(add(sub(wide(centre.y),wide(minimum.y)),wide(centre.y)));
#else
    output.x = static_cast<float>((static_cast<double>(centre.x) - minimum.x) + centre.x);
    output.y = static_cast<float>((static_cast<double>(centre.y) - minimum.y) + centre.y);
#endif
    return output;
}

// The four `ja` tests: unordered comparisons do not reject.
bool insideCentreBox(const Vec2& point, const Vec2& minimum, const Vec2& centre)
{
    if (minimum.x > point.x || minimum.y > point.y)
        return false;
    Vec2 maximum;
    maximum.x = 0.0f;
    maximum.y = 0.0f;
    getBoxMaxCorner(minimum, centre, maximum);
    return !(point.x > maximum.x) && !(point.y > maximum.y);
}

// libaidll.so 0x366D30. The four `ja` tests: unordered comparisons do not reject.
bool insideCornerBox(const Vec2& point, const Vec2& minimum, const Vec2& maximum)
{
    if (minimum.x > point.x || minimum.y > point.y || point.x > maximum.x)
        return false;
    return !(point.y > maximum.y);
}

// libaidll.so 0x366DB0.
void getBoxCentre(const Vec2& minimum, Vec2& centre, const Vec2& maximum)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083F7B32..083F7B42 / AI 00366DCE..00366DDE: sum stays live through halving.
    using namespace bf2x87;
    centre.x=store(mul(add(wide(maximum.x),wide(minimum.x)),wide(0.5f)));
    centre.y=store(mul(add(wide(maximum.y),wide(minimum.y)),wide(0.5f)));
#else
    centre.x = (maximum.x + minimum.x) * 0.5f;
    centre.y = (maximum.y + minimum.y) * 0.5f;
#endif
}

// ELF 0x366F60 (libaidll.so), engine ELF 0x83F7CC0: preserve the early axis collapses.
bool getBoxIntersections(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d,
                         Vec2& outMinimum, Vec2& outMaximum)
{
    float minimum;
    float maximum;
    float collapsed = 0.0f;
    bool collapse = false;
    if (d.x > b.x)
    {
        if (c.x > b.x)
            return false;
        maximum = b.x;
        if (b.x == c.x || c.x > a.x)
            minimum = c.x;
        else
        {
            minimum = a.x;
            collapse = true;
            collapsed = b.y > d.y ? d.y : c.y;
        }
    }
    else if (b.x == d.x)
    {
        minimum = c.x > a.x ? c.x : a.x;
        maximum = d.x;
    }
    else
    {
        if (a.x > d.x)
            return false;
        maximum = d.x;
        if (a.x == d.x || !(c.x > a.x))
            minimum = a.x;
        else
        {
            minimum = c.x;
            collapse = true;
            collapsed = d.y > b.y ? b.y : a.y;
        }
    }
    outMinimum.x = minimum;
    outMaximum.x = maximum;
    if (collapse)
    {
        outMinimum.y = collapsed;
        outMaximum.y = collapsed;
        return true;
    }

    if (d.y > b.y)
    {
        if (c.y > b.y)
            return false;
        maximum = b.y;
        if (b.y == c.y || c.y > a.y)
            minimum = c.y;
        else
        {
            minimum = a.y;
            collapse = true;
            collapsed = b.x > d.x ? d.x : c.x;
        }
    }
    else if (b.y == d.y)
    {
        minimum = c.y > a.y ? c.y : a.y;
        maximum = d.y;
    }
    else
    {
        if (a.y > d.y)
            return false;
        maximum = d.y;
        if (a.y == d.y || !(c.y > a.y))
            minimum = a.y;
        else
        {
            minimum = c.y;
            collapse = true;
            collapsed = d.x > b.x ? b.x : a.x;
        }
    }
    outMinimum.y = minimum;
    outMaximum.y = maximum;
    if (collapse)
    {
        outMinimum.x = collapsed;
        outMaximum.x = collapsed;
    }
    return true;
}

// libaidll.so 0x3671E0. The line is direction . q + offset = 0 with direction = (normal.y,
// -normal.x); atMinimum / atMaximum are its values at the two corners. Each range test is written
// so that a NaN parameter fails it, as the image's `jb` tests do.
void getIntersection(const Vec2& minimum, const Vec2& maximum, const Vec2& normal,
                     const Vec2& point, Vec2& out)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083F7F30..083F8163 / AI 003671E0..0036744A. The height
    // comparison pops its live value; the width survives the X-edge tests.
    using namespace bf2x87;
    const float maxX=maximum.x,minX=minimum.x,maxY=maximum.y,minY=minimum.y;
    const Real width=sub(wide(maxX),wide(minX));
    const Real height=sub(wide(maxY),wide(minY));
    const float savedHeight=store(height);
    if (width==wide(0) || height==wide(0)) { out=point; return; }
    const float nx=normal.x;
    const Real dx=wide(normal.y),dy=-wide(nx);
    const Real offset=-add(mul(dy,wide(point.y)),mul(dx,wide(point.x)));
    const float minProduct=store(mul(wide(minX),dx));
    const float atMinimum=store(add(add(mul(dy,wide(minY)),wide(minProduct)),offset));
    const Real atMaximum=add(add(mul(dy,wide(maxY)),mul(wide(maxX),dx)),offset);
    const float savedMaximum=store(atMaximum);
    const auto inRange=[](Real t) { return greaterEqual(t,wide(0)) && greaterEqual(wide(1),t); };
    if (greater(wide(normal.y),wide(0))) {
        const Real t=div(atMaximum,mul(dx,width));
        if (inRange(t)) {
            out.y=maxY;
            out.x=store(sub(wide(maxX),mul(t,width)));
            return;
        }
    } else if (greater(wide(0),wide(normal.y))) {
        const Real t=div(-wide(atMinimum),mul(dx,width));
        if (inRange(t)) {
            out.y=minY;
            out.x=store(add(mul(t,width),wide(minX)));
            return;
        }
    }
    if (greater(wide(0),wide(nx))) {
        const Real t=div(-wide(atMinimum),mul(wide(savedHeight),dy));
        if (!inRange(t)) return;
        out.x=minX;
        out.y=store(add(wide(minY),mul(t,wide(savedHeight))));
    } else if (greater(wide(nx),wide(0))) {
        const Real t=div(wide(savedMaximum),mul(wide(savedHeight),dy));
        if (!inRange(t)) return;
        out.x=maxX;
        out.y=store(sub(wide(maxY),mul(t,wide(savedHeight))));
    }
#else
    const float width = maximum.x - minimum.x;
    const float height = maximum.y - minimum.y;
    if (width == 0.0f || height == 0.0f)
    {
        out = point;
        return;
    }
    Vec2 direction;
    direction.x = normal.y;
    direction.y = -normal.x;
    const float offset = -(direction.x * point.x + direction.y * point.y);
    const float atMinimum = direction.y * minimum.y + minimum.x * direction.x + offset;
    const float atMaximum = maximum.x * direction.x + direction.y * maximum.y + offset;
    if (normal.y > 0.0f)
    {
        const float t = atMaximum / (normal.y * width);
        if (t >= 0.0f && t <= 1.0f)
        {
            out.y = maximum.y;
            out.x = maximum.x - t * width;
            return;
        }
    }
    else if (normal.y < 0.0f)
    {
        const float t = -atMinimum / (normal.y * width);
        if (t >= 0.0f && t <= 1.0f)
        {
            out.y = minimum.y;
            out.x = t * width + minimum.x;
            return;
        }
    }
    if (normal.x < 0.0f)
    {
        const float t = -atMinimum / (height * direction.y);
        if (!(t >= 0.0f && t <= 1.0f))
            return;
        out.x = minimum.x;
        out.y = minimum.y + t * height;
    }
    else if (normal.x > 0.0f)
    {
        const float t = atMaximum / (height * direction.y);
        if (!(t >= 0.0f && t <= 1.0f))
            return;
        out.x = maximum.x;
        out.y = maximum.y - t * height;
    }
#endif
}

// libaidll.so 0x0036C470; engine ELF 0x083FB680. The cosine is
// clamped twice in the image (same value); the angle to the left normal gives the magnitude, and
// a negative dot product folds it onto the far half circle.
CoordinateScalar getSignedDiffAngleToDir(const Vec2& a, const Vec2& b)
{
    Vec2 normal;
    normal.x = 0.0f;
    normal.y = 0.0f;
    getNormal(a, normal);
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083FB680..083FB748; libaidll 0036C470..0036C564.
    using namespace bf2x87;
    Real c=add(mul(wide(b.y),wide(normal.y)),mul(wide(b.x),wide(normal.x)));
    // Both ordered clamps preserve an unordered cosine.
    for (int i=0;i<2;++i) {
        if (greater(wide(-1),c)) c=wide(-1);
        else if (greater(c,wide(1))) c=wide(1);
    }
    const Real angle=sub(wide(1.57079637f),wide(bf2x87::libAcosf(store(c)))); // ELF calls 0036C4F3 / 083FB6E6
    const Real dot=add(mul(wide(b.y),wide(a.y)),mul(wide(b.x),wide(a.x)));
    if (greaterEqual(dot,wide(0))) return static_cast<CoordinateScalar>(angle);
    const Real sign=greater(angle,wide(0)) ? wide(1) : less(angle,wide(0)) ? wide(-1) : wide(0);
    return static_cast<CoordinateScalar>(sub(mul(sign,wide(3.14159274f)),angle));
#else
    float c = b.x * normal.x + b.y * normal.y;
    if (!(-1.0f <= c))
        c = -1.0f;
    else if (1.0f < c)
        c = 1.0f;
    float angle = 1.57079637f - std::acos(c);
    if (b.x * a.x + b.y * a.y < 0.0f)
    {
        float sign = 1.0f;
        if (angle <= 0.0f)
            sign = (angle < 0.0f) ? -1.0f : 0.0f;
        angle = sign * 3.14159274f - angle;
    }
    return angle;
#endif
}

// libaidll.so 0x36C570 (listing). As getSignedDiffAngleToDir with `normal` supplied; the dot product
// is clamped only when it is ordered and outside [-1, 1], and the flip applies unless b.a >= 0.
CoordinateScalar getSignedDiffAngleToDirWithNormal(const Vec2& a, const Vec2& normal, const Vec2& b)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083FB750..083FB804; libaidll 0036C570..0036C648.
    using namespace bf2x87;
    Real c=add(mul(wide(b.x),wide(normal.x)),mul(wide(b.y),wide(normal.y)));
    for (int i=0;i<2;++i) {
        if (greater(wide(-1),c)) c=wide(-1);
        else if (greater(c,wide(1))) c=wide(1);
    }
    const Real angle=sub(wide(1.57079637f),wide(bf2x87::libAcosf(store(c)))); // ELF calls 0036C5D6 / 083FB79C
    const Real dot=add(mul(wide(b.y),wide(a.y)),mul(wide(b.x),wide(a.x)));
    if (greaterEqual(dot,wide(0))) return static_cast<CoordinateScalar>(angle);
    const Real sign=greater(angle,wide(0)) ? wide(1) : less(angle,wide(0)) ? wide(-1) : wide(0);
    return static_cast<CoordinateScalar>(sub(mul(sign,wide(3.14159274f)),angle));
#else
    float c = b.y * normal.y + b.x * normal.x;
    if (-1.0f > c)
        c = -1.0f;
    else if (c > 1.0f)
        c = 1.0f;
    float angle = 1.57079637f - std::acos(c);
    if (!(b.y * a.y + b.x * a.x >= 0.0f))
    {
        float sign = 1.0f;
        if (!(angle > 0.0f))
            sign = (0.0f > angle) ? -1.0f : 0.0f;
        angle = sign * 3.14159274f - angle;
    }
    return angle;
#endif
}

// ELF 083FB5E0..083FB623; libaidll 0036C3B0..0036C404: forward ST(0) without a store.
CoordinateScalar getSignedDiffAngleToDirXZ(const Vec3& a, const Vec3& b)
{
    Vec2 a2;
    a2.x = a.x;
    a2.y = a.z;
    Vec2 b2;
    b2.x = b.x;
    b2.y = b.z;
    return getSignedDiffAngleToDir(a2, b2);
}

// ELF 083FB630..083FB675; libaidll 0036C410..0036C466: forward ST(0) without a store.
CoordinateScalar getSignedDiffAngleToDirYZ(const Vec3& a, const Vec3& b)
{
    Vec2 a2;
    a2.x = a.y;
    a2.y = a.z;
    Vec2 b2;
    b2.x = b.y;
    b2.y = b.z;
    return getSignedDiffAngleToDir(a2, b2);
}

// ELF 0x36B030; engine ELF 0x83FA400.
void addVec2ToPos3XZ(const Vec2& in, Vec3& out)
{
    out.x = in.x + out.x;
    out.z = in.y + out.z;
}

// ELF 0x36B050; engine ELF 0x83FA420.
void subVec2ToPos3XZ(const Vec2& in, Vec3& out)
{
    out.x = out.x - in.x;
    out.z = out.z - in.y;
}

// ELF 0x36B070; engine ELF 0x83FA440.
void getVectorToXZ(const Vec3& from, const Vec3& to, Vec2& out)
{
    out.x = to.x - from.x;
    out.y = to.z - from.z;
}

// ELF 0x36B090; engine ELF 0x83FA460.
void getVectorToXY(const Vec3& from, const Vec3& to, Vec2& out)
{
    out.x = to.x - from.x;
    out.y = to.y - from.y;
}

// ELF 0x36B0B0; engine ELF 0x83FA480.
void getVectorToYZ(const Vec3& from, const Vec3& to, Vec2& out)
{
    out.x = to.y - from.y;
    out.y = to.z - from.z;
}

// ELF 0x36B0D0; engine ELF 0x83FA4A0.
void flipVec3XZ(Vec3& value)
{
    const float x = value.x;
    const float z = value.z;
    value.z = x;
    value.x = z;
}

// ELF 0x36BEC0; engine ELF 0x83FB190.
CoordinateScalar distXZ(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateSquare(a.x,b.x,a.z,b.z)));
#else
    return std::sqrt(distXZSqr(a, b));
#endif
}

// ELF 0x36BF40; engine ELF 0x83FB200.
CoordinateScalar distXY(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateSquare(a.x,b.x,a.y,b.y)));
#else
    return std::sqrt(distXYSqr(a, b));
#endif
}

// ELF 0x36BF90; engine ELF 0x83FB240.
CoordinateScalar distXYSqr(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateSquare(a.x,b.x,a.y,b.y));
#else
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    return x * x + y * y;
#endif
}

// ELF 0x36BFC0; engine ELF 0x83FB270.
CoordinateScalar distYZ(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateSquare(a.y,b.y,a.z,b.z)));
#else
    return std::sqrt(distYZSqr(a, b));
#endif
}

// ELF 0x36C010; engine ELF 0x83FB2B0.
CoordinateScalar distYZSqr(const Vec3& a, const Vec3& b)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateSquare(a.y,b.y,a.z,b.z));
#else
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return y * y + z * z;
#endif
}

// ELF 0x36C040; engine ELF 0x83FB2E0.
CoordinateScalar magnitudeXY(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateMagnitudeSquare(value.x,value.y)));
#else
    return std::sqrt(magnitudeXYSqr(value));
#endif
}

// ELF 0x36C080; engine ELF 0x83FB310.
CoordinateScalar magnitudeXYSqr(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateMagnitudeSquare(value.x,value.y));
#else
    return value.x * value.x + value.y * value.y;
#endif
}

// ELF 0x36C0A0; engine ELF 0x83FB330.
CoordinateScalar magnitudeXZ(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateMagnitudeSquare(value.x,value.z)));
#else
    return std::sqrt(magnitudeXZSqr(value));
#endif
}

// ELF 0x36C0E0; engine ELF 0x83FB360.
CoordinateScalar magnitudeXZSqr(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateMagnitudeSquare(value.x,value.z));
#else
    return value.x * value.x + value.z * value.z;
#endif
}

// ELF 0x36C100; engine ELF 0x83FB380.
CoordinateScalar magnitudeYZ(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateRoot(coordinateMagnitudeSquare(value.y,value.z)));
#else
    return std::sqrt(magnitudeYZSqr(value));
#endif
}

// ELF 0x36C140; engine ELF 0x83FB3B0.
CoordinateScalar magnitudeYZSqr(const Vec3& value)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<CoordinateScalar>(coordinateMagnitudeSquare(value.y,value.z));
#else
    return value.y * value.y + value.z * value.z;
#endif
}

// ELF 0x36C160; engine ELF 0x83FB3D0.
void rotateXY(const Vec3& in, Vec3& out, float radians)
{
    out.z = 0.0f;
    const float c =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libCosfStored // ELF calls 0036C195 / 083FB3F3
#else
std::cos
#endif
(radians);
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083FB3D0..083FB431; libaidll 0036C160..0036C1D6.
    using namespace bf2x87;
    const Real s=wide(bf2x87::libSinf(radians)); // ELF calls 0036C1A0 / 083FB3FE
    out.x=store(sub(mul(wide(in.x),wide(c)),mul(wide(in.y),s)));
    out.y=store(add(mul(s,wide(in.x)),mul(wide(c),wide(in.y))));
#else
    const float s = std::sin(radians);
    out.x = in.x * c - in.y * s;
    out.y = s * in.x + c * in.y;
#endif
}

// ELF 0x36C260; engine ELF 0x83FB4B0.
void rotateYZ(const Vec3& in, Vec3& out, float radians)
{
    out.x = 0.0f;
    const float c =
#if DEDICATED && !defined(_MSC_VER)
bf2x87::libCosfStored // ELF calls 0036C294 / 083FB4D2
#else
std::cos
#endif
(radians);
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083FB4B0..083FB513; libaidll 0036C260..0036C2D8.
    using namespace bf2x87;
    const Real s=wide(bf2x87::libSinf(radians)); // ELF calls 0036C29F / 083FB4DD
    out.y=store(sub(mul(wide(in.y),wide(c)),mul(wide(in.z),s)));
    out.z=store(add(mul(s,wide(in.y)),mul(wide(c),wide(in.z))));
#else
    const float s = std::sin(radians);
    out.y = in.y * c - in.z * s;
    out.z = s * in.y + c * in.z;
#endif
}

namespace {

// [INFERRED] Packaging for Vec2's inlined component access; both components are attested floats.
float& boxComponent(Vec2& value, int axis)
{
    return *reinterpret_cast<float*>(reinterpret_cast<unsigned char*>(&value) + axis * sizeof(float));
}

const float& boxComponent(const Vec2& value, int axis)
{
    return *reinterpret_cast<const float*>(reinterpret_cast<const unsigned char*>(&value) + axis * sizeof(float));
}

// [INFERRED] Packaging of the inlined Vec3 normalization, dot product and subtraction.
void normaliseGeometry(Vec3& value)
{
    if (!Math::normaliseIfNeeded(value))
        Math::zero(value);
}

float geometryDot(const Vec3& a, const Vec3& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 geometryDifference(const Vec3& to, const Vec3& from)
{
    Vec3 result = { to.x - from.x, to.y - from.y, to.z - from.z };
    return result;
}

} // anonymous namespace

// ELF 0x366DF0; engine ELF 0x83F7B50.
// [INFERRED] int return follows the full-width zero/one materialization in both images.
int getLineIntersections(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d,
                          Vec2& outFirst, Vec2& outSecond, bool& overlap, int firstAxis, int secondAxis)
{
    if (firstAxis != secondAxis)
    {
        const float coordinate = boxComponent(a, secondAxis);
        if (!(coordinate >= boxComponent(c, secondAxis)))
            return false;
        if (!(boxComponent(d, secondAxis) >= coordinate))
            return false;
        const float other = boxComponent(c, firstAxis);
        if (!(other >= boxComponent(a, firstAxis)))
            return false;
        if (!(boxComponent(b, firstAxis) >= other))
            return false;
        boxComponent(outFirst, firstAxis) = other;
        boxComponent(outFirst, secondAxis) = boxComponent(a, secondAxis);
        overlap = false;
        return true;
    }

    const int otherAxis = (firstAxis + 1) % 2;
    if (boxComponent(d, otherAxis) != boxComponent(c, otherAxis))
        return false;
    const float firstMinimum = boxComponent(a, firstAxis);
    const float secondMaximum = boxComponent(d, firstAxis);
    if (!(secondMaximum > firstMinimum))
        return false;
    const float secondMinimum = boxComponent(c, firstAxis);
    const float firstMaximum = boxComponent(b, firstAxis);
    if (secondMinimum > firstMaximum)
        return false;

    const Vec2& left = !(secondMinimum > firstMinimum) ? a : c;
    const Vec2& right = !(secondMaximum > firstMaximum) ? d : b;
    const float leftX = left.x;
    const float leftY = left.y;
    outFirst.y = leftY;
    outFirst.x = leftX;
    const float rightX = right.x;
    const float rightY = right.y;
    outSecond.x = rightX;
    outSecond.y = rightY;
    overlap = true;
    return true;
}

// ELF 0x36BB10; engine ELF 0x83FAE30.
bool allPointsOnSameLine(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d)
{
#if DEDICATED && !defined(_MSC_VER)
    using namespace bf2x87;
    // ELF 083FAE30..083FB18B; AI 0036BB10..0036BEBC.
    const Vec3 first=lineUnit(lineDifference(b,a));
    Vec3 current=lineUnit(lineDifference(c,a));
    for (int i=0;i<2;++i) {
        const Real error=sub(bf2x87::abs(lineDot(lineLoad(first),lineLoad(current))),wide(1));
        if (greater(lineDot(lineLoad(first),lineLoad(first)),wide(0.001f)) &&
            greater(lineDot(lineLoad(current),lineLoad(current)),wide(0.001f)) &&
            greater(bf2x87::abs(error),wide(0.001f))) return false;
#if defined(BF2_IMAGE_AIDLL)
        current=lineUnit(lineDifference(d,a),false,true);
#else
        current=lineUnit(lineDifference(d,a),true,false);
#endif
    }
    return true;
#else
    Vec3 first = geometryDifference(b, a);
    normaliseGeometry(first);
    Vec3 current = geometryDifference(c, a);
    normaliseGeometry(current);
    for (int i = 0; i < 2; ++i)
    {
        const float error = std::fabs(geometryDot(first, current)) - 1.0f;
        if (geometryDot(first, first) > 0.001f && geometryDot(current, current) > 0.001f
            && std::fabs(error) > 0.001f)
            return false;
        // The final iteration repeats this construction and normalization before returning.
        current = geometryDifference(d, a);
        normaliseGeometry(current);
    }
    return true;
#endif
}


} // namespace hfe
} // namespace dice
