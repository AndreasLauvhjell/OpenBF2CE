// Quaternion conversion and interpolation. [INFERRED] Source placement.

#include <cmath>          // acosf / sinf - slerp

#include "Quat.h"
#include "PortableX87.h"

#include <math.h>

#include "Mat4.h"
#include "../Platform/X87Compat.h"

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
#if DEDICATED && !defined(_MSC_VER)
// ELF 083B89D9..083B89EF / 083B8A46..083B8A52 / 083B8B22..083B8B36.
bf2x87::Real quaternionRoot(bf2x87::Real value)
{
    const auto root = bf2x87::squareRoot(value);
    return bf2x87::isNaN(root) ? bf2x87::wide(::sqrtf(bf2x87::store(value))) : root;
}
#endif
} // namespace

// See the header for the shape and for the one shipped oddity.
void Quat::fromMat(const Mat4& m)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B89A0..083B8BCE: trace, root, reciprocal and normalization stay live.
    using namespace bf2x87;
    const Real trace=add(add(wide(m.m[0]),wide(m.m[5])),wide(m.m[10]));
    if (greater(trace,wide(0))) {
        const Real s=quaternionRoot(add(trace,wide(1)));
        const Real t=div(wide(0.5f),s);
        w=store(mul(wide(0.5f),s));
        x=store(mul(sub(wide(m.m[9]),wide(m.m[6])),t));
        y=store(mul(sub(wide(m.m[2]),wide(m.m[8])),t));
        z=store(mul(sub(wide(m.m[4]),wide(m.m[1])),t));
    } else {
        int i=m.m[5]>m.m[0] ? 1 : 0;
        if (m.m[10]>m.m[5*i]) i=2;
        const int j=nxt[i],k=nxt[j];
        Real s=quaternionRoot(add(sub(wide(m.m[5*i]),add(wide(m.m[5*k]),wide(m.m[5*j]))),wide(1)));
        float* const q=&x;
        q[i]=store(mul(s,wide(0.5f)));
        if (greater(bf2x87::abs(s),wide(0x1p-22f))) s=div(wide(0x1p-1f),s);
        w=store(mul(sub(wide(m.m[4*k+j]),wide(m.m[4*j+k])),s));
        q[j]=store(mul(add(wide(m.m[4*i+j]),wide(m.m[4*j+i])),s));
        q[k]=store(mul(add(wide(m.m[4*i+k]),wide(m.m[4*k+i])),s));
    }
    const Real length=quaternionRoot(add(add(add(mul(wide(w),wide(w)),mul(wide(x),wide(x))),
        mul(wide(y),wide(y))),mul(wide(z),wide(z))));
    // JBE takes normalization for unordered length as well.
    if (!greater(wide(0x1p-23f),length)) {
        w=store(div(wide(w),length)); x=store(div(wide(x),length));
        y=store(div(wide(y),length)); z=store(div(wide(z),length));
    } else { w=1; x=0; y=0; z=0; }
#else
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
#endif
}


// Converts using the self-normalizing quaternion factor; preserve interleaved row-store order.

void Quat::toMat(Mat4& out) const
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B8BD0..083B8CBE: only x*w, y*w and y*y products spill.
    using namespace bf2x87;
    const Real qx=wide(x),qy=wide(y),qz=wide(z),qw=wide(w);
    const Real s=div(wide(2),add(add(add(mul(qy,qy),mul(qx,qx)),mul(qz,qz)),mul(qw,qw)));
    const Real xs=mul(qx,s),ys=mul(qy,s),zs=mul(s,qz);
    const Real xw=mul(qw,xs),zz=mul(qz,zs),yw=mul(qw,ys),zw=mul(qw,zs);
    const float savedXw=store(xw),savedYw=store(yw);
    const Real xx=mul(xs,qx),xy=mul(qx,ys),yy=mul(ys,qy),xz=mul(qx,zs),yz=mul(zs,qy);
    const float savedYy=store(yy);
    out.m[0]=store(sub(wide(1),add(yy,zz)));
    out.m[4]=store(add(xy,zw)); out.m[1]=store(sub(xy,zw));
    out.m[5]=store(sub(wide(1),add(zz,xx)));
    out.m[8]=store(sub(xz,wide(savedYw))); out.m[9]=store(add(wide(savedXw),yz));
    out.m[2]=store(add(xz,wide(savedYw))); out.m[6]=store(sub(yz,wide(savedXw)));
    out.m[14]=0; out.m[13]=0; out.m[12]=0; out.m[15]=1;
    out.m[11]=0; out.m[7]=0;
    out.m[10]=store(sub(wide(1),add(xx,wide(savedYy)))); out.m[3]=0;
