// [CHOSEN, not recovered] DX12 renderer: BF2_DX12_MEMBLOCKS=1 (off by default; a larger number = MB in one block, 1 = 64). Textures and static buffers get their place in large blocks of
// memory of the graphics card, and no longer a piece of memory each.
//
// CreateCommittedResource asks Windows for new memory every time. On the test computer that took about half a millisecond for each texture or buffer, so a frame that needed 79 new ones stood
// still for 50 ms. CreatePlacedResource only names a place in memory that is there already. A mod with larger and more textures makes more of them. How it works:
// - One set of blocks for each kind: buffers, textures, and small textures (up to 64 KB, which may begin at every 4 KB and not only at every 64 KB, so they also take less memory). Old cards
//   (resource heap tier 1) cannot hold buffers and textures in the same block.
// - Targets, depth pictures, textures that compute shaders write and anything above 3/8 of a block keep their own memory. They are few.
// - When little room is left, a thread makes the next block ahead of time, so the frame that needs it does not wait.
// - A place is free again when the D3D12 resource is destroyed: the resource holds a small object (Token) that says so. The renderer destroys a resource only after the card is done with the
//   frames that used it, and that rule covers the place too.
// - New memory from Windows is all zero, memory that is used again is not. take() says which it is, and the caller clears the resource before its first use. So a texture that the game fills
//   only in part looks the same as before.
#pragma once
#include "../SlowFrame.h"
#include <d3d12.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace bf2rhi {

/// The free ranges of one block. Not safe for two threads at once.
class FreeRanges {
public:
    explicit FreeRanges(uint64_t size) : size_(size), free_(size) { ranges_[0] = size; }

    /// Finds room for size bytes, the first range that fits. align is a power of two. False: no room.
    bool take(uint64_t size, uint64_t align, uint64_t& offset)
    {
        if (!size || size > free_) return false;
        for (auto r = ranges_.begin(); r != ranges_.end(); ++r) {
            const uint64_t start = r->first, end = start + r->second, at = (start + align - 1) & ~(align - 1);
            if (at + size > end) continue;
            ranges_.erase(r);
            if (at > start) ranges_[start] = at - start;
            if (at + size < end) ranges_[at + size] = end - at - size;
            free_ -= size;
            offset = at;
            return true;
        }
        return false;
    }

    /// Gives back exactly what take() gave.
    void give(uint64_t offset, uint64_t size)
    {
        free_ += size;
        auto next = ranges_.lower_bound(offset);
        if (next != ranges_.end() && offset + size == next->first) {
            size += next->second;
            next = ranges_.erase(next);
        }
        if (next != ranges_.begin()) {
            const auto before = std::prev(next);
            if (before->first + before->second == offset) {
                before->second += size;
                return;
            }
        }
        ranges_[offset] = size;
    }

    uint64_t free() const { return free_; }
    bool empty() const { return free_ == size_; }
    size_t count() const { return ranges_.size(); }

private:
    uint64_t size_, free_;
    std::map<uint64_t, uint64_t> ranges_;   // start, size; two ranges never touch each other
};

/// The blocks of one device. take() may be called from any thread.
class MemoryBlocks {
    template <class T> using ComPtr = Microsoft::WRL::ComPtr<T>;
public:
    /// MB in one block, 0 = off.
    static uint32_t wanted()
    {
        static const uint32_t mb = [] { const char* const e = std::getenv("BF2_DX12_MEMBLOCKS"); const int v = e ? std::atoi(e) : 0; return v <= 0 ? 0u : v == 1 ? 64u : static_cast<uint32_t>((std::min)((std::max)(v, 4), 512)); }();
        return mb;
    }

    /// BF2_DX12_MEMBLOCKS_CLEARALL=1: test bench, for a D3D12 that does not give zeroed memory. Every place counts as used before.
    static bool clearAll() { static const bool on = [] { const char* const e = std::getenv("BF2_DX12_MEMBLOCKS_CLEARALL"); return e && std::atoi(e) > 0; }(); return on; }

