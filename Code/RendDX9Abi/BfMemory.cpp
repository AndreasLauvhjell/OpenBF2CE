// [CHOSEN, not recovered] Shared engine-heap wrappers and modern-MSVC allocation adapters.

#include "BfMemory.h"
#include "MemGuard.h"     // BF2_MEMGUARD=1, off by default

#include <cstdlib>
#include <new>

namespace renddx9abi {

void* engineAlloc(unsigned int size)
{
#if defined(_WIN32)
    if (memguard::on())
        return memguard::allocate(size);
#endif
    return std::malloc(size);
}

void engineFree(void* p)
{
#if defined(_WIN32)
    if (p && memguard::on())
    {
        memguard::release(p);
        return;
    }
#endif
    std::free(p);
}

} // namespace renddx9abi

// Route scalar, array and nothrow allocations through the same heap used by engineFree.
// All allocations use the shared CRT heap.
// Throwing new reports allocation failure with bad_alloc even though the original allocator can return null.
// [CHOSEN, not recovered] engineAlloc takes a 32-bit size; on x64 (issue #7) a larger request is an
// allocation failure rather than a truncated block.

#if !defined(_M_IX86)
namespace {
inline bool exceedsEngineAlloc(size_t size)
{
    return size > 0xFFFFFFFFu;
}
} // anonymous namespace
#endif

// BF2Audio.dll 0x10037650. [CHOSEN, not recovered] Shared-CRT replacement under issue #7.
void* operator new(size_t size)
{
#if !defined(_M_IX86)
    if (exceedsEngineAlloc(size))
        throw std::bad_alloc();
#endif
    void* p = renddx9abi::engineAlloc(static_cast<unsigned int>(size ? size : 1));
    if (!p)
        throw std::bad_alloc();
    return p;
}

// BF2Audio.dll 0x10037670. [CHOSEN, not recovered] Shared-CRT replacement under issue #7.
void* operator new[](size_t size)
{
    return ::operator new(size);
}

void* operator new(size_t size, const std::nothrow_t&) throw()
{
#if !defined(_M_IX86)
    if (exceedsEngineAlloc(size))
        return 0;
#endif
    return renddx9abi::engineAlloc(static_cast<unsigned int>(size ? size : 1));
}

void* operator new[](size_t size, const std::nothrow_t&) throw()
{
#if !defined(_M_IX86)
    if (exceedsEngineAlloc(size))
        return 0;
#endif
    return renddx9abi::engineAlloc(static_cast<unsigned int>(size ? size : 1));
}

// BF2Audio.dll 0x10037690. [CHOSEN, not recovered] Shared-CRT replacement under issue #7.
void operator delete(void* p) throw()
{
    if (p)
        renddx9abi::engineFree(p);
}

// PE 0x1005F370: the retail array delete is `jmp bf_free`; the sibling 0x1005F360 is the scalar
// delete (cited at DecalManager.cpp).
// BF2Audio.dll 0x100376A0. [CHOSEN, not recovered] Shared-CRT replacement under issue #7.
void operator delete[](void* p) throw()
{
    ::operator delete(p);
}

void operator delete(void* p, const std::nothrow_t&) throw()
{
    ::operator delete(p);
}

void operator delete[](void* p, const std::nothrow_t&) throw()
{
    ::operator delete(p);
}

// C++14 sized deallocation uses the same shared-CRT path as the unsized forms.
void operator delete(void* p, size_t) throw()
{
    ::operator delete(p);
}

void operator delete[](void* p, size_t) throw()
{
    ::operator delete(p);
}
