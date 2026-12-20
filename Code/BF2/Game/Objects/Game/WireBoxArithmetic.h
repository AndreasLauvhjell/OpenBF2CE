// [INFERRED] Shared dedicated wire-box probe expressions.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace wire_box_arithmetic {
using namespace bf2x87;
// ELF 0817C9C0..0817CA10 / 081CFBF0..081CFC40: live radius products.
inline Vec3 origin(const Vec3& p,const Vec3& axis,float radius)
{
    const Real x=mul(wide(axis.x),wide(radius)),y=mul(wide(axis.y),wide(radius)),z=mul(wide(radius),wide(axis.z));
    store(x); store(y); store(z);
    return {store(add(x,wide(p.x))),store(add(y,wide(p.y))),store(add(z,wide(p.z)))};
}
// ELF 0817CA99..0817CACF / 081CFCC9..081CFCFF: signed CVTSI2SS,
// then two live products before the position addition.
inline float height(float y,int index,float up)
{ return store(add(mul(mul(wide(static_cast<float>(index)),wide(0.25f)),wide(up)),wide(y))); }
} } } }
#endif
