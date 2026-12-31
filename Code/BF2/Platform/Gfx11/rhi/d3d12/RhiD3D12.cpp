// [CHOSEN, not recovered] DX12 renderer: the D3D12 backend of bf2rhi. Loads d3d12.dll and dxgi.dll at run time, so
// an image that runs on D3D9 or D3D11 has no new import.
//
// One direct queue and one command list. submit() records into the open list; the list is executed at present, when
// something is read back, when a query is asked for, and every few thousand draws. Each of FramesInFlight frames has
// its own allocator, upload pages, descriptor heaps and references, reused after the frame's fence value passed.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../BestAdapter.h"
#include "../FlatStates.h"
#include "../RhiBindlessSwitch.h"
#include "../RhiTextureNumbers.h"
#include "../RhiReplay.h"
#include "../RhiPipelineAhead.h"
#include "../RhiDepthFirst.h"
#include "../RhiEarlyDepth.h"
#include "../RhiReflect.h"
#include "../RhiValidate.h"
#include "../SlowFrame.h"   // BF2_DX_SLOWFRAME
#include "HdrScreen.h"      // openbf2.gfx.hdr
#include "MemoryBlocks.h"   // BF2_DX12_MEMBLOCKS
#include "../../SelfCheck.h"
#include "../../../../Core/Mt/CoreWait.h"   // BF2_MT_COREWAIT
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_5.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <condition_variable>
#include <functional>
#include <iterator>
#include <map>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace bf2rhi {
namespace {

// [CHOSEN, not recovered] BF2_DX12_QUEUETHREAD=1 (off by default; a larger number = microseconds the thread looks for more work before it sleeps, 1 = 50). ExecuteCommandLists, Signal and Present
// leave the submit thread: they go in order through this queue to a thread of their own. What that asks of the rest of the backend:
// - a command list object may be reset only after the queue thread has sent it (sent() against the number that push returned);
// - the back buffer of the next frame is counted, not asked for: each present writes the real index beside the counted one (D3D12Device::present checks it);
// - before the swap chain is resized or let go the queue is empty (drain()).
class GpuQueueThread {
public:
    struct Op {
        enum Kind { Lists, Signal, Present } kind = Lists;
        std::vector<ID3D12CommandList*> lists;
        uint64_t value = 0;      // Signal: the fence value. Present: the index counted for the next frame
        UINT interval = 0, flags = 0;
    };
    std::function<void(Op&)> run;
    void (*started)() = nullptr;

    bool active() const { return thread_.joinable(); }
    void start(uint32_t spinMicroseconds)
    {
        LARGE_INTEGER f; QueryPerformanceFrequency(&f);
        spin_ = static_cast<uint64_t>(f.QuadPart) * spinMicroseconds / 1000000u;
        thread_ = std::thread([this] { loop(); });
    }
    void stop()
    {
        if (!active()) return;
        drain();
        stop_.store(true);
        { std::lock_guard<std::mutex> lock(mutex_); }
        wake_.notify_one();
        thread_.join();
    }
    // One caller at a time (the submit thread, or who holds the layer's lock for it). The operation is filled in place, then push() hands it over; returns its number.
    Op& next()
    {
        const uint64_t at = pushed_.load(std::memory_order_relaxed);
        while (at - done_.load(std::memory_order_acquire) >= Size) std::this_thread::yield();
        return ops_[at % Size];
    }
    uint64_t push()
    {
        const uint64_t number = pushed_.fetch_add(1) + 1;   // seq_cst, against sleeping_ below
        if (sleeping_.load()) {
            { std::lock_guard<std::mutex> lock(mutex_); }
            wake_.notify_one();
        }
        return number;
    }
    uint64_t issued() const { return pushed_.load(std::memory_order_relaxed); }
    uint64_t sent() const { return done_.load(std::memory_order_acquire); }
    void drain() const { while (sent() != issued()) std::this_thread::yield(); }

private:
    static constexpr uint64_t Size = 256;
    static uint64_t now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return static_cast<uint64_t>(t.QuadPart); }
    void loop()
    {
        for (;;) {
            const uint64_t at = done_.load(std::memory_order_relaxed);
            if (pushed_.load(std::memory_order_acquire) == at) {
                bool found = false;
                for (const uint64_t from = now(); !found && now() - from < spin_;) {
                    for (int i = 0; i < 32 && !found; ++i) {
                        const bool rested = dice::hfe::mt::restOn(pushed_, at);
                        found = pushed_.load(std::memory_order_acquire) != at;
                        if (rested) break;   // it may have been 4 us
                    }
                }
                if (!found) {
                    std::unique_lock<std::mutex> lock(mutex_);
                    sleeping_.store(true);
                    wake_.wait(lock, [&] { return stop_.load() || pushed_.load() != at; });
                    sleeping_.store(false);
                    if (pushed_.load() == at) return;   // stop
                }
            }
            Op& op = ops_[at % Size];
            if (started && op.kind == Op::Present) started();
            run(op);
            done_.store(at + 1, std::memory_order_release);
        }
    }

    Op ops_[Size];
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<uint64_t> pushed_{ 0 }, done_{ 0 };
    std::atomic<bool> sleeping_{ false }, stop_{ false };
    uint64_t spin_ = 0;
};

using Microsoft::WRL::ComPtr;

struct FormatInfo { DXGI_FORMAT resource, view, depth; uint32_t bytes; bool block; };

FormatInfo formatInfo(Format f)
{
    const DXGI_FORMAT none = DXGI_FORMAT_UNKNOWN;
    switch (f) {
    case Format::RGBA8: return { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, none, 4, false };
    case Format::BGRA8: return { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, none, 4, false };
    case Format::BGRX8: return { DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM, none, 4, false };
    case Format::B5G6R5: return { DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G6R5_UNORM, none, 2, false };
    case Format::BGR5A1: return { DXGI_FORMAT_B5G5R5A1_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM, none, 2, false };
    case Format::BGRA4: return { DXGI_FORMAT_B4G4R4A4_UNORM, DXGI_FORMAT_B4G4R4A4_UNORM, none, 2, false };
    case Format::R8: return { DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, none, 1, false };
    case Format::RG8: return { DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM, none, 2, false };
    case Format::A8: return { DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_A8_UNORM, none, 1, false };
    case Format::R16: return { DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16_UNORM, none, 2, false };
    case Format::RG16: return { DXGI_FORMAT_R16G16_UNORM, DXGI_FORMAT_R16G16_UNORM, none, 4, false };
    case Format::RGBA16: return { DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_UNORM, none, 8, false };
    case Format::R16F: return { DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16_FLOAT, none, 2, false };
    case Format::RG16F: return { DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, none, 4, false };
    case Format::RGBA16F: return { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, none, 8, false };
    case Format::R32F: return { DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, none, 4, false };
    case Format::RG32F: return { DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32_FLOAT, none, 8, false };
    case Format::RGBA32F: return { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, none, 16, false };
    case Format::RG8Snorm: return { DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R8G8_SNORM, none, 2, false };
    case Format::RGBA8Snorm: return { DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_SNORM, none, 4, false };
    case Format::BC1: return { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM, none, 8, true };
    case Format::BC2: return { DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM, none, 16, true };
    case Format::BC3: return { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM, none, 16, true };
    case Format::BC4: return { DXGI_FORMAT_BC4_UNORM, DXGI_FORMAT_BC4_UNORM, none, 8, true };
    case Format::BC4Snorm: return { DXGI_FORMAT_BC4_SNORM, DXGI_FORMAT_BC4_SNORM, none, 8, true };
    case Format::BC5: return { DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC5_UNORM, none, 16, true };
    case Format::BC5Snorm: return { DXGI_FORMAT_BC5_SNORM, DXGI_FORMAT_BC5_SNORM, none, 16, true };
    case Format::BC6HU: return { DXGI_FORMAT_BC6H_UF16, DXGI_FORMAT_BC6H_UF16, none, 16, true };
    case Format::BC6HS: return { DXGI_FORMAT_BC6H_SF16, DXGI_FORMAT_BC6H_SF16, none, 16, true };
    case Format::BC7: return { DXGI_FORMAT_BC7_UNORM, DXGI_FORMAT_BC7_UNORM, none, 16, true };
    // depth formats are typeless so that shaders can sample them (shadow maps)
    case Format::D16: return { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_D16_UNORM, 2, false };
    case Format::D24S8: return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS,
                                 DXGI_FORMAT_D24_UNORM_S8_UINT, 4, false };
    case Format::D32F: return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_D32_FLOAT, 4, false };
    case Format::D32FS8: return { DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS, DXGI_FORMAT_D32_FLOAT_S8X24_UINT, 8, false };
    case Format::R32Uint: return { DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R32_UINT, none, 4, false };
    case Format::R8Uint: return { DXGI_FORMAT_R8_UINT, DXGI_FORMAT_R8_UINT, none, 1, false };
    case Format::R16Snorm: return { DXGI_FORMAT_R16_SNORM, DXGI_FORMAT_R16_SNORM, none, 2, false };
    case Format::RGB10A2: return { DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM, none, 4, false };
    default: return { none, none, none, 0, false };
    }
}

DXGI_FORMAT vertexFormat(Format f)
{
    switch (f) {
    case Format::Float1: return DXGI_FORMAT_R32_FLOAT;
    case Format::Float2: return DXGI_FORMAT_R32G32_FLOAT;
    case Format::Float3: return DXGI_FORMAT_R32G32B32_FLOAT;
    case Format::Float4: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case Format::UByte4: return DXGI_FORMAT_R8G8B8A8_UINT;
    case Format::UByte4N: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case Format::Short2: return DXGI_FORMAT_R16G16_SINT;
    case Format::Short4: return DXGI_FORMAT_R16G16B16A16_SINT;
    case Format::Short2N: return DXGI_FORMAT_R16G16_SNORM;
    case Format::Short4N: return DXGI_FORMAT_R16G16B16A16_SNORM;
    case Format::BGRA8Vertex: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case Format::Half2: return DXGI_FORMAT_R16G16_FLOAT;
    case Format::Half4: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case Format::UShort2N: return DXGI_FORMAT_R16G16_UNORM;
    case Format::UShort4N: return DXGI_FORMAT_R16G16B16A16_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

// BF2_DX12_COMPUTE: the rest state a Storage buffer is read in (compute srv, indirect draw arguments); a dispatch moves its uav buffers to UNORDERED_ACCESS and the state map brings them back.
const D3D12_RESOURCE_STATES kStorageRead = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
const D3D12_RESOURCE_STATES kShaderRead = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
const D3D12_RESOURCE_STATES kVertexRead = static_cast<D3D12_RESOURCE_STATES>(
    D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_INDEX_BUFFER);

enum : uint32_t {
    TableSize = MaxTextures, ViewHeapSize = 65536, SamplerHeapSize = 2048, QueryHeapSize = 8192,
    ImageTable = MaxComputeTextures + MaxComputeImages, ImageTablesPerFrame = 128,   // descriptors of one texture dispatch, texture dispatches in a frame
    UploadPageSize = 4u << 20, DrawsPerExecute = 2000, SwapBuffers = 2, MaxSwapBuffers = 4
};
enum : uint32_t { // root parameters
    RootVertexConstants = 0, RootPixelConstants = 4, RootVertexViews = 8, RootPixelViews = 9,
    RootVertexSamplers = 10, RootPixelSamplers = 11, RootCount = 12,
    RootNumbers = 12, RootNumberTable = 13, RootNumberedCount = 14   // RhiTextureNumbers.h, only when D3D12Device::numbers_ is there
};

uint32_t align(uint32_t value, uint32_t to) { return (value + to - 1) / to * to; }

// [CHOSEN, not recovered] BF2_DX12_KEEPALIVE=<frames> (default 0 = off): to find out whether a device loss is a lifetime fault. Everything that would be released or reused (destroyed resources and pipelines
// after their fence, CPU descriptor slots, retired dynamic upload memory) is kept for that many more presented frames. If the loss goes away with 8, something was released too early. The memory that is kept
// is capped (BF2_DX12_KEEPALIVE_MB, default 1024): over the cap the oldest go at once and a line says so. Also routed through the graveyard: surplus retired dynamic upload buffers, the large uploads of a
// frame slot, retired sampler heaps. Not covered (reused, never released while the device lives): the per-frame upload pages, the shader-visible view heaps and the command lists, allocators and recorders
// (they are reused every FramesInFlight frames by design; keeping them longer needs more frame slots). BF2_DX12_KEEPALIVE_LOG=1: a ring of the last 8192 created resources (name, size, GPU address of buffers, create frame, thread, release frame); on a device loss the
// entries at the page fault address (when DRED is on) and the most recently released ones are printed.
struct KeepRing {
    struct Entry { const void* key; uint64_t va, size, createFrame, releaseFrame; uint32_t thread, releaseThread; char name[64]; };
    std::mutex lock;
    std::vector<Entry> entries;
    size_t next = 0;
};
struct KeepAlive {
    uint32_t frames = 0;
    bool log = false;
    uint64_t capBytes = 1024ull << 20;
    std::atomic<uint64_t> frame{ 0 };    // presented frames
    std::atomic<uint64_t> bytes{ 0 };    // resource memory that only the keep rule holds
    std::atomic<uint32_t> capNotes{ 0 };
    KeepRing ring;
    KeepAlive()
    {
        if (const char* e = std::getenv("BF2_DX12_KEEPALIVE")) frames = static_cast<uint32_t>(std::max(0, std::atoi(e)));
        if (const char* e = std::getenv("BF2_DX12_KEEPALIVE_MB")) capBytes = static_cast<uint64_t>(std::max(16, std::atoi(e))) << 20;
        const char* l = std::getenv("BF2_DX12_KEEPALIVE_LOG");
        log = l && l[0] == '1';
        if (log) ring.entries.resize(8192, KeepRing::Entry{});
        if (frames || log) std::fprintf(stderr, "[keepalive] frames %u, cap %llu MB, ring log %s\n", frames, static_cast<unsigned long long>(capBytes >> 20), log ? "on" : "off");
    }
    bool holds(uint64_t releasedAt) const { return frames && releasedAt + frames > frame.load(std::memory_order_relaxed) && bytes.load(std::memory_order_relaxed) <= capBytes; }
    void noteCap()
    {
        if (capNotes.fetch_add(1) < 4) std::fprintf(stderr, "[keepalive] cap of %llu MB reached: the oldest released objects go now\n", static_cast<unsigned long long>(capBytes >> 20));
    }
};
KeepAlive& keepAlive() { static KeepAlive k; return k; }
uint32_t threadTag() { return static_cast<uint32_t>(std::hash<std::thread::id>()(std::this_thread::get_id()) & 0xffffffffu); }

// CPU descriptors with a free list. Objects keep their pool alive, so they may outlive the device object.
class DescriptorPool {
public:
    void init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type)
    {
        device_ = device;
        type_ = type;
        step_ = device->GetDescriptorHandleIncrementSize(type);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE take()
    {
        std::lock_guard<std::mutex> lock(lock_);
        while (!delayed_.empty() && !keepAlive().holds(delayed_.front().first)) { free_.push_back(delayed_.front().second); delayed_.pop_front(); }
        if (free_.empty()) {
            const D3D12_DESCRIPTOR_HEAP_DESC d = { type_, 256, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
            ComPtr<ID3D12DescriptorHeap> heap;
            if (FAILED(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&heap)))) return {};
            D3D12_CPU_DESCRIPTOR_HANDLE at = heap->GetCPUDescriptorHandleForHeapStart();
            for (uint32_t i = 0; i < 256; ++i, at.ptr += step_) free_.push_back(at);
            heaps_.push_back(heap);
        }
        const D3D12_CPU_DESCRIPTOR_HANDLE out = free_.back();
        free_.pop_back();
        return out;
    }
    void give(D3D12_CPU_DESCRIPTOR_HANDLE handle)
    {
        std::lock_guard<std::mutex> lock(lock_);
        if (!handle.ptr) return;
        if (keepAlive().frames) delayed_.emplace_back(keepAlive().frame.load(), handle);   // BF2_DX12_KEEPALIVE: the slot is not reused for some more frames
        else free_.push_back(handle);
    }

private:
    ComPtr<ID3D12Device> device_;
    D3D12_DESCRIPTOR_HEAP_TYPE type_ = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    uint32_t step_ = 0;
    std::mutex lock_;
    std::vector<ComPtr<ID3D12DescriptorHeap>> heaps_;
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> free_;
    std::deque<std::pair<uint64_t, D3D12_CPU_DESCRIPTOR_HANDLE>> delayed_;   // BF2_DX12_KEEPALIVE: released at that frame
};
using PoolRef = std::shared_ptr<DescriptorPool>;

// D3D12 does not keep what the GPU still uses. Destroyed objects leave their native objects here until the fence
// passed the work that was recorded when they died.
struct Graveyard {
    std::mutex lock;
    uint64_t next = 1; // the fence value that covers everything recorded so far
    bool closed = false; // the device is gone and idle
    struct Item { uint64_t fence; ComPtr<IUnknown> object; uint64_t frame; uint64_t bytes; };
    std::vector<Item> items;

    void bury(IUnknown* object)
    {
        if (!object) return;
        KeepAlive& keep = keepAlive();
        uint64_t size = 0;
        if (keep.frames || keep.log) {
            ComPtr<ID3D12Resource> resource;
            if (SUCCEEDED(object->QueryInterface(IID_PPV_ARGS(&resource)))) {
                const D3D12_RESOURCE_DESC d = resource->GetDesc();
                size = d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? d.Width : d.Width * d.Height * std::max<uint64_t>(1, d.DepthOrArraySize) * 4;
                if (keep.log) {
                    std::lock_guard<std::mutex> ring(keep.ring.lock);
                    const size_t n = keep.ring.entries.size();
                    for (size_t k = 1; k <= n; ++k) {   // newest first
                        KeepRing::Entry& e = keep.ring.entries[(keep.ring.next + n - k) % n];
                        if (e.key == resource.Get() && !e.releaseFrame) { e.releaseFrame = keep.frame.load() + 1; e.releaseThread = threadTag(); break; }
                    }
                }
            }
        }
        std::lock_guard<std::mutex> guard(lock);
        if (!closed) {
            items.push_back({ next, object, keep.frame.load(), keep.frames ? size : 0 });
            if (keep.frames) keep.bytes.fetch_add(size);
        }
    }
    void collect(uint64_t done)
    {
        KeepAlive& keep = keepAlive();
        std::lock_guard<std::mutex> guard(lock);
        if (keep.frames && keep.bytes.load() > keep.capBytes) keep.noteCap();
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [done, &keep](const Item& i) {
                                       if (i.fence > done || keep.holds(i.frame)) return false;
                                       keep.bytes.fetch_sub(i.bytes);
                                       return true;
                                   }),
                    items.end());
    }
};
using GraveyardRef = std::shared_ptr<Graveyard>;

struct Upload { ComPtr<ID3D12Resource> resource; uint8_t* map = nullptr; D3D12_GPU_VIRTUAL_ADDRESS gpu = 0; uint64_t fence = 0; uint64_t frame = 0; /* presented frames when it was retired (BF2_DX12_KEEPALIVE) */ uint32_t bytes = 0; /* allocate(): size of a large one */ };

// [CHOSEN, not recovered] Spare memory of a dynamic buffer. A buffer that is discarded N times a frame needs about N times the frames in flight of them. Before, all above four were given
// back at the next discard, so a buffer with more than four discards made and freed committed memory in EVERY frame: an expensive call into the graphics kernel, and on some drivers very expensive.
// Now the newest free one is taken again, so one that is really too many gets old, and only those that nobody took for 240 presented frames are given back.
const uint64_t SpareFrames = 240;

inline bool takeSpare(std::vector<Upload>& retired, uint64_t done, Upload& out)
{
    for (size_t i = retired.size(); i-- > 0;) {
        if (retired[i].fence > done || keepAlive().holds(retired[i].frame)) continue;
        out = std::move(retired[i]);
        retired.erase(retired.begin() + static_cast<std::ptrdiff_t>(i));
        return true;
    }
    return false;
}

inline void trimSpares(std::vector<Upload>& retired, uint64_t done, Graveyard& graveyard)
{
    // the oldest are in front
    const uint64_t now = keepAlive().frame.load(std::memory_order_relaxed);
    while (retired.size() > 4 && retired.front().fence <= done && retired.front().frame + SpareFrames < now) {
        graveyard.bury(retired.front().resource.Get());   // through the graveyard: BF2_DX12_KEEPALIVE holds it, counts it and the ring log sees the release
        retired.erase(retired.begin());
    }
}

struct D3D12Buffer : Buffer {
    ComPtr<ID3D12Resource> resource; // static
    D3D12_GPU_VIRTUAL_ADDRESS gpu = 0; // static: its address, asked for once
    Upload current;                  // dynamic: renamed on discard
    std::vector<Upload> retired;
    bool host = false;               // createHostBuffer: only ever read by the GPU, so it needs no barrier (a buffer is promoted from COMMON)
    GraveyardRef graveyard;

    ~D3D12Buffer() override
    {
        if (!graveyard) return;
        graveyard->bury(resource.Get());
        graveyard->bury(current.resource.Get());
        for (const Upload& u : retired) graveyard->bury(u.resource.Get());
    }
};
struct D3D12HostMemory : HostMemory {
    ComPtr<ID3D12Resource> resource;
    GraveyardRef graveyard;
    ~D3D12HostMemory() override { if (graveyard) graveyard->bury(resource.Get()); }
};
// BF2_DX12_CTXRECORD: the new contents a list recorded ahead gave to a dynamic buffer with discard. The upload memory is the worker's own (a retired one or a fresh one); the submit thread makes it
// the buffer's current memory when it sends the list.
struct AheadUpload { D3D12Buffer* buffer; Upload next; };
struct AheadUploads {
    std::vector<AheadUpload> list;
    std::unordered_map<Buffer*, size_t> latest;   // buffer -> its last entry in `list`
};
enum : uint32_t { MaxFrameSlots = 4 };   // frameSlots()
// [CHOSEN, not recovered] Textures by number (RhiTextureNumbers.h). The first TextureNumbers places of every heap of KeptViews hold the views of all textures; `mirror` is the same table in memory of
// the processor, for the next heap. A number is given out again only when no list that used it can still be recorded or running. Any thread. Textures keep it alive, so it may outlive the device.
struct TextureTable {
    std::mutex lock;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12DescriptorHeap> mirror;
    uint32_t step = 0, next = 0;
    std::deque<std::pair<uint64_t, uint32_t>> resting;       // the frame it was given back in, and the number
    std::vector<ID3D12DescriptorHeap*> heaps;                // of KeptViews, also those that a newer one took over from
    std::atomic<uint64_t> frame{ 0 };

    bool init(ID3D12Device* d, D3D12_CPU_DESCRIPTOR_HANDLE none)
    {
        device = d;
        step = d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        const D3D12_DESCRIPTOR_HEAP_DESC desc = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, TextureNumbers, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
        if (FAILED(d->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&mirror)))) return false;
        put(mirror.Get(), next++, none);
        return true;
    }
    uint32_t take(D3D12_CPU_DESCRIPTOR_HANDLE view)          // 0: no number is free
    {
        std::lock_guard<std::mutex> guard(lock);
        uint32_t number = 0;
        if (!resting.empty() && resting.front().first + 2 * MaxFrameSlots + 2 <= frame.load()) { number = resting.front().second; resting.pop_front(); }
        else if (next < TextureNumbers) number = next++;
        else {
            static bool told = false;
            if (!told) { told = true; std::fprintf(stderr, "bf2rhi: more than %u textures: the new ones have no number and stay black with openbf2.gfx.bindless\n", static_cast<uint32_t>(TextureNumbers)); }
            return 0;
        }
        put(mirror.Get(), number, view);
        for (ID3D12DescriptorHeap* const h : heaps) put(h, number, view);
        return number;
    }
    void give(uint32_t number)
    {
        if (!number) return;
        std::lock_guard<std::mutex> guard(lock);
        resting.emplace_back(frame.load(), number);
    }
    void join(ID3D12DescriptorHeap* heap)
    {
        std::lock_guard<std::mutex> guard(lock);
        device->CopyDescriptorsSimple(next, heap->GetCPUDescriptorHandleForHeapStart(), mirror->GetCPUDescriptorHandleForHeapStart(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        heaps.push_back(heap);
    }
    void leave(ID3D12DescriptorHeap* heap)
    {
        std::lock_guard<std::mutex> guard(lock);
        heaps.erase(std::remove(heaps.begin(), heaps.end(), heap), heaps.end());
    }

private:
    void put(ID3D12DescriptorHeap* heap, uint32_t number, D3D12_CPU_DESCRIPTOR_HANDLE view)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE to = heap->GetCPUDescriptorHandleForHeapStart();
        to.ptr += static_cast<SIZE_T>(number) * step;
        device->CopyDescriptorsSimple(1, to, view, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    }
};
struct D3D12Texture : Texture {
    std::shared_ptr<TextureTable> table;
    uint32_t number = 0;       // RhiTextureNumbers.h
    ComPtr<ID3D12Resource> resource;
    D3D12_RESOURCE_STATES rest = kShaderRead;
    PoolRef views, targetViews, depthViews;
    D3D12_CPU_DESCRIPTOR_HANDLE view = {};
    uint32_t viewSerial = 0;   // BF2_DX12_VIEWKEEP: the number of the view, never used twice (0: the texture has none)
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> targets, depths; // face * levels + level
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> images;          // UsageStorage: the write view of each level
    std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> depthsReadOnly;  // the same, D3D12_DSV_FLAG_READ_ONLY_*: depth test, no write, readable as a shader resource
    // the swap chain's back buffer: resource and target view follow the current index
    bool swap = false;
    ComPtr<ID3D12Resource> buffers[MaxSwapBuffers];
    D3D12_CPU_DESCRIPTOR_HANDLE bufferViews[MaxSwapBuffers] = {};
    uint32_t bufferCount = SwapBuffers;   // buffers and views in use
    GraveyardRef graveyard;

    ~D3D12Texture() override
    {
        // the swap chain's buffers must go at once, or ResizeBuffers fails; the device is idle then
        if (graveyard && !swap) graveyard->bury(resource.Get());
        if (table) table->give(number);
        if (views) views->give(view);
        if (views)
            for (const auto& h : images) views->give(h);
        if (targetViews)
            for (const auto& h : swap ? std::vector<D3D12_CPU_DESCRIPTOR_HANDLE>(bufferViews, bufferViews + bufferCount)
                                      : targets) targetViews->give(h);
        if (depthViews)
            for (const auto& h : depths) depthViews->give(h);
        if (depthViews)
            for (const auto& h : depthsReadOnly) depthViews->give(h);
    }
};
struct D3D12Shader : Shader { std::vector<uint8_t> code; const std::vector<uint8_t>* byteCode() const override { return &code; } };

// [CHOSEN, not recovered] BF2_DX12_VIEWKEEP=1 (off by default, needs the tables of BF2_DX12_FASTBIND): the texture tables stay in ONE shader visible heap from frame to frame. A draw that uses textures some
// earlier draw used, in any frame, binds the table that is there. Before, every frame copied the descriptors of every draw again, and each frame had heaps of its own. A table is found by the serial
// numbers of its views, which are never used twice, so a table of a texture that is gone is never found again. Descriptors are only ever added; when the heap is nearly full a new list starts with a new
// heap and the old one waits until no frame uses it. Any thread may look up and add.
struct KeptViews {
    enum : uint32_t { Descriptors = 131072, Places = 32768 };   // 4 MB of descriptors
    struct Place { std::atomic<uint64_t> first{ 0 }; uint64_t second = 0; uint32_t at = 0; };   // `first` is written last: a reader that sees it sees the rest
    ComPtr<ID3D12DescriptorHeap> heap;
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = {};
    D3D12_GPU_DESCRIPTOR_HANDLE gpu = {};
    std::unique_ptr<Place[]> places{ new Place[Places] };
    std::mutex lock;                               // adding
    uint32_t begin = 0;                            // the tables start here; in front of them stands TextureTable, if there is one
    std::atomic<uint32_t> used{ 0 }, tables{ 0 };
    uint64_t retired = 0;                          // the frame a newer heap took over
    bool nearlyFull() const { return used.load(std::memory_order_relaxed) - begin > Descriptors / 4 * 3 || tables.load(std::memory_order_relaxed) > Places / 2; }
    const Place* find(uint64_t first, uint64_t second) const
    {
        for (uint32_t i = static_cast<uint32_t>(first >> 32) & (Places - 1);; i = (i + 1) & (Places - 1)) {
            const uint64_t here = places[i].first.load(std::memory_order_acquire);
            if (!here) return nullptr;
            if (here == first && places[i].second == second) return &places[i];
        }
    }
    void add(uint64_t first, uint64_t second, uint32_t at)
    {
        uint32_t i = static_cast<uint32_t>(first >> 32) & (Places - 1);
        while (places[i].first.load(std::memory_order_relaxed)) i = (i + 1) & (Places - 1);
        places[i].second = second;
        places[i].at = at;
        places[i].first.store(first, std::memory_order_release);
        tables.fetch_add(1, std::memory_order_relaxed);
    }
};
// One draw of a joined command (openbf2.gfx.bindless 2): all that may differ between the draws of one ExecuteIndirect. The order is that of joinedSig_.
#pragma pack(push, 4)
struct JoinedDraw {
    D3D12_GPU_VIRTUAL_ADDRESS vertexConstants, pixelConstants;     // b0 of both
    uint32_t numbers[TextureNumberWords];
    D3D12_VERTEX_BUFFER_VIEW vertices;                             // stream 0
    D3D12_INDEX_BUFFER_VIEW indices;
    D3D12_DRAW_INDEXED_ARGUMENTS draw;
};
#pragma pack(pop)
static_assert(sizeof(JoinedDraw) == 100, "the card reads it without gaps");

// The states of a pipeline for the values of a level and its settings (RhiSteady.h).
struct D3D12Steady : SteadyWatch {
    using SteadyWatch::SteadyWatch;
    ComPtr<ID3D12PipelineState> states[MostStates];     // number n is written before accept() and stays
    GraveyardRef graveyard;
    ~D3D12Steady() override
    {
        if (!graveyard) return;
        for (auto& s : states) if (s) graveyard->bury(s.Get());
    }
};
struct D3D12Pipeline : Pipeline {
    ComPtr<ID3D12PipelineState> state;
    D3D12_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    bool scissor = false;
    GraveyardRef graveyard;
    // Shader model 6 (RhiSixTwin.h): the same with DXIL. `six` is set once, before `sixReady`
    ComPtr<ID3D12PipelineState> six;
    bool sixByNumber = false;   // RhiTextureNumbers.h
    std::shared_ptr<D3D12Steady> steady;   // set before `sixReady`, may be null
    std::atomic<bool> sixReady{ false };
    ~D3D12Pipeline() override
    {
        if (!graveyard) return;
        graveyard->bury(state.Get());
        if (six) graveyard->bury(six.Get());
    }
};
struct D3D12Sampler : Sampler {
    PoolRef pool;
    D3D12_CPU_DESCRIPTOR_HANDLE handle = {};
    ~D3D12Sampler() override { if (pool) pool->give(handle); }
};
struct D3D12Query : Query {
    std::vector<uint32_t> slots; // one per stretch of an occlusion query, one for a timestamp
    std::atomic<uint64_t> fence{ 0 };   // 0: ended but not executed yet. Atomic: BF2_DX_FASTQUERY reads it from the draw thread without a lock
    std::atomic<bool> ended{ false };
    bool running = false;
    // QueryKind::Picture: memory of the processor that the graphics card writes, open all the time
    ComPtr<ID3D12Resource> staging;
    const uint8_t* map = nullptr;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT place = {};
    uint32_t width = 0, height = 0, row = 0;   // row: bytes without the gap
    Format format = Format::Unknown;
};

// [CHOSEN, not recovered] BF2_DX12_FRAMESLOTS=<2..4> (2 without it): how many frames have transient memory of their own (upload pages, allocators, descriptor heaps). With two the submit thread cannot
// begin a frame before the graphics card is done with the frame two before it, whatever the frame limit of the draw thread says, and a list for the next frame (BF2_DX12_CTXRECORD) can only be recorded
// after that. More slots cost memory, not delay: how far the CPU runs ahead is still decided by the draw thread (BF2_DX_FRAMES, BF2_DX_FRAMEFENCE, BF2_DX_PACEMS).
inline uint32_t frameSlots()
{
    static const uint32_t n = [] { const char* e = std::getenv("BF2_DX12_FRAMESLOTS"); const int v = e ? std::atoi(e) : 0; return v < 2 ? 2u : v > 4 ? 4u : static_cast<uint32_t>(v); }();
    return n;
}

struct Frame {
    ComPtr<ID3D12CommandAllocator> allocator;
    uint64_t fence = 0;
    std::vector<Upload> pages;
    size_t page = 0;
    uint32_t roomy = 0;        // reclaims in a row that found most pages unused (D3D12Device::reclaim)
    uint32_t pageUsed = 0;
    std::vector<Upload> large; // allocations bigger than a page
    uint64_t uploaded = 0;
    std::vector<ComPtr<ID3D12DescriptorHeap>> viewHeaps;
    size_t viewHeap = 0;
    uint32_t viewUsed = 0;
    uint32_t imageTables = 0;  // texture dispatches so far (D3D12Device::imageHeap_)
    std::vector<std::shared_ptr<Object>> retained;
    std::vector<ComPtr<ID3D12DescriptorHeap>> retiredHeaps;
    std::vector<uint32_t> gpuSlots; // [TEMP] BF2_DX_GPUTIME: first timestamp slot of each list of the frame
    std::vector<uint64_t> gpuSubmitted; // [TEMP] BF2_DX_GPUTIME: QueryPerformanceCounter when each of those lists went to the queue
};

using BufferStates = FlatStates<ID3D12Resource, D3D12_RESOURCE_STATES>;

struct Allocation { ID3D12Resource* resource = nullptr; uint32_t offset = 0; uint8_t* cpu = nullptr; D3D12_GPU_VIRTUAL_ADDRESS gpu = 0; };

// Device::health: what the card finished, and whether Windows took it away.
struct D3D12Health final : Device::Health {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence;
    std::atomic<uint64_t> sent{ 0 };
    std::string text() override
    {
        const HRESULT removed = device->GetDeviceRemovedReason();
        const uint64_t done = fence->GetCompletedValue();   // UINT64_MAX after the device was removed
        const char* const name = removed == DXGI_ERROR_DEVICE_HUNG ? " (hung: work it could not finish)" : removed == DXGI_ERROR_DEVICE_REMOVED ? " (gone from the system)" :
                                 removed == DXGI_ERROR_DEVICE_RESET ? " (reset by Windows)" : removed == DXGI_ERROR_DRIVER_INTERNAL_ERROR ? " (fault inside the driver)" : "";
        char out[200];
        if (FAILED(removed)) std::snprintf(out, sizeof out, "the graphics card was removed: 0x%08lx%s", static_cast<unsigned long>(removed), name);
        else std::snprintf(out, sizeof out, "the graphics card is there and finished %llu of %llu pieces of work%s", static_cast<unsigned long long>(done),
                           static_cast<unsigned long long>(sent.load()), done < sent.load() ? ": it stands still or works on one" : ": it waits for the game");
        return out;
    }
};

struct Replayer;
class D3D12Device final : public Device {
public:
    std::shared_ptr<Health> health() override { return health_; }
    ~D3D12Device() override;
    bool init(const DeviceDesc& desc, std::string& error);
    void startQueueThread(const DeviceDesc& desc);   // BF2_DX12_QUEUETHREAD, after init

    BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) override;
    TextureRef createTexture(const TextureDesc& desc) override;
    ShaderRef createShader(Stage stage, const void* bytecode, size_t size) override;
    bool compilesPipelines() const override { return true; }
    PipelineRef createPipeline(const PipelineDesc& desc) override;
    int shaderModel() const override { return shaderModel_; }
    bool addSix(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, bool byNumber) override;
    void shareSix(Pipeline& from, Pipeline& to) override;
    std::shared_ptr<SteadyWatch> watchSteady(Pipeline& pipeline, const std::vector<SteadyPart>& parts) override;
    bool addSteady(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel) override;
    void useSix(bool on) override { sixAsked_.store(on, std::memory_order_relaxed); }
    std::shared_ptr<HostMemory> createHostMemory(uint32_t size) override;
    BufferRef createHostBuffer(BufferKind kind, uint32_t size, uint8_t*& cpu) override;
    uint64_t submittedTicket() override { return open_ || owesSignal_ || !mergePending_.empty() ? signalled_ + 1 : signalled_; }   // what is not executed yet ends before the next signal
    bool ticketDone(uint64_t ticket) override { return fence_->GetCompletedValue() >= ticket; }
    bool ticketWait(uint64_t ticket, uint32_t milliseconds) override
    {
        if (milliseconds && !ticketDone(ticket)) {
            static thread_local HANDLE own = CreateEventW(nullptr, FALSE, FALSE, nullptr);   // event_ belongs to the submit thread's wait()
            if (own && SUCCEEDED(fence_->SetEventOnCompletion(ticket, own))) WaitForSingleObject(own, milliseconds);
        }
        return true;
    }
    bool takesNumbers() const override { return numbers_ != nullptr; }
    bool supportsCompute() const override { return computeRoot_ && drawIndirectSig_; }
    bool supportsTextureCompute() const override { return imageRoot_ && imageHeap_; }
    uint32_t shadingRateTile() const override { return rateTile_; }
    void takeCoarseDraws(unsigned long long& all, unsigned long long& coarse) override { all = rateDraws_.exchange(0); coarse = coarseDraws_.exchange(0); }
    PipelineRef createTextureComputePipeline(const void* bytecode, size_t size) override;
    bool supportsForeignWork() const override { return supportsTextureCompute(); }
    void* nativeDevice() override { return device_.Get(); }
    PipelineRef createComputePipeline(const void* bytecode, size_t size) override;
    SamplerRef createSampler(const SamplerState& state) override;
    uint64_t frameNumber() const override { return frameNumber_; }
    uint32_t supportedSamples(Format format, uint32_t requested) override
    {
        const FormatInfo f = formatInfo(format);
        for (uint32_t n = std::min<uint32_t>(requested, 8); n > 1; --n) {
            D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS q = {};
            q.Format = f.view;
            q.SampleCount = n;
            if (SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &q, sizeof q)) && q.NumQualityLevels > 0) return n;
        }
        return 1;
    }
    void submit(const CommandList& list) override { submitList(list, nullptr); }
    void submitOwned(CommandList& list) override { submitList(list, &list); }
    // BF2_DX12_EXECLAZY=1 (off by default), or the most draws one native list may hold (1 = 200). Before, every piece of a frame (BF2_DX_CHUNK) went to the GPU with an ExecuteCommandLists and a Signal
    // of its own, also when the next piece was waiting already. Now the submit thread sends only when nothing waits, at that many draws, and at the present.
    static uint32_t execLazy()
    {
        static const uint32_t v = [] { const char* e = std::getenv("BF2_DX12_EXECLAZY"); const int n = e ? std::atoi(e) : 0; return n <= 0 ? 0u : n == 1 ? 200u : static_cast<uint32_t>(n); }();
        return v;
    }
    bool holdsLists() const override { return execLazy() != 0; }
    bool takeSubmitTimes(SubmitTimes& out) override
    {
        out.execute = timeExecute_.exchange(0); out.present = timePresent_.exchange(0); out.wait = timeWait_.exchange(0); out.executes = countExecutes_.exchange(0); out.signals = countSignals_.exchange(0);
        return true;
    }
    std::atomic<uint64_t> timeExecute_{ 0 }, timePresent_{ 0 }, timeWait_{ 0 }, countExecutes_{ 0 }, countSignals_{ 0 };
    static uint64_t ticks() { LARGE_INTEGER now; QueryPerformanceCounter(&now); return static_cast<uint64_t>(now.QuadPart); }
    struct TimeInto {
        std::atomic<uint64_t>& sum;
        const uint64_t start = ticks();
        explicit TimeInto(std::atomic<uint64_t>& s) : sum(s) {}
        ~TimeInto() { sum.fetch_add(ticks() - start, std::memory_order_relaxed); }
    };
    // ExecuteCommandLists for all paths, counted and timed.
    void send(UINT count, ID3D12CommandList* const* lists)
    {
        if (queueThread_.active()) {
            GpuQueueThread::Op& op = queueThread_.next();
            op.kind = GpuQueueThread::Op::Lists;
            op.lists.assign(lists, lists + count);
            queueThread_.push();
            return;
        }
        sendNow(count, lists);
    }
    void sendNow(UINT count, ID3D12CommandList* const* lists)
    {
        TimeInto time(timeExecute_);
        const slowframe::Zone zone("ExecuteCommandLists");
        countExecutes_.fetch_add(1, std::memory_order_relaxed);
        queue_->ExecuteCommandLists(count, lists);
    }
    // [CHOSEN, not recovered] BF2_DX12_SENDFEW=<n> (off by default, 1 = 3; needs EXECLAZY and QUEUETHREAD): the native lists of a frame, recorded ahead or by the submit thread, are collected and go
    // to the graphics card in a few groups. Every ExecuteCommandLists and every Signal is a packet of its own for Windows and the card, and between two packets the card does nothing: 13 of them in a
    // frame of 0.8 ms cost more than the drawing. A group goes out early only when the card has finished everything it was given, at most n - 1 times in a frame; the rest goes with the present, which
    // also has the only signal for it. A list that copies into buffers is sent as a group of its own, because buffers go back to the common state only between groups.
    static uint32_t sendFew()
    {
        static const uint32_t v = [] {
            const char* e = std::getenv("BF2_DX12_SENDFEW");
            const int n = e ? std::atoi(e) : 0;
            const char* const q = std::getenv("BF2_DX12_QUEUETHREAD");
            if (n <= 0 || !execLazy() || !q || std::atoi(q) <= 0) return 0u;
            return n == 1 ? 3u : static_cast<uint32_t>(n);
        }();
        return v;
    }
    enum : size_t { FewMost = 32 };   // lists in one group; only reached without presents (loading)
    void sendHeld() override
    {
        if (!sendFew()) { if (draws_) execute(); return; }
        if (groups_ + 1 < sendFew() && (open_ || !mergePending_.empty()) && fence_->GetCompletedValue() >= signalled_) execute();
    }
    void submitList(const CommandList& list, CommandList* owned);   // owned: the same list when its references may be taken
    void submitBatch(const CommandList* const* lists, size_t count) override;
    uint32_t parallelWorkers() const override { return parallelWorkers_; }
    // [CHOSEN, not recovered] BF2_DX12_CTXRECORD=1 (off by default), see Device::recordAhead in Rhi.h.
    bool recordsAhead() const override { return aheadOn_; }
    std::shared_ptr<RecordedList> recordAhead(const CommandList& list, uint64_t frame) override;
    bool submitRecorded(RecordedList& recorded, uint64_t frame) override { return submitRecordedImpl(recorded, frame, false); }
    bool submitRecordedMerge(RecordedList& recorded, uint64_t frame) override { return submitRecordedImpl(recorded, frame, true); }
    void flushRecorded() override { if (!sendFew()) flushCollected(); }   // SENDFEW: the caller's end of a batch is no reason to send
    void flushCollected();
    void sendCollected();       // without the signal: owesSignal_
    bool endedEvents(const CommandList& list);
    void presentSignal() { if (owesSignal_) flushCollected(); else signal(); }
    bool owesSignal_ = false;   // lists are sent and no signal follows them yet
    uint32_t groups_ = 0;       // SENDFEW: groups sent in this frame
    std::vector<std::shared_ptr<Object>> collectedQueries_;   // ended in collected lists: their fence number is that of the signal behind the group
    bool submitRecordedImpl(RecordedList& recorded, uint64_t frame, bool merge);
    std::vector<ID3D12CommandList*> mergePending_;   // BF2_DX12_EXECMERGE: recorded native lists collected for one ExecuteCommandLists (submit thread only)
    QueryRef createQuery(QueryKind kind) override;
    QueryRef createPictureQuery(uint32_t width, uint32_t height, Format format) override;
    bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) override;
    int queryPoll(const QueryRef& query) override;
    uint64_t presentsFinished() override
    {
        std::lock_guard<std::mutex> lock(presentLock_);
        const uint64_t done = fence_->GetCompletedValue();
        while (!presentFences_.empty() && presentFences_.front() <= done) { presentFences_.pop_front(); ++presentsDone_; }
        return presentsDone_;
    }
    uint32_t framesNotFinished() override
    {
        const uint64_t done = fence_->GetCompletedValue();
        uint32_t n = 0;
        const Frame* const current = &frames_[frameNumber_ % frameSlots()];   // the frame being recorded is counted as queued by the caller
        for (const Frame& f : frames_) if (&f != current && f.fence > done) ++n;
        return n;
    }
    void queryWait(const QueryRef& query, uint32_t milliseconds) override;
    bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) override;
    bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) override;
    TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) override;
    TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) override;
    void hideWindow(bool hidden) override { hidden_.store(hidden); }
    bool showing() override { return shows_.load() != 0; }
    void leaveFullScreen() override;
    bool setHdrOutput(bool on) override { hdrWanted_ = on; return true; }
    bool screenLight(void* monitor, bool again, ScreenLight& out) override
    {
        if (!again && !hdrScreen_.changed()) return false;
        out = hdrScreen_.look(monitor);
        return true;
    }
    bool inFullScreen() override;
    bool present(uint32_t interval) override;
    const std::string& adapterName() const override { return adapter_; }
    std::string memoryText() override;
    std::mutex largeLock_;                   // of largeSpare_: a list recorded ahead allocates for the next frame slot at the same time
    std::vector<Upload> largeSpare_;         // allocate(): upload memory above a page that a finished frame gave back 
    std::atomic<uint32_t> uploadsMade_{ 0 };  // upload buffers made since the start; BF2_DX_GPUTIME tells how many a frame made
    uint32_t uploadsTold_ = 0;               // at the last line of BF2_DX_GPUTIME
    std::atomic<uint32_t> pagesKept_{ 0 };   // BF2_DX_MEMLOG: upload pages of all frame slots
    ComPtr<IDXGIAdapter3> adapter3_;         // BF2_DX_MEMLOG
    std::string lastError() const override;
    std::vector<std::string> debugMessages() override;

