#pragma once
// [CHOSEN, not recovered] Waits for a moment of the clock in Core/Mt/LateStart.h: with a timer of high resolution, and the last part without sleep,
// because a frame that starts late costs frame rate. Windows 10 1803 or newer has the timer; older ones wait in steps of Sleep(1). One thread only.
#if defined(_WIN32)
#include <windows.h>
#include "../../Core/Mt/LateStart.h"

namespace dice {
namespace hfe {

inline void waitUntil(latestart::Time moment)
{
    using namespace latestart;
    const Time awake = Millisecond * 3 / 10;          // the timer wakes this much too late at worst on a quiet machine
    static const HANDLE timer = CreateWaitableTimerExW(0, 0, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, SYNCHRONIZE | TIMER_MODIFY_STATE);
    Time left = moment - now();
    if (timer && left > awake + Millisecond / 10)
    {
        LARGE_INTEGER due;
        due.QuadPart = -((left - awake) / 100);       // units of 100 ns, negative = from now
        if (SetWaitableTimer(timer, &due, 0, 0, 0, FALSE))
            WaitForSingleObject(timer, static_cast<DWORD>(left / Millisecond) + 2);
    }
    else if (!timer)
        for (; left > 2 * Millisecond; left = moment - now())
            Sleep(1);
    while (now() < moment)
        YieldProcessor();
}

} // namespace hfe
} // namespace dice
#endif
