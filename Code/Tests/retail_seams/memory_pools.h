// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#pragma once
#include "memory_image.h"
namespace retail_seam {
// Requires an initialized pool table and a block size served by that table.
memory_image::ChunkPool* chunkPoolForSize(unsigned int blockSize);
// Returns the previous head so the replay can restore it before teardown.
memory_image::MemoryPool* setChunkPoolFreeHead(unsigned int blockSize, memory_image::MemoryPool* head);
}