private:
    friend struct Replayer;
    friend struct PreSink;
    bool check(HRESULT hr, const char* what);
    bool makeState(const PipelineDesc& desc, D3D12_SHADER_BYTECODE vertex, D3D12_SHADER_BYTECODE pixel, ComPtr<ID3D12PipelineState>& state, D3D12_PRIMITIVE_TOPOLOGY& topology);
    // Shader model 6. Lists are recorded up to MaxFrameSlots - 1 frames ahead, so a change counts from a frame that nobody records yet: sixFrom_ = that frame * 2 + the new value.
    void stepSix();        // submit thread, when a frame begins
    bool sixIn(uint64_t frame) const { const uint64_t from = sixFrom_.load(std::memory_order_acquire); return (frame >= from >> 1) == ((from & 1) != 0) && from; }
    ID3D12PipelineState* stateOf(const D3D12Pipeline& p) const { return p.sixReady.load(std::memory_order_acquire) && sixIn(workingFrame()) ? p.six.Get() : p.state.Get(); }
    int shaderModel_ = 0;
    std::mutex sixLock_;   // D3D12Pipeline::six
    std::atomic<bool> sixAsked_{ false };
    std::atomic<uint64_t> sixFrom_{ 0 };
    uint32_t sixQuiet_ = 0;
    bool createRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize);
    ComPtr<ID3D12Resource> committed(D3D12_HEAP_TYPE heap, const D3D12_RESOURCE_DESC& desc,
                                     D3D12_RESOURCE_STATES state, const char* what, const D3D12_CLEAR_VALUE* clear = nullptr);
    ComPtr<ID3D12Resource> placed(const D3D12_RESOURCE_DESC& desc, D3D12_RESOURCE_STATES state, const char* what, bool& used);   // BF2_DX12_MEMBLOCKS. Null: use committed()
    void named(ID3D12Resource* resource, const D3D12_RESOURCE_DESC& desc, D3D12_HEAP_TYPE heap, const char* what);
    Upload uploadBuffer(uint32_t size);
    Allocation allocate(uint32_t size, uint32_t alignment);
    void signal();
    void open();
    void execute(bool collect = false);   // collect: BF2_DX12_SENDFEW may keep the list for the next group
    void wait(uint64_t value);
    void waitIdle();
    void reclaim(Frame& frame);
    void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                 UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES);
    void beginSegment(D3D12Query& query);
    void endSegment(D3D12Query& query);
    // The first `count` slots of the table are written; the caller asks for fewer than all only when the shader reads no slot past them (BF2_DX12_FASTBIND).
    D3D12_GPU_DESCRIPTOR_HANDLE viewTable(Texture* const* textures, uint32_t count = TableSize);
    // Parallel recording (BF2_DX12_PARALLEL=<workers>, default 0 = off). These take resourceLock_ while lists record at once.
    D3D12_GPU_DESCRIPTOR_HANDLE viewTableShared(Texture* const* textures, ID3D12DescriptorHeap*& heap, uint32_t count = TableSize);
    D3D12_GPU_DESCRIPTOR_HANDLE samplerTableShared(Sampler* const* samplers, ID3D12DescriptorHeap*& heap);
    ID3D12DescriptorHeap* currentViewHeapShared();
    ID3D12DescriptorHeap* samplerHeapShared();
    bool updateDynamic(D3D12Buffer& b, uint32_t offset, const void* data, uint32_t size, bool discard);
    // BF2_DX12_CTXRECORD: a recording thread takes descriptor tables in blocks (the lock once per block, the CopyDescriptors outside it), so several recorders do not queue on resourceLock_ for every draw.
    struct ViewBlock { ID3D12DescriptorHeap* heap = nullptr; D3D12_CPU_DESCRIPTOR_HANDLE cpu = {}; D3D12_GPU_DESCRIPTOR_HANDLE gpu = {}; uint32_t left = 0; /* descriptors */ };
    D3D12_GPU_DESCRIPTOR_HANDLE viewTableBlock(ViewBlock& block, Texture* const* textures, ID3D12DescriptorHeap*& heap, uint32_t count = TableSize);
    Upload takeDynamicUpload(D3D12Buffer& b);   // BF2_DX12_CTXRECORD: memory for a discard that a recording thread does (a retired one the GPU is done with, or a new one)
    void recordParallel(const CommandList* const* lists, size_t count, const std::vector<size_t>& groupStart);
    bool ensureRecorders(size_t count);
    D3D12_GPU_DESCRIPTOR_HANDLE samplerTable(Sampler* const* samplers);
    ID3D12DescriptorHeap* currentViewHeap();
    static bool fastTables() { static const bool on = [] { const char* e = std::getenv("BF2_DX12_FASTBIND"); const int n = e ? std::atoi(e) : 0; return n == 1 || (n > 0 && ((n >> 1) & 2)); }(); return on; }   // Replayer::FastTables
    static bool viewKeep() { static const bool on = [] { const char* e = std::getenv("BF2_DX12_VIEWKEEP"); return e && e[0] == '1'; }(); return on; }
    KeptViews* keptForList();   // BF2_DX12_VIEWKEEP, start of a list: the heap it uses to its end (null: the switch is off or no heap could be made)
    bool keptTable(KeptViews& kept, Texture* const* textures, uint32_t count, D3D12_GPU_DESCRIPTOR_HANDLE& out);
    bool newSamplerHeap();
    void releaseChain();

    ComPtr<IDXGIFactory4> factory_;
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12Fence> fence_;
    HANDLE event_ = nullptr;
    uint64_t signalled_ = 0;
    ComPtr<ID3D12GraphicsCommandList> list_;
    bool open_ = false;
    // BF2_DX12_QUEUETHREAD
    GpuQueueThread queueThread_;
    void runQueued(GpuQueueThread::Op& op);
    std::deque<std::pair<ComPtr<ID3D12GraphicsCommandList>, uint64_t>> sentLists_;   // the serial list objects handed over, with the number to wait for before the next Reset
    UINT backIndex_ = 0;                          // the back buffer this frame draws to
    std::atomic<HRESULT> queuedPresent_{ S_OK };  // the first present that failed on the queue thread
    std::atomic<bool> backMissed_{ false };       // a counted index was not the real one
    uint32_t presentsInStep_ = 0;                 // presents since the chain was made or since a miss: the first ones are waited for and compared
    std::mutex presentLock_;                 // [TEMP] BF2_DX_INPUTLAT: the signal values taken after each Present (submit thread writes, draw thread reads)
    std::deque<uint64_t> presentFences_;
    uint64_t presentsDone_ = 0;
    uint32_t draws_ = 0;

    // Parallel recording: one command list and one allocator per frame in flight for each bf2rhi list of a batch, a worker
    // pool, and a lock for the shared transient data (upload pages, descriptor heaps) while they record.
    struct Recorder {
        ComPtr<ID3D12GraphicsCommandList> list;
        ComPtr<ID3D12CommandAllocator> allocator[MaxFrameSlots];
        uint64_t sentAt = 0;   // BF2_DX12_QUEUETHREAD: not reset before the queue thread is past this number
    };
    struct Pool {
        std::vector<std::thread> threads;
        std::mutex lock;
        std::condition_variable wake, done;
        std::function<void(size_t)> job;
        size_t count = 0, finished = 0;
        size_t next = 0;   // guarded by lock, like count and finished
        uint64_t generation = 0;
        bool claim(size_t& index);
        bool stop = false;
        void start(uint32_t workers);
        void run(size_t tasks, const std::function<void(size_t)>& fn);
        void shutdown();
    };
    uint32_t parallelWorkers_ = 0;
    std::vector<Recorder> recorders_;
    // BF2_DX12_CTXRECORD: native lists that other threads record before the submit thread reaches them. A recorder is busy from recordAhead until its list object is destroyed. The shared transient data
    // (upload pages, descriptor heaps) are taken under resourceLock_, which stays locked for every list when the switch is on (parallelActive_), the serial replay included.
    // slotFrame_ / frameSlotReady(): the frame whose slot is reclaimed; a list is only recorded in the frame that is ready, and the submit thread cannot leave
    // that frame before the list is sent, because the present of the frame comes after the list in the queue.
    // [CHOSEN, not recovered] BF2_DX12_PASSKEEP=1 (off by default; turns BF2_DX12_BARRIERBATCH on). A frame is many command lists (one per drawing context and piece), and most of them draw into the
    // same colour and depth textures. Each list took its targets from "read by shaders" to "drawn into" and back, so the graphics card had to finish all drawing and unpack the depth buffer at every
    // list border. Now the way back at the end of a list stays open here (`carried_`), and the first pass of the next list cancels it when it draws into the same textures. A list that is recorded
    // ahead (BF2_DX12_CTXRECORD) does not know the list in front of it: it leaves out the barriers of its first pass and of its end, and the submit thread puts in what is still needed between them.
    // What is left goes to the list before the present, a readback, a wait for the card and BF2_DX12_PARALLEL lists.
    struct PassEdges {
        bool on = false, opened = false;
        std::vector<D3D12_RESOURCE_BARRIER> entry, exit, sent;   // sent: =2 only, what stands in the list itself
    };
    // =2: the texture barriers of all lists are followed in the order the queue gets them; each must start in the state the one before left (self check counter PASSKEEP).
    static bool passCheck()
    {
        static const bool on = [] { const char* e = std::getenv("BF2_DX12_PASSKEEP"); const bool v = e && std::atoi(e) == 2; if (v) bf2selfcheck::get("PASSKEEP"); return v; }();
        return on;
    }
    std::map<std::pair<ID3D12Resource*, UINT>, D3D12_RESOURCE_STATES> followed_;   // submit thread
    void follow(const std::vector<D3D12_RESOURCE_BARRIER>& sent)
    {
        static bf2selfcheck::Counter& check = bf2selfcheck::get("PASSKEEP");
        for (const D3D12_RESOURCE_BARRIER& b : sent) {
            if (b.Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION || b.Transition.pResource->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_BUFFER) continue;
            const auto key = std::make_pair(b.Transition.pResource, b.Transition.Subresource);
            const auto at = followed_.find(key);
            check.note(at != followed_.end() ? at->second != b.Transition.StateBefore : b.Transition.StateBefore != kShaderRead && b.Transition.StateBefore != D3D12_RESOURCE_STATE_PRESENT);
            followed_[key] = b.Transition.StateAfter;
        }
    }
    void followedAtRest()   // at the present: nothing may still be a target
    {
        static bf2selfcheck::Counter& check = bf2selfcheck::get("PASSKEEP");
        for (const auto& f : followed_) check.note(f.second != kShaderRead && f.second != D3D12_RESOURCE_STATE_PRESENT);
        followed_.clear();
    }
    static bool passKeep()
    {
        static const bool on = [] { const char* e = std::getenv("BF2_DX12_PASSKEEP"); return e && std::atoi(e) > 0; }();
        return on;
    }
    static bool drawnInto(D3D12_RESOURCE_STATES s)
    {
        return s == D3D12_RESOURCE_STATE_RENDER_TARGET || s == D3D12_RESOURCE_STATE_DEPTH_WRITE || (s & D3D12_RESOURCE_STATE_DEPTH_READ) != 0;
    }
    // Moves the barriers of pass targets out of `from`: those into a pass (`begin`) or those back to the rest state.
    static void takeTargets(std::vector<D3D12_RESOURCE_BARRIER>& from, std::vector<D3D12_RESOURCE_BARRIER>& to, bool begin)
    {
        size_t left = 0;
        for (const D3D12_RESOURCE_BARRIER& b : from) {
            const D3D12_RESOURCE_STATES in = begin ? b.Transition.StateAfter : b.Transition.StateBefore, rest = begin ? b.Transition.StateBefore : b.Transition.StateAfter;
            if (drawnInto(in) && rest == kShaderRead) to.push_back(b); else from[left++] = b;
        }
        from.resize(left);
    }
    std::vector<D3D12_RESOURCE_BARRIER> carried_;   // submit thread. The textures live at least until the frame slot is reclaimed, and settleCarried() runs before that
    std::atomic<uint64_t> keptPasses_{ 0 }, fixedPasses_{ 0 };   // [TEMP] list borders without / with barriers, for one log line. RETIRE-WHEN the switch is settled
    void settleCarried();
    void joinCarried(PassEdges& edges);
    struct AheadList final : RecordedList {
        D3D12Device* device = nullptr;
        Recorder* recorder = nullptr;
        std::vector<std::shared_ptr<Object>> objects;
        uint32_t draws = 0;
        AheadUploads uploads;   // dynamic buffers this list renamed: published when it is sent
        PassEdges edges;        // BF2_DX12_PASSKEEP
        ~AheadList() override { if (device && recorder) device->releaseAhead(recorder); }
    };
    Recorder* acquireAhead();
    void releaseAhead(Recorder* recorder);
    bool aheadOn_ = false;
    std::atomic<uint64_t> slotFrame_[MaxFrameSlots];   // the frame each slot has been reclaimed for (present() or an early reclaim by a recording thread)
    std::vector<std::pair<ComPtr<ID3D12DescriptorHeap>, uint64_t>> aheadRetired_;   // old sampler heaps and the frame they were retired in (resourceLock_)
    // The frame whose slot the calling thread works in: the submit thread's, or the one a recordAhead is recording for.
    static uint64_t& recordFrame() { static thread_local uint64_t frame = ~0ull; return frame; }
    uint64_t workingFrame() const { const uint64_t r = recordFrame(); return r != ~0ull ? r : frameNumber_.load(); }
    Frame& workingSlot() { return frames_[workingFrame() % frameSlots()]; }
    bool frameSlotReady(uint64_t frame);
    std::atomic<int> aheadOutstanding_{ 0 };   // recorders busy: no mid-frame reclaim while above 0
    std::atomic<int> aheadRecording_{ 0 };     // recordAhead calls in progress (from their start: before the size check and the slot check)
    std::mutex aheadGate_;                     // a mid-frame reclaim tests both counters and reclaims under it; recordAhead takes its place in aheadRecording_ under it
    std::mutex aheadLock_;
    std::vector<std::unique_ptr<Recorder>> aheadAll_;
    std::vector<Recorder*> aheadFree_;
    Pool pool_;
    std::mutex resourceLock_;
    std::atomic<bool> parallelActive_{ false };
    Frame frames_[MaxFrameSlots];
    std::atomic<uint64_t> frameNumber_{ 0 };
    ComPtr<ID3D12RootSignature> root_;
    // RhiTextureNumbers.h. Null: the card, Windows or the switches of the start do not allow it. Then root_ has no parameters for it.
    std::shared_ptr<TextureTable> numbers_;
    ComPtr<ID3D12CommandSignature> joinedSig_;       // struct JoinedDraw
    std::atomic<uint64_t> joinedDraws_{ 0 }, joinedCalls_{ 0 }, numberedDraws_{ 0 };
    std::atomic<uint64_t> steadyDraws_{ 0 }, watchedDraws_{ 0 };    // RhiSteady.h: draws with the values written in, and draws that could have them
    uint64_t joinedTold_ = 0, joinedFrames_ = 0;
    void tellJoined();
    std::shared_ptr<D3D12Health> health_;
    ComPtr<ID3D12RootSignature> computeRoot_;       // BF2_DX12_COMPUTE: b0 = 16 root constants, t0-t3 root SRV, u0-u3 root UAV
    ComPtr<ID3D12CommandSignature> drawIndirectSig_; // one DrawIndexedArguments per record
    GraveyardRef graveyard_ = std::make_shared<Graveyard>();

    PoolRef views_, targetViews_, depthViews_, samplers_;
    ComPtr<ID3D12RootSignature> imageRoot_;         // texture dispatches: b0, b1, a table of t0-t15 and u0-u7, two fixed samplers
    ComPtr<ID3D12DescriptorHeap> imageHeap_;        // their tables, a part for each frame slot. Null: the card cannot do it. Submit thread only
    uint32_t rateTile_ = 0;                         // shadingRateTile()
    bool rateDry_ = false;                          // BF2_DX12_COARSETILE
    std::atomic<unsigned long long> rateDraws_{ 0 }, coarseDraws_{ 0 };
    bool imageLoads_ = false;                       // typed UAV load of the optional formats
    D3D12_CPU_DESCRIPTOR_HANDLE nullView_ = {}, nullImage_ = {}, nullSampler_ = {};
    uint32_t viewStep_ = 0, samplerStep_ = 0;
    ComPtr<ID3D12DescriptorHeap> samplerHeap_;
    uint32_t samplerUsed_ = 0;
    std::map<std::array<uint64_t, MaxTextures>, uint32_t> samplerTables_;   // one key per distinct set of samplers (no heap key)
    struct SamplerRecent { std::array<uint64_t, MaxTextures> key; uint32_t at = 0; bool set = false; };
    SamplerRecent samplerRecent_[64];   // the sets asked for last, in front of the map; emptied with it
    bool partialTables_ = false;        // the adapter allows descriptor tables with unset entries (resource binding tier 2 or higher)
    bool heapsChanged_ = true;
    // [CHOSEN, not recovered] BF2_DX12_VIEWCACHE=1|2 (off by default): a texture table with the same list of source descriptors as an earlier one of this frame and heap is not copied again, the earlier slice is bound.
    // The key is the list itself (compared word for word, the hash only picks the entry), the slice stays valid until the frame ends. =2 counts the hits and the hash matches that differ.
    // The handle of a view is not its content: viewGeneration_ counts every shader resource view written into the CPU heap (texture creation), an entry is served only while it is unchanged.
    struct ViewCacheEntry { uint64_t stamp = 0, generation = 0; D3D12_CPU_DESCRIPTOR_HANDLE sources[TableSize] = {}; D3D12_GPU_DESCRIPTOR_HANDLE out = {}; };
    ViewCacheEntry viewCache_[128];
    std::atomic<uint32_t> viewReclaims_{0};   // raised by reclaim(): part of the view cache stamp (a reclaim in the middle of a frame leaves frame and heap number as they were, but overwrites the heaps)
    std::atomic<uint64_t> viewGeneration_{ 0 };
    std::atomic<uint32_t> viewSerials_{ 0 };
    std::atomic<KeptViews*> kept_{ nullptr };
    std::mutex keptLock_;                          // making a new one
    std::vector<std::unique_ptr<KeptViews>> keptAll_;
    std::atomic<uint64_t> viewStatHits_{ 0 }, viewStatMisses_{ 0 }, viewStatCollisions_{ 0 }, viewStatStale_{ 0 };

    ComPtr<ID3D12QueryHeap> occlusionHeap_, timestampHeap_;
    ComPtr<ID3D12Resource> occlusionData_, timestampData_;
    // [TEMP] BF2_DX_GPUTIME=1: a timestamp at the start and at the end of each command list, read back when the frame is reclaimed. RETIRE-WHEN the GPU-versus-CPU question is answered.
    ComPtr<ID3D12QueryHeap> gpuTimeHeap_;
    ComPtr<ID3D12Resource> gpuTimeData_;
    bool gpuTime_ = false;
    uint32_t gpuTimeNext_ = 0;
    uint64_t gpuPrevEnd_ = 0, gpuFrequency_ = 0;
    double gpuBusy_ = 0, gpuLongest_ = 0, gpuGap_ = 0;
    double gpuDelay_ = 0, gpuDelayMax_ = 0;   // ms from the submit of a list to the end of its GPU work (queue wait + work)
    // [TEMP] BF2_GFX_DX12_DRED: the serial command list gets a name (sequence, frame) and the last 32 executed lists are remembered, so the device-removed report names the list that hung.
    struct ListInfo { uint64_t seq = 0, frame = 0; uint32_t draws = 0; };
    ListInfo listInfo_[32];
    uint64_t listSeq_ = 0;
    std::atomic<uint64_t> statBarriers_{ 0 }, statPasses_{ 0 }, statCbBytes_{ 0 }, statCopies_{ 0 }, statUploads_{ 0 }, statDraws_{ 0 };   // [TEMP] BF2_DX_GPUTIME: what the replay asks of the GPU, per frame
    uint64_t gpuLists_ = 0, gpuReports_ = 0;
    static constexpr uint32_t GpuTimeSlots = 512;
    uint32_t occlusionNext_ = 0, timestampNext_ = 0;
    std::vector<std::shared_ptr<Object>> running_;    // occlusion queries between begin and end
    std::vector<std::shared_ptr<Object>> unexecuted_; // ended queries waiting for the next execute

    std::mutex pendingLock_;
    // What has to be in a resource before any list uses it: the initial data of a static buffer, or zeros in a place that was used before (BF2_DX12_MEMBLOCKS). One of buffer and texture is set.
    struct Pending { std::shared_ptr<D3D12Buffer> buffer; std::shared_ptr<D3D12Texture> texture; std::vector<uint8_t> bytes; };
    std::vector<Pending> pending_;
    void fillPending(Replayer& to, const std::vector<Pending>& pending, Frame& frame);
    std::unique_ptr<MemoryBlocks> blocks_;   // BF2_DX12_MEMBLOCKS
    std::shared_ptr<D3D12Buffer> zeros_;     // ZeroBytes of zeros on the card, made when the first place is used again
    enum : uint32_t { ZeroBytes = 1u << 20 };
    BufferStates bufferStates_; // of the open list; buffers decay when it ends

    ComPtr<IDXGISwapChain3> chain_;
    HANDLE latency_ = nullptr;
    // [CHOSEN, not recovered] Swap chain depth and the DXGI frame latency limit. Defaults are the old values (2 buffers, latency FramesInFlight).
    // BF2_DX12_BUFFERS=<2..4> and BF2_DX12_LATENCY=<1..4> change them: a CPU limit on frames ahead alone does not limit the DXGI queue.
    uint32_t swapBuffers_ = SwapBuffers, maxLatency_ = FramesInFlight;
    HWND window_ = nullptr;
    UINT chainFlags_ = 0;
    bool tearing_ = false, fullscreen_ = false;
    bool hdrWanted_ = false, hdrChain_ = false;   // openbf2.gfx.hdr: asked for / Windows reads the numbers of chain_ as HDR10
    HdrScreen hdrScreen_;
    bool nameColours();
    std::atomic<bool> hidden_{ false };      // hideWindow
    std::atomic<int> shows_{ 0 };            // showing: counted up before hidden_ is read
    std::shared_ptr<D3D12Texture> back_;

    ComPtr<ID3D12InfoQueue> messages_;
    bool validate_ = false;
    std::vector<std::string> invalid_;
    std::string adapter_;
    mutable std::mutex errorLock_;
    std::mutex sharedLock_;                                         // the two below: createShader
    std::map<std::array<uint64_t, 4>, std::weak_ptr<Shader>> shared_;
    size_t sharedSweep_ = 1024;
    unsigned reported_ = 0;
    std::string error_;
};

// BF2_DX12_KEEPALIVE_LOG: printed once at the first device loss. `va` = the page fault address from DRED, 0 = unknown.
static void keepAliveDump(uint64_t va)
{
    KeepAlive& keep = keepAlive();
    static std::atomic<bool> done{ false };
    if (!keep.log || done.exchange(true)) return;   // the first caller prints (the DRED block comes first and has the address)
    std::lock_guard<std::mutex> ring(keep.ring.lock);
    const size_t n = keep.ring.entries.size();
    std::fprintf(stderr, "[keepalive] device loss at presented frame %llu%s\n", static_cast<unsigned long long>(keep.frame.load()), va ? "" : " (no page fault address)");
    int shown = 0;
    if (va)
        for (size_t k = 0; k < n; ++k) {
            const KeepRing::Entry& e = keep.ring.entries[k];
            if (e.key && e.va && va >= e.va && va < e.va + e.size) {
                std::fprintf(stderr, "[keepalive] ADDRESS MATCH '%s' %llu bytes at 0x%llx: created frame %llu thread %08x, %s\n", e.name, static_cast<unsigned long long>(e.size), static_cast<unsigned long long>(e.va),
                             static_cast<unsigned long long>(e.createFrame), e.thread, e.releaseFrame ? "released" : "not released");
                if (e.releaseFrame) std::fprintf(stderr, "[keepalive]   released at frame %llu by thread %08x\n", static_cast<unsigned long long>(e.releaseFrame - 1), e.releaseThread);
                ++shown;
            }
        }
    for (size_t k = 1; k <= n && shown < 20; ++k) {   // newest created first: the released ones among them
        const KeepRing::Entry& e = keep.ring.entries[(keep.ring.next + n - k) % n];
        if (!e.key || !e.releaseFrame) continue;
        std::fprintf(stderr, "[keepalive] recently released '%s' %llu bytes at 0x%llx: created frame %llu thread %08x, released frame %llu thread %08x\n", e.name, static_cast<unsigned long long>(e.size),
                     static_cast<unsigned long long>(e.va), static_cast<unsigned long long>(e.createFrame), e.thread, static_cast<unsigned long long>(e.releaseFrame - 1), e.releaseThread);
        ++shown;
    }
}

bool D3D12Device::check(HRESULT hr, const char* what)
{
    if (SUCCEEDED(hr)) return true;
    char text[200];
    const HRESULT removed = device_ ? device_->GetDeviceRemovedReason() : S_OK;
    if (FAILED(removed) && std::getenv("BF2_GFX_DX12_DRED")) {
        static bool reported = false;
        ComPtr<ID3D12DeviceRemovedExtendedData> data;
        if (!reported && SUCCEEDED(device_.As(&data))) {
            reported = true;
            D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT crumbs = {};
            if (SUCCEEDED(data->GetAutoBreadcrumbsOutput(&crumbs))) {
                for (const D3D12_AUTO_BREADCRUMB_NODE* n = crumbs.pHeadAutoBreadcrumbNode; n; n = n->pNext) {
                    const UINT done = n->pLastBreadcrumbValue ? *n->pLastBreadcrumbValue : 0;
                    if (done < n->BreadcrumbCount)
                        std::fprintf(stderr, "[TEMP dx dred] list '%ls' stopped at command %u of %u (op %d), last done op %d\n", n->pCommandListDebugNameW ? n->pCommandListDebugNameW : L"(unnamed)", done,
                                     n->BreadcrumbCount, done < n->BreadcrumbCount ? int(n->pCommandHistory[done]) : -1,
                                     done ? int(n->pCommandHistory[done - 1]) : -1);
                }
            }
            D3D12_DRED_PAGE_FAULT_OUTPUT fault = {};
            if (SUCCEEDED(data->GetPageFaultAllocationOutput(&fault)) && fault.PageFaultVA) keepAliveDump(fault.PageFaultVA);
            if (fault.PageFaultVA)
                std::fprintf(stderr, "[TEMP dx dred] page fault at GPU address 0x%llx\n", static_cast<unsigned long long>(fault.PageFaultVA));
            // what lives at, or was just freed at, the faulting address (resources are named in committed(): what, size, heap)
            for (int pass = 0; pass < 2; ++pass) {
                const D3D12_DRED_ALLOCATION_NODE* a = pass ? fault.pHeadRecentFreedAllocationNode : fault.pHeadExistingAllocationNode;
                for (int i = 0; a && i < 8; ++i, a = a->pNext)
                    std::fprintf(stderr, "[TEMP dx dred] %s allocation: type %d name '%ls'\n", pass ? "RECENTLY FREED" : "existing", static_cast<int>(a->AllocationType), a->ObjectNameW ? a->ObjectNameW : L"(unnamed)");
            }
            for (uint64_t k = 0, last = listSeq_; k < 8 && k < last; ++k) {
                const ListInfo& li = listInfo_[(last - k) % 32];
                std::fprintf(stderr, "[TEMP dx dred] executed list %llu frame %llu draws %u\n", static_cast<unsigned long long>(li.seq), static_cast<unsigned long long>(li.frame), li.draws);
            }
        }
    }
    if (FAILED(removed)) keepAliveDump(0);   // without DRED: only the recently released ones
    std::snprintf(text, sizeof text, "%s failed (0x%08lx, device removed reason 0x%08lx)", what,
                  static_cast<unsigned long>(hr), static_cast<unsigned long>(removed));
    std::lock_guard<std::mutex> lock(errorLock_);
    error_ = text;
    // a failed draw or present is silent on the way up, so the log gets the first ones
    if (reported_ < 32) {
        ++reported_;
        std::fprintf(stderr, "bf2dx12: %s\n", text);
        std::fflush(stderr);
    }
    return false;
}

