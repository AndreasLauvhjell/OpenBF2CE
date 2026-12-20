#ifndef BF2_OBJECTS_TICKCONVERSION_H
#define BF2_OBJECTS_TICKCONVERSION_H
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] tick rate instead of 30
#include "../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace world { namespace tick_conversion {
// ELF AmmoCompTemplate::setReloadTime 0x08258456..0x0825846D and
// the other cited CVTTSS2SI callers store the product before truncation.
inline int stored(float seconds)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::toIntTruncate(bf2x87::wide(bf2x87::store(
        bf2x87::mul(bf2x87::wide(seconds),bf2x87::wide(tickrate::ticksPerSecondF())))));
#else
    return static_cast<int>(seconds * tickrate::ticksPerSecondF());
#endif
}
// ELF LPFireCompTemplate::setRadioMessageDelay 0x08267046..0x0826706A
// and the other cited FISTPLL callers truncate the live product to int64,
// then store its low word. There is no intervening binary32 store.
inline int unspilled(float seconds)
{
#if DEDICATED && !defined(_MSC_VER)
    return bf2x87::lowWord(bf2x87::toInt64Truncate(
        bf2x87::mul(bf2x87::wide(seconds),bf2x87::wide(tickrate::ticksPerSecondF()))));
#else
    return static_cast<int>(seconds * tickrate::ticksPerSecondF());
#endif
}
// ELF postFire 0x0827EB07..0x0827EB70 adds low(FISTPLL(period*30*0.5))
// and low(FISTPLL(returnPeriod*30)). Both products stay live.
// PE client 0x0060A506..0x0060A55C / dedicated 0x005A8F70..0x005A8FC6
// instead subtract FISTPLL(period*-30*0.5), then FISTPL(returnPeriod*-30).
inline unsigned int recoil(float period)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<unsigned int>(bf2x87::toInt64Truncate(bf2x87::mul(
        bf2x87::mul(bf2x87::wide(period),bf2x87::wide(tickrate::ticksPerSecondF())),bf2x87::wide(0.5f))));
#elif DEDICATED
    return 0u - static_cast<unsigned int>(bf2x87::toInt64Truncate(
        bf2x87::wide((static_cast<double>(period)*-tickrate::ticksPerSecondD())*0.5)));
#else
    volatile float product = period * -tickrate::ticksPerSecondF();
    return 0u - static_cast<unsigned int>(bf2x87::toInt64Truncate(
        bf2x87::wideExact(product * 0.5f)));
#endif
}
inline unsigned int recoilReturn(float period)
{
#if DEDICATED && !defined(_MSC_VER)
    return static_cast<unsigned int>(unspilled(period));
#elif DEDICATED
    return 0u - static_cast<unsigned int>(bf2x87::toIntTruncate(
        bf2x87::wide(static_cast<double>(period)*-tickrate::ticksPerSecondD())));
#else
    volatile float product = period * -tickrate::ticksPerSecondF();
    return 0u - static_cast<unsigned int>(bf2x87::toIntTruncate(bf2x87::wideExact(product)));
#endif
}
} } } }
#endif
