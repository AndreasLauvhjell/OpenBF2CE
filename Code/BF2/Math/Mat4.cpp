// Matrix transforms, affine inversion, rotations, and text serialization.

// static init: ELF 0x49B9F0 (__tcf_0 0x49BA50, _GLOBAL__I 0x49BA80): <iostream>'s Init object only.
#include <iostream>

#include "Mat4.h"
#include "MatrixArithmetic.h"
#include "PortableX87.h"

#include <cfloat>
#include <istream>      // the console Mat4 text form
#include <math.h>
#include <ostream>

namespace dice {
namespace hfe {

namespace {
// BF2.exe 0x006D9990/0x006D9A20/0x006D9AB0/0x006DA3D0;
// RendDX9 0x10077DA0/0x10077E30/0x10077EC0/0x10078730/0x10078C80.
// FSINCOS consumes stored radians and stores both results to float.
#if !DEDICATED || defined(_MSC_VER)
void matrixSineCosine(float radians, float& sine, float& cosine)
{
    bf2x87::trig(radians, sine, cosine);
}
#endif
}

#if !DEDICATED
// BF2.exe 0x00505E3D: the same vector is both input and output.
void Mat4::transformPoint(Vec3& point) const { transformPoint(point, point); }
#endif

// BF2.exe 0x00505DE1: z, y, x are all computed before the first output store.
// bf2_w32ded.exe 0x0047C6C0 has the identical arithmetic and output ordering.
void Mat4::transformPoint(const Vec3& point, Vec3& out) const
{
    const auto product = [&](int index, float value) {
        return bf2x87::mul(bf2x87::wide(m[index]), bf2x87::wide(value));
    };
    const auto z = bf2x87::add(bf2x87::add(bf2x87::add(product(2, point.x),
        product(10, point.z)), product(6, point.y)), bf2x87::wide(m[14]));
    const auto y = bf2x87::add(bf2x87::add(bf2x87::add(product(1, point.x),
        product(9, point.z)), product(5, point.y)), bf2x87::wide(m[13]));
    const auto x = bf2x87::add(bf2x87::add(bf2x87::add(product(8, point.z),
        product(4, point.y)), product(0, point.x)), bf2x87::wide(m[12]));
    out.x = bf2x87::store(x);
    out.y = bf2x87::store(y);
    out.z = bf2x87::store(z);
}

#if !DEDICATED
// BF2.exe 0x005CA3A0: copy this before the affine product (including self-aliasing).
void Mat4::operator*=(const Mat4& rhs)
{
    const Mat4 copy = *this;
    mult(copy, rhs);
}

// BF2.exe 0x004C4A80; source name [INFERRED]. The image loads and negates
// x, y, z before calling setRotationZXY with the reversed component order.
void setObjectRotation(Mat4& m, const Vec3& rotation)
{
    const float x = bf2x87::store(-bf2x87::wideQuiet(rotation.x));
    const float y = bf2x87::store(-bf2x87::wideQuiet(rotation.y));
    const float z = bf2x87::store(-bf2x87::wideQuiet(rotation.z));
    setRotationZXY(m, z, y, x);
}
#endif

// ELF 0x499440.
// BF2Audio.dll 0x1000F410.
const Mat4& Mat4::getZero()
{
    static const Mat4 zero = {{ 0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f,
                                0.0f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f }};
    return zero;
}

// ELF 0x499300.
// BF2Audio.dll 0x1000F360.
const Mat4& Mat4::getIdentity()
{
    static const Mat4 identity = {{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    }};
    return identity;
}

// ELF 0x498D50.
// BF2Audio.dll 0x1000F0F0.
Mat4 Mat4::operator*(const Mat4& rhs) const
{
    Mat4 result;
#if DEDICATED && !defined(_MSC_VER)
    for (int row = 0; row != 4; ++row)
    {
        for (int column = 0; column != 4; ++column)
        {
#if DEDICATED && !defined(_MSC_VER)
            // bf2 083B5460..083B57A3; libaidll 00498D50..004990C2.
            using namespace bf2x87;
            const Real a=mul(wide(m[row*4]),wide(rhs.m[column]));
            const Real b=mul(wide(m[row*4+1]),wide(rhs.m[4+column]));
            const Real c=mul(wide(m[row*4+2]),wide(rhs.m[8+column]));
            const Real d=mul(wide(m[row*4+3]),wide(rhs.m[12+column]));
            if (row==0 && column==3) {
                // The first result in the last column alone spills at every step.
                const float first=store(a);
                const float second=store(add(b,wide(first)));
                const float third=store(add(c,wide(second)));
                result.m[column*4+row]=store(add(d,wide(third)));
            } else {
                const Real first=row==1 ? add(a,b) : add(b,a);
                const Real second=row==1 ? add(first,c) : add(c,first);
                result.m[column*4+row]=store(row==1 ? add(second,d) : add(d,second));
            }
#else
            result.m[column * 4 + row] =
                m[row * 4]     * rhs.m[column] +
                m[row * 4 + 1] * rhs.m[4 + column] +
                m[row * 4 + 2] * rhs.m[8 + column] +
                m[row * 4 + 3] * rhs.m[12 + column];
#endif
        }
    }
#else
    matrixarith::returned4(result.m, m, rhs.m);
#endif
    return result;
}

// Writes the full row-major product of lhs and rhs. Output must not alias either input.
// ELF 0x4996D0.
// BF2Audio.dll 0x1000DB80.
void Mat4::fullMult(const Mat4& lhs, const Mat4& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B5D70..083B5FA4 / libaidll.so 004996D0..00499904: live products, final stores.
    using namespace bf2x87;
    for (int column=0;column<4;++column)
        for (int row=0;row<4;++row)
            m[row*4+column]=store(add(add(add(mul(wide(rhs.m[4+column]),wide(lhs.m[row*4+1])),
                mul(wide(rhs.m[column]),wide(lhs.m[row*4]))),mul(wide(rhs.m[8+column]),wide(lhs.m[row*4+2]))),
                mul(wide(rhs.m[12+column]),wide(lhs.m[row*4+3]))));
#else
    matrixarith::full4(m, lhs.m, rhs.m);
#endif
}

// ELF 0x499910.
// BF2Audio.dll 0x1000DDA0.
void Mat4::mult(const Mat4& lhs, const Mat4& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083B5FB0. Three live products; affine translation adds before the final store.
    using namespace bf2x87;
    for (int col=0; col<3; ++col)
        for (int row=0; row<4; ++row) {
            Real value=add(add(mul(wide(rhs.m[col+4]),wide(lhs.m[row*4+1])),
                mul(wide(rhs.m[col]),wide(lhs.m[row*4]))),
                mul(wide(rhs.m[col+8]),wide(lhs.m[row*4+2])));
            if (row==3) value=add(value,wide(rhs.m[col+12]));
            m[row*4+col]=store(value);
        }
    m[3]=m[7]=m[11]=0; m[15]=1;
#else
    matrixarith::affine4(m, lhs.m, rhs.m, false);
#endif
}

// ELF 0x499220.
void Mat4::setInverse(const Mat4& source)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083B5900. Retain loaded rotation lanes across transposed stores, including aliases.
    using namespace bf2x87;
    const Real a00=wide(source.m[0]); m[0]=store(a00);
    const Real a10=wide(source.m[4]); m[1]=store(a10);
    const Real a20=wide(source.m[8]); m[2]=store(a20);
    const Real a01=wide(source.m[1]); m[4]=store(a01);
    const Real a11=wide(source.m[5]); m[5]=store(a11);
    const float a21=source.m[9]; m[6]=a21;
    const Real a02=wide(source.m[2]); m[8]=store(a02);
    const Real a12=wide(source.m[6]); m[9]=store(a12);
    const Real a22=wide(source.m[10]); m[10]=store(a22);
    const auto translation=[&](Real x,Real y,Real z) {
        return store(-add(mul(z,wide(source.m[14])),
            add(mul(y,wide(source.m[13])),mul(x,wide(source.m[12])))));
    };
    m[12]=translation(a00,a01,a02);
    m[13]=translation(a10,a11,a12);
    m[14]=translation(a20,wide(a21),a22);
    m[11]=m[7]=m[3]=0; m[15]=1;
#else
    // BF2.exe 0x006D9570; RendDX9 0x10077980. Translation reads the rotation just stored.
    m[0] = source.m[0]; m[1] = source.m[4]; m[2] = source.m[8];
    m[4] = source.m[1]; m[5] = source.m[5]; m[6] = source.m[9];
    m[8] = source.m[2]; m[9] = source.m[6]; m[10] = source.m[10];
    m[12] = -((source.m[12] * m[0] + m[4] * source.m[13]) + source.m[14] * m[8]);
    m[13] = -((source.m[14] * m[9] + m[5] * source.m[13]) + source.m[12] * m[1]);
    m[14] = -((source.m[14] * m[10] + source.m[13] * m[6]) + source.m[12] * m[2]);
    m[11] = m[7] = m[3] = 0.0f;
    m[15] = 1.0f;
#endif
}

// ELF 0x4990D0; bf2 0x83B57B0. Reload factors for each sequential store, including aliases.
// BF2Audio.dll 0x1000D980.
Mat4& Mat4::scale(const Vec3& factors)
{
    m[0] = factors.x * m[0];
    m[4] = factors.x * m[4];
    m[8] = factors.x * m[8];
    m[12] = factors.x * m[12];
    m[1] = factors.y * m[1];
    m[5] = factors.y * m[5];
    m[9] = factors.y * m[9];
    m[13] = factors.y * m[13];
    m[2] = factors.z * m[2];
    m[6] = factors.z * m[6];
    m[10] = factors.z * m[10];
    m[14] = factors.z * m[14];
    return *this;
}

// ELF 0x499150; bf2 0x83B5830.
// BF2Audio.dll 0x1000DA00.
Mat4& Mat4::rotScale(const Vec3& factors)
{
    m[0] = factors.x * m[0];
    m[4] = factors.x * m[4];
    m[8] = factors.x * m[8];
    m[1] = factors.y * m[1];
    m[5] = factors.y * m[5];
    m[9] = factors.y * m[9];
    m[2] = factors.z * m[2];
    m[6] = factors.z * m[6];
    m[10] = factors.z * m[10];
    return *this;
}

// ELF 0x4991B0; bf2 0x83B5890.
// BF2Audio.dll 0x1000DA60.
Mat4& Mat4::setTranspose(const Mat4& source)
{
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            m[row * 4 + column] = source.m[column * 4 + row];
    return *this;
}

// ELF 0x499580; bf2 0x83B5C30.
// BF2Audio.dll 0x1000F4C0.
const Mat4& Mat4::getTexScaleBias()
{
    static const Mat4 scalebias = {{
        0.5f, 0.0f, 0.0f, 0.0f,
        0.0f, -0.5f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.5f, 0.5f, 0.0f, 1.0f
    }};
    return scalebias;
}

// ELF 0x49AA60; bf2 0x83B6FB0.
// BF2Audio.dll 0x1000EE00.
int calcProjectionMatrix(Mat4& m, float fov, float aspectScale,
                         float nearDistance, float farDistance)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B6FB0..083B7158; libaidll 0049AA60..0049AC0F.
    using namespace bf2x87;
    const float distance=store(sub(wide(farDistance),wide(nearDistance)));
    if (less(wide(distance),wide(FLT_EPSILON))) return -20000;
    const float half=store(mul(wide(fov),wide(0.5f)));
    const float sine=bf2x87::libSinfStored(half); // ELF calls 0049AAA6 / 083B6FED
    const Real cosine=wide(bf2x87::libCosf(half)); // ELF calls 0049AAB6 / 083B6FFD
    const Real depth=div(wide(farDistance),wide(distance));
    const Real cotangent=div(cosine,wide(sine));
    const Real x=mul(cotangent,wide(aspectScale));
    const Real z=depth==wide(1) ? -wide(nearDistance) : mul(-depth,wide(nearDistance));
    store(x); store(cotangent); store(depth); store(z);
    m=Mat4{{store(x),0,0,0,0,store(cotangent),0,0,0,0,store(depth),1,0,0,store(z),0}};
    return 0;
#else
    const float distance = farDistance - nearDistance;
    if (distance < FLT_EPSILON)
        return -20000;