std::string D3D12Device::lastError() const
{
    std::lock_guard<std::mutex> lock(errorLock_);
    return error_;
}

bool D3D12Device::init(const DeviceDesc& desc, std::string& error)
{
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    auto create = d3d12 ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(d3d12, "D3D12CreateDevice")) : nullptr;
    auto serialize = d3d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
                                 GetProcAddress(d3d12, "D3D12SerializeRootSignature")) : nullptr;
    typedef HRESULT(WINAPI * CreateFactory)(UINT, REFIID, void**);
    auto createFactory = dxgi ? reinterpret_cast<CreateFactory>(GetProcAddress(dxgi, "CreateDXGIFactory2")) : nullptr;
    if (!create || !serialize || !createFactory) {
        error = "d3d12.dll is not available";
        return false;
    }
    validate_ = desc.debugLayer;
    if (const char* v = std::getenv("BF2_DX12_PARALLEL")) {   // [CHOSEN, not recovered] lists recorded at once; 0 = off
        parallelWorkers_ = static_cast<uint32_t>(std::max(0, std::min(8, std::atoi(v))));
        if (parallelWorkers_) pool_.start(parallelWorkers_);
    }
    for (uint64_t i = 0; i < MaxFrameSlots; ++i) slotFrame_[i].store(i);   // frame 0 and 1 start on fresh slots
    if (const char* v = std::getenv("BF2_DX12_CTXRECORD")) {   // [CHOSEN, not recovered] lists recorded by the context workers; 0 or unset = off
        aheadOn_ = v[0] == '1';
        if (aheadOn_ && parallelWorkers_) {   // both walk recorders_ (reclaim) while the other grows it: not together
            std::fprintf(stderr, "[ctx] BF2_DX12_CTXRECORD refused: it cannot run together with BF2_DX12_PARALLEL\n");
            aheadOn_ = false;
        }
        if (aheadOn_) parallelActive_ = true;   // every upload and descriptor table goes through resourceLock_ from now on
    }
    if (std::getenv("BF2_GFX_DX12_DRED")) {
        // [TEMP dx dred] Device Removed Extended Data: a GPU hang names the last command it ran (breadcrumbs) and the page
        // fault address. RETIRE-WHEN the DX12 hang on real vertex data is fixed.
        auto debugInterface = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(GetProcAddress(d3d12, "D3D12GetDebugInterface"));
        ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dred;
        if (debugInterface && SUCCEEDED(debugInterface(IID_PPV_ARGS(&dred)))) {
            dred->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            dred->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            std::fprintf(stderr, "[TEMP dx dred] DRED breadcrumbs and page fault data on\n");
        } else std::fprintf(stderr, "[TEMP dx dred] DRED not available (needs the Windows 10 1809 runtime)\n");
    }
    if (desc.debugLayer) {
        auto debugInterface = reinterpret_cast<PFN_D3D12_GET_DEBUG_INTERFACE>(GetProcAddress(d3d12, "D3D12GetDebugInterface"));
        ComPtr<ID3D12Debug> debug;
        if (debugInterface && SUCCEEDED(debugInterface(IID_PPV_ARGS(&debug)))) {
            debug->EnableDebugLayer();
            ComPtr<ID3D12Debug1> more;
            if (desc.gpuValidation && SUCCEEDED(debug.As(&more))) more->SetEnableGPUBasedValidation(TRUE);
        }
    }
    if (FAILED(createFactory(0, IID_PPV_ARGS(&factory_)))) {
        error = "CreateDXGIFactory2 failed";
        return false;
    }
    ComPtr<IDXGIAdapter> adapter;
    if (desc.software) factory_->EnumWarpAdapter(IID_PPV_ARGS(&adapter));
    else adapter = bestAdapter(factory_.Get());
    const HRESULT hr = create(adapter.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device),
                              reinterpret_cast<void**>(device_.GetAddressOf()));
    if (FAILED(hr)) {
        check(hr, "D3D12CreateDevice");
        error = lastError();
        return false;
    }
    for (int model = 0x66; model >= 0x60 && !shaderModel_; --model) {     // the runtime refuses a number that it does not know
        D3D12_FEATURE_DATA_SHADER_MODEL highest = { static_cast<D3D_SHADER_MODEL>(model) };
        if (SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &highest, sizeof highest))) shaderModel_ = (highest.HighestShaderModel >> 4) * 10 + (highest.HighestShaderModel & 15);
    }
    if (const char* const forced = std::getenv("BF2_DX12_SHADERMODEL")) shaderModel_ = std::atoi(forced);      // test bench
    D3D12_FEATURE_DATA_D3D12_OPTIONS options = {};
    partialTables_ = SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options)) && options.ResourceBindingTier >= D3D12_RESOURCE_BINDING_TIER_2;
    imageLoads_ = options.TypedUAVLoadAdditionalFormats != FALSE;
    D3D12_FEATURE_DATA_D3D12_OPTIONS6 rates = {};
    if (SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6, &rates, sizeof rates)) && rates.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_2)
        rateTile_ = rates.ShadingRateImageTileSize;
    // Test bench: everything but the two calls of the card, on a computer whose card cannot do it.
    if (const char* const forced = std::getenv("BF2_DX12_COARSETILE")) if (!rateTile_) { rateTile_ = static_cast<uint32_t>(std::max(0, std::atoi(forced))); rateDry_ = true; }
    DXGI_ADAPTER_DESC info = {};
    if (adapter) adapter.As(&adapter3_);
    if (adapter && SUCCEEDED(adapter->GetDesc(&info)))
        for (const wchar_t* c = info.Description; *c; ++c) adapter_ += *c < 128 ? static_cast<char>(*c) : '?';
    if (desc.debugLayer && SUCCEEDED(device_.As(&messages_))) {
        // no optimised clear value is declared for any target
        D3D12_MESSAGE_ID hide[] = { D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
                                    D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE };
        D3D12_INFO_QUEUE_FILTER filter = {};
        filter.DenyList.NumIDs = 2;
        filter.DenyList.pIDList = hide;
        messages_->AddStorageFilterEntries(&filter);
        // written as they come: a serious one ends the process before debugMessages() is asked
        ComPtr<ID3D12InfoQueue1> live;
        if (SUCCEEDED(device_.As(&live))) {
            DWORD cookie = 0;
            live->RegisterMessageCallback(
                [](D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID, LPCSTR text, void*) {
                    if (severity > D3D12_MESSAGE_SEVERITY_ERROR) return;
                    std::fprintf(stderr, "bf2dx12: %s\n", text);
                    std::fflush(stderr);
                },
                D3D12_MESSAGE_CALLBACK_FLAG_NONE, nullptr, &cookie);
        }
    }
    const D3D12_COMMAND_QUEUE_DESC queue = { D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };
    if (!check(device_->CreateCommandQueue(&queue, IID_PPV_ARGS(&queue_)), "CreateCommandQueue") ||
        !check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "CreateFence")) {
        error = lastError();
        return false;
    }
    health_ = std::make_shared<D3D12Health>();
    health_->device = device_;
    health_->fence = fence_;
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    for (Frame& f : frames_)
        if (!check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&f.allocator)),
                   "CreateCommandAllocator")) {
            error = lastError();
            return false;
        }
    if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames_[0].allocator.Get(), nullptr,
                                          IID_PPV_ARGS(&list_)), "CreateCommandList") || !createRoot(serialize)) {
        error = lastError();
        return false;
    }
    list_->Close();

    if (MemoryBlocks::wanted()) {
        blocks_.reset(new MemoryBlocks(device_.Get()));
        std::fprintf(stderr, "bf2rhi: textures and static buffers get their place in blocks of %u MB (BF2_DX12_MEMBLOCKS)\n", MemoryBlocks::wanted());
    }
    views_ = std::make_shared<DescriptorPool>();
    views_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    targetViews_ = std::make_shared<DescriptorPool>();
    targetViews_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    depthViews_ = std::make_shared<DescriptorPool>();
    depthViews_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    samplers_ = std::make_shared<DescriptorPool>();
    samplers_->init(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
    viewStep_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    samplerStep_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);

    nullView_ = views_->take();
    D3D12_SHADER_RESOURCE_VIEW_DESC none = {};
    none.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    none.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    none.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    none.Texture2D.MipLevels = 1;
    device_->CreateShaderResourceView(nullptr, &none, nullView_);
    if (numbers_ && !numbers_->init(device_.Get(), nullView_)) { check(E_FAIL, "the table of all textures"); numbers_.reset(); }
    nullImage_ = views_->take();
    D3D12_UNORDERED_ACCESS_VIEW_DESC noImage = {};
    noImage.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    noImage.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
    device_->CreateUnorderedAccessView(nullptr, nullptr, &noImage, nullImage_);
    nullSampler_ = samplers_->take();
    D3D12_SAMPLER_DESC plain = {};
    plain.AddressU = plain.AddressV = plain.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    plain.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    plain.MaxLOD = D3D12_FLOAT32_MAX;
    plain.MaxAnisotropy = 1;
    device_->CreateSampler(&plain, nullSampler_);
    if (!newSamplerHeap()) {
        error = lastError();
        return false;
    }

    D3D12_QUERY_HEAP_DESC q = { D3D12_QUERY_HEAP_TYPE_OCCLUSION, QueryHeapSize, 0 };
    D3D12_RESOURCE_DESC b = {};
    b.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    b.Width = QueryHeapSize * 8;
    b.Height = b.DepthOrArraySize = b.MipLevels = 1;
    b.SampleDesc.Count = 1;
    b.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (!check(device_->CreateQueryHeap(&q, IID_PPV_ARGS(&occlusionHeap_)), "CreateQueryHeap")) {
        error = lastError();
        return false;
    }
    q.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    check(device_->CreateQueryHeap(&q, IID_PPV_ARGS(&timestampHeap_)), "CreateQueryHeap");
    occlusionData_ = committed(D3D12_HEAP_TYPE_READBACK, b, D3D12_RESOURCE_STATE_COPY_DEST, "query readback");
    timestampData_ = committed(D3D12_HEAP_TYPE_READBACK, b, D3D12_RESOURCE_STATE_COPY_DEST, "query readback");
    if (!occlusionData_ || !timestampData_ || !timestampHeap_) {
        error = lastError();
        return false;
    }
    if (std::getenv("BF2_DX_GPUTIME") || slowframe::on()) {
        D3D12_QUERY_HEAP_DESC g = { D3D12_QUERY_HEAP_TYPE_TIMESTAMP, GpuTimeSlots, 0 };
        D3D12_RESOURCE_DESC gb = b;
        gb.Width = GpuTimeSlots * 8;
        gpuTime_ = check(device_->CreateQueryHeap(&g, IID_PPV_ARGS(&gpuTimeHeap_)), "CreateQueryHeap gpu time")
            && (gpuTimeData_ = committed(D3D12_HEAP_TYPE_READBACK, gb, D3D12_RESOURCE_STATE_COPY_DEST, "gpu time readback")) != nullptr
            && SUCCEEDED(queue_->GetTimestampFrequency(&gpuFrequency_));
    }
    return true;
}

// b0..b3 of each stage as root descriptors, t0..t15 and s0..s15 of each stage as tables.
bool D3D12Device::createRoot(PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serialize)
{
    static_assert(RootCount == 2 * MaxConstantSlots + 4, "the constant slots, then the four tables");
    D3D12_ROOT_PARAMETER p[RootNumberedCount] = {};
    D3D12_DESCRIPTOR_RANGE ranges[4] = {};
    // RhiTextureNumbers.h: behind the others, so nothing changes for the shaders that do not know them. Three kinds of texture look at the same places.
    static_assert(static_cast<uint32_t>(TextureNumberSlots) == static_cast<uint32_t>(TableSize), "one number for each slot");
    const char* const wish = std::getenv("BF2_DX12_BINDLESS");
    const bool byNumber = shaderModel_ >= 60 && partialTables_ && viewKeep() && fastTables() && !(wish && wish[0] == '-');
    D3D12_DESCRIPTOR_RANGE every[3] = {};
    for (uint32_t i = 0; i < 3; ++i) {
        every[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        every[i].NumDescriptors = TextureNumbers;
        every[i].RegisterSpace = i + 1;
    }
    p[RootNumbers].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    p[RootNumbers].Constants.RegisterSpace = 1;
    p[RootNumbers].Constants.Num32BitValues = TextureNumberWords;
    p[RootNumbers].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    p[RootNumberTable].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    p[RootNumberTable].DescriptorTable.NumDescriptorRanges = 3;
    p[RootNumberTable].DescriptorTable.pDescriptorRanges = every;
    p[RootNumberTable].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const uint32_t rootCount = byNumber ? RootNumberedCount : RootCount;
    for (uint32_t i = 0; i < 2 * MaxConstantSlots; ++i) {
        p[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        p[i].Descriptor.ShaderRegister = i % MaxConstantSlots;
        p[i].ShaderVisibility = i < MaxConstantSlots ? D3D12_SHADER_VISIBILITY_VERTEX : D3D12_SHADER_VISIBILITY_PIXEL;
    }
    for (uint32_t i = 0; i < 4; ++i) {
        ranges[i].RangeType = i < 2 ? D3D12_DESCRIPTOR_RANGE_TYPE_SRV : D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
        ranges[i].NumDescriptors = TableSize;
        D3D12_ROOT_PARAMETER& out = p[RootVertexViews + i];
        out.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        out.DescriptorTable.NumDescriptorRanges = 1;
        out.DescriptorTable.pDescriptorRanges = &ranges[i];
        out.ShaderVisibility = i % 2 ? D3D12_SHADER_VISIBILITY_PIXEL : D3D12_SHADER_VISIBILITY_VERTEX;
    }
    D3D12_ROOT_SIGNATURE_DESC d = {};
    d.NumParameters = rootCount;
    d.pParameters = p;
    d.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ComPtr<ID3DBlob> blob, log;
    // [CHOSEN, not recovered] BF2_DX12_ROOT11=1 (off by default): root signature 1.1. Version 1.0 tells the driver that descriptors and constants may still change after they were set, so it
    // must read them late and through the heap. This layer never does that: a table is written before it is set and its place is used again only when the GPU is done with the frame, and constants
    // are complete before the list is executed. The promise is made for descriptors and constants only. Textures stay volatile: a table can stay set while a pass draws into one of its textures.
    if (const char* v = std::getenv("BF2_DX12_ROOT11")) {
        const HMODULE d3d12 = v[0] == '1' ? GetModuleHandleW(L"d3d12.dll") : nullptr;
        const auto versioned = d3d12 ? reinterpret_cast<PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE>(GetProcAddress(d3d12, "D3D12SerializeVersionedRootSignature")) : nullptr;
        D3D12_FEATURE_DATA_ROOT_SIGNATURE feature = { D3D_ROOT_SIGNATURE_VERSION_1_1 };
        if (versioned && SUCCEEDED(device_->CheckFeatureSupport(D3D12_FEATURE_ROOT_SIGNATURE, &feature, sizeof feature)) && feature.HighestVersion >= D3D_ROOT_SIGNATURE_VERSION_1_1) {
            D3D12_ROOT_PARAMETER1 q[RootNumberedCount] = {};
            D3D12_DESCRIPTOR_RANGE1 stable[4] = {};
            for (uint32_t i = 0; i < 2 * MaxConstantSlots; ++i) {
                q[i].ParameterType = p[i].ParameterType;
                q[i].ShaderVisibility = p[i].ShaderVisibility;
                q[i].Descriptor.ShaderRegister = p[i].Descriptor.ShaderRegister;
                q[i].Descriptor.Flags = D3D12_ROOT_DESCRIPTOR_FLAG_DATA_STATIC_WHILE_SET_AT_EXECUTE;
            }
            for (uint32_t i = 0; i < 4; ++i) {
                stable[i].RangeType = ranges[i].RangeType;
                stable[i].NumDescriptors = ranges[i].NumDescriptors;
                stable[i].Flags = i < 2 ? D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE : D3D12_DESCRIPTOR_RANGE_FLAG_NONE;   // samplers have no data flags
                D3D12_ROOT_PARAMETER1& out = q[RootVertexViews + i];
                out.ParameterType = p[RootVertexViews + i].ParameterType;
                out.ShaderVisibility = p[RootVertexViews + i].ShaderVisibility;
                out.DescriptorTable.NumDescriptorRanges = 1;
                out.DescriptorTable.pDescriptorRanges = &stable[i];
            }
            D3D12_DESCRIPTOR_RANGE1 changing[3] = {};
            for (uint32_t i = 0; i < 3; ++i) {
                changing[i].RangeType = every[i].RangeType;
                changing[i].NumDescriptors = every[i].NumDescriptors;
                changing[i].RegisterSpace = every[i].RegisterSpace;
                changing[i].Flags = static_cast<D3D12_DESCRIPTOR_RANGE_FLAGS>(D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
            }
            q[RootNumbers].ParameterType = p[RootNumbers].ParameterType;
            q[RootNumbers].Constants = p[RootNumbers].Constants;
            q[RootNumbers].ShaderVisibility = p[RootNumbers].ShaderVisibility;
            q[RootNumberTable].ParameterType = p[RootNumberTable].ParameterType;
            q[RootNumberTable].DescriptorTable.NumDescriptorRanges = 3;
            q[RootNumberTable].DescriptorTable.pDescriptorRanges = changing;
            q[RootNumberTable].ShaderVisibility = p[RootNumberTable].ShaderVisibility;
            D3D12_VERSIONED_ROOT_SIGNATURE_DESC newer = {};
            newer.Version = D3D_ROOT_SIGNATURE_VERSION_1_1;
            newer.Desc_1_1.NumParameters = rootCount;
            newer.Desc_1_1.pParameters = q;
            newer.Desc_1_1.Flags = d.Flags;
            if (FAILED(versioned(&newer, &blob, &log))) blob.Reset();
        }
        std::fprintf(stderr, "bf2rhi: BF2_DX12_ROOT11: root signature %s\n", blob ? "1.1" : "1.0");
    }
    if (!blob && !check(serialize(&d, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &log), "D3D12SerializeRootSignature")) return false;
    if (!check(device_->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&root_)),
               "CreateRootSignature")) return false;
    if (byNumber) {
        numbers_ = std::make_shared<TextureTable>();     // init() fills it
        D3D12_INDIRECT_ARGUMENT_DESC part[6] = {};
        part[0].Type = part[1].Type = D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT_BUFFER_VIEW;
        part[0].ConstantBufferView.RootParameterIndex = RootVertexConstants;
        part[1].ConstantBufferView.RootParameterIndex = RootPixelConstants;
        part[2].Type = D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT;
        part[2].Constant.RootParameterIndex = RootNumbers;
        part[2].Constant.Num32BitValuesToSet = TextureNumberWords;
        part[3].Type = D3D12_INDIRECT_ARGUMENT_TYPE_VERTEX_BUFFER_VIEW;
        part[4].Type = D3D12_INDIRECT_ARGUMENT_TYPE_INDEX_BUFFER_VIEW;
        part[5].Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC sd = {};
        sd.ByteStride = sizeof(JoinedDraw);
        sd.NumArgumentDescs = 6;
        sd.pArgumentDescs = part;
        check(device_->CreateCommandSignature(&sd, root_.Get(), IID_PPV_ARGS(&joinedSig_)), "CreateCommandSignature for joined draws");   // without it each draw goes alone
    }
    // [CHOSEN, not recovered] BF2_DX12_COMPUTE: compute root signature and the indirect draw command signature. A failure here is not fatal: supportsCompute() is then false and the switch refuses.
    {
        D3D12_ROOT_PARAMETER c[1 + MaxComputeSrv + MaxComputeUav] = {};
        c[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        c[0].Constants.ShaderRegister = 0;
        c[0].Constants.Num32BitValues = MaxComputeConstants;
        for (uint32_t i = 0; i < MaxComputeSrv + MaxComputeUav; ++i) {
            D3D12_ROOT_PARAMETER& q = c[1 + i];
            q.ParameterType = i < MaxComputeSrv ? D3D12_ROOT_PARAMETER_TYPE_SRV : D3D12_ROOT_PARAMETER_TYPE_UAV;
            q.Descriptor.ShaderRegister = i < MaxComputeSrv ? i : i - MaxComputeSrv;
            q.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
        }
        D3D12_ROOT_SIGNATURE_DESC cd = {};
        cd.NumParameters = 1 + MaxComputeSrv + MaxComputeUav;
        cd.pParameters = c;
        ComPtr<ID3DBlob> cblob, clog;
        if (SUCCEEDED(serialize(&cd, D3D_ROOT_SIGNATURE_VERSION_1, &cblob, &clog)))
            device_->CreateRootSignature(0, cblob->GetBufferPointer(), cblob->GetBufferSize(), IID_PPV_ARGS(&computeRoot_));
        D3D12_INDIRECT_ARGUMENT_DESC arg = {};
        arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC sd = {};
        sd.ByteStride = sizeof(DrawIndexedArguments);
        sd.NumArgumentDescs = 1;
        sd.pArgumentDescs = &arg;
        device_->CreateCommandSignature(&sd, nullptr, IID_PPV_ARGS(&drawIndirectSig_));
    }
    // [CHOSEN, not recovered] Compute with textures (Rhi.h, ComputeTextureBindings). Not fatal either: supportsTextureCompute() is then false.
    if (imageLoads_) {
        D3D12_DESCRIPTOR_RANGE ranges[2] = {};
        ranges[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[0].NumDescriptors = MaxComputeTextures;
        ranges[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        ranges[1].NumDescriptors = MaxComputeImages;
        ranges[1].OffsetInDescriptorsFromTableStart = MaxComputeTextures;
        D3D12_ROOT_PARAMETER c[3] = {};
        c[0].ParameterType = c[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        c[1].Descriptor.ShaderRegister = 1;
        c[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        c[2].DescriptorTable.NumDescriptorRanges = 2;
        c[2].DescriptorTable.pDescriptorRanges = ranges;
        D3D12_STATIC_SAMPLER_DESC fixed[2] = {};
        for (uint32_t i = 0; i < 2; ++i) {
            fixed[i].Filter = i ? D3D12_FILTER_MIN_MAG_MIP_LINEAR : D3D12_FILTER_MIN_MAG_MIP_POINT;
            fixed[i].AddressU = fixed[i].AddressV = fixed[i].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            fixed[i].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
            fixed[i].MaxAnisotropy = 1;
            fixed[i].MaxLOD = D3D12_FLOAT32_MAX;
            fixed[i].ShaderRegister = i;
        }
        D3D12_ROOT_SIGNATURE_DESC cd = {};
        cd.NumParameters = 3;
        cd.pParameters = c;
        cd.NumStaticSamplers = 2;
        cd.pStaticSamplers = fixed;
        ComPtr<ID3DBlob> cblob, clog;
        HRESULT made = serialize(&cd, D3D_ROOT_SIGNATURE_VERSION_1, &cblob, &clog);
        if (SUCCEEDED(made)) made = device_->CreateRootSignature(0, cblob->GetBufferPointer(), cblob->GetBufferSize(), IID_PPV_ARGS(&imageRoot_));
        if (FAILED(made))
            std::fprintf(stderr, "bf2rhi: no compute with textures: the root signature failed, 0x%08lx %s\n", static_cast<unsigned long>(made), clog ? static_cast<const char*>(clog->GetBufferPointer()) : "");
        const D3D12_DESCRIPTOR_HEAP_DESC h = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, ImageTable * ImageTablesPerFrame * MaxFrameSlots, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
        device_->CreateDescriptorHeap(&h, IID_PPV_ARGS(&imageHeap_));
    }
    return true;
}

D3D12Device::~D3D12Device()
{
    if (queue_ && fence_) waitIdle();
    queueThread_.stop();
    pool_.shutdown();
    for (Frame& f : frames_) f.retained.clear();
    running_.clear();
    unexecuted_.clear();
    pending_.clear();
    zeros_.reset();
    releaseChain();
    {
        std::lock_guard<std::mutex> guard(graveyard_->lock);
        graveyard_->closed = true;
        graveyard_->items.clear();
    }
    blocks_.reset();   // after the last resource that the device itself held
    if (event_) CloseHandle(event_);
}

ComPtr<ID3D12Resource> D3D12Device::committed(D3D12_HEAP_TYPE heap, const D3D12_RESOURCE_DESC& desc,
                                              D3D12_RESOURCE_STATES state, const char* what, const D3D12_CLEAR_VALUE* clear)
{
    D3D12_HEAP_PROPERTIES p = {};
    p.Type = heap;
    ComPtr<ID3D12Resource> out;
    const slowframe::Zone zone(heap == D3D12_HEAP_TYPE_DEFAULT ? "new memory on the graphics card" : "new memory of the processor");
    if (!check(device_->CreateCommittedResource(&p, D3D12_HEAP_FLAG_NONE, &desc, state, clear, IID_PPV_ARGS(&out)), what))
        return nullptr;
    named(out.Get(), desc, heap, what);
    return out;
}

ComPtr<ID3D12Resource> D3D12Device::placed(const D3D12_RESOURCE_DESC& desc, D3D12_RESOURCE_STATES state, const char* what, bool& used)
{
    used = false;
    if (!blocks_) return nullptr;
    const slowframe::Zone zone("a place in the memory of the graphics card");
    ComPtr<ID3D12Resource> out = blocks_->take(desc, state, used);
    if (out) named(out.Get(), desc, D3D12_HEAP_TYPE_DEFAULT, what);
    return out;
}

// The name for the debug layer and the ring of BF2_DX12_KEEPALIVE_LOG.
void D3D12Device::named(ID3D12Resource* out, const D3D12_RESOURCE_DESC& desc, D3D12_HEAP_TYPE heap, const char* what)
{
    wchar_t name[96]; // shown by the debug layer and by PIX
    std::swprintf(name, 96, L"%hs %llux%u heap %d", what, static_cast<unsigned long long>(desc.Width), desc.Height,
                  static_cast<int>(heap));
    out->SetName(name);
    if (keepAlive().log) {
        KeepAlive& keep = keepAlive();
        KeepRing::Entry e = {};
        e.key = out;
        e.va = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ? out->GetGPUVirtualAddress() : 0;
        e.size = device_->GetResourceAllocationInfo(0, 1, &desc).SizeInBytes;
        e.createFrame = keep.frame.load();
        e.thread = threadTag();
        std::snprintf(e.name, sizeof e.name, "%s", what);
        std::lock_guard<std::mutex> ring(keep.ring.lock);
        keep.ring.entries[keep.ring.next] = e;
        keep.ring.next = (keep.ring.next + 1) % keep.ring.entries.size();
    }
}

Upload D3D12Device::uploadBuffer(uint32_t size)
{
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = std::max(1u, size);
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    Upload out;
    uploadsMade_.fetch_add(1, std::memory_order_relaxed);
    out.resource = committed(D3D12_HEAP_TYPE_UPLOAD, d, D3D12_RESOURCE_STATE_GENERIC_READ, "upload buffer");
    if (out.resource) {
        const D3D12_RANGE none = { 0, 0 };
        check(out.resource->Map(0, &none, reinterpret_cast<void**>(&out.map)), "Map upload");
        out.gpu = out.resource->GetGPUVirtualAddress();
    }
    return out;
}

// System memory with write-back caching that the GPU reads over the bus (the heap type of a readback buffer, without its state rules). The processor caches stay coherent for such a heap, so the
// draw thread writes and reads it at full speed; upload memory is write-combined and must not be read.
std::shared_ptr<HostMemory> D3D12Device::createHostMemory(uint32_t size)
{
    if (!size) return nullptr;
    D3D12_HEAP_PROPERTIES p = {};
    p.Type = D3D12_HEAP_TYPE_CUSTOM;
    p.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
    p.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = size;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    auto out = std::make_shared<D3D12HostMemory>();
    if (!check(device_->CreateCommittedResource(&p, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&out->resource)), "host memory")) return nullptr;
    out->graveyard = graveyard_;
    const D3D12_RANGE none = { 0, 0 };   // the GPU never writes it: nothing to read back
    void* map = nullptr;
    if (!check(out->resource->Map(0, &none, &map), "Map host memory")) return nullptr;
    out->resource->SetName(L"BF2_DX_CBDIRECT frame memory");
    out->cpu = static_cast<uint8_t*>(map);
    out->gpu = out->resource->GetGPUVirtualAddress();
    out->size = size;
    return out;
}

BufferRef D3D12Device::createHostBuffer(BufferKind kind, uint32_t size, uint8_t*& cpu)
{
    cpu = nullptr;
    const std::shared_ptr<HostMemory> memory = createHostMemory(size);
    if (!memory) return nullptr;
    D3D12HostMemory& host = static_cast<D3D12HostMemory&>(*memory);
    auto out = std::make_shared<D3D12Buffer>();
    out->graveyard = graveyard_;
    out->size = size;
    out->kind = kind;
    out->host = true;
    out->resource = host.resource;
    out->resource->SetName(L"BF2_DX_LOCKPLACE buffer");
    out->gpu = host.gpu;
    host.resource.Reset();   // the buffer has it now
    cpu = host.cpu;
    return out;
}

Allocation D3D12Device::allocate(uint32_t size, uint32_t alignment)
{
    std::unique_lock<std::mutex> shared(resourceLock_, std::defer_lock);
    if (parallelActive_.load(std::memory_order_relaxed)) shared.lock();
    Frame& f = workingSlot();
    f.uploaded += size;
    Upload* from = nullptr;
    uint32_t offset = 0;
    if (size > UploadPageSize) {
        // The large ones of finished frames are used again: a buffer or texture of this size that changes in every frame made and freed committed memory in every frame.
        Upload large;
        {
            std::lock_guard<std::mutex> guard(largeLock_);
            size_t best = largeSpare_.size();
            for (size_t i = 0; i < largeSpare_.size(); ++i)
                if (largeSpare_[i].bytes >= size && largeSpare_[i].bytes / 2 <= size && (best == largeSpare_.size() || largeSpare_[i].bytes < largeSpare_[best].bytes)) best = i;
            if (best < largeSpare_.size()) {
                large = std::move(largeSpare_[best]);
                largeSpare_.erase(largeSpare_.begin() + static_cast<std::ptrdiff_t>(best));
            }
        }
        if (!large.map) {
            large = uploadBuffer(size);
            large.bytes = size;
        }
        f.large.push_back(std::move(large));
        from = &f.large.back();
    } else {
        offset = align(f.pageUsed, alignment);
        if (f.pages.empty() || offset + size > UploadPageSize) {
            if (!f.pages.empty()) ++f.page;
            offset = 0;
            if (f.page >= f.pages.size()) { f.pages.push_back(uploadBuffer(UploadPageSize)); pagesKept_.fetch_add(1, std::memory_order_relaxed); }
        }
        f.pageUsed = offset + size;
        from = &f.pages[f.page];
    }
    Allocation out;
    if (!from->map) return out;
    out.resource = from->resource.Get();
    out.offset = offset;
    out.cpu = from->map + offset;
    out.gpu = from->gpu + offset;
    return out;
}

void D3D12Device::barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                          UINT subresource)
{
    if (before == after) return;
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = resource;
    b.Transition.Subresource = subresource;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    list_->ResourceBarrier(1, &b);
}

void D3D12Device::beginSegment(D3D12Query& q)
{
    const uint32_t slot = occlusionNext_++ % QueryHeapSize;
    q.slots.push_back(slot);
    q.running = true;
    list_->BeginQuery(occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, slot);
}

void D3D12Device::endSegment(D3D12Query& q)
{
    if (!q.running) return;
    const uint32_t slot = q.slots.back();
    list_->EndQuery(occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, slot);
    list_->ResolveQueryData(occlusionHeap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, slot, 1, occlusionData_.Get(), slot * 8ull);
    q.running = false;
}

void D3D12Device::open()
{
    if (open_) return;
    Frame& f = frames_[frameNumber_ % frameSlots()];
    if (!list_) {   // BF2_DX12_QUEUETHREAD: the last one was handed over; take the oldest that is sent, or make one (it starts open)
        if (!sentLists_.empty() && sentLists_.front().second <= queueThread_.sent()) {
            list_ = std::move(sentLists_.front().first);
            sentLists_.pop_front();
        } else if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, f.allocator.Get(), nullptr, IID_PPV_ARGS(&list_)), "CreateCommandList") || !check(list_->Close(), "command list Close")) {
            list_.Reset();
            return;
        }
    }
    if (!check(list_->Reset(f.allocator.Get(), nullptr), "command list Reset")) return;
    open_ = true;
    draws_ = 0;
    heapsChanged_ = true;
    static const bool dredNames = std::getenv("BF2_GFX_DX12_DRED") != nullptr;
    if (dredNames) {
        wchar_t name[64];
        std::swprintf(name, 64, L"serial list %llu frame %llu", static_cast<unsigned long long>(++listSeq_), static_cast<unsigned long long>(frameNumber_));
        list_->SetName(name);
    }
    if (gpuTime_) list_->EndQuery(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_);
    for (const auto& q : running_) beginSegment(static_cast<D3D12Query&>(*q));
}

void D3D12Device::execute(bool collect)
{
    if (!open_) {
        if (sendFew() && !collect) flushCollected();
        return;
    }
    for (const auto& q : running_) endSegment(static_cast<D3D12Query&>(*q));
    open_ = false;
    const bool changesBuffers = !bufferStates_.empty();
    bufferStates_.clear();
    if (gpuTime_) {
        list_->EndQuery(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_ + 1);
        list_->ResolveQueryData(gpuTimeHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, gpuTimeNext_, 2, gpuTimeData_.Get(), gpuTimeNext_ * 8ull);
        frames_[frameNumber_ % frameSlots()].gpuSlots.push_back(gpuTimeNext_);
        { LARGE_INTEGER now; QueryPerformanceCounter(&now); frames_[frameNumber_ % frameSlots()].gpuSubmitted.push_back(static_cast<uint64_t>(now.QuadPart)); }
        gpuTimeNext_ = (gpuTimeNext_ + 2) % GpuTimeSlots;
    }
    { ListInfo& li = listInfo_[listSeq_ % 32]; li.seq = listSeq_; li.frame = frameNumber_; li.draws = draws_; }
    if (!check(list_->Close(), "command list Close")) return;
    if (sendFew()) {
        if (changesBuffers) sendCollected();
        mergePending_.push_back(list_.Get());
        sentLists_.emplace_back(std::move(list_), queueThread_.issued() + 1);   // the group is the next operation: whatever else goes to the queue sends it first
        list_.Reset();
        collectedQueries_.insert(collectedQueries_.end(), unexecuted_.begin(), unexecuted_.end());
        unexecuted_.clear();
        if (changesBuffers) sendCollected();
        if (!collect || mergePending_.size() >= FewMost) flushCollected();
        return;
    }
    ID3D12CommandList* lists[] = { list_.Get() };
    send(1, lists);
    if (queueThread_.active()) { sentLists_.emplace_back(std::move(list_), queueThread_.issued()); list_.Reset(); }
    signal();
    for (const auto& q : unexecuted_) static_cast<D3D12Query&>(*q).fence = signalled_;
    unexecuted_.clear();
}

// Marks the end of the work given to the queue so far, the present of the swap chain included.
void D3D12Device::signal()
{
    countSignals_.fetch_add(1, std::memory_order_relaxed);
    ++signalled_;
    health_->sent.store(signalled_, std::memory_order_relaxed);
    if (queueThread_.active()) {
        GpuQueueThread::Op& op = queueThread_.next();
        op.kind = GpuQueueThread::Op::Signal;
        op.value = signalled_;
        queueThread_.push();
    } else check(queue_->Signal(fence_.Get(), signalled_), "Signal");
    frames_[frameNumber_ % frameSlots()].fence = signalled_;
    std::lock_guard<std::mutex> guard(graveyard_->lock);
    graveyard_->next = signalled_ + 1;
}

void D3D12Device::wait(uint64_t value)
{
    if (!value || fence_->GetCompletedValue() >= value) return;
    TimeInto time(timeWait_);
    const slowframe::Zone zone("frame end: waits for the graphics card");
    if (FAILED(fence_->SetEventOnCompletion(value, event_)) || WaitForSingleObject(event_, 10000) != WAIT_TIMEOUT) return;
    static std::atomic<unsigned> told{ 0 };
    if (told.fetch_add(1) < 4) std::fprintf(stderr, "bf2rhi: waited 10 s for the graphics card in vain: %s\n", health_->text().c_str());
}

void D3D12Device::waitIdle()
{
    flushCollected();   // BF2_DX12_EXECMERGE: lists that were collected and not sent yet go first (the callers send them before; this is the guard)
    settleCarried();
    execute();
    signal();
    wait(signalled_);
    if (queueThread_.active()) queueThread_.drain();
}

void D3D12Device::startQueueThread(const DeviceDesc& desc)
{
    const char* const e = std::getenv("BF2_DX12_QUEUETHREAD");
    const int n = e ? std::atoi(e) : 0;
    if (n <= 0) return;
    queueThread_.run = [this](GpuQueueThread::Op& op) { runQueued(op); };
    queueThread_.started = desc.queueThreadStart;
    queueThread_.start(n == 1 ? 50u : static_cast<uint32_t>(std::min(n, 2000)));
    std::fprintf(stderr, "bf2dx12: BF2_DX12_QUEUETHREAD: ExecuteCommandLists, Signal and Present run on a thread of their own\n");
}

// On the queue thread.
void D3D12Device::runQueued(GpuQueueThread::Op& op)
{
    switch (op.kind) {
    case GpuQueueThread::Op::Lists:
        sendNow(static_cast<UINT>(op.lists.size()), op.lists.data());
        break;
    case GpuQueueThread::Op::Signal:
        check(queue_->Signal(fence_.Get(), op.value), "Signal");
        break;
    case GpuQueueThread::Op::Present: {
        HRESULT shown;
        { TimeInto time(timePresent_); const slowframe::Zone zone("Present"); shown = chain_->Present(op.interval, op.flags); }
        --shows_;
        slowframe::presented();
        if (FAILED(shown)) { HRESULT none = S_OK; queuedPresent_.compare_exchange_strong(none, shown); }
        if (chain_->GetCurrentBackBufferIndex() != static_cast<UINT>(op.value)) backMissed_.store(true, std::memory_order_release);
        break; }
    }
}

std::string D3D12Device::memoryText()
{
    char text[384];
    DXGI_QUERY_VIDEO_MEMORY_INFO local = {}, shared = {};
    if (adapter3_) {
        adapter3_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local);
        adapter3_->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared);
    }
    std::snprintf(text, sizeof text, "graphics memory %llu of %llu MB, shared %llu MB, upload pages %u MB, %u upload buffers made since the start", static_cast<unsigned long long>(local.CurrentUsage >> 20),
                  static_cast<unsigned long long>(local.Budget >> 20), static_cast<unsigned long long>(shared.CurrentUsage >> 20), (pagesKept_.load() * (UploadPageSize >> 10)) >> 10, uploadsMade_.load());
    if (blocks_) { const size_t length = std::strlen(text); blocks_->text(text + length, sizeof text - length); }
    return text;
}

