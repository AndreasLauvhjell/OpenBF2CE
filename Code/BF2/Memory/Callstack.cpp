// Call-stack capture for the allocation records. Compiled out in the shipped configuration: the
// capture reports zero frames and nothing ever activates it. The lock is constructed and destroyed
// with the DLL but never taken.
//
// Names follow the symbolized Linux ELF. Placement [INFERRED].

#include "MemoryInternal.h"

namespace dice {
namespace hfe {
namespace memory {

namespace {

bool s_callstackActive;
Mutex s_callstackLock;

} // namespace

// ELF 0x0804FE60 / PE 0x10001670.
bool CallStack::isInitialized()
{
    return s_callstackActive;
}

// ELF 0x0804FE70 / PE 0x10001680.
void CallStack::init()
{
}

// ELF 0x0804FE80 / PE 0x10001690.
void CallStack::finish()
{
}

// ELF 0x0804FE90 / PE 0x100016A0. Returns the number of frames stored.
int CallStack::build(unsigned int* frames, int maxFrames, int skipFrames)
{
    (void)frames;
    (void)maxFrames;
    (void)skipFrames;
    return 0;
}

// PE 0x100016B0 / ELF 0x0804FEA0. Compiled-out module enumeration; no argument reads.
// [INFERRED] int count return and staticness; the ELF symbol supplies the parameters.
int CallStack::getLoadedModules(ModuleInfo*, int)
{
    return 0;
}

} // namespace memory
} // namespace hfe
} // namespace dice