    explicit MemoryBlocks(ID3D12Device* device) : device_(device), state_(std::make_shared<State>()) {}
    ~MemoryBlocks() { close(); }
    MemoryBlocks(const MemoryBlocks&) = delete;
    MemoryBlocks& operator=(const MemoryBlocks&) = delete;

    /// A texture or buffer in a block, or null: the caller then gives it memory of its own. used = the place held something before, its contents are not zero.
    ComPtr<ID3D12Resource> take(D3D12_RESOURCE_DESC desc, D3D12_RESOURCE_STATES state, bool& used)
    {
        used = false;
        const bool buffer = desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER;
        if (desc.SampleDesc.Count != 1 || (!buffer && desc.Flags)) return nullptr;
        Kind kind = buffer ? Buffers : Textures;
        D3D12_RESOURCE_ALLOCATION_INFO info = {};
        if (!buffer && mayBeSmall(desc)) {
            desc.Alignment = D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT;
            info = allocation(desc);
            if (info.Alignment == D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT) kind = Small;
            else desc.Alignment = 0;
        }
        if (kind != Small) info = allocation(desc);
        const uint64_t size = blockSize(kind);
        if (info.SizeInBytes == UINT64_MAX || !info.SizeInBytes || info.Alignment > D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT || info.SizeInBytes > size / 8 * 3) return nullptr;

        Place place;
        if (!find(kind, size, info, place, used)) return nullptr;
        ComPtr<ID3D12Resource> out;
        const HRESULT made = device_->CreatePlacedResource(place.block->heap.Get(), place.offset, &desc, state, nullptr, IID_PPV_ARGS(&out));
        if (FAILED(made)) {
            if (failures_.fetch_add(1) < 4) { std::fprintf(stderr, "[memblocks] CreatePlacedResource failed, 0x%08lx: this one gets its own memory\n", static_cast<unsigned long>(made)); std::fflush(stderr); }
            State::give(*state_, place);
            return nullptr;
        }
        Token* const token = new Token(state_, place);   // from here on the place is given back when the last reference to the token goes
        const HRESULT held = out->SetPrivateDataInterface(tokenId(), token);
        if (FAILED(held)) out.Reset();   // the resource goes first, then its place
        token->Release();
        return out;
    }

    /// Once per frame: lets go of blocks that stayed empty for a while. One empty block of each kind stays.
    void tidy()
    {
        std::vector<ComPtr<ID3D12Heap>> gone;   // released outside the lock
        std::lock_guard<std::mutex> lock(state_->lock);
        ++state_->frame;
        for (uint32_t kind = 0; kind < Kinds; ++kind) {
            auto& blocks = state_->blocks[kind];
            size_t empty = 0;
            for (size_t i = 0; i < blocks.size();) {
                if (!blocks[i]->ranges.empty() || ++empty < 2 || blocks[i]->emptySince + EmptyFrames > state_->frame) { ++i; continue; }
                gone.push_back(blocks[i]->heap);
                blocks.erase(blocks.begin() + static_cast<std::ptrdiff_t>(i));
            }
        }
    }

    /// For the memory log.
    void text(char* out, size_t size)
    {
        std::lock_guard<std::mutex> lock(state_->lock);
        uint64_t all = 0, free = 0;
        size_t blocks = 0;
        for (uint32_t kind = 0; kind < Kinds; ++kind)
            for (const auto& b : state_->blocks[kind]) { ++blocks; all += b->size; free += b->ranges.free(); }
        std::snprintf(out, size, ", %u blocks with %llu MB (%llu MB free) for %u resources", static_cast<unsigned>(blocks), static_cast<unsigned long long>(all >> 20), static_cast<unsigned long long>(free >> 20),
                      state_->live);
    }

    /// The device goes. Every resource in a block that is left (a texture that lives longer than the device) keeps its memory until the program ends.
    void close()
    {
        for (uint32_t kind = 0; kind < Kinds; ++kind) if (next_[kind].valid()) next_[kind].get();
        std::lock_guard<std::mutex> lock(state_->lock);
        for (uint32_t kind = 0; kind < Kinds; ++kind) {
            for (const auto& b : state_->blocks[kind]) if (!b->ranges.empty()) b->heap.Detach();
            state_->blocks[kind].clear();
        }
    }

private:
    enum Kind : uint32_t { Buffers, Textures, Small, Kinds };
    enum : uint32_t { EmptyFrames = 600 };

