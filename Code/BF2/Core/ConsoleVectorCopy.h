// [INFERRED] Names and packaging for the client's inline console argument copies.
#ifndef CORE_CONSOLEVECTORCOPY_H
#define CORE_CONSOLEVECTORCOPY_H
#include "../Math/Vec3.h"
#include "../Platform/X87Compat.h"
#include <cstdint>
#include <cstring>

#if !DEDICATED
namespace dice { namespace hfe {
// Snapshot the argument before selecting a receiver. For example, BF2.exe
// 57EA6B..57EA86 loads z/y through x87 and x as bits before the lookup57EA90.
inline Vec3 copyConsoleVector(const Vec3& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand z = bf2x87::wideQuiet(value.z);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
    std::uint32_t x;
    std::memcpy(&x, &value.x, sizeof(x));
    Vec3 result;
    std::memcpy(&result.x, &x, sizeof(x));
    result.y = bf2x87::store(y);
    result.z = bf2x87::store(z);
    return result;
}

// The two-word form has the same integer-x/x87-y split.
inline Vec2 copyConsoleVector(const Vec2& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
    std::uint32_t x;
    std::memcpy(&x, &value.x, sizeof(x));
    Vec2 result;
    std::memcpy(&result.x, &x, sizeof(x));
    result.y = bf2x87::store(y);
    return result;
}

// Value setters' executors load x/y through x87 and copy z as an integer.
// BF2.exe 50FE06..50FE27 and 51199B..5119BC, before selecting the receiver.
inline Vec3 copyConsoleValueVector(const Vec3& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand x = bf2x87::wideQuiet(value.x);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
    std::uint32_t z;
    std::memcpy(&z, &value.z, sizeof(z));
    Vec3 result;
    result.x = bf2x87::store(x);
    std::memcpy(&result.z, &z, sizeof(z));
    result.y = bf2x87::store(y);
    return result;
}

// Hidden-result getters load z/y/x before storing any result component.
inline Vec3 loadConsoleVector(const Vec3& value)
{
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand z = bf2x87::wideQuiet(value.z);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand y = bf2x87::wideQuiet(value.y);
#if defined(BF2X87_NATIVE_EXTENDED)
    volatile
#endif
    const bf2x87::Operand x = bf2x87::wideQuiet(value.x);
    Vec3 result;
    result.x = bf2x87::store(x);
    result.y = bf2x87::store(y);
    result.z = bf2x87::store(z);
    return result;
}
} }
#endif
#endif