    const float halfAngle = fov * 0.5f;
    float sine, cosine;
    matrixSineCosine(halfAngle, sine, cosine);
    const float cotangent = cosine / sine;
    const float depth = farDistance / distance;
    const float x = cotangent * aspectScale;
    if (depth == 1.0f)
    {
        m = Mat4{{x, 0.0f, 0.0f, 0.0f,
                  0.0f, cotangent, 0.0f, 0.0f,
                  0.0f, 0.0f, 1.0f, 1.0f,
                  0.0f, 0.0f, -nearDistance, 0.0f}};
    }
    else
    {
        m = Mat4{{x, 0.0f, 0.0f, 0.0f,
                  0.0f, cotangent, 0.0f, 0.0f,
                  0.0f, 0.0f, depth, 1.0f,
                  0.0f, 0.0f, -depth * nearDistance, 0.0f}};
    }
    return 0;
#endif
}

// ELF 0x49AC20; bf2 0x83B7160.
// BF2Audio.dll 0x1000E250.
Mat4& calcRotationMatrixFromAllVectors(Mat4& m, const Vec3& forward, const Vec3& up,
                                       const Vec3& right, const Vec3& eye)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B7160..083B722D; libaidll 0049AC20..0049ACFD.
    using namespace bf2x87;
    const auto offset=[&](const Vec3& axis) {
        const Real sum=add(add(mul(wide(eye.y),wide(axis.y)),mul(wide(eye.x),wide(axis.x))),
            mul(wide(eye.z),wide(axis.z)));
#if defined(BF2X87_NATIVE_EXTENDED)
        volatile Real value=-sum;
        return Real(value);
#else
        return -sum;
#endif
    };
    m.m[0]=right.x; m.m[4]=right.y; m.m[8]=right.z;
    m.m[12]=store(offset(right));
    m.m[1]=up.x; m.m[5]=up.y; m.m[9]=up.z;
    m.m[13]=store(offset(up));
    m.m[2]=forward.x; m.m[6]=forward.y; m.m[10]=forward.z;
    const Real z=offset(forward);
    m.m[3]=m.m[7]=m.m[11]=0;
    m.m[15]=1;
    m.m[14]=store(z);
    return m;