    struct Block {
        explicit Block(uint64_t bytes) : size(bytes), ranges(bytes) {}
        ComPtr<ID3D12Heap> heap;
        uint64_t size;
        FreeRanges ranges;
        uint64_t fresh = 0;        // from here on nothing was ever used: still zero
        uint64_t emptySince = 0;   // the frame
    };
    struct Place { std::shared_ptr<Block> block; uint64_t offset = 0, size = 0; };
    struct State {
        std::mutex lock;
        std::vector<std::shared_ptr<Block>> blocks[Kinds];
        uint64_t frame = 0;
        uint32_t live = 0;
        static void give(State& s, const Place& p)
        {
            std::lock_guard<std::mutex> guard(s.lock);
            p.block->ranges.give(p.offset, p.size);
            if (p.block->ranges.empty()) p.block->emptySince = s.frame;
            --s.live;
        }
    };
    /// Lives in the private data of the resource. The heap is never released from here, because the resource is still being destroyed.
    class Token : public IUnknown {
    public:
        Token(std::shared_ptr<State> state, const Place& place) : state_(std::move(state)), place_(place) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override
        {
            if (!out) return E_POINTER;
            *out = nullptr;
            if (!IsEqualGUID(id, __uuidof(IUnknown))) return E_NOINTERFACE;
            AddRef();
            *out = static_cast<IUnknown*>(this);
            return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            const ULONG left = --references_;
            if (!left) { State::give(*state_, place_); delete this; }
            return left;
        }
    private:
        virtual ~Token() {}
        std::atomic<ULONG> references_{ 1 };
        std::shared_ptr<State> state_;
        Place place_;
    };

    static const GUID& tokenId()
    {
        static const GUID id = { 0x5d1f0c52, 0x7a34, 0x4a0e, { 0x9b, 0x61, 0x2e, 0x0f, 0x83, 0xc4, 0x1d, 0x77 } };
        return id;
    }

    static uint64_t blockSize(Kind kind) { const uint64_t all = static_cast<uint64_t>(wanted()) << 20; return kind == Small ? (std::max)(all / 8, uint64_t(1) << 20) : all; }

