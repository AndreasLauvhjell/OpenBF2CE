// [INFERRED] Private helper placement for the recovered quaternion codecs.
#pragma once
#include "../Math/Quat.h"
#include "../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace io { namespace quaternion_codec_arithmetic {
using namespace bf2x87;

// Forces the FLD/FSTPS pair even when a raw component needs no arithmetic.
inline float load(float value)
{
#if defined(BF2X87_SOFT_EXTENDED)
    return store(wideQuiet(value));
#else
    volatile Real loaded=wideQuiet(value);
    return store(loaded);
#endif
}

// Normalizes W, X, Y, Z with a live length; an unordered length takes division.
inline void normalize(Quat& value,bool writer)
{
    const Real x=wide(value.x),y=wide(value.y),z=wide(value.z),w=wide(value.w);
    const Real xx=mul(x,x),yy=mul(y,y),zz=mul(z,z),ww=mul(w,w);
    // ELF 0843164F..08431655 and 08431F0B..08431F19 have different associations.
    const Real squared=writer ? add(add(yy,add(xx,ww)),zz) : add(add(add(ww,xx),yy),zz);
    const Real length=rootFloat(squared); // ELF SQRTF 08431A15 / 08431F79
    if (!less(length,wide(1.1920928955078125e-7f))) // exact 2^-23, binary32 0x34000000
    {
        value.w=store(div(w,length));value.x=store(div(x,length));
        value.y=store(div(y,length));value.z=store(div(z,length));
    }
    else value=Quat{0,0,0,1};
}

// ELF 084316A5..0843171B and the three repetitions: live remap/clamp,
// exact unsigned mask load, truncating FISTPLL, then only its low word.
inline std::uint32_t encode(float value,int bits)
{
    Real unit=mul(add(wide(value),wide(1)),wide(0.5f));
    if (greater(wide(0),unit)) unit=wide(0);
    else if (greater(unit,wide(1))) unit=wide(1);
    const std::uint32_t mask=(1U<<(unsigned(bits)&31))-1U;
    return static_cast<std::uint32_t>(toInt64Truncate(mul(unit,wide(mask))));
}

// ELF 08431DC2..08431DDE and its repetitions: only the quotient spills.
inline float decode(std::uint32_t value,int bits)
{
    const std::uint32_t mask=(1U<<(unsigned(bits)&31))-1U;
    const float fraction=store(div(wide(value),wide(mask)));
    return store(sub(add(wide(fraction),wide(fraction)),wide(1)));
}
}}}}
#endif