#else
    m.m[0] = right.x;
    m.m[4] = right.y;
    m.m[8] = right.z;
    m.m[12] = -(eye.x * right.x + eye.y * right.y + eye.z * right.z);
    m.m[1] = up.x;
    m.m[5] = up.y;
    m.m[9] = up.z;
    m.m[13] = -(eye.x * up.x + eye.y * up.y + eye.z * up.z);
    m.m[2] = forward.x;
    m.m[6] = forward.y;
    m.m[10] = forward.z;
    const float z = -(eye.x * forward.x + eye.y * forward.y + eye.z * forward.z);
    m.m[3] = m.m[7] = m.m[11] = 0.0f;
    m.m[15] = 1.0f;
    m.m[14] = z;
    return m;
#endif
}

namespace {

const float s_degreesToRadians = 0.0174532924f; // in both shipped builds
const float s_radiansToDegrees = 57.2957764f;   // in both shipped builds

struct Rotation3
{
    float m[9];
};

Rotation3 identityRotation()
{
    Rotation3 result = {
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 1.0f
    };
    return result;
}

Rotation3 multiply(const Rotation3& lhs, const Rotation3& rhs)
{
    Rotation3 result;
#if DEDICATED && !defined(_MSC_VER)
    for (int row = 0; row != 3; ++row)
    {
        for (int column = 0; column != 3; ++column)
        {
#if DEDICATED && !defined(_MSC_VER)
            // bf2 083B5240; libaidll 00498AF0: the first two products add Y then X.
            using namespace bf2x87;
            result.m[row*3+column]=store(add(add(
                mul(wide(lhs.m[row*3+1]),wide(rhs.m[3+column])),
                mul(wide(lhs.m[row*3]),wide(rhs.m[column]))),
                mul(wide(lhs.m[row*3+2]),wide(rhs.m[6+column]))));
#else
            result.m[row * 3 + column] =
                lhs.m[row * 3 + 0] * rhs.m[0 * 3 + column] +
                lhs.m[row * 3 + 1] * rhs.m[1 * 3 + column] +
                lhs.m[row * 3 + 2] * rhs.m[2 * 3 + column];
#endif
        }
    }
#else
    // BF2.exe 0x006DA3D0 and RendDX9 0x10078730 compose through the by-value Mat3 product.
    matrixarith::full3(result.m, lhs.m, rhs.m, true);
#endif
    return result;
}

// BF2.exe 0x6D9B7F, PE 0x68A75F, ELF 0x83B69DB: each test branches to the arctangent unless the
// component is ordered and below FLT_EPSILON, so an unordered component counts as a direction.
bool hasDirection(float first, float second)
{
    return !(fabsf(first) < FLT_EPSILON) || !(fabsf(second) < FLT_EPSILON);
}

float rotationArcTangentDegrees(float y, float x)
{
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x6D9BA3..0x6D9BAB; dedicated PE 0x68A783..0x68A78B:
    // FPATAN, FMUL, one float store.
    return bf2x87::store(bf2x87::mul(
        bf2x87::arcTangentOperand(bf2x87::wideExact(y), bf2x87::wideExact(x)),
        s_radiansToDegrees));
#else
    return atan2f(y, x) * s_radiansToDegrees;
#endif
}

float clampUnit(float value)
{
    if (value < -1.0f)
        return -1.0f;
    if (value > 1.0f)
        return 1.0f;
    return value;
}

} // unnamed namespace

