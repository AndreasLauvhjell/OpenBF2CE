// Per-list storage for sensing cursors that retain a node's identity across erase/insert.
#ifndef AI_AIBOT_SENSINGNODEALLOCATOR_H
#define AI_AIBOT_SENSINGNODEALLOCATOR_H

#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>

namespace dice { namespace hfe { namespace ai {

// [CHOSEN, not recovered] Native-library policy: preserve the immediate reuse supplied by
// GCC 3.3's size-class pool, without replacing std::list. Windows Memory.dll reuse
// depends on heap state: freeing into a non-head, non-full chunk need not supply
// the next allocation. This policy matches the ELF and Windows' immediate-reuse case.
// Rebound allocators share storage; independent lists (including copies) own separate pools.
class SensingNodePool {
    struct alignas(std::max_align_t) Block {
        Block* next;
        std::size_t bytes;
    };
    Block* m_free = nullptr;
public:
    SensingNodePool() = default;
    SensingNodePool(const SensingNodePool&) = delete;
    SensingNodePool& operator=(const SensingNodePool&) = delete;
    ~SensingNodePool()
    {
        while (m_free) {
            Block* const block = m_free;
            m_free = block->next;
            block->~Block();
            ::operator delete(block);
        }
    }
    void* allocate(std::size_t bytes)
    {
        Block** link = &m_free;
        while (*link && (*link)->bytes != bytes)
            link = &(*link)->next;
        Block* block = *link;
        if (block)
            *link = block->next;
        else {
            if (bytes > (std::numeric_limits<std::size_t>::max)() - sizeof(Block))
                throw std::bad_alloc();
            block = new (::operator new(sizeof(Block) + bytes)) Block{nullptr, bytes};
        }
        return block + 1;
    }
    void deallocate(void* pointer) noexcept
    {
        Block* const block = static_cast<Block*>(pointer) - 1;
        block->next = m_free;
        m_free = block;
    }
};

// [CHOSEN, not recovered] C++14 allocator facade for this list's native pool.
template<class T> class SensingNodeAllocator {
    template<class> friend class SensingNodeAllocator;
    std::shared_ptr<SensingNodePool> m_pool;
public:
    using value_type = T;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;
    template<class U> struct rebind { using other = SensingNodeAllocator<U>; };

    SensingNodeAllocator() : m_pool(std::make_shared<SensingNodePool>()) {}
    SensingNodeAllocator(const SensingNodeAllocator&) noexcept = default;
    SensingNodeAllocator& operator=(const SensingNodeAllocator&) noexcept = default;
    template<class U> SensingNodeAllocator(const SensingNodeAllocator<U>& other) noexcept
        : m_pool(other.m_pool) {}
    T* allocate(std::size_t count)
    {
        static_assert(alignof(T) <= alignof(std::max_align_t), "sensing nodes must have ordinary alignment");
        if (count > (std::numeric_limits<std::size_t>::max)() / sizeof(T))
            throw std::bad_alloc();
        return static_cast<T*>(m_pool->allocate(count * sizeof(T)));
    }
    void deallocate(T* pointer, std::size_t) noexcept { m_pool->deallocate(pointer); }
    SensingNodeAllocator select_on_container_copy_construction() const { return {}; }
    template<class U> bool operator==(const SensingNodeAllocator<U>& other) const noexcept
        { return m_pool == other.m_pool; }
    template<class U> bool operator!=(const SensingNodeAllocator<U>& other) const noexcept
        { return !(*this == other); }
};

} } }
#endif
