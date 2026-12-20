// [INFERRED] Private helper placement for the recovered animation sampling bodies.
#pragma once
#include "../../Math/Vec3.h"
#include "../../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace anim { namespace sample_arithmetic {
using namespace bf2x87;
inline float load(float value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return store(wideQuiet(value));
#else
    volatile Real loaded=wideQuiet(value);
    return store(loaded);
#endif
}
inline void frames(float time,float inverse,int count,bool loops,float& last,
                   int& first,float& fraction,int& second)
{
    const Real input=wideQuiet(time),previous=wideQuiet(last);
    if (ordered(input,previous) && input==previous) return;
    last=load(time);
    const Real phase=mul(input,wide(inverse));
    const int span=loops?count:count-1;
    first=-1;
    // 083394CE / 0833921B: unordered phase follows the splitting path.
    if (!loops)
    {
        if (greaterEqual(phase,wide(1))) {fraction=1;first=count-2;second=count-1;}
        else if (lessEqual(phase,wide(0))) {fraction=0;first=0;second=1;}
    }
    if (first!=-1) return;
    float integral;
    Real remainder=wide(::modff(store(phase),&integral)); // ELF calls 08339846 / 083393D1
    if (less(remainder,wide(0))) remainder=add(remainder,wide(1));
    const float scaled=store(mul(remainder,wide(static_cast<float>(span))));
    fraction=load(::modff(scaled,&integral)); // ELF calls 08339875 / 08339400
    first=toIntTruncate(wide(integral));
    if (first>=count)first=0;
    second=first+1;
    if (second>=count)second=0;
}
inline bool same(const hfe::Vec3& a,const hfe::Vec3& b)
{
    const float x=store(sub(wide(a.x),wide(b.x))); // ELF 08339612
    if (!lessEqual(bf2x87::abs(wide(x)),wide(0x1p-23f)))return false;
    if (!lessEqual(bf2x87::abs(sub(wide(a.y),wide(b.y))),wide(0x1p-23f)))return false;
    return lessEqual(bf2x87::abs(sub(wide(a.z),wide(b.z))),wide(0x1p-23f));
}
inline void interpolate(hfe::Vec3& output,const hfe::Vec3& a,const hfe::Vec3& b,float fraction)
{
    // 0833968A..083396D7 / 08339362..083393BA: input copies precede
    // the live differences/products. X adds its live input; Y/Z reload the copies.
    const Real x=wide(a.x),y=wide(a.y),z=wide(a.z),weight=wide(fraction);
    output.x=store(x);output.y=store(y);output.z=store(z);
    const Real dx=sub(wide(b.x),x),dy=sub(wide(b.y),y),dz=sub(wide(b.z),z);
    (void)store(dx);(void)store(dy);(void)store(dz);
    const Real px=mul(dx,weight),py=mul(dy,weight),pz=mul(dz,weight);
    const Real rx=add(px,x);
    (void)store(px);(void)store(py);(void)store(pz);
    const Real ry=add(py,wide(output.y)),rz=add(pz,wide(output.z));
    output.x=store(rx);output.y=store(ry);output.z=store(rz);
}
inline float amplitude(float jitter,float scale) {return store(mul(wide(jitter),wide(scale)));}
inline float jitter(float position,float amplitude,int draw,bool y)
{
    const float sample=static_cast<float>(draw%256-128);
    const Real product=y?mul(wide(sample),wide(amplitude)):mul(wide(amplitude),wide(sample));
    const Real offset=y?mul(wide(0x1p-8f),product):mul(product,wide(0x1p-8f));
    if(y)(void)store(offset); // ELF 083397CB: non-popping copy before adding Y
    return store(add(offset,wide(position))); // ELF 08339781 / 083397D1
}
}}}
#endif
