// [TEMP] [CHOSEN, not recovered] Observe only allocations made while seeding template registries.
// Rebuilding the list under a separate label distinguishes its nodes from the retained ID index
// and name index. Deallocation order checks ELF 0x0832AEB0 without exposing manager internals.
#ifndef BF2_TEST_CONSOLE_TOOL_ALLOCATIONS_H
#define BF2_TEST_CONSOLE_TOOL_ALLOCATIONS_H
#include <cstdlib>
#include <new>

namespace console_tool_allocations {
enum Kind { None, Index, List };
struct Allocation { void* pointer; Kind kind; };
static Allocation allocations[64] = {};
static Kind recording = None;
static void (*onDelete)(Kind) = nullptr;
static void remember(void* pointer)
{
    if (recording == None) return;
    for (auto& allocation : allocations)
        if (!allocation.pointer) { allocation = {pointer, recording}; return; }
    std::abort();
}
static void forget(void* pointer)
{
    if (!pointer) return;
    for (auto& allocation : allocations)
        if (allocation.pointer == pointer)
        {
            const Kind kind = allocation.kind;
            allocation = {};
            if (onDelete) onDelete(kind);
            return;
        }
}
static void reset()
{
    recording = None;
    onDelete = nullptr;
    for (auto& allocation : allocations) allocation = {};
}
}

// Supply the entire native BfMemory adapter so the client's archive does not also
// extract BfMemory.cpp. Its shared CRT heap and 32-bit allocation limit are preserved.
namespace renddx9abi {
void* engineAlloc(unsigned size)
{
    void* pointer = std::malloc(size);
    if (pointer) console_tool_allocations::remember(pointer);
    return pointer;
}
void engineFree(void* pointer)
{
    console_tool_allocations::forget(pointer);
    std::free(pointer);
}
}
void* operator new(std::size_t size)
{
    if (size > 0xFFFFFFFFu) throw std::bad_alloc();
    void* pointer = renddx9abi::engineAlloc(static_cast<unsigned>(size ? size : 1));
    if (!pointer) throw std::bad_alloc();
    return pointer;
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    return size > 0xFFFFFFFFu ? nullptr : renddx9abi::engineAlloc(static_cast<unsigned>(size ? size : 1));
}
void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept { return ::operator new(size, tag); }
void operator delete(void* pointer) noexcept { if (pointer) renddx9abi::engineFree(pointer); }
void operator delete[](void* pointer) noexcept { ::operator delete(pointer); }
void operator delete(void* pointer, const std::nothrow_t&) noexcept { ::operator delete(pointer); }
void operator delete[](void* pointer, const std::nothrow_t&) noexcept { ::operator delete(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { ::operator delete(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { ::operator delete(pointer); }
#endif
