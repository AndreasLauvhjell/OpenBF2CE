// [INFERRED] Grouping of dedicated cover geometry and scoring expressions.
#pragma once
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace cover_tick_arithmetic {
using namespace bf2x87;

// ELF 0021E479..0021E578 / 0021F839..0021F96C: first-quadrant tests
// consume live threat-minus-self differences; diagonals reload their float copies.
inline void quadrants(const Vec3& self,const Vec3& threat,bool fire,int& first,int& second)
{
    const Real x=wide(threat.x)-wide(self.x),y=wide(threat.y)-wide(self.y),z=wide(threat.z)-wide(self.z);
    const Vec3 stored={store(x),store(y),store(z)};
    const Real sx=fire ? x : (x*wide(1)+y*wide(0))+z*wide(0);
    const Real sz=fire ? z : (x*wide(0)+y*wide(0))+z*wide(1);
    first=wide(0)>sz ? 2+int(wide(0)>sx) : int(!(wide(0)>sx));
    const Real plus=(wide(stored.x)*wide(.70710677f)+wide(stored.y)*wide(0))+
        wide(stored.z)*wide(.70710677f);
    const Real minus=(wide(stored.x)*wide(.70710677f)+wide(stored.y)*wide(0))+
        wide(stored.z)*wide(-.70710677f);
    second=wide(0)>plus ? 6+int(wide(0)>minus) : 4+int(!(wide(0)>minus));
}
// ELF 0021F9DC..0021FA3E: only the clamped root stores.
inline float threatDistance(const Vec3& self,const Vec3& threat)
{
    const Real x=wide(self.x)-wide(threat.x),y=wide(self.y)-wide(threat.y),z=wide(self.z)-wide(threat.z);
    const Real distance=rootFloat((y*y+x*x)+z*z); // ELF SQRTF fallback 00220091
    return store(distance>wide(5) ? distance : wide(5));
}
// ELF 0021F12D..0021F1FA / 0021F74E..0021F78F: the sum uses live
// differences; normalization multiplies stored components by one live reciprocal.
inline Vec3 direction(const Vec3& cover,const Vec3& threat)
{
    const Real x=wide(cover.x)-wide(threat.x),y=wide(cover.y)-wide(threat.y),z=wide(cover.z)-wide(threat.z);
    Vec3 value={store(x),store(y),store(z)};
    const Real sum=(y*y+x*x)+z*z;
    const Real epsilon=wide(1.1920928955078125e-7f);
    if (epsilon>bf2x87::abs(sum-wide(1))) return value;
    if (epsilon>wide(std::fabs(store(sum)))) return {0,0,0};
    const Real inverse=wide(1)/rootFloat(sum); // ELF SQRTF fallback 0021F784
    return {store(wide(value.x)*inverse),store(wide(value.y)*inverse),store(inverse*wide(value.z))};
}
// ELF 0021F21C..0021F264 / 0021F286..0021F2BF: the radius scale and
// direction products remain live through each addition to the stored cover position.
inline Vec3 along(const Vec3& origin,const Vec3& direction,Real distance)
{
    return {store(distance*wide(direction.x)+wide(origin.x)),
        store(distance*wide(direction.y)+wide(origin.y)),store(distance*wide(direction.z)+wide(origin.z))};
}
// ELF 0021F3A3..0021F402: division, scales, clamps and weighted sum
// have one final float store; unordered ratios survive the lower/upper clamps.
inline float dimensionFactor(float coverWidth,float width,float coverHeight,float height)
{
    Real w=wide(coverWidth)/wide(width)*wide(.2f),h=wide(coverHeight)/wide(height)*wide(.5f);
    if (wide(0)>w) w=wide(0);
    if (wide(0)>h) h=wide(0);
    if (w>wide(1)) w=wide(1);
    if (h>wide(1)) h=wide(1);
    return store(h*wide(.75f)+w*wide(.25f));
}
// ELF 0021F464..0021F4BD: no distance store before the factor product.
inline float denominator(const Vec3& self,const Vec3& cover,float factor)
{
    const Real x=wide(self.x)-wide(cover.x),y=wide(self.y)-wide(cover.y),z=wide(self.z)-wide(cover.z);
    return store(rootFloat((y*y+x*x)+z*z)*wide(factor)); // ELF SQRTF fallback 0021F715
}
// ELF 0021F542..0021F56A: the scratch store of rating/best*0.3 does not pop.
inline float multiplier(float previous,float rating,float best)
{ return store((wide(rating)/wide(best)*wide(.3f)+wide(1))*wide(previous)); }
}}}}
#endif