    /// Small enough to ask for the 4 KB rule. D3D12 allows it when the most detailed level takes at most 64 KB. Asking for a larger one gives an error in the debug layer.
    static bool mayBeSmall(const D3D12_RESOURCE_DESC& d)
    {
        if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) return false;
        const uint64_t texels = static_cast<uint64_t>((std::max)(d.Width, UINT64(4))) * (std::max)(d.Height, UINT(4)) * d.DepthOrArraySize;
        uint32_t halfBytes;   // for one texel
        switch (d.Format) {
        case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC4_UNORM: case DXGI_FORMAT_BC4_SNORM: halfBytes = 1; break;
        case DXGI_FORMAT_BC2_UNORM: case DXGI_FORMAT_BC3_UNORM: case DXGI_FORMAT_BC5_UNORM: case DXGI_FORMAT_BC7_UNORM: case DXGI_FORMAT_BC5_SNORM: case DXGI_FORMAT_BC6H_UF16: case DXGI_FORMAT_BC6H_SF16: case DXGI_FORMAT_R8_UNORM: case DXGI_FORMAT_A8_UNORM: halfBytes = 2; break;
        case DXGI_FORMAT_R8G8_UNORM: case DXGI_FORMAT_B5G6R5_UNORM: case DXGI_FORMAT_B5G5R5A1_UNORM: case DXGI_FORMAT_B4G4R4A4_UNORM: halfBytes = 4; break;
        case DXGI_FORMAT_R16G16B16A16_UNORM: case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R32G32_FLOAT: halfBytes = 16; break;
        case DXGI_FORMAT_R32G32B32A32_FLOAT: halfBytes = 32; break;
        default: halfBytes = 8; break;
        }
        return texels * halfBytes / 2 <= 65536;
    }

    D3D12_RESOURCE_ALLOCATION_INFO allocation(const D3D12_RESOURCE_DESC& desc) const
    {
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) return device_->GetResourceAllocationInfo(0, 1, &desc);
        D3D12_RESOURCE_ALLOCATION_INFO info = {};   // the rule for buffers is fixed
        info.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
        info.SizeInBytes = (desc.Width + info.Alignment - 1) & ~(info.Alignment - 1);
        return info;
    }

    static ComPtr<ID3D12Heap> makeHeap(ID3D12Device* device, Kind kind, uint64_t size)
    {
        D3D12_HEAP_DESC d = {};
        d.SizeInBytes = size;
        d.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
        d.Flags = kind == Buffers ? D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS : D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
        ComPtr<ID3D12Heap> heap;
        if (SUCCEEDED(device->CreateHeap(&d, IID_PPV_ARGS(&heap)))) heap->SetName(kind == Buffers ? L"block for buffers" : kind == Textures ? L"block for textures" : L"block for small textures");
        return heap;
    }

    /// A place in the blocks that are there. left = what is free in all of them afterwards.
    bool findRoom(Kind kind, const D3D12_RESOURCE_ALLOCATION_INFO& info, Place& place, bool& used, uint64_t& left)
    {
        std::lock_guard<std::mutex> lock(state_->lock);
        left = 0;
        for (const auto& b : state_->blocks[kind]) {
            if (!place.block && b->ranges.take(info.SizeInBytes, info.Alignment, place.offset)) place.block = b;
            left += b->ranges.free();
        }
        if (!place.block) return false;
        place.size = info.SizeInBytes;
        used = place.offset < place.block->fresh || clearAll();
        place.block->fresh = (std::max)(place.block->fresh, place.offset + place.size);
        ++state_->live;
        return true;
    }

    bool find(Kind kind, uint64_t blockBytes, const D3D12_RESOURCE_ALLOCATION_INFO& info, Place& place, bool& used)
    {
        uint64_t left = 0;
        if (!findRoom(kind, info, place, used, left)) {
            // Made outside state_->lock: the frame end gives places back and must not wait for this.
            std::lock_guard<std::mutex> grow(growLock_[kind]);
            if (!findRoom(kind, info, place, used, left)) {   // perhaps another thread made one meanwhile
                const slowframe::Zone zone("new memory on the graphics card: a block");
                const auto block = std::make_shared<Block>(blockBytes);
                if (next_[kind].valid()) block->heap = next_[kind].get();
                if (!block->heap) block->heap = makeHeap(device_.Get(), kind, blockBytes);
                if (!block->heap) {
                    if (failures_.fetch_add(1) < 4) { std::fprintf(stderr, "[memblocks] no new block of %llu MB: this one gets its own memory\n", static_cast<unsigned long long>(blockBytes >> 20)); std::fflush(stderr); }
                    return false;
                }
                {
                    std::lock_guard<std::mutex> lock(state_->lock);
                    state_->blocks[kind].push_back(block);
                }
                if (!findRoom(kind, info, place, used, left)) return false;   // other threads took all of it at once
            }
        }
        if (left < blockBytes / 4) {
            std::unique_lock<std::mutex> grow(growLock_[kind], std::try_to_lock);
            if (grow.owns_lock() && !next_[kind].valid()) {
                const ComPtr<ID3D12Device> device = device_;
                next_[kind] = std::async(std::launch::async, [device, kind, blockBytes] { return makeHeap(device.Get(), kind, blockBytes); });
            }
        }
        return true;
    }

    ComPtr<ID3D12Device> device_;
    std::shared_ptr<State> state_;
    std::mutex growLock_[Kinds];
    std::future<ComPtr<ID3D12Heap>> next_[Kinds];   // the block that a thread makes ahead of time
    std::atomic<uint32_t> failures_{ 0 };
};

} // namespace bf2rhi
