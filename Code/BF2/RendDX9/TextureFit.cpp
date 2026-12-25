// [CHOSEN, not recovered] openbf2.gfx.textureFit, see TextureFit.h.

#ifdef BF2_IMAGE_RENDDX9

#include "TextureFit.h"

#include <algorithm>
#include <map>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include "../Platform/Gfx11/rhi/BestAdapter.h"
#endif

namespace dice {
namespace hfe {
namespace dx9rend {
namespace texturefit {

std::atomic<int>& setting()
{
    static std::atomic<int> value(0);
    return value;
}

namespace {

std::map<std::string, int> s_planned;       // the thread that loads

// The memory that Windows allows this process on the card, or the memory of the card. 0 = unknown.
unsigned long long cardMemory()
{
#if defined(_WIN32)
    using Microsoft::WRL::ComPtr;
    typedef HRESULT(WINAPI * CreateFactory)(REFIID, void**);
    const HMODULE library = LoadLibraryA("dxgi.dll");
    if (!library)
        return 0;
    // The library stays loaded: the renderer uses it too, or the driver does.
    const CreateFactory create = reinterpret_cast<CreateFactory>(GetProcAddress(library, "CreateDXGIFactory1"));
    ComPtr<IDXGIFactory1> factory;
    if (!create || FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(factory.GetAddressOf()))))
        return 0;
    const ComPtr<IDXGIAdapter> adapter = bf2rhi::bestAdapter(factory.Get());
    if (!adapter)
        return 0;
    ComPtr<IDXGIAdapter3> newer;
    DXGI_QUERY_VIDEO_MEMORY_INFO memory = {};
    if (SUCCEEDED(adapter.As(&newer)) && SUCCEEDED(newer->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memory)) && memory.Budget)
        return memory.Budget;
    DXGI_ADAPTER_DESC desc = {};
    return SUCCEEDED(adapter->GetDesc(&desc)) ? desc.DedicatedVideoMemory : 0;
#else
    return 0;
#endif
}

unsigned int number(const unsigned char* at)
{
    return at[0] | at[1] << 8 | at[2] << 16 | static_cast<unsigned int>(at[3]) << 24;
}

} // anonymous namespace

unsigned long long limit(bool fresh)
{
    static int last = 0;
    static unsigned long long room = 0;
    const int value = setting().load(std::memory_order_relaxed);
    if (value <= 0)
        return 0;
    if (value == last && !fresh)
        return room;
    last = value;
    room = value >= 64 ? static_cast<unsigned long long>(value) << 20 : cardMemory() / 100 * 65;
    if (sizeof(void*) == 4)     // each texture has a copy in the memory of the process
        room = (std::min)(room, 1024ull << 20);
    return room;
}

bool readHeader(const unsigned char* header, size_t size, File& file)
{
    enum { CubeMap = 0x200, Volume = 0x200000 };
    if (size < HeaderBytes || memcmp(header, "DDS ", 4) != 0 || number(header + 4) != 124)
        return false;
    file.height = number(header + 12);
    file.width = number(header + 16);
    file.mips = number(header + 28);
    return file.mips > 1 && file.width && file.height && !(number(header + 112) & (CubeMap | Volume));
}

namespace {

// Without its first mip a texture has about a quarter of the bytes.
unsigned long long bytesNow(const File& file) { return file.bytes >> (2 * file.skip); }
unsigned int sideNow(const File& file) { return (std::max)(file.width, file.height) >> file.skip; }

bool canGoOn(const File& file)
{
    return file.canSkip && file.skip + 1 < static_cast<int>(file.mips)
        && ((std::min)(file.width, file.height) >> (file.skip + 1)) >= static_cast<unsigned int>(SmallestSide);
}

// True: `a` is the better one to make smaller.
bool rather(const File& a, const File& b)
{
    if (sideNow(a) != sideNow(b)) return sideNow(a) > sideNow(b);
    if (bytesNow(a) != bytesNow(b)) return bytesNow(a) > bytesNow(b);
    return a.path < b.path;
}

struct LessUrgent
{
    const std::vector<File>* files;
    bool operator()(size_t a, size_t b) const { return rather((*files)[b], (*files)[a]); }
};

} // anonymous namespace

unsigned long long plan(std::vector<File>& files, unsigned long long used, unsigned long long room)
{
    unsigned long long total = used;
    std::vector<size_t> heap;
    LessUrgent order = { &files };
    for (size_t i = 0; i < files.size(); ++i)
    {
        files[i].skip = 0;
        total += files[i].bytes;
        if (canGoOn(files[i]))
            heap.push_back(i);
    }
    std::make_heap(heap.begin(), heap.end(), order);
    while (total > room && !heap.empty())
    {
        std::pop_heap(heap.begin(), heap.end(), order);
        File& file = files[heap.back()];
        const unsigned long long before = bytesNow(file);
        ++file.skip;
        total -= before - bytesNow(file);
        if (canGoOn(file))
            std::push_heap(heap.begin(), heap.end(), order);
        else
            heap.pop_back();
    }
    return total;
}

void remember(const std::vector<File>& files)
{
    s_planned.clear();
    for (size_t i = 0; i < files.size(); ++i)
        s_planned[files[i].path] = files[i].skip;
}

void forget()
{
    s_planned.clear();
}

int planned(const std::string& path)
{
    const std::map<std::string, int>::const_iterator found = s_planned.find(path);
    return found == s_planned.end() ? -1 : found->second;
}

} // namespace texturefit
} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif // BF2_IMAGE_RENDDX9