// ELF 0x499CA0.
// BF2Audio.dll 0x1000E8B0.
void setRotationZXY(Mat4& matrix, float zDegrees, float xDegrees, float yDegrees)
{
    Rotation3 rotateZ = identityRotation();
    Rotation3 rotateX = identityRotation();
    Rotation3 rotateY = identityRotation();
    unsigned int present = 0;

    if (zDegrees != 0.0f)
    {
        const float radians = zDegrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
        const float sine = bf2x87::libSinfStored(radians); // ELF calls 0049A0ED / 083B66FE
        const float cosine = bf2x87::libCosfStored(radians); // ELF calls 0049A101 / 083B6717
#else
        float sine, cosine;
        matrixSineCosine(radians, sine, cosine);
#endif
        rotateZ.m[0] = cosine;
        rotateZ.m[1] = -sine;
        rotateZ.m[3] = sine;
        rotateZ.m[4] = cosine;
        present |= 1;
    }

    if (xDegrees != 0.0f)
    {
        const float radians = xDegrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
        const float sine = bf2x87::libSinfStored(radians); // ELF calls 0049A1E0 / 083B67EA
        const float cosine = bf2x87::libCosfStored(radians); // ELF calls 0049A1F4 / 083B6803
#else
        float sine, cosine;
        matrixSineCosine(radians, sine, cosine);
#endif
        rotateX.m[4] = cosine;
        rotateX.m[5] = -sine;
        rotateX.m[7] = sine;
        rotateX.m[8] = cosine;
        present |= 2;
    }

    if (yDegrees != 0.0f)
    {
        const float radians = yDegrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
        const float sine = bf2x87::libSinfStored(radians); // ELF calls 0049A2CC / 083B68BF
        const float cosine = bf2x87::libCosfStored(radians); // ELF calls 0049A2E0 / 083B68D3
#else
        float sine, cosine;
        matrixSineCosine(radians, sine, cosine);
#endif
        rotateY.m[0] = cosine;
        rotateY.m[2] = sine;
        rotateY.m[6] = -sine;
        rotateY.m[8] = cosine;
        present |= 4;
    }

    Rotation3 rotation;
    switch (present)
    {
    case 0: rotation = identityRotation(); break;
    case 1: rotation = rotateZ; break;
    case 2: rotation = rotateX; break;
    case 3: rotation = multiply(rotateZ, rotateX); break;
    case 4: rotation = rotateY; break;
    case 5: rotation = multiply(rotateZ, rotateY); break;
    case 6: rotation = multiply(rotateX, rotateY); break;
    default: rotation = multiply(rotateZ, multiply(rotateX, rotateY)); break;
    }

    matrix.m[0] = rotation.m[0];
    matrix.m[1] = rotation.m[1];
    matrix.m[2] = rotation.m[2];
    matrix.m[4] = rotation.m[3];
    matrix.m[5] = rotation.m[4];
    matrix.m[6] = rotation.m[5];
    matrix.m[8] = rotation.m[6];
    matrix.m[9] = rotation.m[7];
    matrix.m[10] = rotation.m[8];
}