// The GPU is done with everything the frame used.
void D3D12Device::reclaim(Frame& f)
{
    const slowframe::Zone zone("frame end: takes back the memory of an old frame");
    check(f.allocator->Reset(), "allocator Reset");
    // A level load fills hundreds of MB of pages in one slot, a frame needs a few. They were kept as long as the device lived. After 60 quiet frames all but twice the need go (at least 64 MB stay).
    {
        const size_t used = f.pages.empty() ? 0 : f.page + 1, keep = std::max<size_t>(used * 2, (64u << 20) / UploadPageSize);
        if (f.pages.size() > keep) {
            if (++f.roomy >= 60) {
                for (size_t i = keep; i < f.pages.size(); ++i) graveyard_->bury(f.pages[i].resource.Get());
                pagesKept_.fetch_sub(static_cast<uint32_t>(f.pages.size() - keep), std::memory_order_relaxed);
                f.pages.resize(keep);
                f.roomy = 0;
            }
        } else f.roomy = 0;
    }
    f.page = 0;
    f.pageUsed = 0;
    {   // kept for the next frames, at most 64 MB (a level load uses far more) and 240 presented frames; the oldest are in front
        std::lock_guard<std::mutex> guard(largeLock_);
        const uint64_t now = keepAlive().frame.load(std::memory_order_relaxed);
        for (Upload& u : f.large) {
            u.frame = now;
            if (u.map) largeSpare_.push_back(std::move(u));
        }
        f.large.clear();
        uint64_t total = 0;
        for (const Upload& u : largeSpare_) total += u.bytes;
        while (!largeSpare_.empty() && (total > (64ull << 20) || largeSpare_.front().frame + SpareFrames < now)) {
            total -= largeSpare_.front().bytes;
            graveyard_->bury(largeSpare_.front().resource.Get());   // BF2_DX12_KEEPALIVE: not a plain release
            largeSpare_.erase(largeSpare_.begin());
        }
    }
    f.uploaded = 0;
    f.viewHeap = 0;
    f.viewUsed = 0;
    f.imageTables = 0;
    viewReclaims_.fetch_add(1, std::memory_order_acq_rel);
    f.retained.clear();
    for (const auto& h : f.retiredHeaps) graveyard_->bury(h.Get());
    f.retiredHeaps.clear();
    if (gpuTime_ && !f.gpuSlots.empty()) {
        const uint64_t* t = nullptr;
        D3D12_RANGE all = { 0, GpuTimeSlots * 8ull };
        if (SUCCEEDED(gpuTimeData_->Map(0, &all, reinterpret_cast<void**>(const_cast<uint64_t**>(&t))))) {
            uint64_t gpuClock = 0, cpuClock = 0;
            LARGE_INTEGER qpcFrequency; QueryPerformanceFrequency(&qpcFrequency);
            const bool calibrated = SUCCEEDED(queue_->GetClockCalibration(&gpuClock, &cpuClock));
            size_t at = 0;
            for (uint32_t slot : f.gpuSlots) {
                const uint64_t a = t[slot], e = t[slot + 1];
                if (e < a) continue;
                const double ms = 1000.0 * double(e - a) / double(gpuFrequency_);
                if (calibrated && at < f.gpuSubmitted.size()) {
                    const double endCpu = double(cpuClock) + double(int64_t(e) - int64_t(gpuClock)) / double(gpuFrequency_) * double(qpcFrequency.QuadPart);
                    const double delay = 1000.0 * (endCpu - double(f.gpuSubmitted[at])) / double(qpcFrequency.QuadPart);
                    gpuDelay_ += delay; gpuDelayMax_ = std::max(gpuDelayMax_, delay);
                    if (slowframe::on()) {   // the same clock as the zones of the processor
                        const double toNs = 1e9 / double(qpcFrequency.QuadPart);
                        const int64_t end = static_cast<int64_t>(endCpu * toNs);
                        slowframe::Log::get().zone("card: works on a command list", end - static_cast<int64_t>(ms * 1e6), end);
                    }
                }
                ++at;
                gpuBusy_ += ms;
                gpuLongest_ = std::max(gpuLongest_, ms);
                if (gpuPrevEnd_ && a > gpuPrevEnd_) gpuGap_ += 1000.0 * double(a - gpuPrevEnd_) / double(gpuFrequency_);
                gpuPrevEnd_ = e;
                ++gpuLists_;
            }
            D3D12_RANGE none = { 0, 0 };
            gpuTimeData_->Unmap(0, &none);
            if (++gpuReports_ % 120 == 0) {
                std::fprintf(stderr, "[TEMP gputime] per frame over 120: %.3f ms GPU busy in command lists, longest list %.3f ms, idle between lists %.3f ms, %.1f lists; submit to GPU done: %.3f ms average, %.3f ms longest\n",
                             gpuBusy_ / 120.0, gpuLongest_, gpuGap_ / 120.0, double(gpuLists_) / 120.0, gpuLists_ ? gpuDelay_ / double(gpuLists_) : 0.0, gpuDelayMax_);
                std::fprintf(stderr, "[TEMP gputime] asked of the GPU per frame: %.1f barriers, %.1f passes, %.1f texture uploads, %.1f copies/resolves, %.0f KB of constant buffers\n",
                             statBarriers_.exchange(0) / 120.0, statPasses_.exchange(0) / 120.0, statUploads_.exchange(0) / 120.0, statCopies_.exchange(0) / 120.0, statCbBytes_.exchange(0) / 120.0 / 1024.0);
                const uint32_t made = uploadsMade_.load();
                std::fprintf(stderr, "[TEMP gputime] upload buffers made per frame: %.2f (%u since the start); it must be 0 in play\n", (made - uploadsTold_) / 120.0, made);
                uploadsTold_ = made;
                std::fflush(stderr);
                gpuBusy_ = gpuLongest_ = gpuGap_ = gpuDelay_ = gpuDelayMax_ = 0; gpuLists_ = 0;
            }
        }
        f.gpuSlots.clear();
        f.gpuSubmitted.clear();
    }
    const size_t frameIndex = static_cast<size_t>(&f - frames_);
    for (Recorder& r : recorders_)
        if (r.allocator[frameIndex]) check(r.allocator[frameIndex]->Reset(), "recorder allocator Reset");
    {
        std::lock_guard<std::mutex> lock(aheadLock_);
        for (auto& r : aheadAll_)
            if (r->allocator[frameIndex]) check(r->allocator[frameIndex]->Reset(), "ahead allocator Reset");
    }
    graveyard_->collect(fence_->GetCompletedValue());
    if (blocks_) blocks_->tidy();
}

BufferRef D3D12Device::createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial)
{
    if (kind == BufferKind::Storage && (dynamic || !supportsCompute() || (size & 3u))) { check(E_INVALIDARG, "storage buffer (dynamic, size not a multiple of 4, or no compute)"); return nullptr; }
    auto out = std::make_shared<D3D12Buffer>();
    out->graveyard = graveyard_;
    out->size = size;
    out->kind = kind;
    out->dynamic = dynamic;
    if (dynamic) {
        out->current = uploadBuffer(size);
        if (!out->current.map) return nullptr;
        if (initial) std::memcpy(out->current.map, initial, size);
        return out;
    }
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = std::max(1u, size);
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (kind == BufferKind::Storage) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    bool used = false;
    out->resource = placed(d, D3D12_RESOURCE_STATE_COMMON, "buffer", used);
    if (!out->resource) out->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, D3D12_RESOURCE_STATE_COMMON, "buffer");
    if (!out->resource) return nullptr;
    out->gpu = out->resource->GetGPUVirtualAddress();
    if (initial && size) {
        const uint8_t* bytes = static_cast<const uint8_t*>(initial);
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.push_back({ out, nullptr, std::vector<uint8_t>(bytes, bytes + size) });
    } else if (used) {
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.push_back({ out, nullptr, {} });
    }
    return out;
}

TextureRef D3D12Device::createTexture(const TextureDesc& desc)
{
    const FormatInfo f = formatInfo(desc.format);
    if (f.resource == DXGI_FORMAT_UNKNOWN) {
        check(E_INVALIDARG, "texture format");
        return nullptr;
    }
    const bool storage = (desc.usage & UsageStorage) != 0;
    if (storage && (!supportsTextureCompute() || desc.depth > 1 || desc.cube || desc.samples > 1 || f.depth != DXGI_FORMAT_UNKNOWN || f.block)) {
        check(E_INVALIDARG, "texture a compute shader writes (not a plain 2D texture, or no texture compute)");
        return nullptr;
    }
    auto out = std::make_shared<D3D12Texture>();
    out->graveyard = graveyard_;
    out->width = desc.width;
    out->height = desc.height;
    out->depth = desc.depth;
    out->levels = desc.levels;
    out->format = desc.format;
    out->cube = desc.cube;
    out->usage = desc.usage;
    const uint32_t samples = (desc.samples > 1 && desc.depth <= 1 && !desc.cube && desc.levels == 1 &&
                              (desc.usage & (UsageRenderTarget | UsageDepthStencil))) ? desc.samples : 1;
    out->samples = samples;
    const bool volume = desc.depth > 1;
    const uint32_t faces = desc.cube ? 6 : 1;
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = volume ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = desc.width;
    d.Height = desc.height;
    d.DepthOrArraySize = static_cast<UINT16>(volume ? desc.depth : faces);
    d.MipLevels = static_cast<UINT16>(desc.levels);
    d.Format = f.resource;
    d.SampleDesc.Count = samples;
    if (desc.usage & UsageRenderTarget) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (desc.usage & UsageDepthStencil) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    if (storage) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    // [CHOSEN, not recovered] Cards clear a target fast only to the colour or depth that is named here; to another value they write each pixel. The game clears depth to 1 with stencil 0, colours to
    // black, and the light depth pictures (one or two channels) to 1. A clear to another value stays right. BF2_DX12_CLEARVALUE=0: name none, as before.
    static const bool nameClear = [] { const char* const e = std::getenv("BF2_DX12_CLEARVALUE"); return !e || std::atoi(e) != 0; }();
    D3D12_CLEAR_VALUE clear = {};
    if (desc.usage & UsageDepthStencil) {
        clear.Format = f.depth;
        clear.DepthStencil.Depth = depthClearFor(1.0f, desc.format);
    } else {
        clear.Format = f.view;
        const float value = formatHasFewChannels(desc.format) ? 1.0f : 0.0f;
        for (float& c : clear.Color) c = value;
    }
    const bool target = (desc.usage & (UsageRenderTarget | UsageDepthStencil)) != 0;
    if ((desc.usage & UsageShadingRate) && rateTile_ && !rateDry_) out->rest = static_cast<D3D12_RESOURCE_STATES>(out->rest | D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE);
    bool used = false;
    if (!target && !storage) out->resource = placed(d, out->rest, "texture", used);
    if (!out->resource) out->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, out->rest, "texture", nameClear && target ? &clear : nullptr);
    if (!out->resource) return nullptr;

    out->views = views_;
    out->view = views_->take();
    D3D12_SHADER_RESOURCE_VIEW_DESC v = {};
    v.Format = f.view;
    v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    if (samples > 1) {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DMS; // not read by our shaders; the slot only has to hold a valid view
    } else if (volume) {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
        v.Texture3D.MipLevels = desc.levels;
    } else if (desc.cube) {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        v.TextureCube.MipLevels = desc.levels;
    } else {
        v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        v.Texture2D.MipLevels = desc.levels;
    }
    device_->CreateShaderResourceView(out->resource.Get(), &v, out->view);
    out->viewSerial = viewSerials_.fetch_add(1, std::memory_order_relaxed) + 1;
    if (numbers_ && samples == 1) { out->table = numbers_; out->number = numbers_->take(out->view); }
    viewGeneration_.fetch_add(1, std::memory_order_acq_rel);   // BF2_DX12_VIEWCACHE: a view was (re)written into the CPU heap

    for (uint32_t level = 0; storage && level < desc.levels; ++level) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC u = {};
        u.Format = f.view;
        u.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        u.Texture2D.MipSlice = level;
        out->images.push_back(views_->take());
        device_->CreateUnorderedAccessView(out->resource.Get(), nullptr, &u, out->images.back());
    }
    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < desc.levels; ++level) {
            if (desc.usage & UsageRenderTarget) {
                D3D12_RENDER_TARGET_VIEW_DESC r = {};
                r.Format = f.view;
                if (desc.cube) {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
                    r.Texture2DArray.MipSlice = level;
                    r.Texture2DArray.FirstArraySlice = face;
                    r.Texture2DArray.ArraySize = 1;
                } else if (samples > 1) {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
                } else {
                    r.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
                    r.Texture2D.MipSlice = level;
                }
                out->targetViews = targetViews_;
                out->targets.push_back(targetViews_->take());
                device_->CreateRenderTargetView(out->resource.Get(), &r, out->targets.back());
            }
            if (desc.usage & UsageDepthStencil) {
                D3D12_DEPTH_STENCIL_VIEW_DESC s = {};
                s.Format = f.depth;
                if (desc.cube) {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
                    s.Texture2DArray.MipSlice = level;
                    s.Texture2DArray.FirstArraySlice = face;
                    s.Texture2DArray.ArraySize = 1;
                } else if (samples > 1) {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMS;
                } else {
                    s.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
                    s.Texture2D.MipSlice = level;
                }
                out->depthViews = depthViews_;
                out->depths.push_back(depthViews_->take());
                device_->CreateDepthStencilView(out->resource.Get(), &s, out->depths.back());
                if (!desc.cube && samples <= 1 && (desc.usage & UsageSampled)) {
                    s.Flags = static_cast<D3D12_DSV_FLAGS>(D3D12_DSV_FLAG_READ_ONLY_DEPTH |
                                                           (f.depth == DXGI_FORMAT_D24_UNORM_S8_UINT || f.depth == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? D3D12_DSV_FLAG_READ_ONLY_STENCIL : 0));
                    out->depthsReadOnly.push_back(depthViews_->take());
                    device_->CreateDepthStencilView(out->resource.Get(), &s, out->depthsReadOnly.back());
                }
            }
        }
    }
    if (used) {
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.push_back({ nullptr, out, {} });
    }
    return out;
}

ShaderRef D3D12Device::createShader(Stage stage, const void* bytecode, size_t size)
{
    if (!bytecode || !size) return nullptr;
    // [CHOSEN, not recovered] With RhiPipelineAhead.h: BF2 builds hundreds of effects that hold the same few hundred shaders. Equal byte code gets one object, so the
    // pipeline cache (keyed by shader id) makes one pipeline for all of them and a draw with the next effect does not change the pipeline.
    std::array<uint64_t, 4> key = { { 0, 0, size, static_cast<uint64_t>(stage) } };
    shaderChecksum(bytecode, size, key.data());
    const bool share = PipelineAhead::wanted() && (key[0] | key[1]);
    if (share) {
        std::lock_guard<std::mutex> lock(sharedLock_);
        const auto found = shared_.find(key);
        if (found != shared_.end())
            if (ShaderRef there = found->second.lock()) return there;
    }
    auto out = std::make_shared<D3D12Shader>();
    out->stage = stage;
    const uint8_t* bytes = static_cast<const uint8_t*>(bytecode);
    out->code.assign(bytes, bytes + size);
    out->bindings = reflectBindings(bytecode, size);
    if (stage == Stage::Pixel && (rateTile_ || depthFirstMode() || earlyDepthOn())) reflectCuts(bytecode, size, *out);
    out->content[0] = key[0];
    out->content[1] = key[1];
    if (share) {
        std::lock_guard<std::mutex> lock(sharedLock_);
        std::weak_ptr<Shader>& place = shared_[key];
        if (ShaderRef there = place.lock()) return there;       // another thread was faster
        place = out;
        if (shared_.size() >= sharedSweep_) {
            for (auto it = shared_.begin(); it != shared_.end();) if (it->second.expired()) it = shared_.erase(it); else ++it;
            sharedSweep_ = std::max<size_t>(1024, shared_.size() * 2);
        }
    }
    return out;
}

PipelineRef D3D12Device::createComputePipeline(const void* bytecode, size_t size)
{
    if (!supportsCompute() || !bytecode || !size) return nullptr;
    auto out = std::make_shared<D3D12Pipeline>();
    out->graveyard = graveyard_;
    out->compute = true;
    D3D12_COMPUTE_PIPELINE_STATE_DESC p = {};
    p.pRootSignature = computeRoot_.Get();
    p.CS = { bytecode, size };
    if (!check(device_->CreateComputePipelineState(&p, IID_PPV_ARGS(&out->state)), "CreateComputePipelineState")) return nullptr;
    return out;
}

PipelineRef D3D12Device::createTextureComputePipeline(const void* bytecode, size_t size)
{
    if (!supportsTextureCompute() || !bytecode || !size) return nullptr;
    auto out = std::make_shared<D3D12Pipeline>();
    out->graveyard = graveyard_;
    out->textureCompute = true;
    D3D12_COMPUTE_PIPELINE_STATE_DESC p = {};
    p.pRootSignature = imageRoot_.Get();
    p.CS = { bytecode, size };
    if (!check(device_->CreateComputePipelineState(&p, IID_PPV_ARGS(&out->state)), "CreateComputePipelineState (textures)")) return nullptr;
    return out;
}

// A change counts after the one before it. Back to model 5 at once; to model 6 only after 60 frames without a new pipeline that waits, so the picture does not go to and fro.
void D3D12Device::stepSix()
{
    const uint64_t from = sixFrom_.load(std::memory_order_relaxed), now = frameNumber_.load();
    const bool asked = sixAsked_.load(std::memory_order_relaxed);
    sixQuiet_ = asked ? sixQuiet_ + 1 : 0;
    if (from >> 1 > now || asked == ((from & 1) != 0) || (asked && sixQuiet_ < 60)) return;
    sixFrom_.store((now + MaxFrameSlots) << 1 | (asked ? 1 : 0), std::memory_order_release);
}

// Submit thread, each frame. Every 20 s a line: how many draws were joined, and how many had a steady shader (RhiSteady.h), as a mean of the frames.
void D3D12Device::tellJoined()
{
    const uint64_t now = GetTickCount64();
    ++joinedFrames_;
    if (now < joinedTold_ + 20000) return;
    const double frames = static_cast<double>(joinedFrames_), numbered = static_cast<double>(numberedDraws_.exchange(0)), joined = static_cast<double>(joinedDraws_.exchange(0)), calls = static_cast<double>(joinedCalls_.exchange(0));
    if (joinedTold_ && (numbered > 0 || joined > 0))
        std::fprintf(stderr, "bf2rhi: bindless: %.1f draws a frame have texture numbers; %.1f draws went to the card in %.1f commands\n", numbered / frames, joined / frames, calls / frames);
    const double steady = static_cast<double>(steadyDraws_.exchange(0)), watched = static_cast<double>(watchedDraws_.exchange(0));
    if (joinedTold_ && watched > 0)
        std::fprintf(stderr, "bf2rhi: steady shaders: %.1f of %.1f draws a frame used one\n", steady / frames, watched / frames);
    joinedTold_ = now;
    joinedFrames_ = 0;
}

bool D3D12Device::addSix(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, bool byNumber)
{
    if (byNumber && !numbers_) return false;
    D3D12Pipeline& p = static_cast<D3D12Pipeline&>(pipeline);
    ComPtr<ID3D12PipelineState> made;
    D3D12_PRIMITIVE_TOPOLOGY topology;
    if (vertex.empty() || !makeState(desc, { vertex.data(), vertex.size() }, { pixel.empty() ? nullptr : pixel.data(), pixel.size() }, made, topology)) return false;
    std::lock_guard<std::mutex> lock(sixLock_);
    if (p.sixReady.load()) return true;
    p.six = made;
    p.sixByNumber = byNumber;
    p.sixReady.store(true);
    return true;
}

void D3D12Device::shareSix(Pipeline& from, Pipeline& to)
{
    D3D12Pipeline& a = static_cast<D3D12Pipeline&>(from);
    D3D12Pipeline& b = static_cast<D3D12Pipeline&>(to);
    std::lock_guard<std::mutex> lock(sixLock_);
    if (!a.sixReady.load() || b.sixReady.load()) return;
    b.six = a.six;
    b.sixByNumber = a.sixByNumber;
    b.steady = a.steady;
    b.sixReady.store(true);
}

std::shared_ptr<SteadyWatch> D3D12Device::watchSteady(Pipeline& pipeline, const std::vector<SteadyPart>& parts)
{
    D3D12Pipeline& p = static_cast<D3D12Pipeline&>(pipeline);
    std::lock_guard<std::mutex> lock(sixLock_);
    if (p.sixReady.load()) return nullptr;              // threads that record read `steady` without a lock from here on
    p.steady = std::make_shared<D3D12Steady>(parts);
    p.steady->graveyard = graveyard_;
    return p.steady;
}

bool D3D12Device::addSteady(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel)
{
    D3D12Pipeline& p = static_cast<D3D12Pipeline&>(pipeline);
    if (!p.sixReady.load(std::memory_order_acquire) || !p.steady || p.steady->count() >= SteadyWatch::MostStates) return false;
    D3D12_PRIMITIVE_TOPOLOGY topology;
    return makeState(desc, { vertex.data(), vertex.size() }, { pixel.data(), pixel.size() }, p.steady->states[p.steady->count()], topology);
}

PipelineRef D3D12Device::createPipeline(const PipelineDesc& desc)
{
    const slowframe::Zone zone("makes a pipeline");
    auto vertex = std::static_pointer_cast<D3D12Shader>(desc.vertex);
    auto pixel = std::static_pointer_cast<D3D12Shader>(desc.pixel);
    if (!vertex) return nullptr;
    auto out = std::make_shared<D3D12Pipeline>();
    out->graveyard = graveyard_;
    out->vertexBindings = vertex->bindings;
    if (pixel) out->pixelBindings = pixel->bindings;
    std::memcpy(out->colorFormats, desc.colorFormats, sizeof out->colorFormats);
    out->depthFormat = desc.depthFormat;
    out->samples = std::max(1u, desc.samples);
    out->scissor = desc.raster.scissor;
    if (!makeState(desc, { vertex->code.data(), vertex->code.size() }, pixel ? D3D12_SHADER_BYTECODE{ pixel->code.data(), pixel->code.size() } : D3D12_SHADER_BYTECODE{}, out->state, out->topology)) return nullptr;
    return out;
}

bool D3D12Device::makeState(const PipelineDesc& desc, D3D12_SHADER_BYTECODE vertex, D3D12_SHADER_BYTECODE pixel, ComPtr<ID3D12PipelineState>& state, D3D12_PRIMITIVE_TOPOLOGY& topology)
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {};
    p.pRootSignature = root_.Get();
    p.VS = vertex;
    p.PS = pixel;

    std::vector<D3D12_INPUT_ELEMENT_DESC> elements;
    for (const VertexElement& e : desc.elements)
        elements.push_back({ e.semantic, e.semanticIndex, vertexFormat(e.format), e.stream, e.offset,
                             D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 });
    p.InputLayout = { elements.data(), static_cast<UINT>(elements.size()) };

    p.RasterizerState.FillMode = desc.raster.fill == Fill::Solid ? D3D12_FILL_MODE_SOLID : D3D12_FILL_MODE_WIREFRAME;
    p.RasterizerState.CullMode = desc.raster.cull == Cull::None ? D3D12_CULL_MODE_NONE
                               : desc.raster.cull == Cull::Front ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_BACK;
    p.RasterizerState.DepthClipEnable = TRUE;
    p.RasterizerState.DepthBias = depthBiasSteps(desc.raster.depthBias * depthBiasSign(desc.depthFormat), desc.depthFormat == Format::D16, formatIsFloatDepth(desc.depthFormat));
    p.RasterizerState.SlopeScaledDepthBias = desc.raster.slopeBias * depthBiasSign(desc.depthFormat);   // BF2_DX_REVDEPTH: sign flips

    auto compare = [](Compare c) { return static_cast<D3D12_COMPARISON_FUNC>(static_cast<int>(c) + 1); };
    auto stencil = [](StencilOp op) { return static_cast<D3D12_STENCIL_OP>(static_cast<int>(op) + 1); };
    D3D12_DEPTH_STENCIL_DESC& d = p.DepthStencilState;
    d.DepthEnable = desc.depth.test;
    d.DepthWriteMask = desc.depth.write ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = compare(depthCompareFor(desc.depth.compare, desc.depthFormat));   // BF2_DX_REVDEPTH: LESS <-> GREATER on a reversed depth buffer
    d.StencilEnable = desc.depth.stencil;
    d.StencilReadMask = desc.depth.readMask;
    d.StencilWriteMask = desc.depth.writeMask;
    d.FrontFace = { stencil(desc.depth.front.fail), stencil(desc.depth.front.depthFail),
                    stencil(desc.depth.front.pass), compare(desc.depth.front.compare) };
    d.BackFace = { stencil(desc.depth.back.fail), stencil(desc.depth.back.depthFail), stencil(desc.depth.back.pass),
                   compare(desc.depth.back.compare) };

    static const D3D12_BLEND kBlend[] = {
        D3D12_BLEND_ZERO, D3D12_BLEND_ONE, D3D12_BLEND_SRC_COLOR, D3D12_BLEND_INV_SRC_COLOR, D3D12_BLEND_SRC_ALPHA,
        D3D12_BLEND_INV_SRC_ALPHA, D3D12_BLEND_DEST_ALPHA, D3D12_BLEND_INV_DEST_ALPHA, D3D12_BLEND_DEST_COLOR,
        D3D12_BLEND_INV_DEST_COLOR, D3D12_BLEND_SRC_ALPHA_SAT, D3D12_BLEND_BLEND_FACTOR,
        D3D12_BLEND_INV_BLEND_FACTOR };
    // Colour factors are not allowed on the alpha channel; D3D9 used the matching alpha factor there.
    auto alpha = [](Blend b) {
        switch (b) {
        case Blend::SrcColor: return Blend::SrcAlpha;
        case Blend::InvSrcColor: return Blend::InvSrcAlpha;
        case Blend::DestColor: return Blend::DestAlpha;
        case Blend::InvDestColor: return Blend::InvDestAlpha;
        case Blend::SrcAlphaSat: return Blend::One;
        default: return b;
        }
    };
    p.BlendState.IndependentBlendEnable = TRUE;
    for (uint32_t i = 0; i < 8; ++i) {
        D3D12_RENDER_TARGET_BLEND_DESC& t = p.BlendState.RenderTarget[i];
        t.BlendEnable = desc.blend.enable;
        t.SrcBlend = kBlend[static_cast<int>(desc.blend.src)];
        t.DestBlend = kBlend[static_cast<int>(desc.blend.dst)];
        t.SrcBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.srcAlpha))];
        t.DestBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.dstAlpha))];
        t.BlendOp = static_cast<D3D12_BLEND_OP>(static_cast<int>(desc.blend.op) + 1);
        t.BlendOpAlpha = static_cast<D3D12_BLEND_OP>(static_cast<int>(desc.blend.opAlpha) + 1);
        t.LogicOp = D3D12_LOGIC_OP_NOOP;
        t.RenderTargetWriteMask = desc.blend.writeMask[i < MaxTargets ? i : 0];
    }
    p.SampleMask = 0xFFFFFFFFu;
    p.SampleDesc.Count = std::max(1u, desc.samples);
    p.BlendState.AlphaToCoverageEnable = desc.blend.alphaToCoverage;
    p.RasterizerState.MultisampleEnable = TRUE;

    switch (desc.topology) {
    case Topology::PointList: topology = D3D_PRIMITIVE_TOPOLOGY_POINTLIST; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; break;
    case Topology::LineList: topology = D3D_PRIMITIVE_TOPOLOGY_LINELIST; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
    case Topology::LineStrip: topology = D3D_PRIMITIVE_TOPOLOGY_LINESTRIP; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
    case Topology::TriangleStrip: topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; break;
    default: topology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; break;
    }
    // D3D11 cuts strips at the highest index by itself
    if (desc.topology == Topology::TriangleStrip || desc.topology == Topology::LineStrip)
        p.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF;

    for (uint32_t i = 0; i < MaxTargets; ++i) {
        if (desc.colorFormats[i] == Format::Unknown) continue;
        p.RTVFormats[i] = formatInfo(desc.colorFormats[i]).view;
        p.NumRenderTargets = i + 1;
    }
    if (desc.depthFormat != Format::Unknown) p.DSVFormat = formatInfo(desc.depthFormat).depth;
    if (desc.depthFormat == Format::Unknown) {
        d.DepthEnable = FALSE;
        d.StencilEnable = FALSE;
    }
    return check(device_->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&state)), "CreateGraphicsPipelineState");
}

SamplerRef D3D12Device::createSampler(const SamplerState& s)
{
    D3D12_SAMPLER_DESC d = {};
    const bool anisotropic = s.min == Filter::Anisotropic || s.mag == Filter::Anisotropic;
    if (anisotropic) d.Filter = D3D12_FILTER_ANISOTROPIC;
    else d.Filter = static_cast<D3D12_FILTER>((s.min == Filter::Linear ? 0x10 : 0) |
                                              (s.mag == Filter::Linear ? 0x04 : 0) |
                                              (s.mip == Filter::Linear ? 0x01 : 0));
    auto address = [](Address a) { return static_cast<D3D12_TEXTURE_ADDRESS_MODE>(static_cast<int>(a) + 1); };
    d.AddressU = address(s.u);
    d.AddressV = address(s.v);
    d.AddressW = address(s.w);
    d.MipLODBias = s.lodBias;
    d.MaxAnisotropy = std::max<uint32_t>(1, std::min<uint32_t>(16, s.anisotropy));
    d.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    std::memcpy(d.BorderColor, s.border, sizeof d.BorderColor);
    d.MinLOD = s.minLod;
    d.MaxLOD = s.noMips ? s.minLod : D3D12_FLOAT32_MAX;
    auto out = std::make_shared<D3D12Sampler>();
    out->pool = samplers_;
    out->handle = samplers_->take();
    if (!out->handle.ptr) return nullptr;
    device_->CreateSampler(&d, out->handle);
    return out;
}

ID3D12DescriptorHeap* D3D12Device::currentViewHeap()
{
    Frame& f = workingSlot();
    if (f.viewHeap >= f.viewHeaps.size()) {
        const D3D12_DESCRIPTOR_HEAP_DESC d = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, ViewHeapSize,
                                               D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
        ComPtr<ID3D12DescriptorHeap> heap;
        if (!check(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&heap)), "view heap")) return nullptr;
        f.viewHeaps.push_back(heap);
    }
    return f.viewHeaps[f.viewHeap].Get();
}

KeptViews* D3D12Device::keptForList()
{
    if (!viewKeep() || !partialTables_) return nullptr;
    KeptViews* now = kept_.load(std::memory_order_acquire);
    if (now && !now->nearlyFull()) return now;
    std::lock_guard<std::mutex> guard(keptLock_);
    now = kept_.load(std::memory_order_acquire);
    if (now && !now->nearlyFull()) return now;   // another thread was first
    std::unique_ptr<KeptViews> made(new KeptViews);
    if (numbers_) made->begin = TextureNumbers;
    made->used.store(made->begin);
    const D3D12_DESCRIPTOR_HEAP_DESC d = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, made->begin + KeptViews::Descriptors, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
    if (!check(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&made->heap)), "kept view heap")) return nullptr;
    made->cpu = made->heap->GetCPUDescriptorHandleForHeapStart();
    made->gpu = made->heap->GetGPUDescriptorHandleForHeapStart();
    if (numbers_) numbers_->join(made->heap.Get());
    const uint64_t frame = frameNumber_.load();
    if (now) {
        now->retired = frame;
        static std::atomic<int> noted{ 0 };
        if (noted.fetch_add(1) < 8) std::fprintf(stderr, "bf2rhi: BF2_DX12_VIEWKEEP: the heap holds %u tables, %u descriptors: a new one takes over\n", now->tables.load(), now->used.load());
    }
    for (size_t i = 0; i < keptAll_.size();)   // no list of a frame that far back is still recorded or running
        if (keptAll_[i].get() != now && keptAll_[i]->retired + 2 * frameSlots() + 2 <= frame) { if (numbers_) numbers_->leave(keptAll_[i]->heap.Get()); graveyard_->bury(keptAll_[i]->heap.Get()); keptAll_.erase(keptAll_.begin() + static_cast<std::ptrdiff_t>(i)); } else ++i;
    keptAll_.push_back(std::move(made));
    kept_.store(keptAll_.back().get(), std::memory_order_release);
    return keptAll_.back().get();
}

