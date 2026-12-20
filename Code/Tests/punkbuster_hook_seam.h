// [TEMP] [CHOSEN, not recovered] Retail replay access to the engine's TU-local hook.
// Compile punkbuster_hook_seam.cpp into the check with DEDICATED=0 or 1 and dead stripping.
// The check supplies PbServerTrapConsole and (for DEDICATED=0) PbClientTrapConsole.
#ifndef BF2_TEST_PUNKBUSTER_HOOK_SEAM_H
#define BF2_TEST_PUNKBUSTER_HOOK_SEAM_H
extern "C" bool bf2TestHandleCommandHookPB(const char* command, int length);
#endif
