// [INFERRED] Shared placement for small dedicated ELF event expressions.
#pragma once
#include "../Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace event_arithmetic {
using namespace bf2x87;
// ELF 0847E4FF..0847E513: clamp, subtract and scale without a float spill.
inline float packetAcceptance(float ratio)
{
    if (ratio > 1) ratio = 1;
    else if (ratio < 0) ratio = 0;
    return store(mul(sub(wide(1), wide(ratio)), wide(100)));
}
// ELF 081BEC00/081BEC60: FUCOMI/JA and SETBE admit unordered storage values.
inline bool emptySupply(float capacity, float speed, float current, float shared)
{
    if (capacity == -1) return false;
    const Real threshold = div(wide(speed), wide(5));
    return !quietGreater(wide(current), threshold)
        && !quietGreater(wide(shared), threshold);
}
// ELF 0833AE30..0833AE3A: the selected sum stays live across list iterations.
inline Real animationEnd(float start, float length) { return add(wide(start), wide(length)); }
// ELF 083D26B9/083D26D9: CVTTSS2SI returns integer indefinite on masked invalid.
inline std::int32_t mapSize(float size) { return toIntTruncate(wide(size)); }
// ELF 083D27A7..083D27B8: unsigned count becomes double before the live multiply.
inline double tickTime(unsigned int count, double step)
{ return storeDouble(mul(wide(static_cast<double>(count)), wide(step))); }
} } }
#endif
