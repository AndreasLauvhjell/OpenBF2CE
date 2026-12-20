#ifndef BF2_PROJECTILEFRAME_H
#define BF2_PROJECTILEFRAME_H

#include "../../../Math/Vec3.h"
#include "../../../Platform/X87Compat.h"
#include <cfloat>

namespace dice { namespace hfe { namespace world { namespace projectile_frame {

// [INFERRED] Register carriers for the inlined vector operations. The ELF keeps
// 64 significand bits, the dedicated PE 53, and the client PE 24.
#if DEDICATED
using Real = bf2x87::Real;
using bf2x87::add;
using bf2x87::sub;
using bf2x87::mul;
using bf2x87::div;
using bf2x87::store;
using bf2x87::abs;
using bf2x87::squareRoot;
#else
using Real = float;
inline Real add(Real a, Real b) { volatile Real r = a + b; return r; }
inline Real sub(Real a, Real b) { volatile Real r = a - b; return r; }
inline Real mul(Real a, Real b) { volatile Real r = a * b; return r; }
inline Real div(Real a, Real b) { volatile Real r = a / b; return r; }
inline float store(Real a) { return a; }
inline Real abs(Real a) { return std::fabs(a); }
inline Real squareRoot(Real a) { return std::sqrt(a); }
#endif

struct Registers { Real x, y, z; };
inline bool greaterThan(Real a, Real b)
{ return bf2x87::greater(bf2x87::wide(a),bf2x87::wide(b)); }
inline Registers load(const Vec3& v) { return {Real(v.x), Real(v.y), Real(v.z)}; }
inline Vec3 stored(const Registers& v)
{
    Vec3 result;
    result.x = store(v.x); result.y = store(v.y); result.z = store(v.z);
    return result;
}
inline Registers cross(const Registers& a, const Registers& b)
{
    return {sub(mul(a.y,b.z),mul(a.z,b.y)),
            sub(mul(a.z,b.x),mul(a.x,b.z)),
            sub(mul(a.x,b.y),mul(a.y,b.x))};
}
inline Real lengthZYX(const Registers& v)
{ return add(mul(v.z,v.z),add(mul(v.y,v.y),mul(v.x,v.x))); }
inline float speed(Real length)
{
    float value = store(squareRoot(length));
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0x08299264..0x08299285 / 0x08299981..0x08299989 and
    // 0x0829A803..0x0829A824 / 0x0829B374: test the stored FSQRT.
    if (std::isnan(value)) value = std::sqrt(store(length));
#endif
    return value;
}

// ELF 0x082994C3..0x082994F3 / 0x082998FF..0x08299926 and
// 0x0829AA7C..0x0829AA96 / 0x0829B2E0..0x0829B310. Length and
// inverse stay in registers; the scale multiplies the already stored vector.
// A supplied retained register spills to float only across the root fallback.
inline void normalise(Vec3& v, Real length, bool spillDifference, Real* retained = nullptr)
{
    const Real difference = sub(length,Real(1));
    const Real tested = spillDifference ? Real(store(difference)) : difference;
    // The PE normalizer uses FCOMP (0x0045BFD0 / 0x0045BFE2);
    // the ELF predicates above use quiet FUCOMI/FUCOMPI instead.
    if (greaterThan(Real(FLT_EPSILON),abs(tested))) return;
    if (greaterThan(Real(FLT_EPSILON),abs(length))) {
        v.x = v.y = v.z = 0.0f;
        return;
    }
    Real root = squareRoot(length);
#if DEDICATED && !defined(_MSC_VER)
    // The out-of-line sqrtf fallback is taken only for an unordered FSQRT.
    if (bf2x87::isNaN(root)) {
        // ELF 08281F26: the projectile speed root spills across this call.
        if (retained) *retained = Real(store(*retained));
        root = Real(std::sqrt(store(length)));
    }
#endif
    const Real inverse = div(Real(1),root);
    v = stored({mul(Real(v.x),inverse),mul(Real(v.y),inverse),mul(Real(v.z),inverse)});
}

// Arithmetic-only wrapper; these callers discard the original status return.
inline void normalisePe(Vec3& v)
{
    // BF2.exe 0x004639B0..0x00463A36, dedicated PE 0x0045BFA0:
    // store length before both tests; no store of the reciprocal before scaling.
    const Registers a = load(v);
    const float length = store(add(add(mul(a.x,a.x),mul(a.y,a.y)),mul(a.z,a.z)));
    normalise(v,Real(length),false);
}

// ELF 0x08299515..0x08299693 and 0x0829AAB2..0x0829AC2E.
// The two cross products have different spills and length association.
inline void rebuild(Vec3& right, Vec3& up, const Vec3& forward, bool penetration)
{
    const Registers f = load(forward);
    const Registers r = cross(load(up),f);
    right = stored(r);
#if DEDICATED && !defined(_MSC_VER)
    const Real rightLength = penetration
        ? add(mul(r.z,r.z),add(mul(r.x,r.x),mul(r.y,r.y))) : lengthZYX(r);
    normalise(right,rightLength,false);
    const Registers rr = load(right);
    Registers u;
    // Penetration spills y*z before subtracting z*y (0x0829AB85),
    // then reloads its stored x for the length (0x0829ABB7).
    u.x = sub(penetration ? Real(store(mul(f.y,rr.z))) : mul(f.y,rr.z),mul(f.z,rr.y));
    u.y = sub(mul(f.z,rr.x),mul(f.x,rr.z));
    u.z = sub(mul(f.x,rr.y),mul(f.y,rr.x));
    up = stored(u);
    const Real upLength = penetration
        ? add(add(mul(u.y,u.y),mul(Real(up.x),Real(up.x))),mul(u.z,u.z)) : lengthZYX(u);
    normalise(up,upLength,true);
#else
    normalisePe(right);
    up = stored(cross(f,load(right)));
    normalisePe(up);
#endif
}

} } } }
#endif