// ELF 0x83B6980; libaidll.so 0x49A380.
// BF2.exe 0x6D9B40; PE 0x68A720; BF2Audio.dll 0x1000E0A0.
// Native dedicated math remains open: ELF stores the multiplied library return only
// at 0x083B6AF8/0x083B6A45/0x083B6AAC/0x083B6B9B/0x083B6C1B; the native
// atan2f/asinf paths currently round that return before multiplying it.
void getRotationZXY(const Mat4& matrix, float& zDegrees, float& xDegrees, float& yDegrees)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B6980..083B6C26; libaidll 0049A380..0049A646.
    using namespace bf2x87;
    const auto direction=[](float a,float b) {
        return !less(wide(std::fabs(a)),wide(FLT_EPSILON))
            || !less(wide(std::fabs(b)),wide(FLT_EPSILON));
    };
    const auto angle=[](float y,float x,bool negative) {
        Real value=wide(bf2x87::libAtan2f(y,x)); // ELF calls 0049A4B6 / 0049A4EC / 0049A590 / 0049A62B / 083B6A9E / 083B6AE3 / 083B6B7C / 083B6C0B
        if (negative) value=-value;
        return store(mul(value,wide(s_radiansToDegrees)));
    };
    const Real sine=wide(matrix.m[9]);
    if (!greater(wide(1),sine)) {
        zDegrees=direction(matrix.m[2],matrix.m[0]) ? angle(matrix.m[2],matrix.m[0],false) : 0;
        xDegrees=90; yDegrees=0;
    } else if (!greater(sine,wide(-1))) {
        zDegrees=direction(matrix.m[2],matrix.m[0]) ? angle(matrix.m[2],matrix.m[0],true) : 0;
        xDegrees=-90; yDegrees=0;
    } else {
        zDegrees=direction(matrix.m[1],matrix.m[5]) ? angle(-matrix.m[1],matrix.m[5],false) : 0;
        // Reload after the Z store: the outputs may alias the source matrix.
        Real argument=wide(matrix.m[9]);
        if (greater(wide(-1),argument)) argument=wide(-1);
        else if (greater(argument,wide(1))) argument=wide(1);
        xDegrees=store(mul(wide(bf2x87::libAsinf(store(argument))),wide(s_radiansToDegrees))); // ELF calls 0049A43A / 083B6A2A
        yDegrees=direction(matrix.m[8],matrix.m[10]) ? angle(-matrix.m[8],matrix.m[10],false) : 0;
    }
#else
    const float sineX = matrix.m[9];

    // BF2.exe 0x6D9B55 (jp), PE 0x68A735 (jp), ELF 0x83B69A1 (jbe): an unordered m9 takes the
    // x = 90 branch too.
    if (!(sineX < 1.0f))
    {
        zDegrees = hasDirection(matrix.m[2], matrix.m[0])
            ? rotationArcTangentDegrees(matrix.m[2], matrix.m[0])
            : 0.0f;
        xDegrees = 90.0f;
        yDegrees = 0.0f;
        return;
    }

    if (sineX <= -1.0f)
    {
        zDegrees = hasDirection(matrix.m[2], matrix.m[0])
            ? -rotationArcTangentDegrees(matrix.m[2], matrix.m[0])
            : 0.0f;
        xDegrees = -90.0f;
        yDegrees = 0.0f;
        return;
    }

    zDegrees = hasDirection(matrix.m[1], matrix.m[5])
        ? rotationArcTangentDegrees(-matrix.m[1], matrix.m[5])
        : 0.0f;
