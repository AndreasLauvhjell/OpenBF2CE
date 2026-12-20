// [INFERRED] Dedicated ELF ragdoll-constraint arithmetic shared by the local solvers.
#pragma once
#include "../../Physics/DragArithmetic.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace constraint_arithmetic {
using namespace bf2x87;
using hfe::Vec3;
using Vector=hfe::world::drag_arithmetic::Vector;
struct Pair { Vec3 delta; Real length; };
// ELF 08343B90..08343BD3 and 08343DB0..08343DF3: differences spill for displacement,
// but their live registers supply the length.
inline Real rootAcross(Real sq,Real* first=nullptr,Real* second=nullptr,Real* third=nullptr)
{
    Real result=squareRoot(sq);
    if (isNaN(result)) {
        if (first) *first=wide(store(*first));
        if (second) *second=wide(store(*second));
        if (third) *third=wide(store(*third));
        result=wide(std::sqrt(store(sq)));
    }
    return result;
}
inline Pair pair(const Vec3& a,const Vec3& b,Real* first=nullptr,Real* second=nullptr,Real* third=nullptr,bool zFirst=false)
{
    const Vector v{sub(wide(b.x),wide(a.x)),sub(wide(b.y),wide(a.y)),sub(wide(b.z),wide(a.z))};
    const Real xy=add(mul(v.y,v.y),mul(v.x,v.x));
    const Real sq=zFirst ? add(mul(v.z,v.z),xy) : add(xy,mul(v.z,v.z));
    return {{store(v.x),store(v.y),store(v.z)},rootAcross(sq,first,second,third)};
}
// ELF 08344F63..08344FE0: the two intermediate vector stores do not round the
// registers used by the next operation or the length calculation.
inline Pair dihedral(const Vec3& a,const Vec3& b,const Vec3& c,const Vec3& d)
{
    const Vector v{sub(add(sub(wide(d.x),wide(c.x)),wide(b.x)),wide(a.x)),
        sub(add(sub(wide(d.y),wide(c.y)),wide(b.y)),wide(a.y)),
        sub(add(sub(wide(d.z),wide(c.z)),wide(b.z)),wide(a.z))};
    return {{store(v.x),store(v.y),store(v.z)},rootAcross(add(mul(v.z,v.z),add(mul(v.y,v.y),mul(v.x,v.x))))};
}
// ELF 08343BF0..08343C15 and 08343E1E..08343E3F: no reciprocal/factor spills.
inline Real factor(Real length,float target,Real inverseA,Real inverseB)
{ return div(sub(length,wide(target)),mul(add(inverseA,inverseB),length)); }
// ELF 08343C23..08343CD2 and 08343E4D..08343EF3: X remains live through the
// position addition; Y/Z correction products spill before that operation.
inline void move(Vec3& p,const Vec3& delta,Real factor,Real inverse,bool subtract)
{
    const Real x=mul(mul(wide(delta.x),factor),inverse);
    const float y=store(mul(mul(wide(delta.y),factor),inverse));
    const float z=store(mul(inverse,subtract ? mul(factor,wide(delta.z)) : mul(wide(delta.z),factor)));
    if (subtract) p={store(sub(wide(p.x),x)),store(sub(wide(p.y),wide(y))),store(sub(wide(p.z),wide(z)))};
    else p={store(add(x,wide(p.x))),store(add(wide(y),wide(p.y))),store(add(wide(z),wide(p.z)))};
}
// ELF 08344A96 / 08344B0A / 08344C8F: only the thigh normalization stores
// its near-unit difference before comparing it. All scale arms reload vector fields.
inline Vec3 normalised(const Vector& v,bool storedTest,bool zFirst=true)
{
    const Real epsilon=wide(0.00000011920929f);
    const Real xy=add(mul(v.y,v.y),mul(v.x,v.x));
    const Real sq=zFirst ? add(mul(v.z,v.z),xy) : add(xy,mul(v.z,v.z));
    const Vec3 saved{store(v.x),store(v.y),store(v.z)};
    Real difference=bf2x87::abs(sub(sq,wide(1)));
    if (storedTest) difference=wide(store(difference));
    if (greater(epsilon,difference)) return saved;
    if (greater(epsilon,bf2x87::abs(sq))) return {0,0,0};
    const Real inverse=div(wide(1),rootAcross(sq));
    return {store(mul(wide(saved.x),inverse)),store(mul(wide(saved.y),inverse)),
        store(mul(inverse,wide(saved.z)))};
}
// ELF 08344BC6..08344C10 / 08344D14..08344D64: only the first X update
// consumes an unspilled correction; the second endpoint reloads all three fields.
inline void legMove(Vec3& first,Vec3& second,const Vec3& axis,Real factor,bool subtractFirst)
{
    const Real x=mul(wide(axis.x),factor);
    const Vec3 saved{store(x),store(mul(wide(axis.y),factor)),store(mul(wide(axis.z),factor))};
    if (subtractFirst) {
        first={store(sub(wide(first.x),x)),store(sub(wide(first.y),wide(saved.y))),store(sub(wide(first.z),wide(saved.z)))};
        second={store(add(wide(saved.x),wide(second.x))),store(add(wide(saved.y),wide(second.y))),store(add(wide(saved.z),wide(second.z)))};
    } else {
        first={store(add(x,wide(first.x))),store(add(wide(saved.y),wide(first.y))),store(add(wide(saved.z),wide(first.z)))};
        second={store(sub(wide(second.x),wide(saved.x))),store(sub(wide(second.y),wide(saved.y))),store(sub(wide(second.z),wide(saved.z)))};
    }
}
inline void addStored(Vec3& p,const Vec3& correction,bool subtract)
{
    if (subtract) p={store(sub(wide(p.x),wide(correction.x))),store(sub(wide(p.y),wide(correction.y))),store(sub(wide(p.z),wide(correction.z)))};
    else p={store(add(wide(correction.x),wide(p.x))),store(add(wide(correction.y),wide(p.y))),store(add(wide(correction.z),wide(p.z)))};
}
// ELF 08342357..08342422: the first endpoint's X retains both half factors
// and the penetration live; the remaining endpoint updates reload the correction.
inline void capsuleMove(Vec3& a,Vec3& b,Vec3& c,Vec3& d,const Vec3& normal,float depth)
{
    const Real penetration=-wide(depth),half=wide(0.5f);
    const Real x=mul(mul(mul(wide(normal.x),half),penetration),half);
    const Vec3 saved{store(x),store(mul(mul(mul(wide(normal.y),half),penetration),half)),
        store(mul(half,mul(penetration,mul(wide(normal.z),half))))};
    a={store(add(x,wide(a.x))),store(add(wide(saved.y),wide(a.y))),store(add(wide(saved.z),wide(a.z)))};
    addStored(b,saved,false); addStored(c,saved,true); addStored(d,saved,true);
}
struct Motion { Vec3 start,direction,normal,sweep,end; };
// ELF 08342E50..08343158 / 083434B0..0834379B. The degenerate start's Y
// remains live for its first direction store, then normalization reloads the start.
inline Motion motion(const Vec3& old,const Vec3& end,float radius,bool land)
{
    Motion result;
    result.start=old;
    const Vector raw{sub(wide(end.x),wide(old.x)),sub(wide(end.y),wide(old.y)),sub(wide(end.z),wide(old.z))};
    result.direction={store(raw.x),store(raw.y),store(raw.z)};
    const Real sq=add(mul(raw.z,raw.z),add(mul(raw.y,raw.y),mul(raw.x,raw.x)));
    if (greaterEqual(wide(0.00000011920929f),sq)) {
        const Real y=add(mul(wide(radius),wide(0.5f)),wide(end.y));
        result.start={end.x,store(y),end.z};
        result.direction={store(sub(wide(end.x),wide(end.x))),store(sub(wide(end.y),y)),store(sub(wide(end.z),wide(end.z)))};
    }
    const Vector delta{sub(wide(end.x),wide(result.start.x)),sub(wide(end.y),wide(result.start.y)),sub(wide(end.z),wide(result.start.z))};
    // ELF 08342FE8..08343016 overwrites the first direction with the reload.
    result.direction={store(delta.x),store(delta.y),store(delta.z)};
    result.normal=normalised(delta,true,land);
    const Vector extension{mul(wide(radius),wide(result.normal.x)),mul(wide(radius),wide(result.normal.y)),mul(wide(radius),wide(result.normal.z))};
    if (!land) result.sweep={store(add(wide(result.direction.x),extension.x)),store(add(wide(result.direction.y),extension.y)),store(add(wide(result.direction.z),extension.z))};
    result.end={store(add(extension.x,wide(end.x))),store(add(extension.y,wide(end.y))),store(add(wide(end.z),extension.z))};
    return result;
}
// ELF 0834327D..0834335D / 08343946..08343A09: the intermediate hit position
// and radius products remain live through the final subtraction.
inline Vec3 collisionPosition(const Vec3& end,const Vec3& normal,float along,float radius,const Vec3& direction)
{
    return {store(sub(sub(wide(end.x),mul(wide(normal.x),wide(along))),mul(wide(radius),wide(direction.x)))),
        store(sub(sub(wide(end.y),mul(wide(normal.y),wide(along))),mul(wide(radius),wide(direction.y)))),
        store(sub(sub(wide(end.z),mul(wide(along),wide(normal.z))),mul(wide(radius),wide(direction.z))))};
}
inline Real dot(const Vec3& normal,const Vec3& direction)
{ return add(add(mul(wide(normal.y),wide(direction.y)),mul(wide(normal.x),wide(direction.x))),mul(wide(normal.z),wide(direction.z))); }
// ELF 0834389E..0834392E: preserve the X/Z zero operations, and the Y/Z
// displacement stores before the position additions.
inline void waterMove(Vec3& p,float water)
{
    const Real x=mul(sub(wide(p.x),wide(p.x)),wide(0.01f));
    const float y=store(mul(sub(wide(water),wide(p.y)),wide(0.01f)));
    const float z=store(mul(sub(wide(p.z),wide(p.z)),wide(0.01f)));
    p={store(add(x,wide(p.x))),store(add(wide(y),wide(p.y))),store(add(wide(z),wide(p.z)))};
}
} } }
#endif
