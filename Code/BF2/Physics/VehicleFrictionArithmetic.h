// [INFERRED] Shared placement for ResponsePhysics::addFriction expressions.
#pragma once
#include "ResponseArithmetic.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace vehicle_friction_arithmetic {
using namespace response_arithmetic;

// ELF 0836C540..0836C55C, 0836C6E2..0836C6F6, 0836D936..0836D94B:
// UCOMISS/JB accepts only an ordered denominator above epsilon.
inline Vector project(const Vector& value,const Vector& axis,bool spillTest=true)
{
    const Real denominator=squaredXYZ(axis);
    const Real tested=spillTest ? wide(store(denominator)) : denominator;
    if (!greater(bf2x87::abs(tested),wide(FLT_EPSILON))) return {wide(0),wide(0),wide(0)};
    return times(axis,div(dot(value,axis),denominator));
}

// ELF 0836C8EE..0836C8FE and 0836C9E7..0836C9FB: the ordered
// lower/upper clamps leave an unordered slope unchanged.
inline Real clampSlope(Real value)
{
    if (less(value,wide(-1))) return wide(-1);
    return greater(value,wide(1)) ? wide(1) : value;
}
inline float drive(Real slip,float spin,float y,float slopeGain)
{
    float result=store(slip);
    if (std::fabs(spin)>0.1f) {
        const Real ratio=div(slip,wide(spin));
        const float saved=store(ratio);
        result=store(mul(mul(mul(ratio,ratio),wide(saved)),wide(spin)));
    }
    return store(mul(add(mul(clampSlope(wide(y)),wide(slopeGain)),wide(1)),wide(result)));
}

// ELF 0836D8D4..0836D912 -> 0836DC30..0836DC72: all sum lanes stay live.
inline Vec3 trackNormalPart(Vec3& force,const Vec3& alongForward,float soundInput,const Vec3& normal)
{
    const Vector added=plus(load(force),times(load(alongForward),mul(wide(soundInput),wide(0.5f))));
    force=stored(added);
    return stored(project(added,load(normal)));
}

// ELF 0836DE20..0836DECE -> 0836DFBA..0836DFF4: all axis lanes stay
// live through the norm and dot, despite the FST/FSTP copies at DE3C..DE95.
inline Vec3 lateralPart(const Vec3& tangent,const Vec3& right,const Vec3& normalPart)
{
    const Vector lateral=difference(right,normalPart);
    stored(lateral);
    return stored(project(load(tangent),lateral));
}

// ELF 0836D0C8..0836D176 restores the original lanes to the output buffer
// before both the second norm and its optional scale, even if it does not clip.
inline void slidingAfterGrip(Vec3& out,const Vec3& original,Real limit)
{
    out=original;
    clipContactFriction(out,load(original),limit);
}
} } } }
#endif
