// [INFERRED] Shared placement for native dedicated control-object expressions.
#pragma once
#include "DragArithmetic.h"
#include "../Platform/X87Compat.h"
#include "../Math/Mat4.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace player_control_motion_arithmetic {
using namespace bf2x87;
// ELF 0819B76D..0819B7ED / 0819B802..0819B8A3: Y/X products add first.
inline Vec3 local(const Mat4& m,const Vec3& v,bool acceleration=false)
{
    const Real xy=add(mul(wide(v.y),wide(m.m[1])),mul(wide(v.x),wide(m.m[0])));
    const Real z=mul(wide(v.z),wide(m.m[2]));
    return {store(acceleration ? add(z,xy) : add(xy,z)),
        store(add(mul(wide(v.z),wide(m.m[6])),add(mul(wide(v.y),wide(m.m[5])),mul(wide(v.x),wide(m.m[4]))))),
        store(add(mul(wide(v.z),wide(m.m[10])),add(mul(wide(v.y),wide(m.m[9])),mul(wide(v.x),wide(m.m[8])))))};
}
inline Real unit(Real value)
{
    if (greater(wide(-1),value)) return wide(-1);
    return greater(value,wide(1)) ? wide(1) : value;
}
// ELF 0819B928..0819B965 / 0819BC78..0819BCA4: no intermediate spills.
inline float regulate(float acceleration,float accelerationScale,float speed,float scale,Real gravity=wide(0))
{ return store(unit(mul(add(mul(sub(wide(acceleration),gravity),wide(accelerationScale)),wide(speed)),wide(scale)))); }
// ELF 0819BBDF..0819BC1A: COSF arguments narrow after multiply/divide.
inline float angle(float degrees)
{ return bf2x87::libCosfStored(store(div(mul(wide(degrees),wide(6.2831855f)),wide(360)))); } // ELF calls 0819BBF4 / 0819BC1A
// ELF 0819BCC1..0819BCE8: both differences and the ratio remain live.
inline float fade(float up,float none,float maximum,float correction)
{ return store(mul(div(sub(wide(up),wide(none)),sub(wide(maximum),wide(none))),wide(correction))); }
// ELF 0819C79A..0819C7F9 / 0819CA27..0819CA79: live differences, Y/X sum before Z.
inline Real distanceSquared(const Vec3& a,const Vec3& b)
{
    const Real x=sub(wide(b.x),wide(a.x)),y=sub(wide(b.y),wide(a.y)),z=sub(wide(b.z),wide(a.z));
    return add(mul(z,z),add(mul(y,y),mul(x,x)));
}
} } } }
#endif