bool D3D12Device::keptTable(KeptViews& kept, Texture* const* textures, uint32_t count, D3D12_GPU_DESCRIPTOR_HANDLE& out)
{
    uint64_t first = 0x9E3779B97F4A7C15ull + count, second = 0xC2B2AE3D27D4EB4Full ^ count;
    for (uint32_t i = 0; i < count; ++i) {
        const D3D12Texture* t = static_cast<const D3D12Texture*>(textures[i]);
        const uint64_t serial = t && t->view.ptr ? t->viewSerial : 0u;
        first = (first ^ serial) * 0xFF51AFD7ED558CCDull;
        first ^= first >> 32;
        second = (second + serial) * 0x9E3779B97F4A7C15ull;
        second ^= second >> 29;
    }
    if (!first) first = 1;
    const KeptViews::Place* place = kept.find(first, second);
    if (!place) {
        std::lock_guard<std::mutex> guard(kept.lock);
        place = kept.find(first, second);
        if (!place) {
            const uint32_t at = kept.used.load(std::memory_order_relaxed);
            if (at + count > kept.begin + KeptViews::Descriptors || kept.tables.load(std::memory_order_relaxed) + 1 >= KeptViews::Places) {
                static std::atomic<int> noted{ 0 };
                if (noted.fetch_add(1) < 4) std::fprintf(stderr, "bf2rhi: BF2_DX12_VIEWKEEP: the heap is full in the middle of a list; draws are lost\n");
                return false;
            }
            D3D12_CPU_DESCRIPTOR_HANDLE sources[TableSize], to = kept.cpu;
            UINT sourceSizes[TableSize];
            for (uint32_t i = 0; i < count; ++i) {
                const D3D12Texture* t = static_cast<const D3D12Texture*>(textures[i]);
                sources[i] = t && t->view.ptr ? t->view : nullView_;
                sourceSizes[i] = 1;
            }
            to.ptr += static_cast<SIZE_T>(at) * viewStep_;
            const UINT destinationSize = count;
            device_->CopyDescriptors(1, &to, &destinationSize, count, sources, sourceSizes, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            kept.used.store(at + count, std::memory_order_relaxed);
            kept.add(first, second, at);
            out.ptr = kept.gpu.ptr + static_cast<UINT64>(at) * viewStep_;
            return true;
        }
    }
    out.ptr = kept.gpu.ptr + static_cast<UINT64>(place->at) * viewStep_;
    return true;
}

bool D3D12Device::newSamplerHeap()
{
    // BF2_DX12_CTXRECORD: a list recorded for the next frame may hold the old heap too, so it is freed three frames later (present()), not with the slot of the frame it was retired in
    if (samplerHeap_) { if (aheadOn_) aheadRetired_.emplace_back(samplerHeap_, frameNumber_.load()); else frames_[frameNumber_ % frameSlots()].retiredHeaps.push_back(samplerHeap_); }
    const D3D12_DESCRIPTOR_HEAP_DESC d = { D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SamplerHeapSize,
                                           D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0 };
    samplerHeap_.Reset();
    samplerUsed_ = 0;
    samplerTables_.clear();
    for (SamplerRecent& r : samplerRecent_) r.set = false;
    heapsChanged_ = true;
    return check(device_->CreateDescriptorHeap(&d, IID_PPV_ARGS(&samplerHeap_)), "sampler heap");
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::viewTable(Texture* const* textures, uint32_t count)
{
    Frame& f = workingSlot();
    // One CopyDescriptors call for the whole table (one destination range, `count` single sources) instead of one call per slot.
    D3D12_CPU_DESCRIPTOR_HANDLE sources[TableSize] = {};   // the slots past `count` stay zero: part of the key of the view cache
    UINT sourceSizes[TableSize];
    for (uint32_t i = 0; i < count; ++i) {
        D3D12Texture* t = static_cast<D3D12Texture*>(textures[i]);
        sources[i] = t && t->view.ptr ? t->view : nullView_;
        sourceSizes[i] = 1;
    }
    static const int cacheMode = [] { const char* e = std::getenv("BF2_DX12_VIEWCACHE"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("VIEWCACHE"); return v; }();
    ViewCacheEntry* cacheEntry = nullptr;
    uint64_t cacheStamp = 0, cacheGeneration = 0;
    if (cacheMode) {
        cacheStamp = ((workingFrame() << 16) | ((viewReclaims_.load(std::memory_order_acquire) & 0xFFu) << 8) | (f.viewHeap & 0xFFu)) + 1;
        uint64_t hash = 1469598103934665603ull;
        for (uint32_t i = 0; i < TableSize; ++i) hash = (hash ^ static_cast<uint64_t>(sources[i].ptr)) * 1099511628211ull;
        cacheEntry = &viewCache_[(hash ^ (hash >> 29)) & 127];
        cacheGeneration = viewGeneration_.load(std::memory_order_acquire);
        const bool counted = cacheMode == 2 || gpuTime_;    // a counted step per draw that several recording threads would share
        bool served = false;
        if (cacheEntry->stamp == cacheStamp) {
            const bool same = std::memcmp(cacheEntry->sources, sources, sizeof sources) == 0;
            if (!same) { if (counted) viewStatCollisions_.fetch_add(1, std::memory_order_relaxed); }   // another list in this entry: normal in a table of 128
            else if (cacheEntry->generation != cacheGeneration) { if (counted) viewStatStale_.fetch_add(1, std::memory_order_relaxed); }   // a view was written since: copy again
            else served = true;
        }
        if (served) {
            if (counted) viewStatHits_.fetch_add(1, std::memory_order_relaxed);
            if (cacheMode == 1) return cacheEntry->out;
            // =2: copy as in the old way below; the check is that the kept slice lies inside what this heap has used so far
            ID3D12DescriptorHeap* const kept = f.viewHeaps[f.viewHeap].Get();
            const UINT64 base = kept->GetGPUDescriptorHandleForHeapStart().ptr;
            static bf2selfcheck::Counter& check = bf2selfcheck::get("VIEWCACHE");
            check.note(!(cacheEntry->out.ptr >= base && cacheEntry->out.ptr < base + static_cast<UINT64>(f.viewUsed) * viewStep_));
        } else {
            if (counted) viewStatMisses_.fetch_add(1, std::memory_order_relaxed);
        }
        const uint64_t lookups = viewStatHits_.load(std::memory_order_relaxed) + viewStatMisses_.load(std::memory_order_relaxed);
        if (counted && lookups % 200000 == 0)
            std::fprintf(stderr, "[VIEWCACHE stat] %llu hits, %llu misses, %llu collisions, %llu stale (view written since)\n", static_cast<unsigned long long>(viewStatHits_.load()),
                         static_cast<unsigned long long>(viewStatMisses_.load()), static_cast<unsigned long long>(viewStatCollisions_.load()), static_cast<unsigned long long>(viewStatStale_.load()));
    }
    ID3D12DescriptorHeap* heap = f.viewHeaps[f.viewHeap].Get();
    D3D12_CPU_DESCRIPTOR_HANDLE to = heap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE out = heap->GetGPUDescriptorHandleForHeapStart();
    to.ptr += static_cast<SIZE_T>(f.viewUsed) * viewStep_;
    out.ptr += static_cast<UINT64>(f.viewUsed) * viewStep_;
    const UINT destinationSize = count;
    device_->CopyDescriptors(1, &to, &destinationSize, count, sources, sourceSizes, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    f.viewUsed += count;
    if (cacheEntry) {
        cacheEntry->stamp = cacheStamp;
        cacheEntry->generation = cacheGeneration;
        std::memcpy(cacheEntry->sources, sources, sizeof sources);
        cacheEntry->out = out;
    }
    return out;
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::samplerTable(Sampler* const* samplers)
{
    std::array<uint64_t, MaxTextures> key = {};
    static_assert(TableSize == MaxTextures, "the sampler table key holds one id per slot");
    uint64_t hash = 0;
    for (uint32_t i = 0; i < TableSize; ++i) {
        key[i] = samplers[i] ? samplers[i]->id : 0;
        hash = (hash + key[i]) * 0x9E3779B97F4A7C15ull;
    }
    SamplerRecent& recent = samplerRecent_[hash >> 58];
    const bool known = recent.set && recent.key == key;
    auto found = known ? samplerTables_.end() : samplerTables_.find(key);
    uint32_t at;
    if (known) {
        at = recent.at;
    } else if (found != samplerTables_.end()) {
        at = found->second;
    } else {
        at = samplerUsed_;
        D3D12_CPU_DESCRIPTOR_HANDLE to = samplerHeap_->GetCPUDescriptorHandleForHeapStart();
        to.ptr += static_cast<SIZE_T>(at) * samplerStep_;
        for (uint32_t i = 0; i < TableSize; ++i, to.ptr += samplerStep_) {
            D3D12Sampler* s = static_cast<D3D12Sampler*>(samplers[i]);
            device_->CopyDescriptorsSimple(1, to, s ? s->handle : nullSampler_, D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        }
        samplerUsed_ += TableSize;
        samplerTables_.emplace(key, at);
    }
    if (!known) {
        recent.key = key;
        recent.at = at;
        recent.set = true;
    }
    D3D12_GPU_DESCRIPTOR_HANDLE out = samplerHeap_->GetGPUDescriptorHandleForHeapStart();
    out.ptr += static_cast<UINT64>(at) * samplerStep_;
    return out;
}

// ---- parallel recording support ----

void D3D12Device::Pool::start(uint32_t workers)
{
    for (uint32_t i = 0; i < workers; ++i)
        threads.emplace_back([this] {
            uint64_t seen = 0;
            for (;;) {
                {
                    std::unique_lock<std::mutex> l(lock);
                    wake.wait(l, [&] { return stop || generation != seen; });
                    if (stop) return;
                    seen = generation;
                }
                size_t i;
                while (claim(i)) {
                    job(i);
                    std::lock_guard<std::mutex> l(lock);
                    if (++finished == count) done.notify_all();
                }
            }
        });
}

bool D3D12Device::Pool::claim(size_t& index)
{
    std::lock_guard<std::mutex> l(lock);
    if (next >= count) return false;
    index = next++;
    return true;
}

// Runs fn(0..tasks-1) on the pool threads and on the caller; returns when every task is done.
void D3D12Device::Pool::run(size_t tasks, const std::function<void(size_t)>& fn)
{
    {
        std::lock_guard<std::mutex> l(lock);
        job = fn;
        count = tasks;
        finished = 0;
        next = 0;
        ++generation;
    }
    wake.notify_all();
    size_t i;
    while (claim(i)) {
        fn(i);
        std::lock_guard<std::mutex> l(lock);
        if (++finished == count) done.notify_all();
    }
    std::unique_lock<std::mutex> l(lock);
    done.wait(l, [&] { return finished == count; });
}

void D3D12Device::Pool::shutdown()
{
    {
        std::lock_guard<std::mutex> l(lock);
        stop = true;
    }
    wake.notify_all();
    for (std::thread& t : threads) t.join();
    threads.clear();
}

ID3D12DescriptorHeap* D3D12Device::currentViewHeapShared()
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    return currentViewHeap();
}

ID3D12DescriptorHeap* D3D12Device::samplerHeapShared()
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    return samplerHeap_.Get();
}

// The same table as viewTable(), taken while other lists record: the slice is reserved under the lock, and the heap it
// lives in is returned (a full heap moves the frame to the next one; a list that holds the old heap rebinds).
D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::viewTableShared(Texture* const* textures, ID3D12DescriptorHeap*& heap, uint32_t count)
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    Frame& f = workingSlot();
    if (f.viewUsed + TableSize > ViewHeapSize) {
        ++f.viewHeap;
        f.viewUsed = 0;
    }
    heap = currentViewHeap();
    if (!heap) return {};
    return viewTable(textures, count);
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::samplerTableShared(Sampler* const* samplers, ID3D12DescriptorHeap*& heap)
{
    std::lock_guard<std::mutex> shared(resourceLock_);
    if (!samplerHeap_ || samplerUsed_ + TableSize > SamplerHeapSize) newSamplerHeap();
    heap = samplerHeap_.Get();
    if (!heap) return {};
    return samplerTable(samplers);
}

// The dynamic buffer branch of updateBuffer: renames the buffer on a discard, then copies the data. True when the buffer
// got a new address. Used by the serial replay and by the pre-pass of a parallel batch (same code, so the same result).
bool D3D12Device::updateDynamic(D3D12Buffer& b, uint32_t offset, const void* data, uint32_t size, bool discard)
{
    std::unique_lock<std::mutex> shared(resourceLock_, std::defer_lock);   // BF2_DX12_CTXRECORD: a recording thread takes from the same retired list
    if (aheadOn_) shared.lock();
    bool renamed = false;
    if (discard) {
        const uint64_t done = fence_->GetCompletedValue();
        Upload next;
        if (!takeSpare(b.retired, done, next)) {
            next = uploadBuffer(b.size);
            // fresh upload memory counts like an allocation, so submit() waits and recycles in time
            frames_[frameNumber_ % frameSlots()].uploaded += b.size;
        }
        if (!next.map) return false;
        trimSpares(b.retired, done, *graveyard_);
        b.current.fence = signalled_ + 1; // the open list may still read it
        b.current.frame = keepAlive().frame.load(); b.retired.push_back(b.current);
        b.current = next;
        renamed = true;
    }
    std::memcpy(b.current.map + offset, data, size);
    return renamed;
}

D3D12_GPU_DESCRIPTOR_HANDLE D3D12Device::viewTableBlock(ViewBlock& block, Texture* const* textures, ID3D12DescriptorHeap*& heap, uint32_t count)
{
    static const uint32_t blockTables = 16;   // 256 descriptors at a time
    if (block.left < TableSize) {
        std::lock_guard<std::mutex> shared(resourceLock_);
        Frame& f = workingSlot();
        const uint32_t want = blockTables * TableSize;
        if (f.viewUsed + want > ViewHeapSize) {
            ++f.viewHeap;
            f.viewUsed = 0;
        }
        ID3D12DescriptorHeap* const h = currentViewHeap();
        if (!h) { heap = nullptr; return {}; }
        block.heap = h;
        block.cpu = h->GetCPUDescriptorHandleForHeapStart();
        block.cpu.ptr += static_cast<SIZE_T>(f.viewUsed) * viewStep_;
        block.gpu = h->GetGPUDescriptorHandleForHeapStart();
        block.gpu.ptr += static_cast<UINT64>(f.viewUsed) * viewStep_;
        block.left = want;
        f.viewUsed += want;
    }
    heap = block.heap;
    D3D12_CPU_DESCRIPTOR_HANDLE sources[TableSize];
    UINT sourceSizes[TableSize];
    for (uint32_t i = 0; i < count; ++i) {
        D3D12Texture* t = static_cast<D3D12Texture*>(textures[i]);
        sources[i] = t && t->view.ptr ? t->view : nullView_;
        sourceSizes[i] = 1;
    }
    const UINT destinationSize = count;
    device_->CopyDescriptors(1, &block.cpu, &destinationSize, count, sources, sourceSizes, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    const D3D12_GPU_DESCRIPTOR_HANDLE out = block.gpu;
    block.cpu.ptr += static_cast<SIZE_T>(count) * viewStep_;
    block.gpu.ptr += static_cast<UINT64>(count) * viewStep_;
    block.left -= count;
    return out;
}

Upload D3D12Device::takeDynamicUpload(D3D12Buffer& b)
{
    {
        std::lock_guard<std::mutex> shared(resourceLock_);
        const uint64_t done = fence_->GetCompletedValue();
        Upload taken;
        if (takeSpare(b.retired, done, taken)) return taken;
    }
    Upload fresh = uploadBuffer(b.size);   // created outside the lock
    if (fresh.map) {
        std::lock_guard<std::mutex> shared(resourceLock_);
        workingSlot().uploaded += b.size;   // counts like an allocation, as in updateDynamic
    }
    return fresh;
}

bool D3D12Device::ensureRecorders(size_t count)
{
    while (recorders_.size() < count) {
        Recorder r;
        for (auto& a : r.allocator)
            if (!check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "recorder allocator"))
                return false;
        if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, r.allocator[0].Get(), nullptr,
                                              IID_PPV_ARGS(&r.list)), "recorder list"))
            return false;
        r.list->Close();
        recorders_.push_back(std::move(r));
    }
    return true;
}

// What the serial pre-pass of a batch found out for one list, in command order, so that a worker can record the list
// without touching state that other lists change: dynamic buffer addresses (bind, rename) and upload memory (static
// buffer updates, texture updates). The worker repeats the same tests in the same order and takes the next entry.
struct ListPlan {
    enum : uint64_t { kNone = ~0ull };   // an enum, so that no definition outside the class is needed
    std::vector<uint64_t> addresses;
    std::vector<Allocation> staged;
};

struct TextureStage { uint32_t width, height, columns, rows, depthSlices, pitch, bytes; };

TextureStage stageOf(const D3D12Texture& t, const Region& r)
{
    const FormatInfo f = formatInfo(t.format);
    TextureStage s;
    s.width = f.block ? align(r.width, 4) : r.width;
    s.height = f.block ? align(r.height, 4) : r.height;
    s.columns = f.block ? s.width / 4 : s.width;
    s.rows = f.block ? s.height / 4 : s.height;
    s.depthSlices = std::max(1u, r.depth);
    s.pitch = align(s.columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    s.bytes = s.pitch * s.rows * s.depthSlices;
    return s;
}

// True if a list uses queries (those lists are recorded one at a time, in order).
struct QueryScan final : CommandSink {
    bool found = false;
    uint32_t draws = 0;   // draw calls of the list (BF2_DX12_PARALLEL_MIN)
    void beginPass(const PassTargets&) override {}
    void endPass() override {}
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float[4], float, uint8_t) override {}
    void pipeline(Pipeline*) override {}
    void stencilReference(uint8_t) override {}
    void blendFactor(const float[4]) override {}
    void vertexBuffer(uint32_t, Buffer*, uint32_t, uint32_t) override {}
    void indexBuffer(Buffer*, bool, uint32_t) override {}
    void constants(Stage, uint32_t, const void*, uint32_t) override {}
    void texture(Stage, uint32_t, Texture*) override {}
    void sampler(Stage, uint32_t, Sampler*) override {}
    void draw(uint32_t, uint32_t) override { ++draws; }
    void drawIndexed(uint32_t, uint32_t, int32_t) override { ++draws; }
    void updateBuffer(Buffer*, uint32_t, const void*, uint32_t, bool) override {}
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override {}
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override {}
    void beginQuery(Query*) override { found = true; }
    void endQuery(Query*) override { found = true; }
    void dispatch(Pipeline*, Buffer* const*, Buffer* const*, const uint32_t*, uint32_t, const uint32_t[3]) override { found = true; }   // compute: the serial path
    void dispatchTextures(const TextureDispatch&) override { found = true; }
    void foreign(ForeignWork*, Texture* const*, Texture* const*, const void*, uint32_t) override { found = true; }
    void drawIndexedIndirect(Buffer*, uint32_t, uint32_t) override { found = true; }
};

// [CHOSEN, not recovered] BF2_DX12_CTXRECORD: a list another thread may record before the submit thread reaches it has to be independent of everything that earlier lists change. That is
// every list without queries, without buffer or texture uploads (they need upload memory and the buffer states in list order), without texture copies, and without a swap chain texture (its
// buffer changes at every present). A dynamic buffer is allowed when the list gives it new contents with discard before the first draw that uses it: the address then depends on nothing before
// the list (the worker takes its own upload memory, the submit thread publishes it as the buffer's current one when it sends the list). Draws, state, constants, texture and sampler
// bindings, clears and passes remain: a pass starts from the rest state of its targets and ends there, a buffer starts and ends in COMMON (finish()).
struct AheadScan final : CommandSink {
    enum Why : uint8_t { WhyNone, WhyDynamic, WhyUpload, WhyCopy, WhyQuery, WhySwap, WhyNoDraw, WhyCompute, WhyCount };
    Why why = WhyNone;
    uint32_t draws = 0;
    Buffer* streamBound[MaxStreams + 1] = {};
    Buffer* indexBound = nullptr;
    std::vector<Buffer*> discarded;   // dynamic buffers that got new contents with discard so far
    void fail(Why w) { if (why == WhyNone) why = w; }
    static bool dynamicBuffer(Buffer* buffer) { const D3D12Buffer* b = static_cast<const D3D12Buffer*>(buffer); return b && b->dynamic; }
    bool has(Buffer* buffer) const { return std::find(discarded.begin(), discarded.end(), buffer) != discarded.end(); }
    void checkDraw()
    {
        for (Buffer* b : streamBound) if (dynamicBuffer(b) && !has(b)) fail(WhyDynamic);
        if (dynamicBuffer(indexBound) && !has(indexBound)) fail(WhyDynamic);
    }
    // The swap chain texture changes its buffer at every present: a list for the next frame would name the wrong one.
    static bool swapChain(Texture* texture) { const D3D12Texture* t = static_cast<const D3D12Texture*>(texture); return t && t->swap; }
    void beginPass(const PassTargets& p) override
    {
        for (uint32_t i = 0; i < p.colorCount; ++i) if (swapChain(p.color[i].texture)) fail(WhySwap);
        if (swapChain(p.depth)) fail(WhySwap);
    }
    void endPass() override {}
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float[4], float, uint8_t) override {}
    void pipeline(Pipeline*) override {}
    void stencilReference(uint8_t) override {}
    void blendFactor(const float[4]) override {}
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t, uint32_t) override { if (stream <= MaxStreams) streamBound[stream] = buffer; }
    void indexBuffer(Buffer* buffer, bool, uint32_t) override { indexBound = buffer; }
    void constants(Stage, uint32_t, const void*, uint32_t) override {}
    void texture(Stage, uint32_t, Texture* t) override { if (swapChain(t)) fail(WhySwap); }
    void sampler(Stage, uint32_t, Sampler*) override {}
    void draw(uint32_t, uint32_t) override { ++draws; checkDraw(); }
    void drawIndexed(uint32_t, uint32_t, int32_t) override { ++draws; checkDraw(); }
    void updateBuffer(Buffer* buffer, uint32_t offset, const void*, uint32_t size, bool discard) override
    {
        const D3D12Buffer* b = static_cast<const D3D12Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;   // the replay ignores it too
        if (!b->dynamic) { fail(WhyUpload); return; }
        if (discard) { if (!has(buffer)) discarded.push_back(buffer); }
        else if (!has(buffer)) fail(WhyDynamic);   // new data without a discard in front: the address is the one the lists before it left
    }
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override { fail(WhyUpload); }
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override { fail(WhyCopy); }
    void beginQuery(Query*) override { fail(WhyQuery); }
    void endQuery(Query*) override { fail(WhyQuery); }
    // BF2_DX12_COMPUTE: a list with compute is sent the usual way (it reads buffers other lists wrote)
    void dispatch(Pipeline*, Buffer* const*, Buffer* const*, const uint32_t*, uint32_t, const uint32_t[3]) override { fail(WhyCompute); }
    void dispatchTextures(const TextureDispatch&) override { fail(WhyCompute); }
    void foreign(ForeignWork*, Texture* const*, Texture* const*, const void*, uint32_t) override { fail(WhyCompute); }
    void drawIndexedIndirect(Buffer*, uint32_t, uint32_t) override { fail(WhyCompute); }
};

// True if a list holds ends of Event queries and nothing else (D3D12Device::endedEvents).
struct EventScan final : CommandSink {
    std::vector<D3D12Query*> events;
    bool other = false;
    void beginPass(const PassTargets&) override { other = true; }
    void endPass() override { other = true; }
    void viewport(const Viewport&) override { other = true; }
    void scissor(const Rect&) override { other = true; }
    void clear(uint32_t, const float[4], float, uint8_t) override { other = true; }
    void pipeline(Pipeline*) override { other = true; }
    void stencilReference(uint8_t) override { other = true; }
    void blendFactor(const float[4]) override { other = true; }
    void vertexBuffer(uint32_t, Buffer*, uint32_t, uint32_t) override { other = true; }
    void indexBuffer(Buffer*, bool, uint32_t) override { other = true; }
    void constants(Stage, uint32_t, const void*, uint32_t) override { other = true; }
    void texture(Stage, uint32_t, Texture*) override { other = true; }
    void sampler(Stage, uint32_t, Sampler*) override { other = true; }
    void draw(uint32_t, uint32_t) override { other = true; }
    void drawIndexed(uint32_t, uint32_t, int32_t) override { other = true; }
    void updateBuffer(Buffer*, uint32_t, const void*, uint32_t, bool) override { other = true; }
    void updateTexture(Texture*, const Region&, const void*, uint32_t, uint32_t) override { other = true; }
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override { other = true; }
    void beginQuery(Query*) override { other = true; }
    void endQuery(Query* query) override
    {
        D3D12Query* const q = static_cast<D3D12Query*>(query);
        if (q && q->kind == QueryKind::Event) events.push_back(q);
        else other = true;
    }
    void dispatch(Pipeline*, Buffer* const*, Buffer* const*, const uint32_t*, uint32_t, const uint32_t[3]) override { other = true; }
    void dispatchTextures(const TextureDispatch&) override { other = true; }
    void foreign(ForeignWork*, Texture* const*, Texture* const*, const void*, uint32_t) override { other = true; }
    void drawIndexedIndirect(Buffer*, uint32_t, uint32_t) override { other = true; }
};

// The serial pre-pass: runs the commands that change shared state (buffer renames, upload memory) in list order and
// records what the workers need. It records nothing into a command list.
struct PreSink final : CommandSink {
    D3D12Device& device;
    ListPlan& plan;
    PreSink(D3D12Device& d, ListPlan& p) : device(d), plan(p) {}
    static uint64_t addressOf(D3D12Buffer* b) { return b->current.resource ? b->current.resource->GetGPUVirtualAddress() : 0; }
    void beginPass(const PassTargets&) override {}
    void endPass() override {}
    void viewport(const Viewport&) override {}
    void scissor(const Rect&) override {}
    void clear(uint32_t, const float[4], float, uint8_t) override {}
    void pipeline(Pipeline*) override {}
    void stencilReference(uint8_t) override {}
    void blendFactor(const float[4]) override {}
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t, uint32_t) override
    {
        if (stream > MaxStreams) return;
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (b && b->dynamic) plan.addresses.push_back(addressOf(b));
    }
    void indexBuffer(Buffer* buffer, bool, uint32_t) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (b && b->dynamic) plan.addresses.push_back(addressOf(b));
    }
    void constants(Stage, uint32_t, const void*, uint32_t) override {}
    void texture(Stage, uint32_t, Texture*) override {}
    void sampler(Stage, uint32_t, Sampler*) override {}
    void draw(uint32_t, uint32_t) override {}
    void drawIndexed(uint32_t, uint32_t, int32_t) override {}
    void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;
        if (b->dynamic) {
            const bool renamed = device.updateDynamic(*b, offset, data, size, discard);
            plan.addresses.push_back(renamed ? addressOf(b) : ListPlan::kNone);
            return;
        }
        const Allocation a = device.allocate(size, 16);
        if (a.cpu) std::memcpy(a.cpu, data, size);
        plan.staged.push_back(a);
    }
    void updateTexture(Texture* texture, const Region& r, const void* data, uint32_t rowPitch, uint32_t slicePitch) override
    {
        D3D12Texture* t = static_cast<D3D12Texture*>(texture);
        if (!t) return;
        const FormatInfo f = formatInfo(t->format);
        const TextureStage st = stageOf(*t, r);
        const Allocation a = device.allocate(st.bytes, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (a.cpu)
            for (uint32_t z = 0; z < st.depthSlices; ++z)
                for (uint32_t y = 0; y < st.rows; ++y)
                    std::memcpy(a.cpu + static_cast<size_t>(z * st.rows + y) * st.pitch,
                                static_cast<const uint8_t*>(data) + static_cast<size_t>(z) * slicePitch +
                                    static_cast<size_t>(y) * rowPitch, st.columns * f.bytes);
        plan.staged.push_back(a);
    }
    void copyTexture(Texture*, const Region&, Texture*, const Region&) override {}
    void beginQuery(Query*) override {}
    void endQuery(Query*) override {}
};

// Records the commands of one bf2rhi list. State is applied just before a draw.
// [TEMP] BF2_DX_SKIPDRAWS=1 (FPS test only, no picture): the replay does all its work but the draw calls themselves. RETIRE-WHEN the GPU-versus-CPU question is answered.
static bool skipDraws() { static const bool on = std::getenv("BF2_DX_SKIPDRAWS") != nullptr; return on; }

struct Replayer final : CommandSink {
    D3D12Device& device;
    ID3D12GraphicsCommandList* c;

    PassTargets pass = {};
    D3D12_CPU_DESCRIPTOR_HANDLE targets[MaxTargets] = {}, depth = {};
    bool inPass = false;
    bool depthReadOnlyNow = false;   // the open pass uses the read-only depth view
    // PassDesc::shadingRate. A new native list has no picture and the fine rate.
    ComPtr<ID3D12GraphicsCommandList5> rates;
    Texture* rateSent = nullptr;
    bool rateOn = false;
    unsigned rateDraws = 0, coarseDraws = 0;
    // Before each draw of a pass: the rate picture counts for this draw or it does not.
    void setRate()
    {
        if (!pass.shadingRate) return;
        const DrawFacts& f = bound->facts;
        bool coarse = (f.coarse & pass.rateFor) != 0;
        if (coarse && f.gated) {   // above 1.5 the shader drops pixels, and it would drop whole blocks
            const auto& k = constant[static_cast<int>(Stage::Pixel)][f.gateSlot < MaxConstantSlots ? f.gateSlot : 0];
            float gate = 2.0f;
            if (f.gateSlot < MaxConstantSlots && k.data && f.gateOffset + sizeof gate <= k.size) std::memcpy(&gate, k.data + f.gateOffset, sizeof gate);
            coarse = gate <= 1.5f;
        }
        ++rateDraws;
        if (coarse) ++coarseDraws;
        sendRate(coarse);
    }
    void sendRate(bool on)
    {
        if (on == rateOn) return;
        rateOn = on;
        if (!rates) return;
        const D3D12_SHADING_RATE_COMBINER how[D3D12_RS_SET_SHADING_RATE_COMBINER_COUNT] = { D3D12_SHADING_RATE_COMBINER_PASSTHROUGH, on ? D3D12_SHADING_RATE_COMBINER_OVERRIDE : D3D12_SHADING_RATE_COMBINER_PASSTHROUGH };
        rates->RSSetShadingRate(D3D12_SHADING_RATE_1X1, how);
    }
    // After the targets of a pass are set.
    void openRate()
    {
        if (!pass.shadingRate || device.rateDry_) { sendRate(false); return; }
        if (!rates && FAILED(c->QueryInterface(IID_PPV_ARGS(&rates)))) { pass.shadingRate = nullptr; return; }
        if (rateSent != pass.shadingRate) {
            rateSent = pass.shadingRate;
            rates->RSSetShadingRateImage(native(rateSent)->resource.Get());
        }
    }

    const D3D12Pipeline* bound = nullptr;
    ID3D12PipelineState* boundState = nullptr;   // of `bound`, for the frame of this list
    const uint64_t steadyFrame = device.workingFrame();
    bool boundSix = false, boundByNumber = false;   // boundState is the one with model 6; and it reads its textures by number
    struct { Buffer* buffer; uint32_t offset, stride; } streams[MaxStreams + 1] = {};
    Buffer* indices = nullptr;
    bool wide = false;
    uint32_t indexOffset = 0;
    struct { const uint8_t* data; uint32_t size, placed; D3D12_GPU_VIRTUAL_ADDRESS gpu, at; bool sent; } constant[2][MaxConstantSlots] = {};   // gpu: BF2_DX_CBDIRECT, the block already stands in memory the GPU reads; at: where it was placed; sent: the root has it
    Texture* textures[2][TableSize] = {};
    Sampler* samplers[2][TableSize] = {};
    D3D12_VIEWPORT view = {};
    D3D12_RECT scissorRect = {};
    UINT stencil = 0;
    float factor[4] = { 1, 1, 1, 1 };
    bool pipelineDirty = true, buffersDirty = true, viewDirty = false, scissorDirty = true, factorDirty = true,
         stencilDirty = true;
    bool texturesDirty[2] = { true, true }, samplersDirty[2] = { true, true };

    // [CHOSEN, not recovered] BF2_DX12_FASTBIND=1 (off by default): prepareFast() instead of prepare()/prepareParallel(). The draws are the same; a draw sends only what changed for the shaders it uses:
    // the vertex buffer slots that changed (not all ten), descriptor tables as long as the last slot the shader reads and only when one of the slots it reads changed, no table for a stage
    // that reads none, topology and scissor only when they differ. A static buffer that is only read needs no barrier: buffers go from COMMON to a read state by themselves and back when the list
    // ends (not in the lists of BF2_DX12_PARALLEL, which run in one ExecuteCommandLists with lists that may copy into the same buffer). To find a fault, a sum of 2 = buffers, 4 = tables,
    // 8 = pipeline and scissor switches on a part of it.
    enum : uint32_t { FastBuffers = 1, FastTables = 2, FastPipeline = 4 };
    static uint32_t fastBind()
    {
        static const uint32_t v = [] {
            const char* e = std::getenv("BF2_DX12_FASTBIND");
            const uint32_t n = e ? static_cast<uint32_t>(std::max(0, std::atoi(e))) : 0u;
            return n == 1 ? 7u : (n >> 1) & 7u;
        }();
        return v;
    }
    const uint32_t fast = fastBind();
    uint32_t streamsChanged = 0;              // bit per vertex buffer slot, on top of buffersDirty (all)
    bool indicesChanged = false, rectChanged = true;
    uint32_t viewsValid[2] = {}, samplersValid[2] = {};   // the slots of the bound table that hold what textures/samplers say
    ID3D12PipelineState* sentState = nullptr;
    D3D12_PRIMITIVE_TOPOLOGY sentTopology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
    int sentScissor = -1;                     // -1 nothing sent, 0 the whole target, 1 scissorRect

    explicit Replayer(D3D12Device& d, ID3D12GraphicsCommandList* list) : device(d), c(list) {}

    // Parallel recording (plan set): the shared state is not read or changed here; the pre-pass found out what this list needs.
    ListPlan* plan = nullptr;
    // BF2_DX12_CTXRECORD: a list recorded ahead takes constant memory in blocks of 64 KB (the lock once per block); the rest of a block that was not used stays unused for this frame
    Allocation upBlock;
    uint32_t upUsed = 0;
    Allocation place(uint32_t size, uint32_t alignment)
    {
        if (!ahead || size > 16384) return device.allocate(size, alignment);
        const uint32_t at = align(upUsed, alignment);
        if (!upBlock.cpu || at + size > 65536) {
            upBlock = device.allocate(65536, 256);
            upUsed = 0;
            if (!upBlock.cpu) return upBlock;
        }
        const uint32_t from = align(upUsed, alignment);
        upUsed = from + size;
        Allocation out = upBlock;
        out.offset += from;
        out.cpu += from;
        out.gpu += from;
        return out;
    }
    KeptViews* kept = nullptr;       // BF2_DX12_VIEWKEEP: the heap of this list, taken at its first draw
    bool keptAsked = false;
    D3D12Device::ViewBlock viewBlock;   // BF2_DX12_CTXRECORD: the descriptor block of this list (ahead mode)
    AheadUploads* ahead = nullptr;   // BF2_DX12_CTXRECORD: dynamic buffers are renamed here (the scan allowed them), not taken from the plan
    size_t addressAt = 0, stagedAt = 0;
    std::unordered_map<Buffer*, uint64_t> dynamicAddress;     // dynamic buffers: the address as of this point of the list
    BufferStates localStates;
    ID3D12DescriptorHeap* boundViewHeap = nullptr;
    ID3D12DescriptorHeap* boundSamplerHeap = nullptr;
    uint32_t draws = 0;
    BufferStates& bufferStates() { return plan ? localStates : device.bufferStates_; }