#if !DEDICATED || defined(_WIN32)
    // BF2.exe 0x006D9BC5; dedicated PE 0x68A7A5: _CIasin remains unstored.
    xDegrees = bf2x87::store(bf2x87::mul(bf2x87::runtimeArcSine(clampUnit(sineX)), s_radiansToDegrees));
#else
    xDegrees = asinf(clampUnit(sineX)) * s_radiansToDegrees;
#endif
    yDegrees = hasDirection(matrix.m[8], matrix.m[10])
        ? rotationArcTangentDegrees(-matrix.m[8], matrix.m[10])
        : 0.0f;
#endif
}


// Overwrites m with an X-axis rotation in degrees, including identity translation.

// ELF 0x499A90.
// BF2Audio.dll 0x1000DEF0.
void setRotateXDeg(Mat4& m, float degrees)
{
    m = Mat4::getIdentity();

    const float radians = degrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
    const float sine = bf2x87::libSinfStored(radians); // ELF calls 00499AFA / 083B617C
    const float cosine = bf2x87::libCosfStored(radians); // ELF calls 00499B0D / 083B618F
#else
    float sine, cosine;
    matrixSineCosine(radians, sine, cosine);
#endif

    m.m[5] = cosine;
    m.m[6] = sine;
    m.m[9] = -sine;
    m.m[10] = cosine;
}


// Overwrites m with a Y-axis rotation in degrees, including identity translation.

// ELF 0x499B40.
// BF2Audio.dll 0x1000DF80.
void setRotateYDeg(Mat4& m, float degrees)
{
    m = Mat4::getIdentity();

    const float radians = degrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
    const float sine = bf2x87::libSinfStored(radians); // ELF calls 00499BAA / 083B621C
    const float cosine = bf2x87::libCosfStored(radians); // ELF calls 00499BBD / 083B622F
#else
    float sine, cosine;
    matrixSineCosine(radians, sine, cosine);
#endif

    m.m[0] = cosine;
    m.m[2] = -sine;
    m.m[8] = sine;
    m.m[10] = cosine;
}

// The Z twin of the above, same "identity first, then the four terms" shape.
// ELF 0x499BF0.
// BF2Audio.dll 0x1000E010.
void setRotateZDeg(Mat4& m, float degrees)
{
    m = Mat4::getIdentity();

    const float radians = degrees * s_degreesToRadians;
#if DEDICATED && !defined(_MSC_VER)
    const float sine = bf2x87::libSinfStored(radians); // ELF calls 00499C5A / 083B62BC
    const float cosine = bf2x87::libCosfStored(radians); // ELF calls 00499C6D / 083B62CF
#else
    float sine, cosine;
    matrixSineCosine(radians, sine, cosine);
#endif

    m.m[0] = cosine;
    m.m[1] = -sine;
    m.m[4] = sine;
    m.m[5] = cosine;
}

// lhs * rhs, but only the nine rotation elements are computed and stored - the
// translation row and the fourth column of `this` keep whatever they held. See the header.
// ELF 0x49B0D0.
// BF2Audio.dll 0x1000E300.
void Mat4::rotMult(const Mat4& lhs, const Mat4& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x083B75D0. Column-major publication matters when this aliases an input.
    using namespace bf2x87;
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 3; ++row)
            m[row * 4 + col] = store(add(add(
                mul(wide(rhs.m[col + 4]), wide(lhs.m[row * 4 + 1])),
                mul(wide(rhs.m[col]), wide(lhs.m[row * 4]))),
                mul(wide(rhs.m[col + 8]), wide(lhs.m[row * 4 + 2]))));
#else
    matrixarith::affine4(m, lhs.m, rhs.m, true);
#endif
}

// The change-of-basis rotation about an arbitrary line - see the header for the
// four steps and for the up-hint's degenerate case.
// ELF 0x49A650.
// BF2Audio.dll 0x1000ECC0.
void setRotateAboutLine(Mat4& m, float degrees, const Vec3& axis)
{
    // ELF 0x083B6C30: basis, inverse, Z rotation, rotational multiply, then affine multiply.
    Vec3 up;
    up.x = 0.0f; up.y = 0.0f; up.z = 1.0f;

    Vec3 line = axis;
    if (fabsf(line.x) < 0.1f && fabsf(line.y) < 0.1f)
    {
        // The line is (near enough) vertical - (0,0,1) would be parallel to it.
        up.y = 1.0f;
        up.z = 0.0f;
    }

    Vec3 right;
    right.x = 0.0f; right.y = 0.0f; right.z = 0.0f;
    right.makeOrthonormalBasis(line, up);            // the return code is not consulted

    // The frame, as rows: [right; up; line]. The line becomes the frame's local Z.
    Mat4 basis;
    for (int i = 0; i < 16; ++i) basis.m[i] = 0.0f;
    basis.m[0] = right.x; basis.m[1] = right.y; basis.m[2]  = right.z; basis.m[3]  = 0.0f;
    basis.m[4] = up.x;    basis.m[5] = up.y;    basis.m[6]  = up.z;    basis.m[7]  = 0.0f;
    basis.m[8] = line.x;  basis.m[9] = line.y;  basis.m[10] = line.z;
    basis.m[11] = basis.m[12] = basis.m[13] = basis.m[14] = 0.0f;
    basis.m[15] = 1.0f;

    m.setInverse(basis);

    Mat4 rotation = Mat4::getIdentity();
    setRotateZDeg(rotation, degrees);

    Mat4 scratch = m;
    m.rotMult(scratch, rotation);

    scratch = m;
    m.mult(scratch, basis);
}

