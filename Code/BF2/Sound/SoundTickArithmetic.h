// Native dedicated widths for engine and soldier sound evaluators.
// [CHOSEN, not recovered] Helper factoring; the cited ELF determines the operations.
#ifndef BF2_SOUND_SOUNDTICKARITHMETIC_H
#define BF2_SOUND_SOUNDTICKARITHMETIC_H
#include "../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../Platform/X87Compat.h"
#include "../Platform/ObjectTickLibrary.h"
#include "../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace sound_tick_arithmetic {
using namespace bf2x87;
inline Real clamp(Real v,float low,float high)
{ if(greater(wide(low),v))return wide(low);return greater(v,wide(high))?wide(high):v; }
// ELF 083F1B7E..083F1BDD: the first evaluator uses the live load;
// the second reloads the stored load.
inline void load(float& value,float& first,float& second,bool on,float input)
{
    const Real target=mul(wide(on?1:0),wide(input));
    const Real delta=clamp(sub(target,wide(value)),-.2f,.2f);
    const Real live=add(wide(value),delta);value=store(live);
    first=store(clamp(sub(wide(1),live),0,1));second=store(clamp(wide(value),0,1));
}
// ELF 083F1BFA..083F1C12 / 083F1C9C..083F1CAE.
inline float audioValue(float rpm) { return store(clamp(div(wide(rpm),wide(1.1f)),0,1)); }
inline float legacyValue(float rpm) { return std::fabs(store(div(wide(rpm),wide(1.2f)))); }
// ELF 083F2122..083F217E; a sqrtf fallback spills the amount at 083F2333.
struct Noise { Real lower,span,upper; };
inline Noise noise(float rpm,float wheel,float material,const Vec3& speed)
{
    Real amount=mul(mul(wide(wheel),mul(wide(.1f),wide(material))),div(wide(6.5f),add(mul(wide(rpm),wide(5)),wide(1))));
    const Real squared=add(add(mul(wide(speed.x),wide(speed.x)),mul(wide(speed.y),wide(speed.y))),mul(wide(speed.z),wide(speed.z)));
    const Real length=rootFloat(squared);
    if(isNaN(length))amount=wide(store(amount));
    const Real lower=mul(amount,wide(-.30000001f));
    const Real upper=sub(add(mul(div(length,wide(tickrate::ticksPerSecondF())),wide(23)),wide(2)),wide(0));
    return {lower,sub(amount,lower),upper};
}
// ELF 083F223C..083F2249 / 083F22E3..083F22F4: draw*unit first.
inline float noiseValue(const Noise& n,float draw)
{ return store(add(mul(mul(wide(draw),wide(5.9604645e-08f)),n.span),n.lower)); }
inline int noiseCountdown(const Noise& n,float draw)
{ return toIntTruncate(wide(store(add(mul(mul(wide(draw),wide(5.9604645e-08f)),n.upper),wide(0))))); }
// ELF 083F2397..083F23BE: division by five, no intervening float store.
inline float swayTime(int gear,float first,float last)
{ return store(add(mul(div(wide(static_cast<float>(gear-1)),wide(5)),sub(wide(last),wide(first))),wide(first))); }
// ELF 083F23F2..083F2408 / 083F2454..083F2463.
inline float amplitude(int gear,int old,bool on,float time,float first,float last)
{
    const Real live=mul(add(mul(sub(wide(last),wide(first)),wide(static_cast<float>(gear))),wide(first)),wide(time));
    const float stored=store(live);
    if(old>gear)return store(mul(live,wide(.5f)));
    return on?stored:store(mul(wide(0),wide(stored)));
}
// ELF 083F2429..083F2441. fmodf's binary32-input remainder is exact;
// retain the following product and interpolated frequency until the sine argument store.
inline float phase(Real remainder,int gear,float first,float last)
{ return store(mul(mul(wide(remainder),wide(.85000002f)),add(mul(sub(wide(last),wide(first)),wide(static_cast<float>(gear))),wide(first)))); }
// ELF 083F32FF..083F3322 / 083F3390..083F33A8.
inline float speed(const Vec3& v)
{ return store(rootFloat(add(add(mul(wide(v.x),wide(v.x)),mul(wide(v.y),wide(v.y))),mul(wide(v.z),wide(v.z))))); }
inline bool phase(float length,float time) { return greater(mul(wide(.5f),wide(length)),wide(time)); }
// ELF 083F32A2..083F32A6 / 083F33BA..083F33BE: the two unordered arms differ.
inline bool startWind(float obstruction) { return FLT_EPSILON>=obstruction; }
inline bool movementArm(float speed) { return !(.1f>speed); }
} } }
#endif
#endif
