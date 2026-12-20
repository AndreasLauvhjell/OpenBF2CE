// [INFERRED] Grouping of dedicated squad and incoming-fire arithmetic.
#pragma once
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace squad_tick_arithmetic {
using namespace bf2x87;

// ELF 001AED73..001AED83 / 001B0732..001B073E: no deadline store.
inline bool expired(double now,double previous,double interval)
{ return wide(now)>wide(previous)+wide(interval); }

// ELF 001AFB5B..001AFB85 / 001AFE87..001AFEB1: scratch copies do not pop.
inline Real square(const Vec3& a,const Vec3& b)
{
    const Real x=wide(a.x)-wide(b.x),y=wide(a.y)-wide(b.y),z=wide(a.z)-wide(b.z);
    return (x*x+y*y)+z*z;
}
// ELF 001B1DFE..001B1E30: the XZ overload has no Y component.
inline Real squareXZ(const Vec3& a,const Vec3& b)
{
    const Real x=wide(a.x)-wide(b.x),z=wide(a.z)-wide(b.z);
    return x*x+z*z;
}
// ELF 001B3926..001B393E: the radius square is stored before player callbacks;
// the five-unit margin is added live at the final comparison.
inline bool takingFlag(const Vec3& position,const Vec3& point,float radiusSquare)
{ return wide(radiusSquare)+wide(5)>square(position,point); }

// ELF 002D86E3..002D86FB: age stores float; decay and division stay live.
inline Real fireStrength(double now,double time,float decay,float strength)
{
    const float age=store(wide(now)-wide(time));
    return wide(strength)/(wide(age)*wide(decay)+wide(1));
}
// ELF 0019C539..0019C55B / 0019C724..0019C742: counts enter through
// unsigned integer FILD, and the completed window stores binary64, not float.
inline double fireWindow(unsigned int count,bool attackers)
{
    const Real divisor=count>1 ? wide(static_cast<double>(count)) : wide(1);
    const Real quotient=wide(attackers ? 30 : 60)/divisor;
    return storeDouble(attackers ? (quotient>wide(15) ? quotient : wide(15))
        : (quotient>wide(5) ? wide(5) : quotient));
}
// ELF 0019C640..0019C647 / 0019C791..0019C79A: unordered ages enter
// the recent-shot arm and erase the attacker record respectively.
inline bool recentFire(double now,double previous,double window)
{ return !(wide(now)-wide(previous)>wide(window)); }
inline bool forgetAttacker(double now,double previous,double window)
{ return !(wide(window)>wide(now)-wide(previous)); }

// ELF 0019C5DD..0019C5EF / 0019C610..0019C625 / 0019C7B4..0019C7B7.
inline float accumulateFire(Real strength,float weight,float previous)
{ return store(strength*wide(weight)+wide(previous)); }
// ELF 001A4153..001A4165: unsigned FILD, float scale, live comparison.
inline bool flankDraw(unsigned int draw)
{ return wide(.65f)>wide(static_cast<double>(draw))*wide(0x1p-32f); }
// ELF 0032378E..003237FD: the denominator stays live across all buckets;
// each multiply/add pair has precisely the two published float stores.
inline float sampleOld(float samples,Real total,float previous)
{ return store(wide(samples)/total*wide(previous)); }
inline float sampleObservation(float weight,Real total,float observation,float previous)
{ return store(wide(weight)/total*wide(observation)+wide(previous)); }
// ELF 003DF85F..003DF87B: subtract the stored deadlines, multiply, store once.
inline double searchSlice(double deadline,double botDeadline)
{ return storeDouble((wide(deadline)-wide(botDeadline))*wide(.9)); }
// ELF 00338D5E..00338D6F: the scratch sum store does not pop before multiplication.
inline float attackBase(float input,float factor)
{ return store((wide(1)+wide(input))*wide(factor)); }
// ELF 00338DEA..00338E0B: the nearest-squad root stays live through the range
// tests, reciprocal and both multiplies; only the completed value stores float.
inline float attackDistance(float value,Real distance)
{
    if(distance>wide(1) && wide(100000)>distance)
        return store(wide(1)/distance*wide(100)*wide(value));
    return 0;
}
// ELF 002226D2..002226E9: raw FireObject answer, two multiplies, one store.
inline float attenuatedFire(Real strength,float attenuation)
{ return store(strength*wide(attenuation)*wide(15)); }
}}}}
#endif
