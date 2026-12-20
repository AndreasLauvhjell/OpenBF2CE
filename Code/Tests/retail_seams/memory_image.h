// [TEMP] [CHOSEN, not recovered] Isolate the replay allocator from engine hooks.
// Retire with these seams when the replay can drive the independent Memory image.
#pragma once
#define dice retail_memory_image_dice
#include "../../BF2/Memory/MemoryInternal.h"
#undef dice
namespace retail_seam { namespace memory_image = retail_memory_image_dice::hfe::memory; }
