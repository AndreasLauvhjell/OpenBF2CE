// [INFERRED] Placement of the AI curve's dedicated ELF interpolation arithmetic.
#pragma once
#include "../../../../Platform/X87Compat.h"
#include <cmath>
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
namespace dice { namespace hfe { namespace ai { namespace curve_arithmetic {
using namespace bf2x87;

// ELF 0036F500..0036F5C0: index conversion reads a float copy of the product;
// the fractional remainder and both interpolation products remain in registers.
inline Real interpolate(float x, const float* values)
{
    if (!std::isfinite(x)) return wide(0);
    if (x >= 1) return wide(1);
    if (x < 0) return wide(0);
    const Real scaled=wide(x)*wide(100);
    const int index=static_cast<int>(store(scaled));
    const Real fraction=scaled-wide(static_cast<float>(index));
    return fraction*wide(values[index+1])+(wide(1)-fraction)*wide(values[index]);
}

// ELF 002EFECE..002EFED4 / 002F0353..002F035C / 002F0950..002F0956.
inline float physicalModifier(Real curve, float previous)
{ return store(curve*wide(.5f)+wide(previous)); }

// ELF 002F181E..002F184A: both terms store, and the changed test uses the second float.
inline float unitModifier(Real healthCurve, float ammoTerm)
{ return store(healthCurve*wide(.25f)+wide(ammoTerm)); }
inline float ammoTerm(Real ammoCurve)
{ return store(ammoCurve*wide(.5f)+wide(.25f)); }

// ELF 001FFE34..001FFE3A: subtract from the stored one before the urgency store.
inline float complement(Real curve)
{ return store(wide(1)-curve); }
// ELF 002235F8..00223604: the complement and strength product stay live together.
inline float coveredStrength(Real curve,float strength)
{ return store((wide(1)-curve)*wide(strength)); }
// ELF 00218D39..00218D4C: no score store until a callback or selected-best publication.
inline Real ammoScore(Real curve,float strength,float distance)
{ return wide(strength)/(curve*wide(distance)); }
// ELF 0021EEAF..0021EF64: the differences, squared sum, root and scale stay live.
// FCMOVBE selects ten on equality or unordered; only the scaled argument stores.
inline float coverArgument(const Vec3& threat,const Vec3& position)
{
    const Real x=wide(threat.x)-wide(position.x);
    const Real y=wide(threat.y)-wide(position.y);
    const Real z=wide(threat.z)-wide(position.z);
    const Real distance=rootFloat((y*y+x*x)+z*z); // ELF SQRTF fallback 0021EFD0.
    return store((distance>wide(10) ? distance : wide(10))*wide(.1f));
}
// ELF 0021EFA8..0021EFC3: the slope result is stored, then all four operations stay live.
inline float coverUrgency(Real curve,float slope,float scale)
{ return store(((curve*wide(slope)-wide(.19f))*wide(1))*wide(scale)); }
// ELF 00338721..00338738: the scaled base reloads before the sole product store.
inline float resourceNeed(Real curve,float base)
{ return store((wide(2)-curve)*wide(base)); }
// ELF 00338C6E..00338C8B: the strength sum and curve complement stay live through the product.
inline float defenseNeed(Real curve,float enemy,float temperature)
{ return store((wide(2)-curve)*(wide(enemy)+wide(temperature))); }
} } } }
#endif
