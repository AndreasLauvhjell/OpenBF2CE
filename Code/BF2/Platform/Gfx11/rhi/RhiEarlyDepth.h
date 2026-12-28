// [CHOSEN, not recovered] DX11/DX12 renderer: the depth test before the pixel shader for things that are not in a lod change (on with openbf2.gfx.depthFirst, or alone with BF2_DX_EARLYDEPTH=1; off by default). No graphics API here.
//
// The shaders of 2026 for houses, vehicles and other things hold one `clip`, for the soft lod change (OpenBF2_LodFade.hlsli). It is almost never used, but a graphics card that sees a `clip` in a
// shader and a draw that writes depth must write the depth after the shader, and the exact test moves behind the shader with it. Only blocks of pixels that are hidden as a whole are left out before.
// A shader can order the test to the front ([earlydepthstencil] in HLSL, one bit in the byte code). That is wrong when the `clip` drops a pixel, so the order is only given for draws where the
// switch of the lod change (OBF2LodFade.w) is off. Such a draw never drops a pixel, and the picture is the same.
//
// The second pipeline is made on a thread of low priority after the first draw. Until it is ready the draws use the normal one, so nothing waits for it.
#pragma once
#include "RhiCommandStream.h"
#include "RhiDepthFirstSwitch.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bf2rhi {

// Goes with the depth of the solid things first: only the exact test in front of the shader makes use of every pixel of that depth. BF2_DX_EARLYDEPTH=0 or 1 decides alone, for tests.
inline bool earlyDepthOn()
{
    static const int alone = [] { const char* const e = std::getenv("BF2_DX_EARLYDEPTH"); return e ? static_cast<int>(std::atoi(e) != 0) : -1; }();
    return alone < 0 ? depthFirstMode() != 0 : alone != 0;
}

