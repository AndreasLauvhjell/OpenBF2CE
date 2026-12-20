// [TEMP] [CHOSEN, not recovered] Include the production TU to retain the hook's
// anonymous namespace. No engine lifecycle is run; dead stripping removes it.
#include "../BF2/Game/Main/BF2Engine.cpp"
#include "punkbuster_hook_seam.h"

extern "C" bool bf2TestHandleCommandHookPB(const char* command, int length)
{
    return HandleCommandHookPB(command, length);
}

// Only model the unrelated static-initializer dependencies brought by the TU.
namespace dice { namespace hfe {
float* Vars::getFloat(const char*, float value) { static float storage = value; return &storage; }
#if !DEDICATED && (defined(_WIN32) || defined(__APPLE__) || defined(BF2_LINUX_CLIENT))
namespace inputscript { void setScriptQuery(ScriptQueryFn) {} }
#endif
namespace world {
ObjectManager* objectManager = nullptr;
PlayerManager* playerManager = nullptr;
IObject* getRootParent(const IObject*) { std::abort(); }
}
} }
