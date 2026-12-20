// [INFERRED] Placement for native dedicated object replication expressions.
#pragma once
#include "DragArithmetic.h"
#include "../Math/Quat.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace object_network_arithmetic {
using namespace bf2x87;
// ELF 08241920..08241972 and the eight physics-vector dirty tests.
inline bool unchanged(const Vec3& current,const Vec3& previous)
{
    const Real epsilon=wide(1.1920929e-7f);
    return greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(current.x),wide(previous.x))))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(current.y),wide(previous.y))))
        && greaterEqual(epsilon,bf2x87::abs(sub(wide(current.z),wide(previous.z))));
}
// ELF 0824181A..08241854 / 0824266F..0824269C: W/X/Y/Z square sum,
// live root and division; unordered enters the division arm.
inline void normalize(Quat& q)
{
    const Real sum=add(add(add(mul(wide(q.w),wide(q.w)),mul(wide(q.x),wide(q.x))),
        mul(wide(q.y),wide(q.y))),mul(wide(q.z),wide(q.z)));
    const Real length=world::drag_arithmetic::root(sum);
    if (!greater(wide(1.1920929e-7f),length)) {
        q.w=store(div(wide(q.w),length)); q.x=store(div(wide(q.x),length));
        q.y=store(div(wide(q.y),length)); q.z=store(div(wide(q.z),length));
    } else { q.w=1; q.x=0; q.y=0; q.z=0; }
}
// ELF 082414A4..082414BA / 082419D7..082419ED: double CEIL,
// float spill, then truncating SSE conversion (including integer indefinite).
inline int ceiledHealth(float value)
{ return toIntTruncate(wide(store(wide(::ceil(static_cast<double>(value)))))); }
inline int truncated(float value) { return toIntTruncate(wide(value)); }
inline int addInteger(int a,int b) { return lowWord(static_cast<std::int64_t>(static_cast<unsigned>(a)+static_cast<unsigned>(b))); }
inline int subtractInteger(int a,int b) { return lowWord(static_cast<std::int64_t>(static_cast<unsigned>(a)-static_cast<unsigned>(b))); }
// ELF 08234340..0823434A / 08238400..0823840A: x86 masks SHL's
// count to five bits; the wrapped upper+1 test makes UINT_MAX use zero bits.
// Bounds above INT_MAX retain the shipped nonterminating loop.
inline unsigned rangeBits(unsigned span)
{
    const unsigned bound=span+1u;
    unsigned bits=0;
    if (bound)
        do { ++bits; } while (bound>((1u<<(bits&31u))-1u));
    return bits;
}
// ELF 08245371..08245403: span, reciprocal and differences remain live.
inline Vec3 velocity(const Vec3& current,const Vec3& previous,Real span)
{
    if (!greater(span,wide(0))) return {0,0,0};
    const Real inverse=div(wide(1),div(span,wide(1000)));
    return {store(mul(sub(wide(current.x),wide(previous.x)),inverse)),
        store(mul(sub(wide(current.y),wide(previous.y)),inverse)),
        store(mul(sub(wide(current.z),wide(previous.z)),inverse))};
}
// ELF 082456DF..0824576E: fraction spills before slerp; component differences do not.
inline float interpolate(float first,float second,float fraction)
{ return store(add(mul(sub(wide(second),wide(first)),wide(fraction)),wide(first))); }
// ELF 08245456..082454F4: elapsed/1000 and products stay live.
inline Vec3 extrapolate(const Vec3& position,const Vec3& speed,Real milliseconds)
{
    const Real seconds=div(milliseconds,wide(1000));
    return {store(add(mul(wide(speed.x),seconds),wide(position.x))),
        store(add(mul(wide(speed.y),seconds),wide(position.y))),
        store(add(mul(wide(speed.z),seconds),wide(position.z)))};
}
// ELF 08236F93..0823703E / 08239FFD..0823A0A7: prediction time spills,
// while span, fraction, seconds and component products remain live.
inline Vec3 extrapolateMotion(const Vec3& position,const Vec3& speed,float time,float newest,Real span)
{
    const Real seconds=div(span,wide(1000));
    const Real fraction=div(sub(wide(time),wide(newest)),span);
    return {store(add(mul(mul(wide(speed.x),seconds),fraction),wide(position.x))),
        store(add(mul(mul(wide(speed.y),seconds),fraction),wide(position.y))),
        store(add(mul(mul(wide(speed.z),seconds),fraction),wide(position.z)))};
}
} } }
#endif