// The console text form - see the header block. Per row: '[' float '/' float '/' float '/' float
// ']' - the parse takes each separator as one plain char (any single character passes), the
// BF2.exe 0x007125FB; print writes those characters with default float formatting.
std::istream& operator>>(std::istream& in, Mat4& m)
{
#if !DEDICATED
    // BF2.exe 0x007125FB: one zeroed row persists across all four extractions.
    Vec4 value = {0.0f, 0.0f, 0.0f, 0.0f};
    char separator;
    for (int row = 0; row < 4; ++row)
    {
        in >> separator >> value >> separator;
        m.m[row * 4] = value.x;
        m.m[row * 4 + 1] = value.y;
        m.m[row * 4 + 2] = value.z;
        m.m[row * 4 + 3] = value.w;
    }
#else
    for (int row = 0; row < 4; ++row)
    {
        char sep = 0;
        float f = 0.0f;
        in >> sep;                          // '['
        in >> f; in >> sep; m.m[row * 4 + 0] = f;
        in >> f; in >> sep; m.m[row * 4 + 1] = f;
        in >> f; in >> sep; m.m[row * 4 + 2] = f;
        in >> f;            m.m[row * 4 + 3] = f;
        in >> sep;                          // ']'
    }
#endif
    return in;
}

// BF2.exe 0x005B2EA0.
std::ostream& operator<<(std::ostream& out, const Mat4& m)
{
    for (int row = 0; row < 4; ++row)
    {
        out << '[' << m.m[row * 4 + 0] << '/' << m.m[row * 4 + 1] << '/'
            << m.m[row * 4 + 2] << '/' << m.m[row * 4 + 3] << ']';
    }
    return out;
}


// ELF 0x49AD00.
// BF2Audio.dll 0x1000EF60.
void calcLookAtMatrix(Mat4& m, const Vec3& eye, const Vec3& target, const Vec3& up)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B7230..083B75C8 / AI 0049AD00..0049B0CD: live forward
    // products feed the dot and first cross; the second cross retains forward X.
    using namespace bf2x87;
    m=Mat4::getIdentity();
    const Real fy=sub(wide(target.y),wide(eye.y)),fz=sub(wide(target.z),wide(eye.z)),fx=sub(wide(target.x),wide(eye.x));
    store(fx); store(fy); store(fz);
    m.m[8]=store(fx); m.m[9]=store(fy); m.m[10]=store(fz);
    const Real square=add(mul(fz,fz),add(mul(fy,fy),mul(fx,fx)));
    const auto root=[](Real value) {
        const Real result=squareRoot(value);
        return isNaN(result) ? wide(::sqrtf(store(value))) : result;
    };
    const Real length=root(square),epsilon=wide(FLT_EPSILON);
    if (greater(epsilon,length)) { m=Mat4::getIdentity(); return; }
    const Real inverse=div(wide(1),length);
    Real forwardX=mul(wide(m.m[8]),inverse);
    const Real forwardY=mul(wide(m.m[9]),inverse),forwardZ=mul(inverse,wide(m.m[10]));
    m.m[8]=store(forwardX); m.m[9]=store(forwardY); m.m[10]=store(forwardZ);
    const Real dot=add(add(mul(forwardY,wide(up.y)),mul(forwardX,wide(up.x))),mul(forwardZ,wide(up.z)));
    if (greater(epsilon,bf2x87::abs(sub(dot,wide(1)))) ||
        greater(epsilon,bf2x87::abs(add(dot,wide(1))))) return;
    const Real rx=sub(mul(wide(up.y),forwardZ),mul(wide(up.z),forwardY));
    m.m[0]=store(rx);
    const Real ry=sub(mul(wide(up.z),forwardX),mul(forwardZ,wide(up.x)));
    m.m[1]=store(ry);
    const Real rz=sub(mul(forwardY,wide(up.x)),mul(wide(up.y),forwardX));
    m.m[2]=store(rz);
    const Real rightSquare=add(add(mul(ry,ry),mul(rx,rx)),mul(rz,rz));
    if (!greater(epsilon,bf2x87::abs(sub(rightSquare,wide(1))))) {
        if (greater(epsilon,bf2x87::abs(rightSquare))) m.m[0]=m.m[1]=m.m[2]=0;
        else {
            Real denominator=squareRoot(rightSquare);
            if (isNaN(denominator)) {
                forwardX=wide(m.m[8]);
                denominator=wide(::sqrtf(store(rightSquare)));
            }
            const Real k=div(wide(1),denominator);
            m.m[0]=store(mul(wide(m.m[0]),k));
            m.m[1]=store(mul(wide(m.m[1]),k)); m.m[2]=store(mul(k,wide(m.m[2])));
        }
    }
    const Real ux=sub(mul(wide(m.m[9]),wide(m.m[2])),mul(wide(m.m[1]),wide(m.m[10])));
    const Real uy=sub(mul(wide(m.m[0]),wide(m.m[10])),mul(wide(m.m[2]),forwardX));
    m.m[4]=store(ux); m.m[5]=store(uy);
    const Real uz=sub(mul(forwardX,wide(m.m[1])),mul(wide(m.m[9]),wide(m.m[0])));
    m.m[6]=store(uz);
    const Real upSquare=add(add(mul(ux,ux),mul(uy,uy)),mul(uz,uz));
