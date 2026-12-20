// [INFERRED] Grouping of the aiming wrappers' inline transform and prediction expressions.
#pragma once
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Mat4.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace wrapper_arithmetic {
using namespace bf2x87;
// ELF 001FA671..001FA6E5: all three rows stay live through translation, then store.
inline Vec3 worldPoint(const Mat4& t,const Vec3& local)
{
    return {store(((wide(t.m[0])*wide(local.x)+wide(t.m[4])*wide(local.y))+wide(t.m[8])*wide(local.z))+wide(t.m[12])),
            store(((wide(t.m[1])*wide(local.x)+wide(t.m[5])*wide(local.y))+wide(t.m[9])*wide(local.z))+wide(t.m[13])),
            store(((wide(t.m[6])*wide(local.y)+wide(t.m[2])*wide(local.x))+wide(t.m[10])*wide(local.z))+wide(t.m[14]))};
}
// ELF 001F922A..001F92A2 / 001F9A06..001F9A6C / 001F9ACA..001F9B35.
// The last expansion adds the vertical aim offset before its Y store.
inline Vec3 aimPoint(const Mat4& t,const Vec3& l,bool addOffset=false,float offset=0)
{
    const Real x=((wide(t.m[4])*wide(l.y)+wide(t.m[0])*wide(l.x))+wide(t.m[8])*wide(l.z))+wide(t.m[12]);
    Real y=(wide(t.m[9])*wide(l.z)+(wide(t.m[5])*wide(l.y)+wide(t.m[1])*wide(l.x)))+wide(t.m[13]);
    const Real z=(wide(l.z)*wide(t.m[10])+(wide(l.y)*wide(t.m[6])+wide(l.x)*wide(t.m[2])))+wide(t.m[14]);
    if (addOffset) y+=wide(offset);
    return {store(x),store(y),store(z)};
}
// ELF 001F92D2..001F93AA: Y reloads its float difference for the squared sum; X/Z stay live.
inline Vec3 aimDirection(const Vec3& point,const Vec3& position,float& dy)
{
    const Real x=wide(point.x)-wide(position.x),z=wide(point.z)-wide(position.z);
    dy=store(wide(point.y)-wide(position.y));
    Vec3 result={store(x),dy,store(z)};
    const Real length=rootFloat((x*x+wide(dy)*wide(dy))+z*z); // ELF SQRTF fallback 001F9BED
    if (length==wide(0)) return result;
    const Real inverse=wide(1)/length;
    result.x=store(wide(result.x)*inverse);
    const Real y=wide(result.y)*inverse,zValue=inverse*wide(result.z);
    result.y=store(y);result.z=store(zValue);return result;
}
// ELF 001F9613..001F965F: a stored float lead, live products and additions, final float lanes.
inline Vec3 aimLead(const Vec3& point,const Vec3& velocity,float lead)
{
    return {store(wide(velocity.x)*wide(lead)+wide(point.x)),
            store(wide(lead)*wide(velocity.y)+wide(point.y)),
            store(wide(lead)*wide(velocity.z)+wide(point.z))};
}
// ELF 001FA8EE..001FA917 / 001FA9E3..001FAA0C / 001FAA89..001FAAB2.
inline Real magnitude(const Vec3& v)
{ return rootFloat((wide(v.x)*wide(v.x)+wide(v.y)*wide(v.y))+wide(v.z)*wide(v.z)); }
// ELF 001FAA44..001FAA87: differences remain live through the squared sum and root.
inline Real closing(const Vec3& projectile,const Vec3& target)
{
    const Real x=wide(projectile.x)-wide(target.x),y=wide(projectile.y)-wide(target.y),
               z=wide(projectile.z)-wide(target.z);
    return rootFloat((y*y+x*x)+z*z);
}
// ELF 001FAACE..001FAB00: the prediction products store only after adding the relative position.
inline void lead(Vec3& relative,const Vec3& velocity,Real flight)
{
    const Real x=wide(velocity.x)*flight+wide(relative.x),z=flight*wide(velocity.z)+wide(relative.z),
               y=wide(0)+wide(relative.y);
    relative={store(x),store(y),store(z)};
}
// ELF 001FA73A..001FA83E / 001FABB2..001FACAF: live differences drive both tests and root;
// scaling consumes their stored float copies. Only the squared zero test reads a float copy.
inline Vec3 direction(const Vec3& point,const Vec3& position)
{
    const Real x=wide(point.x)-wide(position.x),y=wide(point.y)-wide(position.y),z=wide(point.z)-wide(position.z);
    Vec3 result={store(x),store(y),store(z)};
    const Real square=(x*x+y*y)+z*z;
    if (wide(1.1920929e-7f)>bf2x87::abs(square-wide(1))) return result;
    if (1.1920929e-7f>std::fabs(store(square))) return {0,0,0};
    const Real inverse=wide(1)/rootFloat(square); // ELF SQRTF fallbacks 001FA848 / 001FACB9
    result.x=store(wide(result.x)*inverse);
    const Real ry=wide(result.y)*inverse,rz=inverse*wide(result.z);
    result.y=store(ry);result.z=store(rz);return result;
}
}}}}
#endif
