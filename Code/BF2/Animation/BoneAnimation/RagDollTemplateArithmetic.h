// [INFERRED] Shared placement for ragdoll constraint expressions.
#pragma once
#include "../../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace ragdoll_constraint_arithmetic {
using namespace bf2x87;
struct Terms { float twiceProduct,squareSum; };
// ELF 08340AA0..08340AF0 and 08340CA9..08340CE0. AB was stored before
// the last bone-distance call; BC/CD stays live through both products.
inline Terms prepare(float ab,Real last,float angle,bool dihedral,float& savedLast,float& radians)
{
    if (dihedral) savedLast=store(last);
    const Real abSquared=mul(wide(ab),wide(ab));
    const Real product=mul(wide(ab),last);
    if (!dihedral) savedLast=store(last);
    const float savedAbSquared=store(abSquared);
    const Real lastSquared=mul(last,last);
    const Real twiceProduct=add(product,product);
    const Real angleRadians=mul(wide(dihedral ? angle : fabsf(angle)),wide(0.017453292f));
    const Real squareSum=add(lastSquared,wide(savedAbSquared));
    const Terms result{store(twiceProduct),store(squareSum)};
    radians=store(angleRadians);
    return result;
}
// ELF 08340AF8..08340B16 and 08340CE8..08340D04 retain COSF through the product.
inline Real distance(const Terms& value,Real cosine)
{
    return rootFloat(sub(wide(value.squareSum),mul(wide(cosine),wide(value.twiceProduct))));
}
} } }
#endif
