// [INFERRED] Private helper placement for the recovered compressed-vector writers.
#pragma once
#include "../Math/Vec3.h"
#include "../Platform/X87Compat.h"

#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace io { namespace vector_codec_arithmetic {
using namespace bf2x87;
struct Values { float inverse;Vec3 delta;Real length; };

// Retains unrounded differences for the selector norm and float copies for payloads.
inline Values values(const Vec3& value,const Vec3& reference,float scale)
{
    Values result;
    result.inverse=store(div(wide(1),wide(scale))); // ELF 08432A67 / 08432F97 / 084334C9
    const Real x=sub(wide(value.x),wide(reference.x)),y=sub(wide(value.y),wide(reference.y));
    const Real z=sub(wide(value.z),wide(reference.z));
    result.delta.x=store(x);const Real xx=mul(x,x);
    result.delta.y=store(y);const Real yy=mul(y,y);
    result.delta.z=store(z);const Real zz=mul(z,z);
    result.length=rootFloat(add(add(yy,xx),zz)); // ELF SQRTF 08432D25 / 08433255 / 08433815
    return result;
}

// Quantization reloads the float differences, spills each scaled lane, then uses CVTTSS2SI.
inline std::int32_t component(float delta,float inverse)
{
    return toIntTruncate(wide(store(mul(wide(delta),wide(inverse))))); // ELF 08432B60 / 08433090 / 0843357B
}
}}}}
#endif