#else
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
#endif
}


// Interpolates a to b along the short arc, using linear interpolation near coincident rotations.

void Quat::slerp(const Quat& a, const Quat& b, float t)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B85E0..083B8869: unordered dot chooses additive linear interpolation.
    using namespace bf2x87;
    const Real aw=wide(a.w),bw=wide(b.w);
    const Real dot=add(add(add(mul(wide(b.y),wide(a.y)),mul(wide(b.x),wide(a.x))),
        mul(wide(b.z),wide(a.z))),mul(bw,aw));
    const bool negative=less(dot,wide(0));
    const Real difference=negative ? add(dot,wide(1)) : sub(wide(1),dot);
    Real scale0,scale1;
    if (!greater(difference,wide(0.000001))) {
        scale0=sub(wide(1),wide(t)); scale1=wide(t);
    } else {
        Real c=negative ? sub(wide(0),dot) : dot;
        if (greater(wide(-1),c)) c=wide(-1);
        else if (greater(c,wide(1))) c=wide(1);
        const float theta=bf2x87::libAcosfStored(store(c)); // ELF calls 083B8666 / 083B8797
        const float denominator=bf2x87::libSinfStored(theta); // ELF calls 083B8671 / 083B87A2
        // First quotient spills across the second SIN call; the second stays live.
        scale0=wide(store(div(wide(bf2x87::libSinf(store(mul(sub(wide(1),wide(t)),wide(theta))))),wide(denominator)))); // ELF calls 083B8688 / 083B87B9
        scale1=div(wide(bf2x87::libSinf(store(mul(wide(t),wide(theta))))),wide(denominator)); // ELF calls 083B869E / 083B87CF
    }
    w=store(negative ? sub(mul(aw,scale0),mul(bw,scale1))
                     : add(mul(aw,scale0),mul(bw,scale1)));
    // ELF 083B86C1 negates the scale before the XYZ multiplies, then adds.
    // Preserve that order under directed rounding as well as signed zero.
    const Real signedScale=negative ? -scale1 : scale1;
    const auto blend=[&](Real first,Real second) {
        return add(mul(first,scale0),mul(second,signedScale));
    };
    // All three lanes are loaded before the first publication, including aliased inputs.
    const Real ax=wide(a.x),ay=wide(a.y),az=wide(a.z),bx=wide(b.x),by=wide(b.y),bz=wide(b.z);
    const Real rx=blend(ax,bx),ry=blend(ay,by),rz=blend(az,bz);
    x=store(rx); y=store(ry); z=store(rz);
#else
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
#endif
}

// ELF 0x083B8870: w is excluded from the sign test. Keep input vector components
// before the stores so either input may alias the output. NaNs take the additive arm.
void Quat::lerp(const Quat& a, const Quat& b, float t)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 083B8870..083B8998: XYZ captured before stores; W loaded afterwards.
    using namespace bf2x87;
    const Real ax=wide(a.x),ay=wide(a.y),az=wide(a.z);
    const Real bx=wide(b.x),by=wide(b.y),bz=wide(b.z),amount=wide(t);
    const Real dot=add(add(mul(ay,by),mul(ax,bx)),mul(az,bz));
    const Real scale=sub(wide(1),amount);
    const bool negative=less(dot,wide(0));
    const auto blend=[&](Real first,Real second) {
        const Real left=mul(first,scale),right=mul(second,amount);
        store(left); store(right);
        return negative ? sub(left,right) : add(left,right);
    };
    const Real xx=blend(ax,bx),yy=blend(ay,by),zz=blend(az,bz);
    store(xx); store(yy); store(zz);
    x=store(xx); y=store(yy); z=store(zz);
    const Real aw=mul(wide(a.w),scale),bw=mul(wide(b.w),amount);
    w=store(negative ? sub(aw,bw) : add(aw,bw));
#else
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
#endif
}

} // namespace hfe
} // namespace dice
