// [CHOSEN, not recovered] DX11 renderer: recording side of bf2rhi::CommandList. No graphics API here.
#include "RhiCommandStream.h"
#include <atomic>
#include <cstring>

namespace bf2rhi {

using namespace stream;

Object::Object() : id([] { static std::atomic<uint64_t> next(1); return next.fetch_add(1); }()) {}

void CommandList::reset()
{
    // One large upload (a level load) would otherwise stay as memory in every pooled list. It goes when eight recordings in a row used less than a quarter of it.
    // A list of this size is always a level load (the draws of a frame need a few MB at most): it goes at once.
    if (data_.capacity() > size_t(12) << 20) { std::vector<uint8_t>().swap(data_); roomy_ = 0; }
    else if (data_.capacity() > size_t(1) << 20 && data_.size() < data_.capacity() / 4) {
        if (++roomy_ >= 8) { std::vector<uint8_t>().swap(data_); roomy_ = 0; }
    } else roomy_ = 0;
    data_.clear();
    objects_.clear();
    inPass_ = false;
}

template<class T> void CommandList::put(uint8_t op, const T& arguments, const void* payload, uint32_t size)
{
    // Appended with insert(): resize() would zero the bytes (the constant blocks are about 2.5 KB per draw) just to overwrite them.
    const uint8_t* const sizeBytes = reinterpret_cast<const uint8_t*>(&size);
    const uint8_t* const argumentBytes = reinterpret_cast<const uint8_t*>(&arguments);
    data_.push_back(op);
    data_.insert(data_.end(), sizeBytes, sizeBytes + sizeof size);
    data_.insert(data_.end(), argumentBytes, argumentBytes + sizeof(T));
    if (size) data_.insert(data_.end(), static_cast<const uint8_t*>(payload), static_cast<const uint8_t*>(payload) + size);
}

int32_t CommandList::keep(const std::shared_ptr<Object>& object)
{
    if (!object) return -1;
    // Once per list: every further reference would be two changes of a count that other threads change too.
    uint32_t& at = recent_[(reinterpret_cast<uintptr_t>(object.get()) >> 4) * 0x9E3779B1u >> 24 & 255u];
    if (at < objects_.size() && objects_[at] == object) return static_cast<int32_t>(at);
    at = static_cast<uint32_t>(objects_.size());
    objects_.push_back(object);
    return static_cast<int32_t>(at);
}

void CommandList::exchangeObject(size_t at, const std::shared_ptr<Object>& object)
{
    const int32_t index = keep(object);
    std::memcpy(&data_[at], &index, sizeof index);
}

void CommandList::beginPass(const PassDesc& pass)
{
    endPass();
    Pass a = {};
    a.colorCount = pass.colorCount < MaxTargets ? pass.colorCount : MaxTargets;
    for (uint32_t i = 0; i < MaxTargets; ++i) {
        const PassColor& c = pass.color[i];
        const bool used = i < a.colorCount;
        a.color[i] = used ? keep(c.texture) : -1;
        a.face[i] = used ? c.face : 0;
        a.level[i] = used ? c.level : 0;
        a.load[i] = static_cast<uint8_t>(c.load);
        a.store[i] = static_cast<uint8_t>(c.store);
        std::memcpy(a.clear[i], c.clear, sizeof c.clear);
    }
    a.depth = keep(pass.depth);
    a.depthLoad = static_cast<uint8_t>(pass.depthLoad);
    a.depthStore = static_cast<uint8_t>(pass.depthStore);
    a.clearDepth = pass.clearDepth;
    a.clearStencil = pass.clearStencil;
    a.depthReadOnly = pass.depthReadOnly ? 1 : 0;
    a.shadingRate = keep(pass.shadingRate);
    a.rateFor = pass.shadingRateFor;
    put(OpBeginPass, a);
    inPass_ = true;
}

void CommandList::endPass()
{
    if (!inPass_) return;
    put(OpEndPass, uint8_t(0));
    inPass_ = false;
}

void CommandList::setViewport(const Viewport& viewport) { put(OpViewport, viewport); }
void CommandList::setScissor(const Rect& rect) { put(OpScissor, rect); }

void CommandList::clear(uint32_t flags, const float rgba[4], float depth, uint8_t stencil)
{
    Clear a = {};
    a.flags = flags;
    if (rgba) std::memcpy(a.rgba, rgba, sizeof a.rgba);
    a.depth = depth;
    a.stencil = stencil;
    put(OpClear, a);
}

void CommandList::setPipeline(const PipelineRef& pipeline) { put(OpPipeline, Bind{ keep(pipeline) }); }
void CommandList::setStencilReference(uint8_t value) { put(OpStencilReference, value); }

void CommandList::setBlendFactor(const float rgba[4])
{
    struct { float v[4]; } a;
    std::memcpy(a.v, rgba, sizeof a.v);
    put(OpBlendFactor, a);
}

void CommandList::setVertexBuffer(uint32_t stream, const BufferRef& buffer, uint32_t offset, uint32_t stride)
{
    put(OpVertexBuffer, VertexBuffer{ stream, offset, stride, keep(buffer) });
}

void CommandList::setIndexBuffer(const BufferRef& buffer, bool wide, uint32_t offset)
{
    put(OpIndexBuffer, IndexBuffer{ wide ? 1u : 0u, offset, keep(buffer) });
}

void CommandList::setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size)
{
    put(OpConstants, Slot{ static_cast<uint8_t>(stage), slot, -1 }, data, size);
}