    void barrier(ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after,
                 UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
    {
        if (before == after) return;
        D3D12_RESOURCE_BARRIER b = {};
        if (device.gpuTime_ && !barrierBatch()) device.statBarriers_.fetch_add(1, std::memory_order_relaxed);
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = resource;
        b.Transition.Subresource = subresource;
        b.Transition.StateBefore = before;
        b.Transition.StateAfter = after;
        if (!barrierBatch()) { c->ResourceBarrier(1, &b); return; }
        // [CHOSEN, not recovered] BF2_DX12_BARRIERBATCH=1|2 (off by default): the transitions wait in `pendingBarriers` and go to the list in ONE ResourceBarrier call just before the
        // next command that needs them (draw, clear, copy, resolve, render target set) or at the end of the list. The order of the transitions of one resource stays: two
        // transitions of the same resource and subresource that meet in the pending list become one (A->B, B->C = A->C, A->B, B->A = none); a transition of a resource that
        // is pending with another subresource flushes first. =2 also checks, at every flush, that each transition starts in the state the last sent one of that subresource ended in
        // (self check counter BARRIERBATCH).
        for (size_t i = pendingBarriers.size(); i-- > 0;) {
            D3D12_RESOURCE_BARRIER& p = pendingBarriers[i];
            if (p.Transition.pResource != resource) continue;
            if (p.Transition.Subresource != subresource) { flushBarriers(); break; }
            if (p.Transition.StateAfter == before) {
                p.Transition.StateAfter = after;
                if (p.Transition.StateBefore == p.Transition.StateAfter) pendingBarriers.erase(pendingBarriers.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
            flushBarriers();   // does not chain: keep it simple, send what is pending first
            break;
        }
        pendingBarriers.push_back(b);
    }
    std::vector<D3D12_RESOURCE_BARRIER> pendingBarriers;
    std::map<std::pair<ID3D12Resource*, UINT>, D3D12_RESOURCE_STATES> sentBarrierStates;   // =2 only
    static int barrierBatch()
    {
        static const int v = [] { const char* e = std::getenv("BF2_DX12_BARRIERBATCH"); const int n = e ? std::atoi(e) : 0; if (n == 2) bf2selfcheck::get("BARRIERBATCH"); return n ? n : D3D12Device::passKeep() ? 1 : 0; }();
        return v;
    }
    D3D12Device::PassEdges* edges = nullptr;   // BF2_DX12_PASSKEEP, a list recorded ahead: the barriers of its first pass and of its end go here
    void flushBarriers()
    {
        if (edges && !edges->opened) {   // the first command of the list comes now
            edges->opened = true;
            D3D12Device::takeTargets(pendingBarriers, edges->entry, true);
        }
        if (pendingBarriers.empty()) return;
        if (device.gpuTime_) device.statBarriers_.fetch_add(pendingBarriers.size(), std::memory_order_relaxed);
        if (D3D12Device::passCheck()) {
            if (edges) edges->sent.insert(edges->sent.end(), pendingBarriers.begin(), pendingBarriers.end());
            else if (!plan) device.follow(pendingBarriers);
        }
        if (barrierBatch() == 2) {
            static bf2selfcheck::Counter& check = bf2selfcheck::get("BARRIERBATCH");
            for (const D3D12_RESOURCE_BARRIER& p : pendingBarriers) {
                const auto key = std::make_pair(p.Transition.pResource, p.Transition.Subresource);
                const auto at = sentBarrierStates.find(key);
                check.note(at != sentBarrierStates.end() && at->second != p.Transition.StateBefore);
                sentBarrierStates[key] = p.Transition.StateAfter;
            }
        }
        c->ResourceBarrier(static_cast<UINT>(pendingBarriers.size()), pendingBarriers.data());
        pendingBarriers.clear();
    }
    // End of a list recorded in parallel: buffers go back to the common state, so the next list starts from a known one.
    void finish()
    {
        for (const auto& s : localStates) {
            if (ahead && (fast & FastBuffers) && !(s.second & ~kVertexRead)) continue;   // read without a barrier: back in COMMON when the lists end (AheadScan: these lists never write a static buffer)
            barrier(s.first, s.second, D3D12_RESOURCE_STATE_COMMON);
        }
        localStates.clear();
        if (edges && edges->opened) D3D12Device::takeTargets(pendingBarriers, edges->exit, false);
        flushBarriers();
    }

    static D3D12Texture* native(Texture* t) { return static_cast<D3D12Texture*>(t); }
    static UINT subresource(const D3D12Texture& t, uint32_t face, uint32_t level) { return face * t.levels + level; }

    // The target of one colour attachment, or all of a depth texture, from its rest state into `state` or back.
    void transitionPass(bool begin)
    {
        for (uint32_t i = 0; i < pass.colorCount; ++i) {
            D3D12Texture* t = native(pass.color[i].texture);
            if (!t) continue;
            const UINT sub = subresource(*t, pass.color[i].face, pass.color[i].level);
            barrier(t->resource.Get(), begin ? t->rest : D3D12_RESOURCE_STATE_RENDER_TARGET,
                           begin ? D3D12_RESOURCE_STATE_RENDER_TARGET : t->rest, sub);
        }
        if (D3D12Texture* d = native(pass.depth)) {
            // a read-only pass keeps the texture readable by shaders: DEPTH_READ together with the shader-read states
            const D3D12_RESOURCE_STATES during = depthReadOnlyNow ? static_cast<D3D12_RESOURCE_STATES>(D3D12_RESOURCE_STATE_DEPTH_READ | kShaderRead)
                                                                  : D3D12_RESOURCE_STATE_DEPTH_WRITE;
            barrier(d->resource.Get(), begin ? d->rest : during, begin ? during : d->rest);
        }
    }

    // [CHOSEN, not recovered] BF2_DX12_CUT=<draws> (off by default): the open command list goes to the GPU in the middle of a replay once it holds that many draws: before a pass begins, and
    // inside a pass before a draw. Without it the GPU gets the list when the whole bf2rhi list (a whole frame, unless the draw thread sends pieces) has been recorded, so the recording
    // and the GPU work follow each other. Serial path only (the parallel path has its own lists). Buffers go back to COMMON with explicit barriers first (no reliance on decay), the
    // textures stay where the pass has them (their state belongs to the texture, not to the list), then everything this list had set is set again on the new list.
    static uint32_t cutDraws()
    {
        static const uint32_t v = [] { const char* e = std::getenv("BF2_DX12_CUT"); return e ? static_cast<uint32_t>(std::max(0, std::atoi(e))) : 0u; }();
        return v;
    }
    uint32_t packedNow = 0;   // the colour targets bound in the open pass
    void cutList()
    {
        for (const auto& s : device.bufferStates_) barrier(s.first, s.second, D3D12_RESOURCE_STATE_COMMON);
        flushBarriers();
        device.execute();
        device.open();
        if (!device.open_) return;
        pipelineDirty = buffersDirty = scissorDirty = factorDirty = stencilDirty = true;
        sentState = nullptr;
        sentTopology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
        sentScissor = -1;
        boundViewHeap = boundSamplerHeap = nullptr;   // the new list has no heaps yet
        if (view.Width > 0) viewDirty = true;   // a viewport that was never set stays unset
        if (inPass) c->OMSetRenderTargets(packedNow, targets, FALSE, depth.ptr ? &depth : nullptr);
        rates.Reset();
        rateSent = nullptr;
        rateOn = false;
        if (inPass) openRate();
        static std::atomic<unsigned> cuts{ 0 };
        if (cuts.fetch_add(1) == 0) std::fprintf(stderr, "bf2rhi: BF2_DX12_CUT: the command list is cut every %u draws\n", cutDraws());
    }

    void beginPass(const PassTargets& p) override
    {
        endPass();
        if (!plan && cutDraws() && device.draws_ >= cutDraws()) cutList();   // between two passes: nothing of this list is open
        if (device.gpuTime_) device.statPasses_.fetch_add(1, std::memory_order_relaxed);
        pass = p;
        inPass = true;
        {   // decided before the barriers: a read-only view exists only for a sampled, single-sample, non-cube depth texture
            const D3D12Texture* dt = native(p.depth);
            depthReadOnlyNow = p.depthReadOnly && dt && !dt->depthsReadOnly.empty();
        }
        for (auto& stage : textures)
            for (Texture*& t : stage) t = nullptr;
        texturesDirty[0] = texturesDirty[1] = true;
        viewsValid[0] = viewsValid[1] = 0;
        transitionPass(true);
        uint32_t count = 0;
        for (uint32_t i = 0; i < MaxTargets; ++i) {
            targets[i] = {};
            D3D12Texture* t = i < p.colorCount ? native(p.color[i].texture) : nullptr;
            if (!t) continue;
            const size_t at = subresource(*t, p.color[i].face, p.color[i].level);
            if (at >= t->targets.size()) {
                static bool logged = false;
                if (!logged) {
                    logged = true;
                    std::fprintf(stderr, "bf2rhi: D3D12 pass color target %u refused: view %zu of %zu (the texture was not created as a target)\n",
                                 i, at, t->targets.size());
                }
                continue;
            }
            targets[i] = t->targets[at];
            count = i + 1;
        }
        D3D12Texture* d = native(p.depth);
        depth = d && depthReadOnlyNow ? d->depthsReadOnly[0] : d && !d->depths.empty() ? d->depths[0] : D3D12_CPU_DESCRIPTOR_HANDLE{};
        // holes need a descriptor too: a null target view would be required, the layer never leaves one
        uint32_t packed = 0;
        while (packed < count && targets[packed].ptr) ++packed;
        packedNow = packed;
        flushBarriers();
        c->OMSetRenderTargets(packed, targets, FALSE, depth.ptr ? &depth : nullptr);
        openRate();
        for (uint32_t i = 0; i < count; ++i)
            if (targets[i].ptr && p.color[i].load == LoadOp::Clear)
                c->ClearRenderTargetView(targets[i], p.color[i].clear, 0, nullptr);
        if (depth.ptr && !depthReadOnlyNow && p.depthLoad == LoadOp::Clear)
            c->ClearDepthStencilView(depth, depthFlags(ClearDepth | ClearStencil), depthClearFor(p.clearDepth, p.depth ? p.depth->format : Format::Unknown), p.clearStencil, 0, nullptr);
    }
    void endPass() override
    {
        if (!inPass) return;
        sendJoined();
        countJoined();
        sendRate(false);   // the next replayer may go on in this native list, and it starts with the fine rate
        if (rateDraws) {
            device.rateDraws_.fetch_add(rateDraws, std::memory_order_relaxed);
            device.coarseDraws_.fetch_add(coarseDraws, std::memory_order_relaxed);
            rateDraws = coarseDraws = 0;
        }
        transitionPass(false);
        inPass = false;
    }

    D3D12_CLEAR_FLAGS depthFlags(uint32_t flags) const
    {
        UINT out = 0;
        if (flags & ClearDepth) out |= D3D12_CLEAR_FLAG_DEPTH;
        if ((flags & ClearStencil) && pass.depth && formatHasStencil(pass.depth->format)) out |= D3D12_CLEAR_FLAG_STENCIL;
        return static_cast<D3D12_CLEAR_FLAGS>(out);
    }

    void viewport(const Viewport& v) override
    {
        view = { v.x, v.y, v.width, v.height, v.minDepth, v.maxDepth };
        viewDirty = true;
    }
    void scissor(const Rect& r) override
    {
        scissorRect = { r.left, r.top, r.right, r.bottom };
        scissorDirty = rectChanged = true;
    }
    void clear(uint32_t flags, const float rgba[4], float z, uint8_t s) override
    {
        sendJoined();
        flushBarriers();
        if (flags & ClearColor)
            for (uint32_t i = 0; i < MaxTargets; ++i)
                if (targets[i].ptr && inPass) c->ClearRenderTargetView(targets[i], rgba, 0, nullptr);
        const D3D12_CLEAR_FLAGS what = depthFlags(flags);
        if (what && depth.ptr && inPass && !depthReadOnlyNow) c->ClearDepthStencilView(depth, what, depthClearFor(z, pass.depth ? pass.depth->format : Format::Unknown), s, 0, nullptr);
    }
    void pipeline(Pipeline* p) override
    {
        bound = static_cast<D3D12Pipeline*>(p);
        boundState = bound ? device.stateOf(*bound) : nullptr;
        boundSix = bound && boundState != bound->state.Get();
        boundByNumber = boundSix && bound->sixByNumber;
        pipelineDirty = scissorDirty = true;
        if (!(fast & FastPipeline)) { sentState = nullptr; sentScissor = -1; }
    }
    // Before each draw: the state with the values written in when the constants of this draw are those (RhiSteady.h), else the normal one.
    void chooseSteady()
    {
        if (!boundSix || !bound->steady) return;
        ID3D12PipelineState* want = bound->six.Get();
        if (steadyOn()) {
            const auto& k = constant[static_cast<int>(Stage::Pixel)][0];
            const int n = bound->steady->pick(k.data, k.size, steadyFrame);
            if (n >= 0) want = bound->steady->states[n].Get();
        }
        if (want == boundState) return;
        boundState = want;
        pipelineDirty = true;
    }
    void stencilReference(uint8_t value) override
    {
        stencil = value;
        stencilDirty = true;
    }
    void blendFactor(const float rgba[4]) override
    {
        std::memcpy(factor, rgba, sizeof factor);
        factorDirty = true;
    }
    void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t offset, uint32_t stride) override
    {
        if (stream > MaxStreams) return;
        const bool planned = plan && !ahead && buffer && static_cast<D3D12Buffer*>(buffer)->dynamic;
        if ((fast & FastBuffers) && !planned) {
            if (streams[stream].buffer == buffer && streams[stream].offset == offset && streams[stream].stride == stride) return;   // new contents of a dynamic buffer set buffersDirty (updateBuffer)
            streams[stream] = { buffer, offset, stride };
            streamsChanged |= 1u << stream;
            return;
        }
        streams[stream] = { buffer, offset, stride };
        if (planned) dynamicAddress[buffer] = plan->addresses[addressAt++];
        buffersDirty = true;
    }
    void indexBuffer(Buffer* buffer, bool is32, uint32_t offset) override
    {
        const bool planned = plan && !ahead && buffer && static_cast<D3D12Buffer*>(buffer)->dynamic;
        if ((fast & FastBuffers) && !planned) {
            if (indices == buffer && wide == is32 && indexOffset == offset) return;
            indices = buffer;
            wide = is32;
            indexOffset = offset;
            indicesChanged = true;
            return;
        }
        indices = buffer;
        wide = is32;
        indexOffset = offset;
        if (planned) dynamicAddress[buffer] = plan->addresses[addressAt++];
        buffersDirty = true;
    }
    void constants(Stage stage, uint32_t slot, const void* data, uint32_t size) override
    {
        if (slot >= MaxConstantSlots) return;
        constant[static_cast<int>(stage)][slot] = { static_cast<const uint8_t*>(data), size, 0, 0, 0, false };
    }
    void constantsAt(Stage stage, uint32_t slot, const void* data, uint64_t gpu, uint32_t size) override
    {
        if (slot >= MaxConstantSlots) return;
        constant[static_cast<int>(stage)][slot] = { static_cast<const uint8_t*>(data), size, 0, (gpu & 255) ? 0 : gpu, 0, false };
    }
    // Gives one constant block its place. False: no memory for the copy.
    bool placeConstants(uint32_t stage, uint32_t slot, uint32_t declared)
    {
        auto& k = constant[stage][slot];
        const uint32_t need = align(std::max(std::max(k.size, declared), 16u), 256);
        if (k.placed >= need) return true;
        D3D12_GPU_VIRTUAL_ADDRESS at = 0;
        if (k.gpu && declared <= k.size) {   // the shader reads no byte past the block
            at = k.gpu;
        } else {
            const Allocation a = place(need, 256);
            if (device.gpuTime_) device.statCbBytes_.fetch_add(need, std::memory_order_relaxed);
            if (!a.cpu) return false;
            // upload memory is write-combined: write every byte once (data, then zero for the rest of the range), not zero first and data over it
            const uint32_t used = std::min(k.size, need);
            if (used) std::memcpy(a.cpu, k.data, used);
            std::memset(static_cast<uint8_t*>(a.cpu) + used, 0, need - used);
            at = a.gpu;
        }
        k.placed = need;
        k.at = at;
        k.sent = false;
        return true;
    }
    // Binds one constant block. False: no memory for the copy.
    bool bindConstants(uint32_t stage, uint32_t slot, uint32_t declared)
    {
        if (!placeConstants(stage, slot, declared)) return false;
        auto& k = constant[stage][slot];
        if (k.sent) return true;
        k.sent = true;
        c->SetGraphicsRootConstantBufferView((stage ? RootPixelConstants : RootVertexConstants) + slot, k.at);
        return true;
    }
    void texture(Stage stage, uint32_t slot, Texture* t) override
    {
        if (slot >= TableSize || textures[static_cast<int>(stage)][slot] == t) return;
        textures[static_cast<int>(stage)][slot] = t;
        texturesDirty[static_cast<int>(stage)] = true;
        viewsValid[static_cast<int>(stage)] &= ~(1u << slot);
    }
    void sampler(Stage stage, uint32_t slot, Sampler* s) override
    {
        if (slot >= TableSize || samplers[static_cast<int>(stage)][slot] == s) return;
        samplers[static_cast<int>(stage)][slot] = s;
        samplersDirty[static_cast<int>(stage)] = true;
        samplersValid[static_cast<int>(stage)] &= ~(1u << slot);
    }

    // The address a buffer has now: a dynamic buffer moves when it is discarded.
    D3D12_GPU_VIRTUAL_ADDRESS address(Buffer* buffer)
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b) return 0;
        if (b->dynamic) {
            if (plan) {
                auto at = dynamicAddress.find(buffer);
                return at == dynamicAddress.end() ? 0 : at->second;
            }
            return b->current.resource ? b->current.resource->GetGPUVirtualAddress() : 0;
        }
        if (b->host) return b->gpu;
        if (!b->resource) return 0; // creation failed earlier (logged there): the draw reads nothing
        // always an explicit state: a later copy in the same list needs a barrier from a known one
        auto found = bufferStates().emplace(b->resource.Get(), D3D12_RESOURCE_STATE_COMMON).first;
        if (found->second != kVertexRead) {
            barrier(b->resource.Get(), found->second, kVertexRead);
            found->second = kVertexRead;
        }
        return b->resource->GetGPUVirtualAddress();
    }