// The checksum of a DXBC container over everything behind it: the rounds of MD5 with another last block.
inline void dxbcChecksum(const uint8_t* bytes, size_t size, uint32_t out[4])
{
    static const uint32_t sines[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };
    static const uint8_t turns[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    uint32_t state[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    const auto block = [&state](const uint8_t* data) {
        uint32_t w[16];
        std::memcpy(w, data, sizeof w);
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        for (uint32_t i = 0; i < 64; ++i) {
            const uint32_t round = i / 16;
            const uint32_t f = round == 0 ? (b & c) | (~b & d) : round == 1 ? (d & b) | (~d & c) : round == 2 ? b ^ c ^ d : c ^ (b | ~d);
            const uint32_t at = round == 0 ? i : round == 1 ? (5 * i + 1) & 15 : round == 2 ? (3 * i + 5) & 15 : (7 * i) & 15;
            const uint32_t sum = a + f + sines[i] + w[at], turn = turns[round][i & 3];
            a = d; d = c; c = b;
            b += (sum << turn) | (sum >> (32 - turn));
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    };
    const uint8_t* const data = bytes + 20;
    const size_t length = size - 20, whole = length & ~size_t(63), rest = length - whole;
    for (size_t i = 0; i < whole; i += 64) block(data + i);
    const uint32_t first = static_cast<uint32_t>(length * 8), last = static_cast<uint32_t>(length * 2) | 1u;
    uint8_t tail[64] = {};
    if (rest >= 56) {
        std::memcpy(tail, data + whole, rest);
        tail[rest] = 0x80;
        block(tail);
        std::memset(tail, 0, sizeof tail);
    } else {
        std::memcpy(tail + 4, data + whole, rest);
        tail[4 + rest] = 0x80;
    }
    std::memcpy(tail, &first, 4);
    std::memcpy(tail + 60, &last, 4);
    block(tail);
    std::memcpy(out, state, sizeof state);
}

// The same shader with [earlydepthstencil]. Empty when it has that order already, or when the container is not one that this function knows.
inline std::vector<uint8_t> withEarlyDepth(const void* bytecode, size_t size)
{
    std::vector<uint8_t> out;
    const uint8_t* const bytes = static_cast<const uint8_t*>(bytecode);
    const auto word = [bytes](size_t at) { uint32_t v; std::memcpy(&v, bytes + at, sizeof v); return v; };
    if (size < 36 || std::memcmp(bytes, "DXBC", 4) != 0 || word(24) != size) return out;
    uint32_t sum[4];
    dxbcChecksum(bytes, size, sum);
    if (std::memcmp(sum, bytes + 4, sizeof sum) != 0) return out;
    const uint32_t chunks = word(28);
    enum : uint32_t { GlobalFlags = 0x6A, ForceEarly = 1u << 13, OneWord = 1u << 24 };
    for (uint32_t i = 0; i < chunks && 36 + size_t(i) * 4 <= size; ++i) {
        const size_t chunk = word(32 + size_t(i) * 4);
        if (chunk + 20 > size || (std::memcmp(bytes + chunk, "SHEX", 4) != 0 && std::memcmp(bytes + chunk, "SHDR", 4) != 0)) continue;
        const size_t flags = chunk + 16;              // behind the head of the chunk, the version and the length: the flags come first when there are any
        const uint32_t token = word(flags);
        const bool there = (token & 0x7FF) == GlobalFlags;
        if (there && (token & ForceEarly)) return out;
        out.assign(bytes, bytes + size);
        const auto put = [&out](size_t at, uint32_t v) { std::memcpy(&out[at], &v, sizeof v); };
        if (there) put(flags, token | ForceEarly);
        else {
            put(chunk + 4, word(chunk + 4) + 4);      // bytes of the chunk
            put(chunk + 12, word(chunk + 12) + 1);    // words of the program
            put(24, static_cast<uint32_t>(size) + 4);
            for (uint32_t k = 0; k < chunks; ++k)
                if (word(32 + size_t(k) * 4) > chunk) put(32 + size_t(k) * 4, word(32 + size_t(k) * 4) + 4);
            const uint32_t added = GlobalFlags | ForceEarly | OneWord;
            const uint8_t* const from = reinterpret_cast<const uint8_t*>(&added);
            out.insert(out.begin() + static_cast<std::ptrdiff_t>(flags), from, from + 4);
        }
        dxbcChecksum(out.data(), out.size(), sum);
        std::memcpy(&out[4], sum, sizeof sum);
        return out;
    }
    return out;
}

struct EarlyDepthCounts { std::atomic<unsigned> ready{ 0 }, failed{ 0 }; std::atomic<unsigned long long> binds{ 0 }, left{ 0 }; };    // pipelines; and how often a list took one, or not (a lod change)
inline EarlyDepthCounts& earlyDepthCounts() { static EarlyDepthCounts& c = *new EarlyDepthCounts; return c; }

// Makes the second pipelines. One per PipelineCache; the device must live longer.
class EarlyDepthMaker {
public:
    ~EarlyDepthMaker() { stop(); }

    void add(Device& device, const PipelineDesc& desc, const PipelineRef& pipeline)
    {
        if (!earlyDepthOn() || !pipeline || !pipeline->facts.gated || !pipeline->facts.depthWrite || !desc.pixel) return;
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_) return;
        waiting_.push_back({ &device, desc, pipeline });
        if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
        signal_.notify_one();
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
            waiting_.clear();
        }
        signal_.notify_one();
        if (!thread_.joinable()) return;
        thread_.join();
        tell();
    }

private:
    struct Work { Device* device; PipelineDesc desc; std::weak_ptr<Pipeline> pipeline; };

    void run()
    {
#if defined(_WIN32)
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
        for (;;) {
            Work work;
            bool lastOne;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                signal_.wait(lock, [this] { return stop_ || !waiting_.empty(); });
                if (stop_) return;
                work = std::move(waiting_.front());
                waiting_.pop_front();
                lastOne = waiting_.empty();
            }
            EarlyDepthCounts& counts = earlyDepthCounts();
            if (const PipelineRef normal = work.pipeline.lock()) {
                try {
                    const ShaderRef pixel = work.desc.pixel;
                    const std::vector<uint8_t>* const code = pixel->early ? nullptr : pixel->byteCode();
                    if (code) {
                        const std::vector<uint8_t> changed = withEarlyDepth(code->data(), code->size());
                        if (!changed.empty()) pixel->early = work.device->createShader(Stage::Pixel, changed.data(), changed.size());
                    }
                    PipelineRef made;
                    if (pixel->early) { work.desc.pixel = pixel->early; made = work.device->createPipeline(work.desc); }
                    if (made) {
                        made->facts = normal->facts;
                        made->facts.gated = false;                 // it is only used where nothing is dropped
                        made->depthOnly = normal->depthOnly;
                        work.device->shareSix(*normal, *made);     // shader model 6: the bit in the byte code is not known there, so the normal shader draws
                        normal->early = made;
                        normal->earlyReady.store(true);
                        work.device->shareSix(*normal, *made);     // its second state may have come in between
                        counts.ready.fetch_add(1, std::memory_order_release);
                    } else counts.failed.fetch_add(1);
                } catch (...) { counts.failed.fetch_add(1); }
            }
            if (lastOne && counts.ready.load() + counts.failed.load() >= told_ + (told_ ? 25 : 1)) tell();
        }
    }

    void tell()
    {
        const EarlyDepthCounts& counts = earlyDepthCounts();
        told_ = counts.ready.load();
        std::fprintf(stderr, "bf2rhi: BF2_DX_EARLYDEPTH: %u pipelines ready, %u failed; the lists took one %llu times and kept the normal one %llu times (lod change)\n", told_, counts.failed.load(),
                     counts.binds.load(), counts.left.load());
    }

    std::mutex mutex_;                 // guards the three below
    std::condition_variable signal_;
    std::deque<Work> waiting_;
    bool stop_ = false;
    std::thread thread_;
    unsigned told_ = 0;                // the thread only, and stop() after it
};

