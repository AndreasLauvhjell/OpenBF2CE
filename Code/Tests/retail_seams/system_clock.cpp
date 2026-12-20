// [TEMP] [CHOSEN, not recovered] Compile the production clock body with a deterministic OS input.
// As with normal_random.cpp, including the TU gives access to its private state.
// No clock arithmetic or production method is replaced.
#include <sys/time.h>
namespace {
unsigned long long replayTicks;
void (*clockRead)();
int replayGettimeofday(timeval* value, void*)
{
    if(clockRead)clockRead();
    value->tv_sec = replayTicks / 1000000;
    value->tv_usec = replayTicks % 1000000;
    return 0;
}
}
#define gettimeofday replayGettimeofday
#include "../../BF2/Core/System.cpp"
#undef gettimeofday
#include "system_clock.h"
namespace retail_seam {
void setSystemClock(unsigned long long ticks, unsigned long long frequency, void (*onRead)())
{
    replayTicks = ticks;
    clockRead = onRead;
    dice::hfe::g_startTime = 0;
    dice::hfe::g_frequency = frequency;
}
}
