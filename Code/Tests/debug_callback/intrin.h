// [TEMP] Observe a breakpoint without delivering a host signal.
#pragma once
#define __debugbreak debugCallbackTestBreak
void debugCallbackTestBreak();