    // The same for prepareFast(). `use`: vertex or index read. A static buffer nobody wrote in this list is only noted as read (see FastBuffers).
    D3D12_GPU_VIRTUAL_ADDRESS addressFast(Buffer* buffer, D3D12_RESOURCE_STATES use)
    {
        if (!(fast & FastBuffers) || (plan && !ahead)) return address(buffer);
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b) return 0;
        if (b->dynamic) {
            if (!ahead) return b->current.gpu;
            auto at = dynamicAddress.find(buffer);
            return at == dynamicAddress.end() ? 0 : at->second;
        }
        if (b->host) return b->gpu;
        if (!b->resource) return 0;
        D3D12_RESOURCE_STATES& now = bufferStates().emplace(b->resource.Get(), D3D12_RESOURCE_STATE_COMMON).first->second;
        if (now & ~kVertexRead) {
            barrier(b->resource.Get(), now, kVertexRead);
            now = kVertexRead;
        } else {
            now = now | use;
        }
        return b->gpu;
    }

    // BF2_DX12_FASTBIND: prepare() and prepareParallel() in one, see fastBind().
    bool prepareFast()
    {
        if (!bound || !inPass) return false;
        const bool shared = plan || device.aheadOn_;   // other threads record at the same time: tables under the lock, heaps of this list
        const bool tables = (fast & FastTables) && device.partialTables_;
        if (!keptAsked) { keptAsked = true; if (tables) kept = device.keptForList(); }
        if (!plan && cutDraws() && device.draws_ >= cutDraws()) cutList();
        const ShaderBindings* const reads[2] = { &bound->vertexBindings, &bound->pixelBindings };
        uint32_t viewsUsed[2], samplersUsed[2], viewCount[2];
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const uint32_t all = (1u << TableSize) - 1;
            viewsUsed[stage] = stage && boundByNumber ? 0 : tables ? reads[stage]->textures & all : all;
            samplersUsed[stage] = tables ? reads[stage]->samplers & all : all;
            viewCount[stage] = 0;
            while (viewsUsed[stage] >> viewCount[stage]) ++viewCount[stage];
        }
        // the samplers a shader does not read are left out of the key, so that shaders with the same samplers share a table
        auto samplersOf = [&](uint32_t stage, Sampler* (&out)[TableSize]) {
            for (uint32_t i = 0; i < TableSize; ++i) out[i] = (samplersUsed[stage] >> i) & 1u ? samplers[stage][i] : nullptr;
        };
        auto dropArguments = [&] {   // a new root signature binding drops every argument
            viewsValid[0] = viewsValid[1] = samplersValid[0] = samplersValid[1] = 0;
            numbersSent = numberTableSent = false;
            for (auto& stage : constant)
                for (auto& k : stage) k.placed = 0;
        };
        D3D12_GPU_DESCRIPTOR_HANDLE viewTables[2] = {}, samplerTables[2] = {};
        bool newViews[2] = {}, newSamplers[2] = {};
        if (!shared) {
            Frame& f = device.frames_[device.frameNumber_ % frameSlots()];
            if (!kept && f.viewUsed + 2 * TableSize > ViewHeapSize) {
                ++f.viewHeap;
                f.viewUsed = 0;
                device.heapsChanged_ = true;
            }
            if (device.samplerUsed_ + 2 * TableSize > SamplerHeapSize) device.newSamplerHeap();
            if (device.heapsChanged_) {
                ID3D12DescriptorHeap* heaps[] = { kept ? kept->heap.Get() : device.currentViewHeap(), device.samplerHeap_.Get() };
                if (!heaps[0] || !heaps[1]) return false;
                c->SetDescriptorHeaps(2, heaps);
                c->SetGraphicsRootSignature(device.root_.Get());
                device.heapsChanged_ = false;
                dropArguments();
            }
            for (uint32_t stage = 0; stage < 2; ++stage) {
                newViews[stage] = (viewsUsed[stage] & ~viewsValid[stage]) != 0;
                if (newViews[stage] && kept) { if (!device.keptTable(*kept, textures[stage], viewCount[stage], viewTables[stage])) return false; }
                else if (newViews[stage]) viewTables[stage] = device.viewTable(textures[stage], viewCount[stage]);
                newSamplers[stage] = (samplersUsed[stage] & ~samplersValid[stage]) != 0;
                if (newSamplers[stage]) {
                    Sampler* set[TableSize];
                    samplersOf(stage, set);
                    samplerTables[stage] = device.samplerTable(set);
                }
            }
        } else {
            for (;;) {   // as in prepareParallel(): tables may land in another heap than the one this list has bound; then the heaps are bound first and the tables taken again
                ID3D12DescriptorHeap* lastView = nullptr;
                ID3D12DescriptorHeap* lastSampler = nullptr;
                bool consistent = boundViewHeap && boundSamplerHeap;
                for (uint32_t stage = 0; stage < 2; ++stage) {
                    newViews[stage] = (viewsUsed[stage] & ~viewsValid[stage]) != 0;
                    if (newViews[stage]) {
                        ID3D12DescriptorHeap* h = nullptr;
                        if (kept) { if (device.keptTable(*kept, textures[stage], viewCount[stage], viewTables[stage])) h = kept->heap.Get(); }
                        else viewTables[stage] = ahead ? device.viewTableBlock(viewBlock, textures[stage], h, viewCount[stage]) : device.viewTableShared(textures[stage], h, viewCount[stage]);
                        if (!h) return false;
                        consistent = consistent && h == boundViewHeap;
                        lastView = h;
                    }
                    newSamplers[stage] = (samplersUsed[stage] & ~samplersValid[stage]) != 0;
                    if (newSamplers[stage]) {
                        Sampler* set[TableSize];
                        samplersOf(stage, set);
                        ID3D12DescriptorHeap* h = nullptr;
                        samplerTables[stage] = device.samplerTableShared(set, h);
                        if (!h) return false;
                        consistent = consistent && h == boundSamplerHeap;
                        lastSampler = h;
                    }
                }
                if (consistent) break;
                if (!lastView) lastView = boundViewHeap ? boundViewHeap : kept ? kept->heap.Get() : device.currentViewHeapShared();
                if (!lastSampler) lastSampler = boundSamplerHeap ? boundSamplerHeap : device.samplerHeapShared();
                if (!lastView || !lastSampler) return false;
                ID3D12DescriptorHeap* heaps[] = { lastView, lastSampler };
                c->SetDescriptorHeaps(2, heaps);
                c->SetGraphicsRootSignature(device.root_.Get());
                boundViewHeap = lastView;
                boundSamplerHeap = lastSampler;
                dropArguments();
            }
        }
        if (sentState != boundState) {
            sentState = boundState;
            c->SetPipelineState(sentState);
        }
        if (sentTopology != bound->topology) {
            sentTopology = bound->topology;
            c->IASetPrimitiveTopology(sentTopology);
        }
        if (stencilDirty) {
            c->OMSetStencilRef(stencil);
            stencilDirty = false;
        }
        if (factorDirty) {
            c->OMSetBlendFactor(factor);
            factorDirty = false;
        }
        if (viewDirty) {
            c->RSSetViewports(1, &view);
            viewDirty = false;
        }
        const int wantScissor = bound->scissor ? 1 : 0;
        if (sentScissor != wantScissor || (wantScissor && rectChanged)) {   // D3D12 always scissors
            const D3D12_RECT all = { 0, 0, 16384, 16384 };
            c->RSSetScissorRects(1, wantScissor ? &scissorRect : &all);
            sentScissor = wantScissor;
            rectChanged = false;
        }
        if (buffersDirty || streamsChanged) {
            uint32_t first = 0, last = MaxStreams;
            if (!buffersDirty) {
                while (!((streamsChanged >> first) & 1u)) ++first;
                while (!((streamsChanged >> last) & 1u)) --last;
            }
            D3D12_VERTEX_BUFFER_VIEW views[MaxStreams + 1] = {};
            for (uint32_t i = first; i <= last; ++i) {
                Buffer* b = streams[i].buffer;
                if (!b || streams[i].offset >= b->size) continue;
                views[i] = { addressFast(b, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) + streams[i].offset, b->size - streams[i].offset, streams[i].stride };
            }
            c->IASetVertexBuffers(first, last - first + 1, views + first);
        }
        if ((buffersDirty || indicesChanged) && indices && indexOffset < indices->size) {
            const D3D12_INDEX_BUFFER_VIEW v = { addressFast(indices, D3D12_RESOURCE_STATE_INDEX_BUFFER) + indexOffset, indices->size - indexOffset,
                                                wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT };
            c->IASetIndexBuffer(&v);
        }
        buffersDirty = indicesChanged = false;
        streamsChanged = 0;
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const ShaderBindings& b = *reads[stage];
            for (uint32_t slot = 0; slot < MaxConstantSlots; ++slot)
                if ((b.constants & (1u << slot)) && !bindConstants(stage, slot, b.constantSize[slot])) return false;
            if (newViews[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelViews : RootVertexViews, viewTables[stage]);
                viewsValid[stage] = (1u << viewCount[stage]) - 1;   // every slot up to the last one was written
            }
            if (newSamplers[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelSamplers : RootVertexSamplers, samplerTables[stage]);
                samplersValid[stage] = samplersUsed[stage];
            }
        }
        if (boundByNumber) {
            if (!kept) return false;      // its heap could not be made (logged there)
            if (!numberTableSent) { c->SetGraphicsRootDescriptorTable(RootNumberTable, kept->gpu); numberTableSent = true; }
            uint32_t words[TextureNumberWords];
            numbersNow(words);
            if (!numbersSent || std::memcmp(words, numbers, sizeof words)) {
                std::memcpy(numbers, words, sizeof words);
                c->SetGraphicsRoot32BitConstants(RootNumbers, TextureNumberWords, numbers, 0);
                numbersSent = true;
            }
            ++numberedDraws;
        }
        ++draws;
        countSteady();
        if (!plan) ++device.draws_;
        setRate();
        return true;
    }

    // ---- textures by number and joined draws (RhiTextureNumbers.h, openbf2.gfx.bindless) ----
    uint32_t numbers[TextureNumberWords] = {};
    bool numbersSent = false, numberTableSent = false;    // the root of this list has `numbers`; and the table
    uint32_t numberedDraws = 0, joinedDraws = 0, joinedCalls = 0;
    void numbersNow(uint32_t (&words)[TextureNumberWords]) const
    {
        std::memset(words, 0, sizeof words);
        for (uint32_t i = 0; i < TableSize; ++i)
            if ((bound->pixelBindings.textures >> i) & 1u)
                if (const Texture* const t = textures[1][i]) words[i / 2] |= static_cast<const D3D12Texture*>(t)->number << (i & 1 ? 16 : 0);
    }

    // Draws wait here as long as they differ only in what JoinedDraw holds. The first one has set its state on the list as any draw does. Everything else that goes to the list calls sendJoined()
    // before, so the order of all commands stays. What waits counts as sent for prepareFast().
    enum : uint32_t { LeastJoined = 4, MostJoined = 160 };    // fewer go one by one; and 160 fit in one block of place()
    const bool joins = device.joinedSig_ && bindlessMode() >= 2;
    std::vector<JoinedDraw> waiting;
    const D3D12Pipeline* waitingFor = nullptr;
    const ID3D12PipelineState* waitingState = nullptr;    // chooseSteady() can give the draws of one pipeline different ones

    // All that `out` needs, from the state now. False: this draw cannot be one of a joined command.
    bool fillJoined(JoinedDraw& out, uint32_t count, uint32_t firstIndex, int32_t baseVertex)
    {
        const ShaderBindings* const reads[2] = { &bound->vertexBindings, &bound->pixelBindings };
        Buffer* const b = streams[0].buffer;
        if (!(reads[0]->constants & 1u) || !b || streams[0].offset >= b->size || !indices || indexOffset >= indices->size) return false;
        for (uint32_t stage = 0; stage < 2; ++stage)
            if ((reads[stage]->constants & 1u) && !placeConstants(stage, 0, reads[stage]->constantSize[0])) return false;
        out.vertexConstants = constant[0][0].at;
        out.pixelConstants = reads[1]->constants & 1u ? constant[1][0].at : out.vertexConstants;      // not read: any block will do
        if (boundByNumber) numbersNow(out.numbers); else std::memset(out.numbers, 0, sizeof out.numbers);
        out.vertices = { addressFast(b, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) + streams[0].offset, b->size - streams[0].offset, streams[0].stride };
        out.indices = { addressFast(indices, D3D12_RESOURCE_STATE_INDEX_BUFFER) + indexOffset, indices->size - indexOffset, wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT };
        out.draw = { count, 1, firstIndex, baseVertex, 0 };
        return true;
    }
    // Nothing changed since the draw before but what JoinedDraw holds.
    bool followsJoined() const
    {
        if (bound != waitingFor || boundState != waitingState || waiting.size() >= MostJoined || buffersDirty || (streamsChanged & ~1u) || stencilDirty || factorDirty || viewDirty || (bound->scissor && rectChanged)) return false;
        if (!plan && !device.aheadOn_ && device.heapsChanged_) return false;
        const ShaderBindings* const reads[2] = { &bound->vertexBindings, &bound->pixelBindings };
        const uint32_t all = (1u << TableSize) - 1;
        for (uint32_t stage = 0; stage < 2; ++stage) {
            if (!(stage && boundByNumber) && (reads[stage]->textures & all & ~viewsValid[stage])) return false;
            if (reads[stage]->samplers & all & ~samplersValid[stage]) return false;
            for (uint32_t slot = 1; slot < MaxConstantSlots; ++slot)
                if (((reads[stage]->constants >> slot) & 1u) && !constant[stage][slot].sent) return false;
        }
        return true;
    }
    // True: the draw is taken care of. False: draw it alone, after sendJoined().
    bool join(uint32_t count, uint32_t firstIndex, int32_t baseVertex)
    {
        if (!joins || !boundSix || !inPass || pass.shadingRate || skipDraws() || (!plan && cutDraws())) return false;
        JoinedDraw next;
        chooseSteady();
        if (!waiting.empty() && followsJoined()) {
            if (!fillJoined(next, count, firstIndex, baseVertex)) return false;
            ++draws;
            countSteady();
            if (!plan) ++device.draws_;
            if (boundByNumber) ++numberedDraws;
        } else {
            sendJoined();
            if (!prepareFast()) return true;       // nothing to draw with, as without joining
            if (!fillJoined(next, count, firstIndex, baseVertex)) { flushBarriers(); c->DrawIndexedInstanced(count, 1, firstIndex, baseVertex, 0); return true; }
            waitingFor = bound;
            waitingState = boundState;
        }
        constant[0][0].sent = true;
        if (bound->pixelBindings.constants & 1u) constant[1][0].sent = true;
        if (boundByNumber) std::memcpy(numbers, next.numbers, sizeof numbers);
        streamsChanged = 0;
        indicesChanged = false;
        waiting.push_back(next);
        return true;
    }
    void sendJoined()
    {
        if (waiting.empty()) return;
        const uint32_t count = static_cast<uint32_t>(waiting.size()), bytes = count * static_cast<uint32_t>(sizeof(JoinedDraw));
        flushBarriers();
        const Allocation a = count >= LeastJoined ? place(bytes, 16) : Allocation{};
        if (a.cpu) {
            std::memcpy(a.cpu, waiting.data(), bytes);
            c->ExecuteIndirect(device.joinedSig_.Get(), count, a.resource, a.offset, nullptr, 0);
            // the command leaves all that it sets undefined
            constant[0][0].sent = constant[1][0].sent = false;
            numbersSent = false;
            streamsChanged |= 1u;
            indicesChanged = true;
            joinedDraws += count;
            ++joinedCalls;
        } else {
            for (uint32_t i = 0; i < count; ++i) {
                const JoinedDraw& d = waiting[i];
                if (i) {
                    const JoinedDraw& before = waiting[i - 1];
                    if (d.vertexConstants != before.vertexConstants) c->SetGraphicsRootConstantBufferView(RootVertexConstants, d.vertexConstants);
                    if (d.pixelConstants != before.pixelConstants && (waitingFor->pixelBindings.constants & 1u)) c->SetGraphicsRootConstantBufferView(RootPixelConstants, d.pixelConstants);
                    if (std::memcmp(d.numbers, before.numbers, sizeof d.numbers)) c->SetGraphicsRoot32BitConstants(RootNumbers, TextureNumberWords, d.numbers, 0);
                    if (std::memcmp(&d.vertices, &before.vertices, sizeof d.vertices)) c->IASetVertexBuffers(0, 1, &d.vertices);
                    if (std::memcmp(&d.indices, &before.indices, sizeof d.indices)) c->IASetIndexBuffer(&d.indices);
                }
                c->DrawIndexedInstanced(d.draw.IndexCountPerInstance, 1, d.draw.StartIndexLocation, d.draw.BaseVertexLocation, 0);
            }
        }
        waiting.clear();
    }
    // After a draw is taken care of, for the log.
    void countSteady()
    {
        if (!boundSix || !bound->steady || !steadyOn()) return;
        ++watchedDraws;
        if (boundState != bound->six.Get()) ++steadyDraws;
    }
    uint32_t steadyDraws = 0, watchedDraws = 0;
    void countJoined()
    {
        if (numberedDraws) device.numberedDraws_.fetch_add(numberedDraws, std::memory_order_relaxed);
        if (steadyDraws || watchedDraws) { device.steadyDraws_.fetch_add(steadyDraws, std::memory_order_relaxed); device.watchedDraws_.fetch_add(watchedDraws, std::memory_order_relaxed); }
        steadyDraws = watchedDraws = 0;
        if (joinedCalls) { device.joinedDraws_.fetch_add(joinedDraws, std::memory_order_relaxed); device.joinedCalls_.fetch_add(joinedCalls, std::memory_order_relaxed); }
        numberedDraws = joinedDraws = joinedCalls = 0;
    }

    // prepare() for a list recorded in parallel: the same state calls, but descriptor tables and constants come from the
    // shared transient data under the device's resource lock, and the heaps this list has bound are its own.
    bool prepareParallel()
    {
        if (!bound || !inPass) return false;
        D3D12_GPU_DESCRIPTOR_HANDLE viewTables[2] = {}, samplerTables[2] = {};
        for (;;) {
            ID3D12DescriptorHeap* lastView = nullptr;
            ID3D12DescriptorHeap* lastSampler = nullptr;
            bool consistent = boundViewHeap && boundSamplerHeap;
            for (uint32_t stage = 0; stage < 2; ++stage) {
                if (texturesDirty[stage]) {
                    ID3D12DescriptorHeap* h = nullptr;
                    viewTables[stage] = ahead ? device.viewTableBlock(viewBlock, textures[stage], h) : device.viewTableShared(textures[stage], h);
                    if (!h) return false;
                    consistent = consistent && h == boundViewHeap;
                    lastView = h;
                }
                if (samplersDirty[stage]) {
                    ID3D12DescriptorHeap* h = nullptr;
                    samplerTables[stage] = device.samplerTableShared(samplers[stage], h);
                    if (!h) return false;
                    consistent = consistent && h == boundSamplerHeap;
                    lastSampler = h;
                }
            }
            if (consistent) break;
            if (!lastView) lastView = boundViewHeap ? boundViewHeap : device.currentViewHeapShared();
            if (!lastSampler) lastSampler = boundSamplerHeap ? boundSamplerHeap : device.samplerHeapShared();
            if (!lastView || !lastSampler) return false;
            ID3D12DescriptorHeap* heaps[] = { lastView, lastSampler };
            c->SetDescriptorHeaps(2, heaps);
            c->SetGraphicsRootSignature(device.root_.Get());
            boundViewHeap = lastView;
            boundSamplerHeap = lastSampler;
            // a new root signature binding drops every argument: the tables are taken again, the constants placed again
            texturesDirty[0] = texturesDirty[1] = samplersDirty[0] = samplersDirty[1] = true;
            for (auto& stage : constant)
                for (auto& k : stage) k.placed = 0;
        }
        if (pipelineDirty) {
            c->SetPipelineState(boundState);
            c->IASetPrimitiveTopology(bound->topology);
            pipelineDirty = false;
        }
        if (stencilDirty) {
            c->OMSetStencilRef(stencil);
            stencilDirty = false;
        }
        if (factorDirty) {
            c->OMSetBlendFactor(factor);
            factorDirty = false;
        }
        if (viewDirty) {
            c->RSSetViewports(1, &view);
            viewDirty = false;
        }
        if (scissorDirty) { // D3D12 always scissors
            const D3D12_RECT all = { 0, 0, 16384, 16384 };
            c->RSSetScissorRects(1, bound->scissor ? &scissorRect : &all);
            scissorDirty = false;
        }
        if (buffersDirty) {
            D3D12_VERTEX_BUFFER_VIEW views[MaxStreams + 1] = {};
            for (uint32_t i = 0; i <= MaxStreams; ++i) {
                Buffer* b = streams[i].buffer;
                if (!b || streams[i].offset >= b->size) continue;
                views[i] = { address(b) + streams[i].offset, b->size - streams[i].offset, streams[i].stride };
            }
            c->IASetVertexBuffers(0, MaxStreams + 1, views);
            if (indices && indexOffset < indices->size) {
                const D3D12_INDEX_BUFFER_VIEW v = { address(indices) + indexOffset, indices->size - indexOffset,
                                                    wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT };
                c->IASetIndexBuffer(&v);
            }
            buffersDirty = false;
        }
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const ShaderBindings& b = stage ? bound->pixelBindings : bound->vertexBindings;
            for (uint32_t slot = 0; slot < MaxConstantSlots; ++slot) {
                if (!(b.constants & (1u << slot))) continue;
                if (!bindConstants(stage, slot, b.constantSize[slot])) return false;
            }
            if (texturesDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelViews : RootVertexViews, viewTables[stage]);
                texturesDirty[stage] = false;
            }
            if (samplersDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelSamplers : RootVertexSamplers, samplerTables[stage]);
                samplersDirty[stage] = false;
            }
        }
        ++draws;
        if (!plan) ++device.draws_;
        setRate();
        return true;
    }

    bool prepare()
    {
        chooseSteady();
        if (fast) return prepareFast();
        if (plan || device.aheadOn_) return prepareParallel();   // aheadOn_: other threads record at the same time, the serial replay takes its tables and constants under the lock too
        if (!bound || !inPass) return false;
        if (cutDraws() && device.draws_ >= cutDraws()) cutList();   // inside a pass: the targets are bound again on the new list
        Frame& f = device.frames_[device.frameNumber_ % frameSlots()];
        if (f.viewUsed + 2 * TableSize > ViewHeapSize) {
            ++f.viewHeap;
            f.viewUsed = 0;
            device.heapsChanged_ = true;
        }
        if (device.samplerUsed_ + 2 * TableSize > SamplerHeapSize) device.newSamplerHeap();
        if (device.heapsChanged_) {
            ID3D12DescriptorHeap* heaps[] = { device.currentViewHeap(), device.samplerHeap_.Get() };
            if (!heaps[0] || !heaps[1]) return false;
            c->SetDescriptorHeaps(2, heaps);
            c->SetGraphicsRootSignature(device.root_.Get());
            device.heapsChanged_ = false;
            // a new root signature binding drops every argument
            texturesDirty[0] = texturesDirty[1] = samplersDirty[0] = samplersDirty[1] = true;
            for (auto& stage : constant)
                for (auto& k : stage) k.placed = 0;
        }
        if (pipelineDirty) {
            c->SetPipelineState(boundState);
            c->IASetPrimitiveTopology(bound->topology);
            pipelineDirty = false;
        }
        if (stencilDirty) {
            c->OMSetStencilRef(stencil);
            stencilDirty = false;
        }
        if (factorDirty) {
            c->OMSetBlendFactor(factor);
            factorDirty = false;
        }
        if (viewDirty) {
            c->RSSetViewports(1, &view);
            viewDirty = false;
        }
        if (scissorDirty) { // D3D12 always scissors
            const D3D12_RECT all = { 0, 0, 16384, 16384 };
            c->RSSetScissorRects(1, bound->scissor ? &scissorRect : &all);
            scissorDirty = false;
        }
        if (buffersDirty) {
            D3D12_VERTEX_BUFFER_VIEW views[MaxStreams + 1] = {};
            for (uint32_t i = 0; i <= MaxStreams; ++i) {
                Buffer* b = streams[i].buffer;
                if (!b || streams[i].offset >= b->size) continue;
                views[i] = { address(b) + streams[i].offset, b->size - streams[i].offset, streams[i].stride };
            }
            c->IASetVertexBuffers(0, MaxStreams + 1, views);
            if (indices && indexOffset < indices->size) {
                const D3D12_INDEX_BUFFER_VIEW v = { address(indices) + indexOffset, indices->size - indexOffset,
                                                    wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT };
                c->IASetIndexBuffer(&v);
            }
            buffersDirty = false;
        }
        for (uint32_t stage = 0; stage < 2; ++stage) {
            const ShaderBindings& b = stage ? bound->pixelBindings : bound->vertexBindings;
            for (uint32_t slot = 0; slot < MaxConstantSlots; ++slot) {
                if (!(b.constants & (1u << slot))) continue;
                // at least what the shader declares; the rest reads as zero, as a bound range does on D3D11
                // [TEMP dx pad] RETIRE-WHEN RW-undergrowth-dx11: test if an out of range array read in a vertex shader hangs the GPU
                static const bool pad = std::getenv("BF2_DX12_PADCB") != nullptr;
                if (!bindConstants(stage, slot, (pad && stage == 0) ? 65536u : b.constantSize[slot])) return false;
            }
            if (texturesDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelViews : RootVertexViews,
                                                  device.viewTable(textures[stage]));
                texturesDirty[stage] = false;
            }
            if (samplersDirty[stage]) {
                c->SetGraphicsRootDescriptorTable(stage ? RootPixelSamplers : RootVertexSamplers,
                                                  device.samplerTable(samplers[stage]));
                samplersDirty[stage] = false;
            }
        }
        ++device.draws_;
        setRate();
        return true;
    }

    void draw(uint32_t vertices, uint32_t firstVertex) override
    {
        sendJoined();
        if (prepare() && !skipDraws()) { flushBarriers(); c->DrawInstanced(vertices, 1, firstVertex, 0); }
    }
    void drawIndexed(uint32_t count, uint32_t firstIndex, int32_t baseVertex) override
    {
        if (indices && join(count, firstIndex, baseVertex)) return;
        sendJoined();
        if (indices && prepare() && !skipDraws()) { flushBarriers(); c->DrawIndexedInstanced(count, 1, firstIndex, baseVertex, 0); }
    }

    void drawIndexedInstanced(uint32_t count, uint32_t instances, uint32_t firstIndex, int32_t baseVertex) override
    {
        sendJoined();
        if (indices && instances && prepare() && !skipDraws()) { flushBarriers(); c->DrawIndexedInstanced(count, instances, firstIndex, baseVertex, 0); }
    }

    // Moves a Storage buffer into `state` (the state map knows where it is; a new buffer is in COMMON).
    void storageTo(Buffer* buffer, D3D12_RESOURCE_STATES state)
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b || !b->resource) return;
        auto found = bufferStates().emplace(b->resource.Get(), D3D12_RESOURCE_STATE_COMMON).first;
        if (found->second != state) {
            barrier(b->resource.Get(), found->second, state);
            found->second = state;
        }
    }
    static D3D12_GPU_VIRTUAL_ADDRESS storageAddress(Buffer* buffer)
    {
        const D3D12Buffer* b = static_cast<const D3D12Buffer*>(buffer);
        return b && b->resource ? b->resource->GetGPUVirtualAddress() : 0;
    }

    // BF2_DX12_COMPUTE: one dispatch with root constants and root descriptors only. Outside a pass (CommandList::dispatch ended it).
    void dispatch(Pipeline* pipeline, Buffer* const* srv, Buffer* const* uav, const uint32_t* constants, uint32_t constantCount, const uint32_t groups[3]) override
    {
        const D3D12Pipeline* p = static_cast<const D3D12Pipeline*>(pipeline);
        if (!p || !p->compute || !p->state || !device.computeRoot_ || inPass) return;
        for (uint32_t i = 0; i < MaxComputeSrv; ++i) storageTo(srv[i], kStorageRead);
        for (uint32_t i = 0; i < MaxComputeUav; ++i) storageTo(uav[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();
        c->SetComputeRootSignature(device.computeRoot_.Get());
        c->SetPipelineState(p->state.Get());
        if (constantCount) c->SetComputeRoot32BitConstants(0, std::min(constantCount, static_cast<uint32_t>(MaxComputeConstants)), constants, 0);
        for (uint32_t i = 0; i < MaxComputeSrv; ++i)
            if (srv[i]) c->SetComputeRootShaderResourceView(1 + i, storageAddress(srv[i]));
        for (uint32_t i = 0; i < MaxComputeUav; ++i)
            if (uav[i]) c->SetComputeRootUnorderedAccessView(1 + MaxComputeSrv + i, storageAddress(uav[i]));
        c->Dispatch(groups[0], groups[1], groups[2]);
        // the next dispatch (or a copy) must see these writes: one UAV barrier per written buffer
        for (uint32_t i = 0; i < MaxComputeUav; ++i) {
            if (!uav[i]) continue;
            D3D12_RESOURCE_BARRIER u = {};
            u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            u.UAV.pResource = static_cast<D3D12Buffer*>(uav[i])->resource.Get();
            c->ResourceBarrier(1, &u);
        }
        pipelineDirty = true;   // the graphics pipeline state was replaced
        sentState = nullptr;
        buffersDirty = true;    // a bound vertex buffer may be one this dispatch wrote: its state is asked for again
    }

    // A texture (one level, or all) that the next dispatch or library writes. When the command before wrote it too, its way back is still in `pendingBarriers` (BF2_DX12_BARRIERBATCH), and the two
    // transitions would cancel each other: nothing would make this command wait for those writes. Such a resource goes to `rewritten`, for a UAV barrier in rewriteWaits().
    void toWrite(ID3D12Resource* resource, D3D12_RESOURCE_STATES rest, UINT subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES)
    {
        for (const D3D12_RESOURCE_BARRIER& p : pendingBarriers)
            if (p.Transition.pResource == resource && p.Transition.Subresource == subresource && p.Transition.StateBefore == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
                rewritten.push_back(resource);
                break;
            }
        barrier(resource, rest, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, subresource);
    }
    void rewriteWaits()   // after flushBarriers()
    {
        for (ID3D12Resource* const resource : rewritten) {
            D3D12_RESOURCE_BARRIER u = {};
            u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            u.UAV.pResource = resource;
            c->ResourceBarrier(1, &u);
        }
        rewritten.clear();
    }
    std::vector<ID3D12Resource*> rewritten;

    // One dispatch with textures. Every texture is in its rest state between commands, so the ones it writes go to UNORDERED_ACCESS and back: the way back also makes the next command wait for
    // the writes. Lists with a dispatch are always recorded on the submit thread, in order (QueryScan, AheadScan), so the descriptor heap needs no lock.
    void dispatchTextures(const TextureDispatch& d) override
    {
        const D3D12Pipeline* p = static_cast<const D3D12Pipeline*>(d.pipeline);
        if (!p || !p->textureCompute || !p->state || !device.supportsTextureCompute() || inPass) return;
        Frame& f = device.frames_[device.frameNumber_ % frameSlots()];
        if (f.imageTables >= ImageTablesPerFrame) { device.check(E_OUTOFMEMORY, "too many texture dispatches in one frame"); return; }
        const Allocation blocks[2] = { place(align(std::max(d.constantSize[0], 16u), 256), 256), place(align(std::max(d.constantSize[1], 16u), 256), 256) };
        if (!blocks[0].cpu || !blocks[1].cpu) return;
        for (uint32_t i = 0; i < 2; ++i) {
            if (d.constantSize[i]) std::memcpy(blocks[i].cpu, d.constants[i], d.constantSize[i]);
            std::memset(blocks[i].cpu + d.constantSize[i], 0, align(std::max(d.constantSize[i], 16u), 256) - d.constantSize[i]);
        }
        D3D12_CPU_DESCRIPTOR_HANDLE sources[ImageTable];
        UINT sizes[ImageTable];
        for (uint32_t i = 0; i < ImageTable; ++i) sizes[i] = 1;
        for (uint32_t i = 0; i < MaxComputeTextures; ++i) {
            const D3D12Texture* t = native(d.read[i]);
            sources[i] = t && !t->swap && t->view.ptr ? t->view : device.nullView_;
        }
        const auto written = [&](uint32_t i) { D3D12Texture* t = native(d.write[i]); return t && d.writeLevel[i] < t->images.size() ? t : nullptr; };
        for (uint32_t i = 0; i < MaxComputeImages; ++i) {
            D3D12Texture* const t = written(i);
            sources[MaxComputeTextures + i] = t ? t->images[d.writeLevel[i]] : device.nullImage_;
            if (t) toWrite(t->resource.Get(), t->rest, subresource(*t, 0, d.writeLevel[i]));
        }
        flushBarriers();
        rewriteWaits();
        const uint32_t first = (static_cast<uint32_t>(device.frameNumber_ % frameSlots()) * ImageTablesPerFrame + f.imageTables++) * ImageTable;
        D3D12_CPU_DESCRIPTOR_HANDLE to = device.imageHeap_->GetCPUDescriptorHandleForHeapStart();
        D3D12_GPU_DESCRIPTOR_HANDLE table = device.imageHeap_->GetGPUDescriptorHandleForHeapStart();
        to.ptr += static_cast<SIZE_T>(first) * device.viewStep_;
        table.ptr += static_cast<UINT64>(first) * device.viewStep_;
        const UINT all = ImageTable;
        device.device_->CopyDescriptors(1, &to, &all, all, sources, sizes, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        ID3D12DescriptorHeap* const heap = device.imageHeap_.Get();
        c->SetDescriptorHeaps(1, &heap);
        c->SetComputeRootSignature(device.imageRoot_.Get());
        c->SetPipelineState(p->state.Get());
        c->SetComputeRootConstantBufferView(0, blocks[0].gpu);
        c->SetComputeRootConstantBufferView(1, blocks[1].gpu);
        c->SetComputeRootDescriptorTable(2, table);
        c->Dispatch(d.groups[0], d.groups[1], d.groups[2]);
        for (uint32_t i = 0; i < MaxComputeImages; ++i)
            if (D3D12Texture* const t = written(i)) barrier(t->resource.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, t->rest, subresource(*t, 0, d.writeLevel[i]));
        forgetBound(false);
    }

    // After a dispatch or work of another library: the next draw binds its pipeline and heaps again, on either path. `all`: nothing that was set on the native list counts any more.
    void forgetBound(bool all)
    {
        pipelineDirty = true;
        sentState = nullptr;
        device.heapsChanged_ = true;
        boundViewHeap = boundSamplerHeap = nullptr;
        if (!all) return;
        sentTopology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
        sentScissor = -1;
        buffersDirty = scissorDirty = rectChanged = stencilDirty = factorDirty = true;
        viewDirty = view.Width > 0.0f;
        texturesDirty[0] = texturesDirty[1] = samplersDirty[0] = samplersDirty[1] = true;
        viewsValid[0] = viewsValid[1] = samplersValid[0] = samplersValid[1] = 0;
        for (auto& stage : constant)
            for (auto& k : stage) k.placed = 0;
    }

    void foreign(ForeignWork* work, Texture* const* read, Texture* const* write, const void* values, uint32_t size) override
    {
        if (!work || inPass) return;
        const auto usable = [](Texture* t) { D3D12Texture* const n = native(t); return n && !n->swap ? n : nullptr; };
        void* reads[MaxForeignRead] = {};
        void* writes[MaxForeignWrite] = {};
        for (uint32_t i = 0; i < MaxForeignRead; ++i)
            if (D3D12Texture* const t = usable(read[i])) reads[i] = t->resource.Get();
        const auto written = [&](uint32_t i) { D3D12Texture* const t = usable(write[i]); return t && !t->images.empty() ? t : nullptr; };
        for (uint32_t i = 0; i < MaxForeignWrite; ++i)
            if (D3D12Texture* const t = written(i)) {
                writes[i] = t->resource.Get();
                toWrite(t->resource.Get(), t->rest);
            }
        flushBarriers();
        rewriteWaits();
        work->record(device.device_.Get(), c, reads, writes, values, size);
        for (uint32_t i = 0; i < MaxForeignWrite; ++i)
            if (D3D12Texture* const t = written(i)) barrier(t->resource.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, t->rest);
        forgetBound(true);
    }

    void drawIndexedIndirect(Buffer* arguments, uint32_t offset, uint32_t maxCount) override
    {
        sendJoined();
        D3D12Buffer* a = static_cast<D3D12Buffer*>(arguments);
        if (!a || !a->resource || !maxCount || !device.drawIndirectSig_ || !indices || !prepare() || skipDraws()) return;
        storageTo(arguments, kStorageRead);
        flushBarriers();
        c->ExecuteIndirect(device.drawIndirectSig_.Get(), maxCount, a->resource.Get(), offset, nullptr, 0);
    }

    void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) override
    {
        D3D12Buffer* b = static_cast<D3D12Buffer*>(buffer);
        if (!b || !size || offset + size > b->size) return;
        sendJoined();
        if (b->dynamic) {
            if (ahead) {   // BF2_DX12_CTXRECORD: a discard takes new memory of this thread; an update without discard goes into the memory the last discard took (the scan guarantees there was one)
                auto at = ahead->latest.find(buffer);
                if (discard || at == ahead->latest.end()) {
                    Upload next = device.takeDynamicUpload(*b);
                    if (!next.map) return;
                    ahead->list.push_back({ b, next });
                    ahead->latest[buffer] = ahead->list.size() - 1;
                    dynamicAddress[buffer] = next.resource->GetGPUVirtualAddress();
                    buffersDirty = true;
                    at = ahead->latest.find(buffer);
                }
                std::memcpy(ahead->list[at->second].next.map + offset, data, size);
                return;
            }
            if (plan) {   // the pre-pass renamed the buffer and copied the data
                const uint64_t at = plan->addresses[addressAt++];
                if (at != ListPlan::kNone) {
                    dynamicAddress[buffer] = at;
                    buffersDirty = true;
                }
                return;
            }
            if (device.updateDynamic(*b, offset, data, size, discard)) buffersDirty = true;
            return;
        }
        const Allocation a = plan ? plan->staged[stagedAt++] : device.allocate(size, 16);
        if (!a.cpu) return;
        if (!plan) std::memcpy(a.cpu, data, size);
        // buffers leave the common state by themselves; only a way back from reading needs a barrier
        auto state = bufferStates().find(b->resource.Get());
        if (state != bufferStates().end())
            barrier(b->resource.Get(), state->second, D3D12_RESOURCE_STATE_COPY_DEST);
        flushBarriers();
        c->CopyBufferRegion(b->resource.Get(), offset, a.resource, a.offset, size);
        bufferStates()[b->resource.Get()] = D3D12_RESOURCE_STATE_COPY_DEST;
        buffersDirty = true;
    }

    // The zeros are only read from here on: from the state that the last use left them in.
    ID3D12Resource* zerosToRead()
    {
        ID3D12Resource* const r = device.zeros_->resource.Get();
        const auto state = bufferStates().find(r);
        if (state != bufferStates().end() && state->second != D3D12_RESOURCE_STATE_COPY_SOURCE) { barrier(r, state->second, D3D12_RESOURCE_STATE_COPY_SOURCE); state->second = D3D12_RESOURCE_STATE_COPY_SOURCE; }
        return r;
    }

    // BF2_DX12_MEMBLOCKS: a place that was used before still holds the old bytes. New memory from Windows is zero, and a texture that is filled only in part must look the same in both.
    void clearToZero(D3D12Buffer& b)
    {
        ID3D12Resource* const zeros = zerosToRead();
        flushBarriers();
        for (uint32_t at = 0; at < b.size; at += D3D12Device::ZeroBytes)
            c->CopyBufferRegion(b.resource.Get(), at, zeros, 0, std::min<uint32_t>(b.size - at, D3D12Device::ZeroBytes));
        bufferStates()[b.resource.Get()] = D3D12_RESOURCE_STATE_COPY_DEST;
    }

    void clearToZero(D3D12Texture& t)
    {
        const FormatInfo f = formatInfo(t.format);
        ID3D12Resource* const zeros = zerosToRead();
        barrier(t.resource.Get(), t.rest, D3D12_RESOURCE_STATE_COPY_DEST);
        flushBarriers();
        for (uint32_t face = 0; face < (t.cube ? 6u : 1u); ++face)
            for (uint32_t level = 0; level < t.levels; ++level) {
                uint32_t width = std::max(1u, t.width >> level), height = std::max(1u, t.height >> level);
                if (f.block) { width = align(width, 4); height = align(height, 4); }
                const uint32_t step = f.block ? 4 : 1, pitch = align((f.block ? width / 4 : width) * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
                const uint32_t most = D3D12Device::ZeroBytes / pitch * step;   // rows of texels in one copy
                D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
                to.pResource = t.resource.Get();
                to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
                to.SubresourceIndex = subresource(t, face, level);
                from.pResource = zeros;
                from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
                for (uint32_t z = 0; z < std::max(1u, t.depth >> level); ++z)
                    for (uint32_t y = 0; y < height; y += most) {
                        from.PlacedFootprint.Footprint = { f.resource, width, std::min(height - y, most), 1, pitch };
                        c->CopyTextureRegion(&to, 0, y, z, &from, nullptr);
                    }
            }
        barrier(t.resource.Get(), D3D12_RESOURCE_STATE_COPY_DEST, t.rest);
    }

    void updateTexture(Texture* texture, const Region& r, const void* data, uint32_t rowPitch,
                       uint32_t slicePitch) override
    {
        D3D12Texture* t = native(texture);
        if (!t) return;
        sendJoined();
        const FormatInfo f = formatInfo(t->format);
        const uint32_t width = f.block ? align(r.width, 4) : r.width, height = f.block ? align(r.height, 4) : r.height;
        const uint32_t columns = f.block ? width / 4 : width, rows = f.block ? height / 4 : height;
        const uint32_t depthSlices = std::max(1u, r.depth);
        const uint32_t pitch = align(columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
        const Allocation a = plan ? plan->staged[stagedAt++] : device.allocate(pitch * rows * depthSlices, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
        if (!a.cpu) return;
        if (!plan)
        for (uint32_t z = 0; z < depthSlices; ++z)
            for (uint32_t y = 0; y < rows; ++y)
                std::memcpy(a.cpu + static_cast<size_t>(z * rows + y) * pitch,
                            static_cast<const uint8_t*>(data) + static_cast<size_t>(z) * slicePitch +
                                static_cast<size_t>(y) * rowPitch, columns * f.bytes);
        D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
        to.pResource = t->resource.Get();
        to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        to.SubresourceIndex = subresource(*t, r.face, r.level);
        from.pResource = a.resource;
        from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        from.PlacedFootprint.Offset = a.offset;
        from.PlacedFootprint.Footprint = { f.resource, width, height, depthSlices, pitch };
        barrier(t->resource.Get(), t->rest, D3D12_RESOURCE_STATE_COPY_DEST, to.SubresourceIndex);
        flushBarriers();
        c->CopyTextureRegion(&to, r.x, r.y, r.z, &from, nullptr);
        device.statUploads_.fetch_add(1, std::memory_order_relaxed);
        barrier(t->resource.Get(), D3D12_RESOURCE_STATE_COPY_DEST, t->rest, to.SubresourceIndex);
    }

    void copyTexture(Texture* destination, const Region& to, Texture* source, const Region& from) override
    {
        D3D12Texture* out = native(destination);
        D3D12Texture* in = native(source);
        if (!out || !in) return;
        sendJoined();
        const bool depthCopy = formatInfo(in->format).depth != DXGI_FORMAT_UNKNOWN;
        const UINT planes = formatHasStencil(in->format) ? 2 : 1;
        const UINT all = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        const UINT inSub = subresource(*in, from.face, from.level), outSub = subresource(*out, to.face, to.level);
        if (out == in && (inSub == outSub || depthCopy)) return;
        if (in->samples > 1) { // multisampled source: resolve the whole surface into an equal-sized single-sample target
            const bool wholeSource = !from.width || (!from.x && !from.y && from.width == in->width && from.height == in->height && !to.x && !to.y);
            if (out->samples != 1 || !wholeSource || out->width != in->width || out->height != in->height || depthCopy ||
                out->format != in->format) {
                {
                char why[200];
                std::snprintf(why, sizeof why, "copyTexture from multisampled %ux%u fmt %d: out %ux%u fmt %d samples %u, region width %u, depth %d",
                              in->width, in->height, static_cast<int>(in->format), out->width, out->height,
                              static_cast<int>(out->format), out->samples, from.width, depthCopy ? 1 : 0);
                device.check(E_INVALIDARG, why);
            }
                return;
            }
            barrier(in->resource.Get(), in->rest, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, inSub);
            barrier(out->resource.Get(), out->rest, D3D12_RESOURCE_STATE_RESOLVE_DEST, outSub);
            flushBarriers();
            c->ResolveSubresource(out->resource.Get(), outSub, in->resource.Get(), inSub, formatInfo(in->format).view);
            device.statCopies_.fetch_add(1, std::memory_order_relaxed);
            barrier(in->resource.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE, in->rest, inSub);
            barrier(out->resource.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, out->rest, outSub);
            return;
        }
        if (out->samples > 1) return; // into a multisampled target: not supported
        barrier(in->resource.Get(), in->rest, D3D12_RESOURCE_STATE_COPY_SOURCE, depthCopy ? all : inSub);
        barrier(out->resource.Get(), out->rest, D3D12_RESOURCE_STATE_COPY_DEST, depthCopy ? all : outSub);
        flushBarriers();
        for (UINT plane = 0; plane < planes; ++plane) {
            D3D12_TEXTURE_COPY_LOCATION a = {}, b = {};
            a.pResource = out->resource.Get();
            b.pResource = in->resource.Get();
            a.Type = b.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            a.SubresourceIndex = outSub + plane * out->levels * (out->cube ? 6 : 1);
            b.SubresourceIndex = inSub + plane * in->levels * (in->cube ? 6 : 1);
            device.statCopies_.fetch_add(1, std::memory_order_relaxed);
            if (!from.width) {
                c->CopyTextureRegion(&a, 0, 0, 0, &b, nullptr);
            } else {
                const bool block = formatInfo(in->format).block;
                const D3D12_BOX box = { from.x, from.y, from.z,
                                        block ? align(from.x + from.width, 4) : from.x + from.width,
                                        block ? align(from.y + from.height, 4) : from.y + from.height,
                                        from.z + std::max(1u, from.depth) };
                c->CopyTextureRegion(&a, to.x, to.y, to.z, &b, &box);
            }
        }
        barrier(in->resource.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, in->rest, depthCopy ? all : inSub);
        barrier(out->resource.Get(), D3D12_RESOURCE_STATE_COPY_DEST, out->rest, depthCopy ? all : outSub);
    }

    std::shared_ptr<Object> keep(const CommandList& list, const Object* object) const
    {
        for (const auto& o : list.objects())
            if (o.get() == object) return o;
        return nullptr;
    }
    const CommandList* source = nullptr;

    void beginQuery(Query* query) override
    {
        sendJoined();
        D3D12Query* q = static_cast<D3D12Query*>(query);
        if (!q || q->kind != QueryKind::Occlusion || q->running) return;
        q->ended = false;
        q->fence = 0;
        q->slots.clear();
        device.beginSegment(*q);
        device.running_.push_back(keep(*source, q));
    }
    void endQuery(Query* query) override
    {
        sendJoined();
        D3D12Query* q = static_cast<D3D12Query*>(query);
        if (!q) return;
        q->fence = 0;
        q->ended = true;
        q->played.fetch_add(1, std::memory_order_release);   // see Query::unplayed
        if (q->kind == QueryKind::Occlusion) {
            device.endSegment(*q);
            auto& running = device.running_;
            running.erase(std::remove_if(running.begin(), running.end(),
                                         [q](const std::shared_ptr<Object>& o) { return o.get() == q; }),
                          running.end());
        } else if (q->kind == QueryKind::Timestamp) {
            const uint32_t slot = device.timestampNext_++ % QueryHeapSize;
            q->slots.assign(1, slot);
            c->EndQuery(device.timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot);
            c->ResolveQueryData(device.timestampHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot, 1,
                                device.timestampData_.Get(), slot * 8ull);
        }
        device.unexecuted_.push_back(keep(*source, q));
    }
    void readTexture(Query* query, Texture* texture) override
    {
        D3D12Query* const q = static_cast<D3D12Query*>(query);
        D3D12Texture* const t = native(texture);
        if (!q || q->kind != QueryKind::Picture) return;
        sendJoined();
        if (t && !t->swap && t->samples == 1 && t->width == q->width && t->height == q->height && t->format == q->format) {
            barrier(t->resource.Get(), t->rest, D3D12_RESOURCE_STATE_COPY_SOURCE, 0);
            flushBarriers();
            D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
            to.pResource = q->staging.Get();
            to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            to.PlacedFootprint = q->place;
            from.pResource = t->resource.Get();
            from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
            barrier(t->resource.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, t->rest, 0);
        }
        endQuery(query);
    }
};

// [CHOSEN, not recovered] The engine ends an Event query right after each present and waits for the one of the frame before. In the open list that query would go to
// the card together with the whole next frame, so the engine waited for the frame it had just handed over: processor and card took turns (seen 2026-12-25 on a
// laptop: 8 ms of waiting in every frame, and the card stayed at its lowest clock). When all work before the End is sent and signalled, its number is that signal.
bool D3D12Device::endedEvents(const CommandList& list)
{
    if (open_ || !signalled_ || owesSignal_ || !mergePending_.empty() || list.data().empty() || list.data().size() > 256) return false;
    EventScan scan;
    if (!replayInto(list, scan) || scan.other || scan.events.empty()) return false;
    for (D3D12Query* q : scan.events) {
        q->fence.store(signalled_, std::memory_order_release);
        q->ended = true;
        q->played.fetch_add(1, std::memory_order_release);   // see Query::unplayed
    }
    return true;
}

void D3D12Device::submitList(const CommandList& list, CommandList* owned)
{
    if (validate_) validate(list, invalid_);
    if (endedEvents(list)) return;
    Frame* frame = &frames_[frameNumber_ % frameSlots()];
    // without a present (loading, tools) transient data would grow without limit; not while a list is recorded ahead (BF2_DX12_CTXRECORD): its allocator and pages must stay
    {
        std::unique_lock<std::mutex> gate(aheadGate_, std::defer_lock);
        if (aheadOn_) gate.lock();   // no recordAhead can start between the test and the reclaim
        if (aheadOutstanding_.load() == 0 && aheadRecording_.load() == 0 && (frame->uploaded > (256ull << 20) || frame->viewHeap >= 8)) {
            waitIdle();
            reclaim(*frame);
        }
    }
    open();
    if (!open_) return;
    heapsChanged_ = true; // each bf2rhi list starts from the default state

    std::vector<Pending> pending;
    {
        std::lock_guard<std::mutex> lock(pendingLock_);
        pending.swap(pending_);
    }
    Replayer replayer(*this, list_.Get());
    replayer.source = &list;
    fillPending(replayer, pending, *frame);
    if (!carried_.empty()) {   // BF2_DX12_PASSKEEP: the targets of the list before wait here; the first pass cancels them or they go to the list before its first command
        replayer.pendingBarriers.insert(replayer.pendingBarriers.end(), carried_.begin(), carried_.end());
        carried_.clear();
    }
    if (!replayInto(list, replayer)) check(E_FAIL, "unknown command");
    if (passKeep()) takeTargets(replayer.pendingBarriers, carried_, false);
    replayer.flushBarriers();
    if (owned) owned->giveObjects(frame->retained);
    else frame->retained.insert(frame->retained.end(), list.objects().begin(), list.objects().end());
    // [CHOSEN, not recovered] BF2_DX12_EXECUTE=<draws> (default DrawsPerExecute): the open list goes to the GPU once it holds that many draws. With BF2_DX_CHUNK a value of 1 sends every piece of a
    // frame at once (one ExecuteCommandLists per piece), so the GPU starts while the draw thread still records the rest of the frame.
    static const uint32_t executeDraws = [] {
        const char* e = std::getenv("BF2_DX12_EXECUTE");
        if (e) return static_cast<uint32_t>(std::max(1, std::atoi(e)));
        const char* chunk = std::getenv("BF2_DX_CHUNK");   // pieces of a frame are only worth it when each piece goes to the GPU at once: 1 unless set
        return chunk && std::atoi(chunk) > 0 ? 1u : static_cast<uint32_t>(DrawsPerExecute);
    }();
    if (draws_ >= (execLazy() ? std::max(executeDraws, execLazy()) : executeDraws)) execute(true);
    {   // [TEMP dx sync] RETIRE-WHEN RW-undergrowth-dx11: run every list to its end so a hang is blamed on the right list
        static const bool sync = std::getenv("BF2_DX12_SYNC") != nullptr;
        if (sync) {
            const unsigned long long seq = listSeq_, at = frameNumber_;
            const unsigned drawsOfList = draws_;
            execute();
            waitIdle();
            const HRESULT r = device_ ? device_->GetDeviceRemovedReason() : S_OK;
            if (FAILED(r)) std::fprintf(stderr, "[TEMP dx sync] device removed (0x%08lx) by the list just run: serial list %llu, frame %llu, %u draws, %zu objects, thread %lu\n", static_cast<unsigned long>(r), seq, at, drawsOfList, list.objects().size(), static_cast<unsigned long>(GetCurrentThreadId()));
        }
    }
}

// Lists in order. With BF2_DX12_PARALLEL a run of lists without queries is recorded at the same time (see recordParallel);
// everything else, and every batch of one list, takes the serial path. The result is the same either way.
void D3D12Device::submitBatch(const CommandList* const* lists, size_t count)
{
    if (!parallelWorkers_ || count < 2) {
        for (size_t i = 0; i < count; ++i) submit(*lists[i]);
        return;
    }
    // [CHOSEN, not recovered] BF2_DX12_PARALLEL_MIN=<n> (default 0 = every list is its own command list): a command list is only worth its recording and
    // submit cost with enough draws. Consecutive lists are grouped until a group has n draw calls; each group is one command list (its lists replayed in order
    // by one worker), all groups of a run go to one ExecuteCommandLists. A run that makes one group is recorded by the submit thread as before. Barriers are
    // still only at list borders (each list ends its passes and leaves its resources at rest).
    static const uint32_t minDraws = [] { const char* e = std::getenv("BF2_DX12_PARALLEL_MIN"); return e ? static_cast<uint32_t>(std::max(0, std::atoi(e))) : 0u; }();
    std::vector<char> queries(count);
    std::vector<uint32_t> drawsOf(count, 0);
    for (size_t i = 0; i < count; ++i) {
        QueryScan scan;
        replayInto(*lists[i], scan);
        queries[i] = scan.found;
        drawsOf[i] = scan.draws;
    }
    size_t i = 0;
    while (i < count) {
        size_t j = i;
        while (j < count && !queries[j]) ++j;
        std::vector<size_t> groupStart;   // index of the first list of each group, relative to i
        if (j - i >= 2) {
            uint32_t sum = 0;
            for (size_t k = i; k < j; ++k) {
                if (groupStart.empty() || sum >= minDraws) { groupStart.push_back(k - i); sum = 0; }
                sum += drawsOf[k];
            }
            if (groupStart.size() >= 2 && sum < minDraws) groupStart.pop_back();   // a short last group joins the one before it
        }
        if (groupStart.size() >= 2) {
            recordParallel(lists + i, j - i, groupStart);
            i = j;
        } else if (j - i >= 2) {
            for (; i < j; ++i) submit(*lists[i]);
        } else {
            submit(*lists[i]);
            ++i;
        }
    }
}

// [CHOSEN, not recovered] Records `count` lists (no queries) into their own command lists at once and executes them in
// order with one ExecuteCommandLists. Everything the lists share goes through a serial pre-pass first (buffer renames,
// upload memory) or through the resource lock (descriptor tables, constants). A list leaves textures at rest (replay()
// ends its passes) and buffers common (finish()), so the lists need no state hand-over.
void D3D12Device::recordParallel(const CommandList* const* lists, size_t count, const std::vector<size_t>& groupStart)
{
    if (validate_)
        for (size_t i = 0; i < count; ++i) validate(*lists[i], invalid_);
    Frame* frame = &frames_[frameNumber_ % frameSlots()];
    {
        std::unique_lock<std::mutex> gate(aheadGate_, std::defer_lock);
        if (aheadOn_) gate.lock();   // no recordAhead can start between the test and the reclaim
        if (aheadOutstanding_.load() == 0 && aheadRecording_.load() == 0 && (frame->uploaded > (256ull << 20) || frame->viewHeap >= 8)) {
            waitIdle();
            reclaim(*frame);
        }
    }
    // work already recorded in the open list goes first, then the initial data of static buffers
    settleCarried();
    execute();
    {
        std::vector<Pending> pending;
        {
            std::lock_guard<std::mutex> lock(pendingLock_);
            pending.swap(pending_);
        }
        if (!pending.empty()) {
            open();
            if (!open_) return;
            Replayer init(*this, list_.Get());
            fillPending(init, pending, *frame);
            execute();
        }
    }
    const size_t groups = groupStart.size();
    if (!ensureRecorders(groups)) return;
    const size_t slot = frameNumber_ % frameSlots();
    std::vector<ListPlan> plans(count);
    parallelActive_ = true;
    for (size_t i = 0; i < count; ++i) {   // serial, in list order
        PreSink pre(*this, plans[i]);
        replayInto(*lists[i], pre);
    }
    std::vector<uint32_t> drawCounts(count, 0);
    pool_.run(groups, [&](size_t g) {
        Recorder& r = recorders_[g];
        if (!check(r.list->Reset(r.allocator[slot].Get(), nullptr), "recorder Reset")) return;
        const size_t first = groupStart[g], end = g + 1 < groups ? groupStart[g + 1] : count;
        for (size_t i = first; i < end; ++i) {   // the lists of a group in order, one Replayer each (it sets the heaps and root signature again)
            Replayer rep(*this, r.list.Get());
            rep.plan = &plans[i];
            rep.source = lists[i];
            if (!replayInto(*lists[i], rep)) check(E_FAIL, "unknown command");
            rep.finish();
            drawCounts[i] = rep.draws;
        }
        check(r.list->Close(), "recorder Close");
    });
    parallelActive_ = aheadOn_;
    std::vector<ID3D12CommandList*> all;
    for (size_t g = 0; g < groups; ++g) all.push_back(recorders_[g].list.Get());
    send(static_cast<UINT>(all.size()), all.data());
    signal();
    if (queueThread_.active()) queueThread_.drain();   // recorders_ are reset by the next batch
    for (size_t i = 0; i < count; ++i) {
        frame->retained.insert(frame->retained.end(), lists[i]->objects().begin(), lists[i]->objects().end());
        draws_ += drawCounts[i];
    }
    heapsChanged_ = true;
}

D3D12Device::Recorder* D3D12Device::acquireAhead()
{
    std::lock_guard<std::mutex> lock(aheadLock_);
    Recorder* r = nullptr;
    const uint64_t sent = queueThread_.sent();
    for (size_t i = aheadFree_.size(); i-- > 0 && !r;)
        if (aheadFree_[i]->sentAt <= sent) {   // always true without BF2_DX12_QUEUETHREAD
            r = aheadFree_[i];
            aheadFree_.erase(aheadFree_.begin() + i);
        }
    if (!r) {
        if (aheadAll_.size() >= 96) return nullptr;
        std::unique_ptr<Recorder> fresh(new Recorder);
        for (auto& a : fresh->allocator)
            if (!check(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)), "ahead allocator"))
                return nullptr;
        if (!check(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, fresh->allocator[0].Get(), nullptr,
                                              IID_PPV_ARGS(&fresh->list)), "ahead list"))
            return nullptr;
        fresh->list->Close();
        r = fresh.get();
        aheadAll_.push_back(std::move(fresh));
    }
    aheadOutstanding_.fetch_add(1);
    return r;
}

void D3D12Device::releaseAhead(Recorder* recorder)
{
    std::lock_guard<std::mutex> lock(aheadLock_);
    aheadFree_.push_back(recorder);
    aheadOutstanding_.fetch_sub(1);
}

// [CHOSEN, not recovered] BF2_DX12_CTXRECORD. Any thread. Records `list` into a native command list of its own when it is independent of the lists before it (AheadScan) and the submit thread
// is in the same frame and has reclaimed that frame's slot. The commands are replayed with a plan that is empty (no dynamic buffers, no uploads): descriptor tables and constants come from
// the frame's shared pages under resourceLock_, buffer states are local and end in COMMON, textures follow their rest state.
std::shared_ptr<RecordedList> D3D12Device::recordAhead(const CommandList& list, uint64_t frame)
{
    static std::atomic<unsigned long long> recorded{ 0 }, wrongFrame{ 0 }, serialList{ 0 }, dynamicLists{ 0 };   // [TEMP] counted for the log line below. RETIRE-WHEN the switch is settled
    static std::atomic<unsigned long long> why[AheadScan::WhyCount];
    auto note = [&] {
        const unsigned long long total = recorded + wrongFrame + serialList;
        if (total == 1 || total % 2000 == 0)
            std::fprintf(stderr, "[ctx] CTXRECORD: %llu lists recorded ahead (%llu of them renamed a dynamic buffer), %llu refused (the submit thread was in another frame), %llu serial: %llu dynamic buffer used without a discard in front, %llu upload, %llu texture copy, %llu query, %llu swap chain, %llu no draw\n",
                         recorded.load(), dynamicLists.load(), wrongFrame.load(), serialList.load(), why[AheadScan::WhyDynamic].load(), why[AheadScan::WhyUpload].load(), why[AheadScan::WhyCopy].load(),
                         why[AheadScan::WhyQuery].load(), why[AheadScan::WhySwap].load(), why[AheadScan::WhyNoDraw].load());
    };
    if (!aheadOn_ || list.empty()) return nullptr;
    struct Recording {   // from here on a mid-frame reclaim waits for this call (the slot checks and the recording use the frame's pages and allocator)
        D3D12Device& d;
        explicit Recording(D3D12Device& device) : d(device) { std::lock_guard<std::mutex> gate(d.aheadGate_); d.aheadRecording_.fetch_add(1); }
        ~Recording() { d.aheadRecording_.fetch_sub(1); }
    } recording(*this);
    if (!frameSlotReady(frame)) { ++wrongFrame; note(); return nullptr; }
    AheadScan scan;
    const bool scanned = replayInto(list, scan);
    if (scanned && scan.why == AheadScan::WhyNone && !scan.draws) scan.why = AheadScan::WhyNoDraw;
    if (!scanned || scan.why != AheadScan::WhyNone) { ++serialList; ++why[scanned ? scan.why : AheadScan::WhyNoDraw]; note(); return nullptr; }
    {   // the same size limits as the serial path; here the list simply stays serial
        std::lock_guard<std::mutex> shared(resourceLock_);
        const Frame& f = frames_[frame % frameSlots()];
        if (f.uploaded > (192ull << 20) || f.viewHeap >= 6) return nullptr;
    }
    Recorder* const recorder = acquireAhead();
    if (!recorder) return nullptr;
    struct FrameScope { explicit FrameScope(uint64_t f) { recordFrame() = f; } ~FrameScope() { recordFrame() = ~0ull; } } frameScope(frame);   // allocate / descriptor tables use the slot of `frame`
    std::shared_ptr<AheadList> out = std::make_shared<AheadList>();
    out->device = this;
    out->recorder = recorder;   // given back when `out` goes
    const size_t slot = frame % frameSlots();
    if (!check(recorder->list->Reset(recorder->allocator[slot].Get(), nullptr), "ahead Reset")) return nullptr;
    ListPlan plan;
    Replayer rep(*this, recorder->list.Get());
    rep.plan = &plan;
    rep.ahead = &out->uploads;
    if (passKeep()) { out->edges.on = true; rep.edges = &out->edges; }
    rep.source = &list;
    const bool replayed = replayInto(list, rep);
    if (replayed) rep.finish();
    const HRESULT closed = recorder->list->Close();
    if (!replayed) { check(E_FAIL, "unknown command"); return nullptr; }
    if (!check(closed, "ahead Close")) return nullptr;
    out->objects = list.objects();
    out->draws = rep.draws;
    ++recorded;
    if (!out->uploads.list.empty()) ++dynamicLists;
    note();
    return out;
}

// Submit thread. False: the frame is not the one the list was recorded for (cannot happen while the present of the frame is behind the list; checked anyway), the caller sends the list the old way.
// BF2_DX12_CTXRECORD. True when the slot of `frame` is reclaimed: the submit thread's frame (present() did it) or a later one (at most frameSlots() - 1), whose slot only needs the GPU to be done with the frame that used it last
// (the fence of the slot has passed): then this thread reclaims it at once instead of waiting for the submit thread to finish the frame in front.
bool D3D12Device::frameSlotReady(uint64_t frame)
{
    const uint64_t current = frameNumber_.load(std::memory_order_acquire);
    if (frame < current || frame > current + frameSlots() - 1) return false;
    auto& done = slotFrame_[frame % frameSlots()];
    if (done.load(std::memory_order_acquire) == frame) return true;
    if (frame == current) return false;   // present() is reclaiming it now
    Frame& f = frames_[frame % frameSlots()];
    if (f.fence && fence_->GetCompletedValue() < f.fence) return false;   // the GPU still works on the frame that used this slot
    std::lock_guard<std::mutex> shared(resourceLock_);
    if (done.load(std::memory_order_acquire) == frame) return true;
    if (frameNumber_.load(std::memory_order_acquire) >= frame) return false;   // moved on while the lock was taken
    reclaim(f);
    done.store(frame, std::memory_order_release);
    return true;
}

// BF2_DX12_PASSKEEP: the targets go back to their rest state, behind everything given to the queue so far.
void D3D12Device::settleCarried()
{
    if (carried_.empty()) return;
    flushRecorded();   // SENDFEW: the open list goes behind the collected ones anyway
    open();
    if (open_) {
        list_->ResourceBarrier(static_cast<UINT>(carried_.size()), carried_.data());
        if (passCheck()) follow(carried_);
        if (gpuTime_) statBarriers_.fetch_add(carried_.size(), std::memory_order_relaxed);
    }
    carried_.clear();
}

// BF2_DX12_PASSKEEP: puts what is needed between the lists sent so far and a list recorded ahead into the open list. Nothing when both draw into the same textures.
void D3D12Device::joinCarried(PassEdges& edges)
{
    for (const D3D12_RESOURCE_BARRIER& e : edges.entry) {
        size_t i = 0;
        while (i < carried_.size() && !(carried_[i].Transition.pResource == e.Transition.pResource && carried_[i].Transition.Subresource == e.Transition.Subresource)) ++i;
        if (i == carried_.size()) { carried_.push_back(e); continue; }
        carried_[i].Transition.StateAfter = e.Transition.StateAfter;   // back to rest and out of it again = straight there
        if (carried_[i].Transition.StateBefore == carried_[i].Transition.StateAfter) carried_.erase(carried_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    (carried_.empty() ? keptPasses_ : fixedPasses_).fetch_add(1, std::memory_order_relaxed);
    const uint64_t kept = keptPasses_, fixed = fixedPasses_;
    if (kept + fixed == 1 || (kept + fixed) % 4000 == 0)
        std::fprintf(stderr, "[ctx] PASSKEEP: %llu lists went on in the pass of the list before, %llu needed barriers in front\n", static_cast<unsigned long long>(kept), static_cast<unsigned long long>(fixed));
    settleCarried();
    if (passCheck()) follow(edges.sent);
    carried_ = edges.exit;
}

void D3D12Device::sendCollected()
{
    if (mergePending_.empty()) return;
    send(static_cast<UINT>(mergePending_.size()), mergePending_.data());
    mergePending_.clear();
    owesSignal_ = true;
    ++groups_;
}

void D3D12Device::flushCollected()
{
    sendCollected();
    if (!owesSignal_) return;
    signal();   // one signal for all of them: the fence number that submitRecordedImpl handed out (signalled_ + 1) is this one
    owesSignal_ = false;
    for (const auto& q : collectedQueries_) static_cast<D3D12Query&>(*q).fence = signalled_;
    collectedQueries_.clear();
}

bool D3D12Device::submitRecordedImpl(RecordedList& recorded, uint64_t frame, bool merge)
{
    AheadList& a = static_cast<AheadList&>(recorded);
    if (!aheadOn_ || !a.recorder || frameNumber_.load() != frame) return false;
    Frame* const current = &frames_[frameNumber_ % frameSlots()];
    if (a.edges.on) joinCarried(a.edges);
    if (!sendFew() && !mergePending_.empty()) {   // what the open list or the initial data below would send goes AFTER the collected lists: send those first
        bool later = open_;
        if (!later) { std::lock_guard<std::mutex> lock(pendingLock_); later = !pending_.empty(); }
        if (later) flushCollected();
    }
    execute(true);   // what the open list holds goes first
    {   // the initial data of static buffers goes first too (as in recordParallel)
        std::vector<Pending> pending;
        {
            std::lock_guard<std::mutex> lock(pendingLock_);
            pending.swap(pending_);
        }
        if (!pending.empty()) {
            open();
            if (!open_) return false;
            Replayer init(*this, list_.Get());
            fillPending(init, pending, *current);
            execute(true);
        }
    }
    if (!a.uploads.list.empty()) {   // the dynamic buffers this list renamed: their new memory is the current one from here on, the old one is retired as a serial discard does it
        std::lock_guard<std::mutex> shared(resourceLock_);
        const uint64_t done = fence_->GetCompletedValue();
        for (AheadUpload& u : a.uploads.list) {
            D3D12Buffer& b = *u.buffer;
            trimSpares(b.retired, done, *graveyard_);
            b.current.fence = signalled_ + 1;   // this list (and the ones sent before it) may still read it: it is free after the signal that follows this list
            b.current.frame = keepAlive().frame.load(); b.retired.push_back(b.current);
            b.current = u.next;
        }
    }
    if (merge || sendFew()) {
        mergePending_.push_back(a.recorder->list.Get());
        if (queueThread_.active()) a.recorder->sentAt = queueThread_.issued() + 1;   // the collected lists are the next operation: everything else sends them first
        if (mergePending_.size() >= (sendFew() ? size_t(FewMost) : size_t(8))) flushCollected();   // the cap
    } else {
        flushCollected();
        ID3D12CommandList* lists[] = { a.recorder->list.Get() };
        send(1, lists);
        if (queueThread_.active()) a.recorder->sentAt = queueThread_.issued();
        signal();
    }
    current->retained.insert(current->retained.end(), std::make_move_iterator(a.objects.begin()), std::make_move_iterator(a.objects.end()));   // sent once: the references move on, no count changes
    a.objects.clear();
    draws_ += a.draws;
    heapsChanged_ = true;
    return true;
}

void D3D12Device::fillPending(Replayer& to, const std::vector<Pending>& pending, Frame& frame)
{
    for (const Pending& p : pending) {
        if (p.bytes.empty() && !zeros_) {
            zeros_ = std::make_shared<D3D12Buffer>();
            zeros_->graveyard = graveyard_;
            zeros_->size = ZeroBytes;
            zeros_->kind = BufferKind::Vertex;
            D3D12_RESOURCE_DESC d = {};
            d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
            d.Width = ZeroBytes;
            d.Height = d.DepthOrArraySize = d.MipLevels = 1;
            d.SampleDesc.Count = 1;
            d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            zeros_->resource = committed(D3D12_HEAP_TYPE_DEFAULT, d, D3D12_RESOURCE_STATE_COMMON, "zeros");
            if (zeros_->resource) to.updateBuffer(zeros_.get(), 0, std::vector<uint8_t>(ZeroBytes).data(), ZeroBytes, false);
        }
        const bool zeros = zeros_ && zeros_->resource;
        if (!p.bytes.empty()) to.updateBuffer(p.buffer.get(), 0, p.bytes.data(), static_cast<uint32_t>(p.bytes.size()), false);
        else if (zeros && p.buffer) to.clearToZero(*p.buffer);
        else if (zeros) to.clearToZero(*p.texture);
        if (p.buffer) frame.retained.push_back(p.buffer);
        else frame.retained.push_back(p.texture);
    }
}

QueryRef D3D12Device::createQuery(QueryKind kind)
{
    auto out = std::make_shared<D3D12Query>();
    out->kind = kind;
    return out;
}

QueryRef D3D12Device::createPictureQuery(uint32_t width, uint32_t height, Format format)
{
    const FormatInfo f = formatInfo(format);
    if (!width || !height || f.block || f.resource == DXGI_FORMAT_UNKNOWN || f.depth != DXGI_FORMAT_UNKNOWN) return nullptr;
    auto out = std::make_shared<D3D12Query>();
    out->kind = QueryKind::Picture;
    out->width = width;
    out->height = height;
    out->format = format;
    out->row = width * f.bytes;
    out->place.Footprint = { f.resource, width, height, 1, align(out->row, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT) };
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = static_cast<UINT64>(out->place.Footprint.RowPitch) * height;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    out->staging = committed(D3D12_HEAP_TYPE_READBACK, d, D3D12_RESOURCE_STATE_COPY_DEST, "picture for the processor");
    void* map = nullptr;
    if (!out->staging || !check(out->staging->Map(0, nullptr, &map), "Map picture for the processor")) return nullptr;
    out->map = static_cast<const uint8_t*>(map);
    return out;
}

// [CHOSEN, not recovered] BF2_DX_FASTQUERY. ID3D12Fence::GetCompletedValue may be called from any thread; the query numbers are atomics.
int D3D12Device::queryPoll(const QueryRef& query)
{
    const D3D12Query* q = static_cast<const D3D12Query*>(query.get());
    if (q && q->kind == QueryKind::Picture) {                    // never worth sending a list for: without a number it is just not ready
        const uint64_t number = q->unplayed() || !q->ended.load(std::memory_order_acquire) ? 0 : q->fence.load(std::memory_order_acquire);
        return number && fence_->GetCompletedValue() >= number ? 1 : 0;
    }
    if (!q || q->kind != QueryKind::Event) return -1;
    if (q->unplayed()) return 0;                                 // End recorded, not played yet: the number below is the one of the round before
    if (!q->ended.load(std::memory_order_acquire)) return -1;      // not recorded yet: the slow path decides
    const uint64_t number = q->fence.load(std::memory_order_acquire);
    if (!number) return -1;                                      // in the open list: only queryData may send it
    return fence_->GetCompletedValue() >= number ? 1 : 0;
}

void D3D12Device::queryWait(const QueryRef& query, uint32_t milliseconds)
{
    const D3D12Query* q = static_cast<const D3D12Query*>(query.get());
    if (!q || q->kind != QueryKind::Event) return;
    const uint64_t number = q->fence.load(std::memory_order_acquire);
    if (!number || fence_->GetCompletedValue() >= number) return;
    // an event of the waiting thread: device.event_ belongs to the submit thread's wait()
    static thread_local HANDLE own = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (own && SUCCEEDED(fence_->SetEventOnCompletion(number, own))) WaitForSingleObject(own, milliseconds);
}

bool D3D12Device::queryData(const QueryRef& query, void* out, uint32_t size, bool)
{
    auto q = std::static_pointer_cast<D3D12Query>(query);
    if (!q || !q->ended || q->unplayed()) return false;
    if (q->kind == QueryKind::Picture) {   // reads only memory of this query: any thread, after queryPoll said 1
        if (queryPoll(query) != 1 || size != q->row * q->height || !out) return false;
        for (uint32_t y = 0; y < q->height; ++y) std::memcpy(static_cast<uint8_t*>(out) + static_cast<size_t>(y) * q->row, q->map + static_cast<size_t>(y) * q->place.Footprint.RowPitch, q->row);
        return true;
    }
    // a query still in the open list would never finish, so it is sent even without the flush request
    if (!q->fence) execute();
    if (!q->fence || fence_->GetCompletedValue() < q->fence) return false;
    struct { uint64_t value; BOOL disjoint; } data = {};
    uint32_t have = sizeof(uint64_t);
    auto sum = [this](ID3D12Resource* from, const std::vector<uint32_t>& slots) {
        uint64_t total = 0;
        uint8_t* map = nullptr;
        if (FAILED(from->Map(0, nullptr, reinterpret_cast<void**>(&map)))) return total;
        for (uint32_t slot : slots) {
            uint64_t v;
            std::memcpy(&v, map + slot * 8ull, 8);
            total += v;
        }
        const D3D12_RANGE none = { 0, 0 };
        from->Unmap(0, &none);
        return total;
    };
    switch (q->kind) {
    case QueryKind::Occlusion: data.value = sum(occlusionData_.Get(), q->slots); break;
    case QueryKind::Timestamp: data.value = sum(timestampData_.Get(), q->slots); break;
    case QueryKind::Event: data.value = 1; have = sizeof(BOOL); break;
    case QueryKind::Picture: return false;   // answered above
    case QueryKind::TimestampDisjoint:
        check(queue_->GetTimestampFrequency(&data.value), "GetTimestampFrequency");
        have = sizeof data;
        break;
    }
    if (out && size) std::memcpy(out, &data, std::min(size, have));
    return true;
}

bool D3D12Device::readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out)
{
    auto t = std::static_pointer_cast<D3D12Texture>(texture);
    if (!t || t->depth > 1) return false;
    settleCarried();
    ID3D12Resource* source = t->swap ? t->buffers[backIndex_].Get() : t->resource.Get();
    D3D12_RESOURCE_STATES sourceRest = t->rest;
    ComPtr<ID3D12Resource> resolved;
    if (t->samples > 1) { // resolve into a single-sample copy first
        D3D12_RESOURCE_DESC rd = t->resource->GetDesc();
        rd.SampleDesc.Count = 1;
        rd.Flags = D3D12_RESOURCE_FLAG_NONE;
        resolved = committed(D3D12_HEAP_TYPE_DEFAULT, rd, D3D12_RESOURCE_STATE_RESOLVE_DEST, "resolve for readback");
        if (!resolved) return false;
        open();
        barrier(source, t->rest, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, 0);
        list_->ResolveSubresource(resolved.Get(), 0, source, 0, formatInfo(t->format).view);
        barrier(source, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, t->rest, 0);
        barrier(resolved.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE, 0);
        source = resolved.Get();
        sourceRest = D3D12_RESOURCE_STATE_COPY_SOURCE;
    }
    const FormatInfo f = formatInfo(t->format);
    const uint32_t width = std::max(1u, t->width >> level), height = std::max(1u, t->height >> level);
    const uint32_t columns = f.block ? (width + 3) / 4 : width, rows = f.block ? (height + 3) / 4 : height;
    const uint32_t pitch = align(columns * f.bytes, D3D12_TEXTURE_DATA_PITCH_ALIGNMENT);
    D3D12_RESOURCE_DESC d = {};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width = static_cast<UINT64>(pitch) * rows;
    d.Height = d.DepthOrArraySize = d.MipLevels = 1;
    d.SampleDesc.Count = 1;
    d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> staging = committed(D3D12_HEAP_TYPE_READBACK, d, D3D12_RESOURCE_STATE_COPY_DEST, "readback");
    if (!staging) return false;
    open();
    const UINT sub = face * t->levels + level;
    D3D12_TEXTURE_COPY_LOCATION to = {}, from = {};
    to.pResource = staging.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = { f.resource, f.block ? align(width, 4) : width,
                                     f.block ? align(height, 4) : height, 1, pitch };
    from.pResource = source;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    from.SubresourceIndex = sub;
    if (sourceRest != D3D12_RESOURCE_STATE_COPY_SOURCE) barrier(source, sourceRest, D3D12_RESOURCE_STATE_COPY_SOURCE, sub);
    list_->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    if (sourceRest != D3D12_RESOURCE_STATE_COPY_SOURCE) barrier(source, D3D12_RESOURCE_STATE_COPY_SOURCE, sourceRest, sub);
    waitIdle();
    uint8_t* map = nullptr;
    if (!check(staging->Map(0, nullptr, reinterpret_cast<void**>(&map)), "Map readback")) return false;
    out.resize(static_cast<size_t>(columns) * f.bytes * rows);
    for (uint32_t y = 0; y < rows; ++y)
        std::memcpy(&out[static_cast<size_t>(y) * columns * f.bytes], map + static_cast<size_t>(y) * pitch,
                    columns * f.bytes);
    const D3D12_RANGE none = { 0, 0 };
    staging->Unmap(0, &none);
    return true;
}

bool D3D12Device::readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out)
{
    auto b = std::static_pointer_cast<D3D12Buffer>(buffer);
    if (!b) return false;
    if (b->dynamic) {
        out.assign(b->current.map, b->current.map + b->size);
        return true;
    }
    D3D12_RESOURCE_DESC d = b->resource->GetDesc();
    d.Flags = D3D12_RESOURCE_FLAG_NONE;   // a Storage buffer has ALLOW_UNORDERED_ACCESS; a readback heap refuses it
    ComPtr<ID3D12Resource> staging = committed(D3D12_HEAP_TYPE_READBACK, d, D3D12_RESOURCE_STATE_COPY_DEST, "readback");
    if (!staging) return false;
    open();
    auto state = bufferStates_.find(b->resource.Get());
    if (state != bufferStates_.end()) { barrier(b->resource.Get(), state->second, D3D12_RESOURCE_STATE_COPY_SOURCE); state->second = D3D12_RESOURCE_STATE_COPY_SOURCE; }
    list_->CopyBufferRegion(staging.Get(), 0, b->resource.Get(), 0, b->size);
    waitIdle();
    uint8_t* map = nullptr;
    if (!check(staging->Map(0, nullptr, reinterpret_cast<void**>(&map)), "Map readback")) return false;
    out.assign(map, map + b->size);
    const D3D12_RANGE none = { 0, 0 };
    staging->Unmap(0, &none);
    return true;
}

void D3D12Device::releaseChain()
{
    if (chain_ && fullscreen_) chain_->SetFullscreenState(FALSE, nullptr);
    fullscreen_ = false;
    if (back_) { // the caller has dropped its reference; drop the buffers of ours
        for (auto& b : back_->buffers) b.Reset();
        back_->resource.Reset();
        back_.reset();
    }
    chain_.Reset();
    hdrChain_ = false;
    if (latency_) CloseHandle(latency_);
    latency_ = nullptr;
}

bool D3D12Device::inFullScreen()
{
    BOOL fullscreen = FALSE;
    return chain_ && fullscreen_ && SUCCEEDED(chain_->GetFullscreenState(&fullscreen, nullptr)) && fullscreen;
}

void D3D12Device::leaveFullScreen()
{
    if (!chain_ || !fullscreen_) return;
    waitIdle();
    chain_->SetFullscreenState(FALSE, nullptr);
    fullscreen_ = false;
}

TextureRef D3D12Device::createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen)
{
    waitIdle();
    for (Frame& f : frames_) f.retained.clear();
    releaseChain();
    window_ = static_cast<HWND>(window);
    {
        const char* buffers = std::getenv("BF2_DX12_BUFFERS");
        const char* latency = std::getenv("BF2_DX12_LATENCY");
        swapBuffers_ = buffers ? std::min<uint32_t>(MaxSwapBuffers, std::max<uint32_t>(2, static_cast<uint32_t>(std::atoi(buffers)))) : SwapBuffers;
        maxLatency_ = latency ? std::min<uint32_t>(4, std::max<uint32_t>(1, static_cast<uint32_t>(std::atoi(latency)))) : FramesInFlight;
        if (frameSlots() > 2) {   // the chain must not stop the submit thread where the slots do not
            maxLatency_ = std::max(maxLatency_, frameSlots());
            swapBuffers_ = std::max(swapBuffers_, std::min<uint32_t>(MaxSwapBuffers, frameSlots() + 1));
        }
    }
    ComPtr<IDXGIFactory5> factory5;
    BOOL tearing = FALSE;
    if (SUCCEEDED(factory_.As(&factory5)) &&
        FAILED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing))) tearing = FALSE;
    // waiting for the swap chain and tearing exist in windowed mode only
    tearing_ = !fullscreen && tearing;
    chainFlags_ = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    if (!fullscreen) chainFlags_ |= DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (tearing_) chainFlags_ |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    DXGI_SWAP_CHAIN_DESC1 d = {};
    d.Width = width;
    d.Height = height;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; // no sRGB conversion, as D3D9
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = swapBuffers_;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = chainFlags_;
    ComPtr<IDXGISwapChain1> chain;
    if (!check(factory_->CreateSwapChainForHwnd(queue_.Get(), window_, &d, nullptr, nullptr, &chain),
               "CreateSwapChainForHwnd") || !check(chain.As(&chain_), "IDXGISwapChain3")) return nullptr;
    factory_->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    if (chainFlags_ & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
        chain_->SetMaximumFrameLatency(maxLatency_);
        latency_ = chain_->GetFrameLatencyWaitableObject();
    }
    return resizeSwapChain(width, height, fullscreen);
}

