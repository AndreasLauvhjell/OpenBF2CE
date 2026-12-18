// [TEMP] [CHOSEN, not recovered] Dedicated console fixture entry; no game startup.
#include "../BF2/Game/Main/Game.h"
#include <console_game_probe.h>
#include "console_tool_bindings_runtime.h"
static unsigned checks;
static void check(bool value, const char* message)
{
    ++checks;
    if (!value) { std::fprintf(stderr, "FAIL %s\n", message); std::_Exit(2); }
}
int main()
{
    console_tool_bindings::run(check);
    std::printf("tool console bindings: %u checks passed\n", checks);
    return 0;
}
