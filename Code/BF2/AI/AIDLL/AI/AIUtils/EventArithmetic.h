// [INFERRED] Grouping of inline squad, timing and camera-quadrant arithmetic.
#pragma once
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace ai { namespace event_arithmetic {
using namespace bf2x87;
// ELF 002DBA20..002DBA2D: compare against the live binary64-plus-binary32 sum.
inline bool informationUpdateRequired(double now, double previous, float interval)
{ return wide(now)>wide(previous)+wide(interval); }

// ELF 001E30DC..001E30E3: JB skips firing on a smaller or unordered elapsed time.
inline bool flareReady(double now, double previous, double interval)
{ return wide(now)-wide(previous)>=wide(interval); }

// ELF 001C5430..001C543F: strict ordered comparison of the live subtraction.
inline bool hornExpired(double now,double previous)
{ return wide(now)-wide(previous)>wide(2); }

// ELF 00202E61..00202E7A: the timer and completed age each have a binary64 store.
inline double driverAge(double now,double previous)
{ return storeDouble(wide(now)-wide(previous)); }

// ELF 001A6947..001A69AB: scratch copies do not replace the live squared sum.
inline bool squadHasPosition(const Vec3& position)
{
    const Real x=wide(0)-wide(position.x),y=wide(0)-wide(position.y),z=wide(0)-wide(position.z);
    return !((y*y+x*x)+z*z<wide(.001f));
}

// ELF 001C42F1..001C4325 / 001C446E..001C4470: only the completed deadline stores.
inline double messageTime(double now, float interval)
{ return storeDouble(wide(now)+wide(interval)); }

// ELF 001AA150..001AA167: the deadline constant is binary64.
inline Real formationDeadline(double now)
{ return wide(now)+wide(.2); }

// ELF 003E5940..003E5974: component scratch stores do not pop the differences.
inline Real messageDistanceSquared(const Vec2& position, const Vec2& centre)
{
    const Real x=wide(position.x)-wide(centre.x), y=wide(position.y)-wide(centre.y);
    return x*x+y*y;
}

// ELF 003E5997..003E599C / 003E59BC..003E59C3.
inline bool messageExpired(double now, double previous)
{ return wide(now)-wide(previous)>wide(60); }

// ELF 001AA0F8..001AA130 / 001B1CAF..001B1CF4: scratch copies do not replace ST0.
inline Real distanceSquared(const Vec3& a, const Vec3& b)
{
    const Real x=wide(a.x)-wide(b.x), y=wide(a.y)-wide(b.y), z=wide(a.z)-wide(b.z);
    return (x*x+y*y)+z*z;
}

// ELF 001AB94B..001AB9DE / 001ABB2B..001ABBBE / 001ABD1B..001ABDAE.
// The first radius product stores; X consumes the live sum, Y/Z its float copy.
inline Vec3 formationOffset(const Vec3& offset, const Vec3& reference, float ownProduct, float other)
{
    const Real spread=wide(other)*wide(3)+wide(ownProduct);
    const float stored=store(spread);
    return {store(spread*wide(offset.x)+wide(reference.x)),
        store(wide(stored)*wide(offset.y)+wide(reference.y)),
        store(wide(stored)*wide(offset.z)+wide(reference.z))};
}

// ELF 001D77B6..001D77F8: the products stay live until the target stores.
inline float projectedTarget(float distance, float axis, float origin)
{ return store(wide(distance)*wide(axis)+wide(origin)); }

// X/Y compare live; Z compares a binary32 difference. All three reject unordered.
inline bool samePosition(const Vec3& a,const Vec3& b,bool reverseX=false)
{
    const Real epsilon=wide(1.1920929e-07f);
    const Real x=reverseX ? wide(b.x)-wide(a.x) : wide(a.x)-wide(b.x);
    if (isNaN(x)||bf2x87::abs(x)>epsilon) return false;
    const Real y=wide(a.y)-wide(b.y);
    if (isNaN(y)||bf2x87::abs(y)>epsilon) return false;
    const float z=store(wide(a.z)-wide(b.z));
    return !std::isnan(z)&&epsilon>=wide(std::fabs(z));
}
// The squared distance may use live differences, but scaling reloads their float copies.
inline bool normalize(Vec2& value,Real square,bool refuseZero)
{
    if (quietGreater(wide(1.1920929e-07f),bf2x87::abs(square-wide(1)))) return true;
    if (quietGreater(wide(1.4210855e-14f),wide(std::fabs(store(square))))) {
        value={0,0};return !refuseZero;
    }
    const Real inverse=wide(1)/rootFloat(square); // ELF SQRTF fallbacks 001BDA42/001BDBA3
    value={store(wide(value.x)*inverse),store(inverse*wide(value.y))};return true;
}
inline bool quadrants(float x,float z,float cameraX,float cameraZ,int* result)
{
    const Real dx=wide(x)-wide(cameraX),dz=wide(z)-wide(cameraZ);
    Vec2 value={store(dx),store(dz)};
    if (!normalize(value,dx*dx+dz*dz,true)) return false;
    const Real a=wide(value.x)*wide(.70710677f)+wide(value.y)*wide(.70710677f);
    const Real b=wide(value.y)*-wide(.70710677f)+wide(value.x)*wide(.70710677f);
    result[0]=!quietGreater(wide(0),a) ? !quietGreater(wide(0),b)
        : quietGreater(wide(0),b)+2;
    const Real c=wide(value.x)*wide(0)+wide(value.y)*wide(1);
    const Real d=wide(value.y)*wide(0)+wide(value.x)*wide(1);
    result[1]=!quietGreater(wide(0),c) ? quietGreater(wide(0),d)*3+4
        : quietGreater(wide(0),d)+5;
    return true;
}
inline bool focus(const Vec2& value,const Vec2& direction)
{
    return quietGreater(wide(value.y)*wide(direction.y)+wide(value.x)*wide(direction.x),wide(.9848f));
}
}}}}
#endif
