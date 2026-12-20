// [TEMP] [CHOSEN, not recovered] Test-only retail replay access; production linkage is unchanged.
#include "memory_image.h"
#define dice retail_memory_image_dice
#include "../../BF2/Memory/ChunkPools.cpp"
#undef dice
#include "memory_pools.h"

namespace retail_seam {
memory_image::ChunkPool* chunkPoolForSize(unsigned int blockSize)
{ return memory_image::s_poolBySize[blockSize]; }
memory_image::MemoryPool* setChunkPoolFreeHead(unsigned int blockSize, memory_image::MemoryPool* head)
{
    memory_image::ChunkPool* pool = chunkPoolForSize(blockSize);
    memory_image::MemoryPool* previous = pool->m_freeHead;
    pool->m_freeHead = head;
    return previous;
}
}