#if defined(BF2_IMAGE_AIDLL)
    // AI 0049AF8A..0049AFB5: live difference, stored magnitude test.
    const Real difference=sub(upSquare,wide(1));
    const Real magnitude=wide(store(upSquare));
#else
    // Server 083B748F..083B74BA: stored difference, live magnitude test.
    const Real difference=wide(store(sub(upSquare,wide(1))));
    const Real magnitude=upSquare;
#endif
    if (!greater(epsilon,bf2x87::abs(difference))) {
        if (greater(epsilon,bf2x87::abs(magnitude))) m.m[4]=m.m[5]=m.m[6]=0;
        else {
            const Real k=div(wide(1),root(upSquare));
            m.m[4]=store(mul(wide(m.m[4]),k));
            m.m[5]=store(mul(wide(m.m[5]),k)); m.m[6]=store(mul(k,wide(m.m[6])));
        }
    }
    m.m[12]=eye.x; m.m[13]=eye.y; m.m[14]=eye.z;
#else
    float* f = m.m;
    for (int i = 0; i < 16; ++i)
        f[i] = 0.0f;
    f[0] = 1.0f; f[5] = 1.0f; f[10] = 1.0f; f[15] = 1.0f;

    const float fy = target.y - eye.y;
    const float fz = target.z - eye.z;
    const float fx = target.x - eye.x;
    f[8] = fx; f[9] = fy; f[10] = fz;
    const float len = sqrtf(fz * fz + fy * fy + fx * fx);
    if (len >= FLT_EPSILON)
    {
        const float inv = 1.0f / len;
        f[8] = f[8] * inv;
        f[9] = f[9] * inv;
        f[10] = inv * f[10];
        const float d = f[9] * up.y + f[8] * up.x + f[10] * up.z;
        if (fabsf(d - 1.0f) >= FLT_EPSILON && fabsf(d + 1.0f) >= FLT_EPSILON)
        {
            // right = up x forward
            f[0] = up.y * f[10] - up.z * f[9];
            f[1] = up.z * f[8] - f[10] * up.x;
            f[2] = f[9] * up.x - up.y * f[8];
            float lenSq = f[1] * f[1] + f[0] * f[0] + f[2] * f[2];
            if (fabsf(lenSq - 1.0f) >= FLT_EPSILON)
            {
                if (fabsf(lenSq) >= FLT_EPSILON)
                {
                    const float k = 1.0f / sqrtf(lenSq);
                    f[0] = f[0] * k;
                    f[1] = f[1] * k;
                    f[2] = k * f[2];
                }
                else
                {
                    f[0] = 0.0f; f[1] = 0.0f; f[2] = 0.0f;
                }
            }
            // up' = forward x right
            f[4] = f[9] * f[2] - f[1] * f[10];
            f[5] = f[0] * f[10] - f[2] * f[8];
            f[6] = f[8] * f[1] - f[9] * f[0];
            lenSq = f[4] * f[4] + f[5] * f[5] + f[6] * f[6];
            if (fabsf(lenSq - 1.0f) >= FLT_EPSILON)
            {
                if (fabsf(lenSq) >= FLT_EPSILON)
                {
                    const float k = 1.0f / sqrtf(lenSq);
                    f[4] = f[4] * k;
                    f[5] = f[5] * k;
                    f[6] = k * f[6];
                }
                else
                {
                    f[4] = 0.0f; f[5] = 0.0f; f[6] = 0.0f;
                }
            }
            f[12] = eye.x; f[13] = eye.y; f[14] = eye.z;
        }
    }
    else
    {
        for (int i = 0; i < 16; ++i)
            f[i] = 0.0f;
        f[0] = 1.0f; f[5] = 1.0f; f[10] = 1.0f; f[15] = 1.0f;
    }
#endif
}

} // namespace hfe
} // namespace dice
