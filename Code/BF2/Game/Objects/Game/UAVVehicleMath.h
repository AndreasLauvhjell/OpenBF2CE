// UAV turn-rate expressions from the client and dedicated images.
#ifndef GAME_OBJECTS_GAME_UAVVEHICLEMATH_H
#define GAME_OBJECTS_GAME_UAVVEHICLEMATH_H

#include "../../../Platform/X87Compat.h"
#if !defined(_MSC_VER)
#include "../../../Platform/X87Transcendental.h"
#endif
#include <cmath>

#if defined(_MSC_VER) && defined(_M_IX86)
extern "C" double __cdecl _CIasin(); // CRT intrinsic: operand and result on the x87 stack.
#endif

namespace dice { namespace hfe { namespace world { namespace uavmath {

// BF2.exe 0x973E98; dedicated PE 0x82FE98; ELF 0x08896068: float 0x42652EE0.
const float kRadiansToDegrees = 57.2957763671875f;
// BF2.exe 0x8EA7BC; dedicated PE 0x7CE454: float 0xBF06BCA2, not a division by -1.9f.
const float kTurnRateReciprocal = -0.52631580829620361328125f;
// ELF 0x088A3144: float 0xBFF33333.
const float kTurnRateDivisor = -1.89999997615814208984375f;

// The argument has already been clamped to [-1, 1] and stored as binary32.
// BF2.exe 0x5C5EC8 calls 0x83DA00 -> [0x87F570], MSVCR71!_CIasin; dedicated PE
// 0x564AB8 calls 0x756AB0 -> [0x783498], the same import. Both retain its st0 result,
// multiply by the two floats in order, then store once (0x5C5EDC / 0x564ACC).
inline float turnRatePE(float bankArgument)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    float result;
    __asm {
        fld bankArgument
        call _CIasin
        fmul kRadiansToDegrees
        fmul kTurnRateReciprocal
        fstp result
    }
    return result;
#elif defined(_MSC_VER)
    const bf2x87::Operand radians = std::asin(bf2x87::wideExact(bankArgument));
    return bf2x87::store(bf2x87::mul(
        bf2x87::mul(radians, bf2x87::wide(kRadiansToDegrees)),
        bf2x87::wide(kTurnRateReciprocal)));
#else
    // [CHOSEN, not recovered] Fixed arc-sine value policy for native clients
    // without MSVCR71. Its identity is unverified; no host libm participates.
    using namespace bf2x87::transcendental;
    const Ext value=evaluate(Op::Asinf,{fromFloat(bankArgument),{}}).value;
#if defined(BF2X87_SOFT_EXTENDED)
    const bf2x87::Operand radians=bf2x87::Real::fromBinary80(value.sig,value.se);
#elif defined(BF2X87_CLIENT_FLOAT)
    const bf2x87::Operand radians=toDouble(value);
#else
    // Load ST0's binary80 bits exactly, without an intervening numeric cast.
    unsigned char bytes[sizeof(bf2x87::Operand)]={};
    std::memcpy(bytes,&value.sig,8);std::memcpy(bytes+8,&value.se,2);
    bf2x87::Operand radians;std::memcpy(&radians,bytes,sizeof(radians));
#endif
    // PE 005C5ED0/005C5ED6: multiply at the caller's precision, then FSTPS.
    return bf2x87::store(bf2x87::mul(
        bf2x87::mul(radians, bf2x87::wide(kRadiansToDegrees)),
        bf2x87::wide(kTurnRateReciprocal)));
#endif
}

// [PLATFORM] ELF 0x081CD531 calls asinf@plt after its argument's float store; 0x081CD536
// multiplies its result by float 0x42652EE0, 0x081CD54B divides by float 0xBFF33333, and
// 0x081CD551 is the only result store. The dedicated ELF keeps extended arithmetic.
inline float turnRateELF(float bankArgument)
{
#if DEDICATED && !defined(_MSC_VER)
    const bf2x87::Real radians=bf2x87::libAsinf(bankArgument); // ELF calls 081CD531
#else
    const float radians = std::asin(bankArgument);
#endif
    return bf2x87::store(bf2x87::div(
        bf2x87::mul(bf2x87::wide(radians), bf2x87::wide(kRadiansToDegrees)),
        bf2x87::wide(kTurnRateDivisor)));
}

} } } } // namespace dice::hfe::world::uavmath
#endif
