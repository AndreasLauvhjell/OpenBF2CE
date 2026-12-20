// [INFERRED] Placement of the fixed-wing control's inline ELF arithmetic.
#pragma once
#include "../../../../Platform/X87Compat.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"
#include "LibraryArgumentArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace plane_arithmetic {
using namespace bf2x87;

// [INFERRED] helper placement. ELF 002CDDEA..002CDDF8 selects before the float store.
inline float sampledAltitude(float previous, Real sample)
{
    return store(sample>wide(previous) ? wide(previous) : sample);
}

inline Real clamp(Real value, float minimum, float maximum)
{
    return quietGreater(wide(minimum), value) ? wide(minimum)
        : quietGreater(value, wide(maximum)) ? wide(maximum) : value;
}

// ELF 002C1A3C..002C1A87 / 002C1AF4..002C1B39 / 002C1F92..002C1FE6 /
// 002C2056..002C20A8: the first lower clamp selects -1 on unordered input.
inline float cosineArgument(Real value)
{
    const Real upper = quietGreater(value, wide(1)) ? wide(1) : value;
    return store(quietGreater(upper, wide(-1)) ? upper : wide(-1));
}

struct ControlInputs
{
    Real pitch;
    Real yaw;
};

// ELF 002CEF74..002CF012: both composed inputs remain live to 002CF072/002CF07A.
inline ControlInputs controlInputs(const Vec3& up, const Vec3& right, const Vec3& levelRight,
    const Vec3& levelUp, float upright, float pitch, Real yaw)
{
    using library_argument_arithmetic::dotYXZ;
    const Real pitchInput = mul(-add(mul(wide(upright), wide(pitch)),
        mul(dotYXZ(up, levelRight), yaw)), wide(4));
    const Real pitchBank = mul(dotYXZ(right, levelUp), wide(pitch));
    return {pitchInput, add(mul(dotYXZ(right, levelRight), yaw), add(pitchBank, pitchBank))};
}

// ELF 002CF014..002CF01E / 002CF630..002CF69B: JB also flips an unordered upright.
inline float adjustedBank(float upright, float bank)
{
    if (upright >= 0.0f) return bank;
    const Real value = wide(bank);
    const Real sign = value > wide(0) ? wide(1) : wide(0) > value ? wide(-1) : wide(0);
    return store(sub(add(sign, sign), value));
}

// ELF 002CE747..002CE7B8 / 002CF959..002CF9E4; the level-right copy at
// 002CE84A..002CE8DB tests a float copy of the sum only for the zero case.
inline void normalize(Vec3& value, bool storedZero = false)
{
    const Real sum = add(add(mul(wide(value.x), wide(value.x)),
        mul(wide(value.y), wide(value.y))), mul(wide(value.z), wide(value.z)));
    if (quietGreater(wide(1.1920929e-07f), bf2x87::abs(sub(sum, wide(1))))) return;
    if (quietGreater(wide(1.1920929e-07f), bf2x87::abs(storedZero ? wide(store(sum)) : sum))) {
        value = {0, 0, 0};
        return;
    }
    const Real inverse = div(wide(1), rootFloat(sum));
    value = {store(mul(wide(value.x), inverse)), store(mul(wide(value.y), inverse)),
             store(mul(wide(value.z), inverse))};
}

// ELF 002C15D9..002C1660 / 002C1678..002C1700 / 002C24F8..002C2733:
// the unit test reads the live sum, the zero test its float copy.
inline void normalize2(Vec2& value)
{
    const Real sum = add(mul(wide(value.x), wide(value.x)), mul(wide(value.y), wide(value.y)));
    if (quietGreater(wide(1.1920929e-07f), bf2x87::abs(sub(sum, wide(1))))) return;
    if (quietGreater(wide(1.4210855e-14f), bf2x87::abs(wide(store(sum))))) {
        value = {0, 0};
        return;
    }
    const Real inverse = div(wide(1), rootFloat(sum));
    value = {store(mul(wide(value.x), inverse)), store(mul(wide(value.y), inverse))};
}

// ELF 002C1541..002C1574: the altitude and error stores do not pop.
inline float raisedTarget(float altitude, Real current, float positionY, float targetY, float& error)
{
    const Real difference = sub(wide(altitude), current);
    error = store(difference);
    const Real raised = add(difference, wide(positionY));
    return store(quietGreater(raised, wide(targetY)) ? raised : wide(targetY));
}

// ELF 002C17DC..002C1847 / 002C276C..002C27D4: the numerator stores,
// the world-position magnitude remains live through the quotient.
inline float perpendicularSlope(float targetY, const Vec3& position)
{
    const float numerator = store(sub(wide(targetY), wide(position.y)));
    const Real sum = add(add(mul(wide(position.x), wide(position.x)),
        mul(wide(position.y), wide(position.y))), mul(wide(position.z), wide(position.z)));
    return store(div(wide(numerator), rootFloat(sum)));
}