// Gives every draw of `list` that cannot drop pixels its pipeline with the early test. Before the list is replayed or read by another thread.
inline void useEarlyDepth(CommandList& list)
{
    using namespace stream;
    if (!earlyDepthOn() || !earlyDepthCounts().ready.load(std::memory_order_acquire)) return;
    struct Found { size_t at; const PipelineRef* early; };
    static thread_local std::vector<Found> found;
    found.clear();
    const std::vector<uint8_t>& data = list.data();
    const std::vector<std::shared_ptr<Object>>& objects = list.objects();
    struct Block { const uint8_t* data; uint32_t size; } constants[MaxConstantSlots] = {};
    const Pipeline* now = nullptr;     // a pipeline whose twin is ready
    size_t boundAt = 0;
    bool drew = false, solid = true;
    unsigned long long left = 0;
    const auto finish = [&] {
        if (now && drew) { if (solid) found.push_back({ boundAt, &now->early }); else ++left; }
        now = nullptr;
    };
    for (size_t at = 0; at < data.size();) {
        const uint8_t op = data[at++];
        uint32_t size;
        std::memcpy(&size, &data[at], sizeof size);
        at += sizeof size;
        size_t arguments = 0;
        switch (op) {
        case OpBeginPass: arguments = sizeof(Pass); break;
        case OpEndPass: case OpStencilReference: arguments = 1; break;
        case OpViewport: arguments = sizeof(Viewport); break;
        case OpScissor: arguments = sizeof(Rect); break;
        case OpClear: arguments = sizeof(Clear); break;
        case OpBlendFactor: arguments = 4 * sizeof(float); break;
        case OpVertexBuffer: arguments = sizeof(VertexBuffer); break;
        case OpIndexBuffer: arguments = sizeof(IndexBuffer); break;
        case OpTexture: case OpSampler: arguments = sizeof(Slot); break;
        case OpUpdateBuffer: arguments = sizeof(UpdateBuffer); break;
        case OpUpdateTexture: arguments = sizeof(UpdateTexture); break;
        case OpCopyTexture: arguments = sizeof(CopyTexture); break;
        case OpBeginQuery: case OpEndQuery: arguments = sizeof(Bind); break;
        case OpReadTexture: arguments = sizeof(ReadTexture); break;
        case OpDispatch: arguments = sizeof(Dispatch); break;
        case OpDispatchTextures: arguments = sizeof(DispatchTextures); break;
        case OpForeign: arguments = sizeof(Foreign); break;
        case OpPipeline: {
            arguments = sizeof(Bind);
            finish();
            Bind a;
            std::memcpy(&a, &data[at], sizeof a);
            const Pipeline* const p = a.object < 0 ? nullptr : static_cast<const Pipeline*>(objects[a.object].get());
            if (p && p->earlyReady.load(std::memory_order_acquire)) { now = p; boundAt = at; drew = false; solid = true; }
            break;
        }
        case OpConstants: {
            arguments = sizeof(Slot);
            Slot a;
            std::memcpy(&a, &data[at], sizeof a);
            if (static_cast<Stage>(a.stage) == Stage::Pixel && a.slot < MaxConstantSlots) constants[a.slot] = { data.data() + at + sizeof a, size };
            break;
        }
        case OpConstantsAt: {
            arguments = sizeof(ConstantsAt);
            ConstantsAt a;
            std::memcpy(&a, &data[at], sizeof a);
            if (static_cast<Stage>(a.stage) == Stage::Pixel && a.slot < MaxConstantSlots) constants[a.slot] = { static_cast<const uint8_t*>(a.data), a.size };
            break;
        }
        case OpDraw: case OpDrawIndexed: case OpDrawIndexedInstanced: case OpDrawIndexedIndirect:
            arguments = op == OpDrawIndexedInstanced ? sizeof(DrawInstanced) : op == OpDrawIndexedIndirect ? sizeof(DrawIndirect) : sizeof(Draw);
            if (now && solid) {
                drew = true;
                const DrawFacts& f = now->facts;
                float gate = 2.0f;                       // not known: it may drop pixels
                const Block& c = constants[f.gateSlot < MaxConstantSlots ? f.gateSlot : 0];
                if (c.data && f.gateOffset + sizeof gate <= c.size) std::memcpy(&gate, c.data + f.gateOffset, sizeof gate);
                solid = gate <= 1.5f;
            }
            break;
        default: return;                                 // an unknown command: leave the list alone
        }
        at += arguments + size;
    }
    finish();
    for (const Found& f : found) list.exchangeObject(f.at, PipelineRef(*f.early));
    earlyDepthCounts().binds.fetch_add(found.size(), std::memory_order_relaxed);
    if (left) earlyDepthCounts().left.fetch_add(left, std::memory_order_relaxed);
}

} // namespace bf2rhi
