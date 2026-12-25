// [CHOSEN, not recovered] BF2_MEMGUARD=1 (off by default, Windows only): finds the code that damages the heap. Windows itself only says "heap corruption" (0xC0000374) at some later allocation, on
// a thread that has nothing to do with it.
//   - every block of this image has a few known bytes behind its end. Freeing the block tells whether somebody wrote past the end, and names who had allocated it.
//   - a freed block is filled and kept for a while. When it is given back it tells whether somebody wrote to it after the free, and names who had freed it.
// The reports are lines "[memguard]" in stderr with module+offset, for the symbol files of the build. Nothing stands in front of a block, so other images may free it as before, and blocks of other
// images may be freed here. It costs a little time and up to 256 MB. Never use it for FPS rows.
#ifndef BF2_RENDDX9ABI_MEMGUARD_H
#define BF2_RENDDX9ABI_MEMGUARD_H

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <malloc.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace renddx9abi {
namespace memguard {

enum : unsigned { kFrames = 6, kShards = 16, kKept = 8192 };           // blocks kept per shard
const size_t kLargest = 1u << 20, kMostBytes = 16u << 20;              // of a kept block; of a shard
const uint64_t kSizeKey = 0x5BF2C0DE91A7E355ull, kEnd = 0xE7D0B6F2C0FFEE17ull;
const unsigned char kFreed = 0xDD;

struct Tail { uint64_t size; void* from[kFrames]; uint64_t end; };     // behind the last byte of a block, not aligned

inline bool on()
{
    static std::atomic<int> known{ -1 };                               // not a function static with a guard: the first allocation can come before the C runtime of the image is ready for one
    int value = known.load(std::memory_order_relaxed);
    if (value < 0)
    {
        char text[4] = {};
        value = ::GetEnvironmentVariableA("BF2_MEMGUARD", text, sizeof(text)) == 1 && text[0] == '1' ? 1 : 0;
        known.store(value, std::memory_order_relaxed);
    }
    return value != 0;
}

inline void callers(void* (&from)[kFrames])
{
    std::memset(from, 0, sizeof(from));
    ::CaptureStackBackTrace(2, kFrames, from, 0);
}

inline void report(const char* what, const void* block, size_t size, size_t at, void* const (&from)[kFrames], const char* role)
{
    static std::atomic<unsigned> told{ 0 };
    if (told.fetch_add(1) >= 40) return;
    char line[1400];
    int used = std::snprintf(line, sizeof(line), "[memguard] %s: block %p of %llu bytes, first wrong byte at %llu, thread %lu; %s by", what, block, static_cast<unsigned long long>(size),
                             static_cast<unsigned long long>(at), static_cast<unsigned long>(::GetCurrentThreadId()), role);
    for (void* const address : from)
    {
        HMODULE module = 0;
        char path[MAX_PATH] = "?";
        if (!address || used < 0 || used > static_cast<int>(sizeof(line)) - 200) break;
        if (::GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<const char*>(address), &module))
            ::GetModuleFileNameA(module, path, sizeof(path) - 1);
        const char* const slash = std::strrchr(path, '\\');
        used += std::snprintf(line + used, sizeof(line) - used, " %.60s+0x%llx", slash ? slash + 1 : path,
                              static_cast<unsigned long long>(static_cast<const char*>(address) - reinterpret_cast<const char*>(module)));
    }
    std::fprintf(stderr, "%s\n", line);
    std::fflush(stderr);
}

inline void* allocate(size_t size)
{
    unsigned char* const block = static_cast<unsigned char*>(std::malloc(size + sizeof(Tail)));
    if (!block) return 0;
    Tail tail;
    tail.size = size ^ kSizeKey;
    callers(tail.from);
    tail.end = kEnd;
    std::memcpy(block + size, &tail, sizeof(tail));
    return block;
}

struct Kept { unsigned char* block; size_t size; void* from[kFrames]; };
struct Shard
{
    std::atomic_flag lock;
    unsigned first, count;                                             // a ring, the oldest one at `first`
    size_t bytes;
    Kept kept[kKept];
    void takeOldest(Kept& out)
    {
        out = kept[first];
        first = (first + 1) % kKept;
        --count;
        bytes -= out.size;
    }
};
inline Shard* shards() { static Shard* const all = static_cast<Shard*>(std::calloc(kShards, sizeof(Shard))); return all; }     // never given back

inline void giveBack(const Kept& old)
{
    for (size_t i = 0; i < old.size; ++i)
        if (old.block[i] != kFreed) { report("WRITTEN AFTER FREE", old.block, old.size, i, old.from, "freed"); break; }
    std::free(old.block);
}

inline void release(void* p)
{
    unsigned char* const block = static_cast<unsigned char*>(p);
    const size_t whole = ::_msize(p);
    if (whole >= sizeof(Tail))
    {
        Tail tail;
        const size_t size = whole - sizeof(Tail);
        std::memcpy(&tail, block + size, sizeof(tail));
        if (tail.end == kEnd && tail.size != (size ^ kSizeKey))        // the far end is right and the near end is not: a short write past the end
        {
            const uint64_t right = size ^ kSizeKey;
            size_t at = 0;
            while (at < sizeof(right) && reinterpret_cast<const unsigned char*>(&right)[at] == block[size + at]) ++at;
            report("WRITTEN PAST THE END", block, size, size + at, tail.from, "allocated");
        }
    }
    Shard* const all = shards();
    if (!all || whole > kLargest) { std::free(p); return; }
    std::memset(block, kFreed, whole);
    Kept now;
    now.block = block;
    now.size = whole;
    callers(now.from);
    Shard& shard = all[::GetCurrentThreadId() / 4 % kShards];
    Kept out[8];
    unsigned count = 0;
    while (shard.lock.test_and_set(std::memory_order_acquire)) ::SwitchToThread();
    if (shard.count == kKept) shard.takeOldest(out[count++]);
    shard.kept[(shard.first + shard.count) % kKept] = now;
    ++shard.count;
    shard.bytes += whole;
    while (shard.bytes > kMostBytes && count < 8) shard.takeOldest(out[count++]);
    shard.lock.clear(std::memory_order_release);
    for (unsigned i = 0; i < count; ++i) giveBack(out[i]);
}

} // namespace memguard
} // namespace renddx9abi
#endif
#endif