// Tells Windows how to read the numbers in the buffers of chain_. False: it does not take HDR10. A chain that never had HDR10 is left alone.
bool D3D12Device::nameColours()
{
    if (!hdrWanted_ && !hdrChain_) return true;
    const DXGI_COLOR_SPACE_TYPE space = hdrWanted_ ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    UINT support = 0;
    const bool taken = SUCCEEDED(chain_->CheckColorSpaceSupport(space, &support)) && (support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT) && SUCCEEDED(chain_->SetColorSpace1(space));
    hdrChain_ = hdrWanted_ && taken;
    return taken || !hdrWanted_;      // every screen takes the common colours
}

TextureRef D3D12Device::resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen)
{
    if (!chain_) return nullptr;
    // another mode needs other creation flags
    if (fullscreen == !!(chainFlags_ & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT))
        return createSwapChain(window_, width, height, fullscreen);
    waitIdle();
    for (Frame& f : frames_) f.retained.clear();
    if (back_) {
        for (auto& b : back_->buffers) b.Reset();
        back_->resource.Reset();
        back_.reset();
    }
    if (fullscreen != fullscreen_) {
        if (SUCCEEDED(chain_->SetFullscreenState(fullscreen, nullptr))) fullscreen_ = fullscreen;
    }
    const auto buffers = [&] { return check(chain_->ResizeBuffers(swapBuffers_, width, height, hdrWanted_ ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM, chainFlags_),
                                            "ResizeBuffers (is an old back buffer still referenced?)"); };
    if (!buffers()) return nullptr;
    if (!nameColours()) {
        hdrWanted_ = false;
        if (!buffers()) return nullptr;
        nameColours();
    }
    auto out = std::make_shared<D3D12Texture>();
    out->width = width;
    out->height = height;
    out->format = hdrChain_ ? Format::RGB10A2 : Format::BGRA8;
    out->usage = UsageRenderTarget | UsagePresent;
    out->rest = D3D12_RESOURCE_STATE_PRESENT;
    out->swap = true;
    out->targetViews = targetViews_;
    out->bufferCount = swapBuffers_;
    for (uint32_t i = 0; i < swapBuffers_; ++i) {
        if (!check(chain_->GetBuffer(i, IID_PPV_ARGS(&out->buffers[i])), "GetBuffer")) return nullptr;
        out->bufferViews[i] = targetViews_->take();
        device_->CreateRenderTargetView(out->buffers[i].Get(), nullptr, out->bufferViews[i]);
    }
    const UINT current = backIndex_ = chain_->GetCurrentBackBufferIndex();
    presentsInStep_ = 0;
    backMissed_.store(false);
    queuedPresent_.store(S_OK);
    out->resource = out->buffers[current];
    out->targets.assign(1, out->bufferViews[current]);
    back_ = out;
    return out;
}

bool D3D12Device::present(uint32_t interval)
{
    if (!chain_ || !back_) return false;
    settleCarried();
    if (passCheck()) followedAtRest();
    execute(true);
    sendCollected();   // SENDFEW: the signal behind the present is the one for these lists too
    const UINT flags = !interval && tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0;
    HRESULT shown;
    ++shows_;                       // the queue thread counts its present down itself
    const bool hidden = hidden_.load();
    if (hidden) {
        --shows_;
        presentSignal();       // the frame ends as always, and the same back buffer is used again
        groups_ = 0;
    } else if (!queueThread_.active()) {
        { TimeInto time(timePresent_); const slowframe::Zone zone("Present"); shown = chain_->Present(interval, flags); }
        --shows_;
        slowframe::presented();
        if (!check(shown, "Present")) return false;
        presentSignal();
    } else {
        // The buffers of a flip chain take turns, so the next index is known before the present has run. The first presents of a chain are waited for and compared, and so are 64 more after any miss.
        backIndex_ = (backIndex_ + 1) % swapBuffers_;
        GpuQueueThread::Op& op = queueThread_.next();
        op.kind = GpuQueueThread::Op::Present;
        op.interval = interval;
        op.flags = flags;
        op.value = backIndex_;
        queueThread_.push();
        presentSignal();
        groups_ = 0;
        const bool missed = backMissed_.load(std::memory_order_acquire);
        if (missed || presentsInStep_ < 64) {
            queueThread_.drain();
            if (backMissed_.exchange(false)) {
                static std::atomic<unsigned> count{ 0 };
                const unsigned n = ++count;
                if (n <= 4 || n % 256 == 0) std::fprintf(stderr, "bf2dx12: [queue] the back buffer after a present was %u, not the counted %u (%u times)\n", chain_->GetCurrentBackBufferIndex(), backIndex_, n);
                presentsInStep_ = 0;
            }
            backIndex_ = chain_->GetCurrentBackBufferIndex();
        }
        if (presentsInStep_ < 64) ++presentsInStep_;
        shown = queuedPresent_.exchange(S_OK);
        if (!check(shown, "Present")) return false;
    }
    static const bool inputLat = std::getenv("BF2_DX_INPUTLAT") != nullptr;
    if (inputLat) {   // [TEMP] BF2_DX_INPUTLAT: the signal value of this present; entries the GPU has passed are counted and dropped here too, so the list stays short when nobody asks
        std::lock_guard<std::mutex> lock(presentLock_);
        presentFences_.push_back(signalled_);
        const uint64_t done = fence_->GetCompletedValue();
        while (presentFences_.size() > 8 && presentFences_.front() <= done) { presentFences_.pop_front(); ++presentsDone_; }
    }
    // the frame slot moves on; wait until the GPU is done with what it last held
    ++frameNumber_;
    stepSix();
    if (numbers_) numbers_->frame.store(frameNumber_.load());
    tellJoined();
    keepAlive().frame.fetch_add(1, std::memory_order_relaxed);
    Frame& next = frames_[frameNumber_ % frameSlots()];
    if (!aheadOn_) {
        wait(next.fence);
        reclaim(next);
    } else {   // BF2_DX12_CTXRECORD: a recording thread may have reclaimed this slot already (frameSlotReady); whoever gets the lock first does it
        const uint64_t number = frameNumber_.load();
        auto& done = slotFrame_[number % frameSlots()];
        if (done.load(std::memory_order_acquire) != number) {
            wait(next.fence);
            std::lock_guard<std::mutex> shared(resourceLock_);
            if (done.load(std::memory_order_acquire) != number) {
                reclaim(next);
                done.store(number, std::memory_order_release);
            }
        }
        std::lock_guard<std::mutex> shared(resourceLock_);   // a list that uses a retired sampler heap was recorded for at most frameSlots() - 1 frames later, and the card is done with it as many frames after that
        for (size_t i = 0; i < aheadRetired_.size();)
            if (aheadRetired_[i].second + 2 * frameSlots() - 1 <= number) { graveyard_->bury(aheadRetired_[i].first.Get()); aheadRetired_.erase(aheadRetired_.begin() + i); }   // through the graveyard: BF2_DX12_KEEPALIVE
            else ++i;
    }
    if (latency_ && !hidden) { TimeInto time(timeWait_); WaitForSingleObjectEx(latency_, 1000, TRUE); }
    if (!queueThread_.active()) backIndex_ = chain_->GetCurrentBackBufferIndex();
    const UINT current = backIndex_;
    back_->resource = back_->buffers[current];
    back_->targets.assign(1, back_->bufferViews[current]);
    return true;
}

std::vector<std::string> D3D12Device::debugMessages()
{
    std::vector<std::string> out;
    out.swap(invalid_);
    if (!messages_) return out;
    const UINT64 count = messages_->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        messages_->GetMessage(i, nullptr, &size);
        std::vector<uint8_t> storage(size);
        auto* m = reinterpret_cast<D3D12_MESSAGE*>(storage.data());
        if (SUCCEEDED(messages_->GetMessage(i, m, &size)) && m->Severity <= D3D12_MESSAGE_SEVERITY_WARNING)
            out.emplace_back(m->pDescription);
    }
    messages_->ClearStoredMessages();
    return out;
}

} // namespace

std::unique_ptr<Device> createD3D12Device(const DeviceDesc& desc, std::string& error)
{
    std::unique_ptr<D3D12Device> device(new D3D12Device);
    if (!device->init(desc, error)) return nullptr;
    device->startQueueThread(desc);
    return std::move(device);
}

} // namespace bf2rhi
