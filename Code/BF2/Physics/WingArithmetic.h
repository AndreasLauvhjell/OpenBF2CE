// [INFERRED] Shared placement for the ELF wing lift expression.
#pragma once
#include "MomentArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace wing_arithmetic {
using namespace moment_arithmetic;
using AsinAnswer=Real (*)(float);
inline Real libraryAsin(float value) { return libAsinf(value); } // ELF calls 082ABB30
// ELF 082AEF06..082AEF84: the quotient and pitch subtraction stay live through both clamps.
inline float flapDeflection(float rotation,float flap,float wing,float offset)
{
    Real angle=sub(div(mul(wide(rotation),wide(flap)),add(wide(flap),wide(wing))),wide(offset));
    if (less(angle,wide(-360))) angle=wide(-360);
    else if (greater(angle,wide(360))) angle=wide(360);
    return store(angle);
}
// ELF 082ABB8F..082ABBA8: (ny*sy + nx*sx) + nz*sz.
inline Real storedDirectionDot(const Vec3& normal,const Vec3& saved)
{
    return add(add(mul(wide(normal.y),wide(saved.y)),mul(wide(normal.x),wide(saved.x))),
        mul(wide(normal.z),wide(saved.z)));
}
// ELF 082ABA50..082ABBFB. The angle dot uses live directions; the final dot reloads their stores.
inline Real lift(const Vec3& airflow,const Vec3& normal,float scale,AsinAnswer asinAnswer=libraryAsin)
{
    Real speed=root(squaredXYZ(load(airflow)));
    if (speed==wide(0)) return wide(0);
    const Real inverse=div(wide(1),speed);
    const Vector direction{mul(wide(airflow.x),inverse),mul(wide(airflow.y),inverse),mul(wide(airflow.z),inverse)};
    const Vec3 saved=stored(direction);
    Real dot=add(add(mul(direction.x,wide(normal.x)),mul(direction.y,wide(normal.y))),
        mul(direction.z,wide(normal.z)));
    Real curve=wide(0);
    if (dot!=wide(0)) {
        speed=wide(store(speed)); // Across ASINF, including its zero/NaN curve arms.
        if (greater(dot,wide(1))) dot=wide(1);
        if (less(dot,wide(-1))) dot=wide(-1);
        if (greater(dot,wide(1))) dot=wide(1);
        const Real degrees=mul(asinAnswer(store(dot)),wide(57.295776f));
        if (less(bf2x87::abs(wide(store(degrees))),wide(45))) {
            const Real fold=less(degrees,wide(0)) ? add(wide(45),degrees) : sub(wide(45),degrees);
            curve=div(mul(degrees,fold),wide(506.25f));
        }
    }
    const Real storedDot=storedDirectionDot(normal,saved);
    const Real coefficient=add(mul(curve,wide(0.75f)),mul(storedDot,wide(0.25f)));
    return mul(mul(mul(mul(coefficient,speed),speed),wide(scale)),wide(0.0024999999f));
}
} } } }
#endif
