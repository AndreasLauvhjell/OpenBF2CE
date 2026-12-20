// [INFERRED] Shared placement for the dedicated ELF ladder and zipline clamps.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace container_arithmetic {
using namespace bf2x87;
// ELF 081D6CF2..081D6D24 and 0818D072..0818D0A4: FSTS keeps the sum live;
// unordered passes both clamps and preserves the NaN.
inline void addForce(float& force,float amount)
{
    Real sum=add(wide(force),wide(amount));
    force=store(sum);
    if (greater(wide(-30),sum)) sum=wide(-30);
    else if (greater(sum,wide(30))) sum=wide(30);
    force=store(sum);
}
// ELF 081D3371..081D3383: unordered passes the lower and upper bounds.
inline float throttle(float input)
{
    const Real value=wide(input);
    if (greater(wide(-1),value)) return -1;
    return store(greater(value,wide(1)) ? wide(1) : value);
}
// ELF 081D2DD3..081D2DF7 includes the zero additions in X and Z.
inline Vec3 enterPosition(const Vec3& p)
{ return {store(add(wide(p.x),wide(0))),store(add(wide(1),wide(p.y))),store(add(wide(0),wide(p.z)))}; }
// ELF 0818B002..0818B020: the relative Y already spilled before the camera callbacks.
inline Vec3 ladderPosition(const Vec3& p,float relativeY)
{ return {store(add(wide(p.x),wide(0))),store(add(wide(relativeY),wide(p.y))),store(add(wide(0),wide(p.z)))}; }
// ELF 0817E6FE..0817E744: neither the differences nor radius square spill
// before the ordered radius comparison.
inline bool withinRadius(const Vec3& midpoint,const Vec3& position,float radius)
{
    const Real x=sub(wide(midpoint.x),wide(position.x));
    const Real y=sub(wide(midpoint.y),wide(position.y));
    const Real z=sub(wide(midpoint.z),wide(position.z));
    return greater(mul(wide(radius),wide(radius)),add(mul(z,z),add(mul(y,y),mul(x,x))));
}
} } } }
#endif