void CommandList::setConstantsAt(Stage stage, uint32_t slot, const void* data, uint64_t gpu, uint32_t size)
{
    put(OpConstantsAt, ConstantsAt{ static_cast<uint8_t>(stage), slot, size, gpu, data });
}

void CommandList::setTexture(Stage stage, uint32_t slot, const TextureRef& texture)
{
    put(OpTexture, Slot{ static_cast<uint8_t>(stage), slot, keep(texture) });
}

void CommandList::setSampler(Stage stage, uint32_t slot, const SamplerRef& sampler)
{
    put(OpSampler, Slot{ static_cast<uint8_t>(stage), slot, keep(sampler) });
}

void CommandList::dispatch(const PipelineRef& pipeline, const ComputeBindings& bindings, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)
{
    endPass();
    Dispatch a = {};
    a.pipeline = keep(pipeline);
    for (uint32_t i = 0; i < MaxComputeSrv; ++i) a.srv[i] = keep(bindings.srv[i]);
    for (uint32_t i = 0; i < MaxComputeUav; ++i) a.uav[i] = keep(bindings.uav[i]);
    a.groups[0] = groupsX; a.groups[1] = groupsY; a.groups[2] = groupsZ;
    a.constantCount = bindings.constants ? (bindings.constantCount < MaxComputeConstants ? bindings.constantCount : MaxComputeConstants) : 0;
    put(OpDispatch, a, bindings.constants, a.constantCount * 4);
}

void CommandList::dispatchTextures(const PipelineRef& pipeline, const ComputeTextureBindings& bindings, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ)
{
    endPass();
    DispatchTextures a = {};
    a.pipeline = keep(pipeline);
    for (uint32_t i = 0; i < MaxComputeTextures; ++i) a.read[i] = keep(bindings.read[i]);
    for (uint32_t i = 0; i < MaxComputeImages; ++i) { a.write[i] = keep(bindings.write[i]); a.writeLevel[i] = bindings.writeLevel[i]; }
    a.groups[0] = groupsX; a.groups[1] = groupsY; a.groups[2] = groupsZ;
    uint8_t blocks[2 * MaxComputeBlock];
    uint32_t used = 0;
    for (uint32_t i = 0; i < 2; ++i) {
        if (!bindings.constants[i]) continue;
        a.constantSize[i] = std::min(bindings.constantSize[i], static_cast<uint32_t>(MaxComputeBlock));
        std::memcpy(blocks + used, bindings.constants[i], a.constantSize[i]);
        used += a.constantSize[i];
    }
    put(OpDispatchTextures, a, blocks, used);
}

void CommandList::foreign(const ForeignCall& call)
{
    endPass();
    Foreign a = {};
    a.work = keep(call.work);
    for (uint32_t i = 0; i < MaxForeignRead; ++i) a.read[i] = keep(call.read[i]);
    for (uint32_t i = 0; i < MaxForeignWrite; ++i) a.write[i] = keep(call.write[i]);
    put(OpForeign, a, call.values, call.values ? std::min(call.size, static_cast<uint32_t>(MaxForeignValues)) : 0u);
}

void CommandList::drawIndexedInstanced(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t baseVertex)
{
    put(OpDrawIndexedInstanced, DrawInstanced{ indices, instances, firstIndex, baseVertex });
}

void CommandList::drawIndexedIndirect(const BufferRef& arguments, uint32_t offset, uint32_t maxCount)
{
    put(OpDrawIndexedIndirect, DrawIndirect{ keep(arguments), offset, maxCount });
}

void CommandList::draw(uint32_t vertices, uint32_t firstVertex) { put(OpDraw, Draw{ vertices, firstVertex, 0 }); }

void CommandList::drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex)
{
    put(OpDrawIndexed, Draw{ indices, firstIndex, baseVertex });
}

void CommandList::updateBuffer(const BufferRef& buffer, uint32_t offset, const void* data, uint32_t size, bool discard)
{
    // a dynamic buffer is written through upload memory and may change inside a pass
    if (buffer && !buffer->dynamic) endPass();
    put(OpUpdateBuffer, UpdateBuffer{ keep(buffer), offset, discard ? 1u : 0u }, data, size);
}

void CommandList::updateTexture(const TextureRef& texture, const Region& region, const void* data, uint32_t rowPitch,
                                uint32_t slicePitch, uint32_t size)
{
    endPass();
    put(OpUpdateTexture, UpdateTexture{ keep(texture), region, rowPitch, slicePitch }, data, size);
}

void CommandList::copyTexture(const TextureRef& destination, const Region& to, const TextureRef& source,
                              const Region& from)
{
    endPass();
    put(OpCopyTexture, CopyTexture{ keep(destination), keep(source), to, from });
}

void CommandList::beginQuery(const QueryRef& query) { put(OpBeginQuery, Bind{ keep(query) }); }
void CommandList::endQuery(const QueryRef& query)
{
    if (query) { query->issuedAt.store(Query::now(), std::memory_order_relaxed); query->issued.fetch_add(1, std::memory_order_release); }   // see Query::unplayed
    put(OpEndQuery, Bind{ keep(query) });
}
void CommandList::readTexture(const QueryRef& query, const TextureRef& texture)
{
    if (!query || !texture) return;
    endPass();
    query->issuedAt.store(Query::now(), std::memory_order_relaxed);
    query->issued.fetch_add(1, std::memory_order_release);   // see Query::unplayed
    put(OpReadTexture, ReadTexture{ keep(query), keep(texture) });
}

} // namespace bf2rhi
