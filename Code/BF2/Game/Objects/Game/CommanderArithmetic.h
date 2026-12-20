// [INFERRED] Placement of the dedicated ELF expression feeding the commander drop
// deviation's library calls.
#pragma once
#include "../../../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace commander_arithmetic {
// ELF 080C7942..080C794C: subtract and add wrap at 32 bits around IDIV.
inline int distance(int draw,int maximum,int minimum)
{
    const std::uint32_t difference=std::uint32_t(maximum)-std::uint32_t(minimum);
    int divisor;std::memcpy(&divisor,&difference,4);
    const int remainder=draw%divisor;
    const std::uint32_t sum=std::uint32_t(minimum)+std::uint32_t(remainder);
    int result;std::memcpy(&result,&sum,4);return result;
}
// ELF 080C797C..080C798E: FILD of rand() % 360, FDIV by the float 360, FMUL by
// the double 6.28, then the only store (FSTP qword) before the library calls.
inline double dropAngle(int degrees)
{
    using namespace bf2x87;
    return storeDouble(mul(div(wide(degrees), wide(360.0f)), wide(6.28)));
}
} } } }
#endif