// ELF 002C1D51..002C1D9F: square before multiplying by the ordered sign.
inline float signedSquare(float value)
{
    const Real v = wide(value);
    const Real sign = quietGreater(v, wide(0)) ? wide(1) : quietGreater(wide(0), v) ? wide(-1) : wide(0);
    return store(mul(mul(v, v), sign));
}

// ELF 002CE900..002CEA0A: only completed cross components store.
inline Vec3 cross(const Vec3& a, const Vec3& b)
{
    return {store(sub(mul(wide(a.y), wide(b.z)), mul(wide(a.z), wide(b.y)))),
            store(sub(mul(wide(a.z), wide(b.x)), mul(wide(a.x), wide(b.z)))),
            store(sub(mul(wide(a.x), wide(b.y)), mul(wide(a.y), wide(b.x))))};
}

// ELF 002CEA7C..002CEB4C: X spills after every addition and its first product;
// Y spills its partial sum, Z stores only the completed sum.
inline Vec3 rotation(const Mat4& m, const Vec3& v)
{
    const float x = store(mul(wide(m.m[0]), wide(v.x)));
    const float xy = store(add(wide(x), mul(wide(m.m[4]), wide(v.y))));
    const float y = store(add(mul(wide(m.m[1]), wide(v.x)), mul(wide(m.m[5]), wide(v.y))));
    return {store(add(wide(xy), mul(wide(m.m[8]), wide(v.z)))),
            store(add(wide(y), mul(wide(m.m[9]), wide(v.z)))),
            store(add(add(mul(wide(m.m[2]), wide(v.x)), mul(wide(m.m[6]), wide(v.y))),
                mul(wide(m.m[10]), wide(v.z))))};
}

// ELF 002CEB47..002CEB6E: the upright partial sum spills before adding Z.
inline float upright(const Vec3& up, const Vec3& levelUp)
{
    const float partial = store(add(mul(wide(up.x), wide(levelUp.x)),
                                    mul(wide(up.y), wide(levelUp.y))));
    return store(add(wide(partial), mul(wide(up.z), wide(levelUp.z))));
}

// ELF 002CEB74..002CEC1F: the ratio and both products stay live to the clamp.
inline float altitudeFactor(float heightError, float clearance)
{
    const Real ratio = div(wide(heightError), sub(wide(clearance), wide(10)));
    const Real sign = quietGreater(ratio, wide(0)) ? wide(1)
        : quietGreater(wide(0), ratio) ? wide(-1) : wide(0);
    return store(clamp(mul(ratio, mul(sign, ratio)), 0, 1));
}

// ELF 002CEC25..002CEC6E: no speed-fraction or product store before EXPF.
inline float expArgument(float speed)
{
    const Real fraction = clamp(div(wide(speed), wide(43)), 0, 1);
    return store(clamp(mul(sub(wide(1), fraction), wide(2.302585125f)), -10, 10));
}

// ELF 002CECDD..002CED0F / 002CF820..002CF893: JB includes unordered.
inline Real pitchLimit(float up, float forward, float climb)
{
    if (wide(0) >= wide(up)) return wide(1);
    if (wide(0) >= wide(forward)) return div(wide(climb), wide(up));
    return climb >= 0 ? mul(wide(climb), wide(up))
        : mul(sub(wide(1), wide(up)), wide(climb));
}

// ELF 002CF1AD..002CF1BD / 002CF547..002CF555 / 002CF580..002CF590.
inline float logArgument(Real value, bool negative)
{
    const Real product = mul(value, wide(9));
    return store(negative ? sub(wide(1), product) : add(product, wide(1)));
}

// ELF 002C1700..002C17C4: centre and difference stores do not pop the values
// used by the squared sum. The ACOSF numerator later reloads the stored Y.
inline Real centreDistance(float radius, const Vec2& targetNormal, const Vec2& point,
    const Vec2& normal, const Vec2& position, Vec2& target, Vec2& difference)
{
    const Real x = add(mul(wide(radius), wide(targetNormal.x)), wide(point.x));
    const Real y = add(mul(wide(targetNormal.y), wide(radius)), wide(point.y));
    target = {store(x), store(y)};
    const Real dx = sub(x, add(mul(wide(normal.x), wide(radius)), wide(position.x)));
    const Real dy = sub(y, add(mul(wide(normal.y), wide(radius)), wide(position.y)));
    difference = {store(dx), store(dy)};
    return rootFloat(add(mul(dx, dx), mul(dy, dy)));
}
} } } }
#endif
