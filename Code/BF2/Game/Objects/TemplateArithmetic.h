// [INFERRED] Placement for the dedicated ELF's template-bound expressions.
#pragma once
#include "../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace template_arithmetic {
using namespace bf2x87;
// ELF 0816B398..0816B3F6: negative points subtract radius twice, while
// nonnegative/unordered points consume an unspilled doubled radius.
inline float expandedPoint(float point,float radius)
{
    const Real p=wide(point),r=wide(radius);
    return store(greater(wide(0),p) ? sub(sub(p,r),r) : add(add(r,r),p));
}
// ELF 081F0B70..081F0BDB / 081F0D4B..081F0DB0: X's reference
// difference spills, Y/Z remain extended through the inclusive tolerance tests.
inline bool differs(float x,float y,float z,float reference)
{
    const Real r=wide(reference),epsilon=wide(0.00000011920929f);
    return !(greaterEqual(epsilon,bf2x87::abs(wide(store(sub(wide(x),r))))) &&
             greaterEqual(epsilon,bf2x87::abs(sub(wide(y),r))) &&
             greaterEqual(epsilon,bf2x87::abs(sub(wide(z),r))));
}
// ELF 081F0C4E..081F0C73: compare the live squared length with zero.
inline bool nonzeroOffset(float x,float y,float z)
{ return add(add(mul(wide(x),wide(x)),mul(wide(y),wide(y))),mul(wide(z),wide(z)))!=wide(0); }
} } } }
#endif
