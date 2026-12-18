// UAV turn-rate expressions from the client and dedicated images.
#ifndef GAME_OBJECTS_GAME_UAVVEHICLEMATH_H
#define GAME_OBJECTS_GAME_UAVVEHICLEMATH_H

#include "../../../Platform/X87Compat.h"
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
#else
    // Follow X87Compat's native numeric arms: native x87 retains the extended libm result;
    // the binary32 client carries the binary64 transcendental into its first rounded multiply,
    // and software extended uses the existing binary64 libm policy. Never call asinf here.
    // X87Compat.h records client PC24 (D3D9 flags 0x50, no FPU_PRESERVE); dedicated PE
    // startup 0x756E08 selects PC53. Native x87 operations honor the caller's control word.
#if defined(BF2X87_SOFT_EXTENDED)
    const bf2x87::Operand radians = bf2x87::wideExact(std::asin(static_cast<double>(bankArgument)));
#else
    const bf2x87::Operand radians = std::asin(bf2x87::wideExact(bankArgument));
#endif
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
    const float radians = std::asin(bankArgument);
    return bf2x87::store(bf2x87::div(
        bf2x87::mul(bf2x87::wide(radians), bf2x87::wide(kRadiansToDegrees)),
        bf2x87::wide(kTurnRateDivisor)));
}

} } } } // namespace dice::hfe::world::uavmath
#endif
