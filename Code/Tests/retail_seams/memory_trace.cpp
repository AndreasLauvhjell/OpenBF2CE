// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "memory_image.h"
#define dice retail_memory_image_dice
#include "../../BF2/Memory/MemoryTrace.cpp"
#undef dice
#include "memory_trace.h"

namespace retail_seam {
memory_image::ThreadId memoryTraceThreadId() { return ::get_current_thread_id(); }
}
