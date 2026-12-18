// Quaternion conversion and interpolation. [INFERRED] Source placement.

#include <cmath>          // acosf / sinf - slerp

#include "Quat.h"
#include "PortableX87.h"

#include <math.h>

#include "Mat4.h"

namespace dice {
namespace hfe {

namespace {
const int nxt[3] = { 1, 2, 0 };
#if !DEDICATED
// BF2.exe 0x006D92FF..0x006D932F / 0x006D937C..0x006D93AC.
void sphericalWeights(float cosine, float t, bf2x87::Real& first, bf2x87::Real& second)
{
    using namespace bf2x87;
    if (cosine >= 1.0f) cosine = 1.0f;
    if (!(cosine >= -1.0f)) cosine = -1.0f;
#if defined(_MSC_VER) && defined(_M_IX86) && !defined(BF2X87_CLIENT_FLOAT)
    float storedTheta, inverseSine;
    const float one = 1.0f;
    Real* firstDestination = &first;
    Real* secondDestination = &second;
    // This arm retains FPATAN through FSIN, with only the two retail float spills.
    __asm {
        fld cosine
        fld1
        fadd st(0), st(1)
        fld1
        fsub st(0), st(2)
        fmulp st(1), st(0)
        fsqrt
        fxch st(1)
        fpatan
        fst storedTheta
        fsin
        fdivr one
        fstp inverseSine
        fld1
        fsub t
        fmul storedTheta
        fsin
        fmul inverseSine
        mov eax, firstDestination
        fstp qword ptr [eax]
        fld storedTheta
        fmul t
        fsin
        fmul inverseSine
        mov eax, secondDestination
        fstp qword ptr [eax]
    }
#else
    const Operand theta = runtimeArcCosine(cosine);
    const float storedTheta = store(theta);
    const float inverseSine = store(div(1.0f, sineOperand(theta)));
    first = mul(sineOperand(mul(sub(1.0f, t), storedTheta)), inverseSine);
    second = mul(sineOperand(mul(storedTheta, t)), inverseSine);
#endif
}
#endif
} // namespace

// See the header for the shape and for the one shipped oddity.
void Quat::fromMat(const Mat4& m)
{
    const float trace = m.m[0] + m.m[5] + m.m[10];

    if (trace > 0.0f)
    {
        const float s = sqrtf(trace + 1.0f);
        const float t = 0.5f / s;
        w = 0.5f * s;
        x = (m.m[9] - m.m[6]) * t;
        y = (m.m[2] - m.m[8]) * t;
        z = t * (m.m[4] - m.m[1]);
    }
    else
    {
        // The largest diagonal element decides which component is built first.
        int i = (m.m[5] > m.m[0]) ? 1 : 0;
        if (m.m[10] > m.m[5 * i])
            i = 2;
        const int j = nxt[i];
        const int k = nxt[j];

        float s = sqrtf(m.m[5 * i] - (m.m[5 * k] + m.m[5 * j]) + 1.0f);

        float* const q = &x;                                 // x/y/z are indexable; w is separate
        q[i] = s * 0.5f;

        // the reciprocal is conditional - see the header. A tiny s is multiplied by, not
        // divided by, and the normalise below turns the result into the identity.
        if (fabsf(s) > 0.00000023841858f)
            s = 0.5f / s;

        w    = (m.m[4 * k + j] - m.m[4 * j + k]) * s;
        q[j] = (m.m[4 * i + j] + m.m[4 * j + i]) * s;
        q[k] = s * (m.m[4 * i + k] + m.m[4 * k + i]);
    }

    const float length = sqrtf(w * w + x * x + y * y + z * z);
    if (length >= 0.00000011920929f)                         // FLT_EPSILON
    {
        w /= length;
        x /= length;
        y /= length;
        z /= length;
    }
    else
    {
        w = 1.0f;                                            // the identity, never a NaN
        x = 0.0f;
        y = 0.0f;
        z = 0.0f;
    }
}


// Converts using the self-normalizing quaternion factor; preserve interleaved row-store order.

void Quat::toMat(Mat4& out) const
{
    // two over the squared norm - not the textbook bare 2.
    const float s = 2.0f / (y * y + x * x + z * z + w * w);

    const float xs = x * s, ys = y * s, zs = z * s;
    const float xx = x * xs, yy = y * ys, zz = z * zs;
    const float xy = x * ys, xz = x * zs, yz = z * ys;
    const float xw = w * xs, yw = w * ys, zw = w * zs;

    out.m[0]  = 1.0f - (yy + zz);
    out.m[1]  = xy - zw;
    out.m[2]  = xz + yw;
    out.m[3]  = 0.0f;

    out.m[4]  = xy + zw;
    out.m[5]  = 1.0f - (zz + xx);
    out.m[6]  = yz - xw;
    out.m[7]  = 0.0f;

    out.m[8]  = xz - yw;
    out.m[9]  = xw + yz;
    out.m[10] = 1.0f - (xx + yy);
    out.m[11] = 0.0f;

    // the translation ROW is zeroed and m[15] set - toMat owns the whole matrix.
    out.m[12] = 0.0f;
    out.m[13] = 0.0f;
    out.m[14] = 0.0f;
    out.m[15] = 1.0f;
}


// Interpolates a to b along the short arc, using linear interpolation near coincident rotations.

void Quat::slerp(const Quat& a, const Quat& b, float t)
{
#if !DEDICATED
    // BF2.exe 0x006D929F..0x006D92BD: z, y, x, w; the dot is then stored to float.
    using namespace bf2x87;
    const float dot = store(add(add(add(mul(b.z, a.z), mul(b.y, a.y)), mul(a.x, b.x)), mul(b.w, a.w)));
    bf2x87::Real scale0, scale1;
    if (!(dot < 0.0f))
#else
    const float dot = b.y * a.y + b.x * a.x + b.z * a.z + a.w * b.w;

    float scale0;
    float scale1;

    if (dot >= 0.0f)
#endif
    {
#if !DEDICATED
        // BF2.exe 0x006D9364: C0|C3 also selects linear interpolation when unordered.
        if (!greater(sub(1.0f, dot), wideExact(0.000001)))
#else
        if (1.0f - dot <= 0.000001f)
#endif
        {
            scale0 = 1.0f - t;                       // a plain lerp - see the header
            scale1 = t;
        }
        else
        {
            float c = dot;
            if (dot < -1.0f)      c = -1.0f;         // dead here: dot >= 0
            else if (dot > 1.0f)  c = 1.0f;

#if !DEDICATED
            sphericalWeights(c, t, scale0, scale1);
#else
            const float theta = acosf(c);
            const float sinTheta = sinf(theta);
            scale0 = sinf((1.0f - t) * theta) / sinTheta;
            scale1 = sinf(t * theta) / sinTheta;
#endif
        }

#if !DEDICATED
        w = store(add(mul(a.w, scale0), mul(b.w, scale1)));
        x = store(add(mul(a.x, scale0), mul(b.x, scale1)));
        y = store(add(mul(a.y, scale0), mul(b.y, scale1)));
        z = store(add(mul(a.z, scale0), mul(b.z, scale1)));
#else
        w = a.w * scale0 + b.w * scale1;
        x = a.x * scale0 + b.x * scale1;
        y = a.y * scale0 + b.y * scale1;
        z = a.z * scale0 + b.z * scale1;
#endif
    }
    else
    {
        // the short WAY round: work on -dot and subtract the second term.
#if !DEDICATED
        // BF2.exe 0x006D92E2 compares the rounded sum with a binary64 epsilon.
        if (!greater(add(dot, 1.0f), wideExact(0.000001)))
#else
        if (dot + 1.0f <= 0.000001f)
#endif
        {
            scale0 = 1.0f - t;
            scale1 = t;
        }
        else
        {
            float c = -dot;
            if (c < -1.0f)      c = -1.0f;
            else if (c > 1.0f)  c = 1.0f;

#if !DEDICATED
            sphericalWeights(c, t, scale0, scale1);
#else
            const float theta = acosf(c);
            const float sinTheta = sinf(theta);
            scale0 = sinf((1.0f - t) * theta) / sinTheta;
            scale1 = sinf(t * theta) / sinTheta;
#endif
        }

#if !DEDICATED
        w = store(sub(mul(a.w, scale0), mul(b.w, scale1)));
        x = store(sub(mul(a.x, scale0), mul(b.x, scale1)));
        y = store(sub(mul(a.y, scale0), mul(b.y, scale1)));
        z = store(sub(mul(a.z, scale0), mul(b.z, scale1)));
#else
        w = a.w * scale0 - b.w * scale1;
        x = a.x * scale0 - b.x * scale1;
        y = a.y * scale0 - b.y * scale1;
        z = a.z * scale0 - b.z * scale1;
#endif
    }
}

// ELF 0x083B8870: w is excluded from the sign test. Keep input vector components
// before the stores so either input may alias the output. NaNs take the additive arm.
void Quat::lerp(const Quat& a, const Quat& b, float t)
{
    const float ax = a.x, ay = a.y, az = a.z;
    const float bx = b.x, by = b.y, bz = b.z;
    const float dot = ay * by + ax * bx + az * bz;
    const float scale = 1.0f - t;
    if (!(dot < 0.0f))
    {
        x = ax * scale + bx * t;
        y = ay * scale + by * t;
        z = az * scale + bz * t;
        w = a.w * scale + b.w * t;
    }
    else
    {
        x = ax * scale - bx * t;
        y = ay * scale - by * t;
        z = az * scale - bz * t;
        w = a.w * scale - b.w * t;
    }
}

} // namespace hfe
} // namespace dice
