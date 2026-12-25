// [CHOSEN, not recovered] DX11 renderer: binary layout of a recorded bf2rhi::CommandList, and its one decoder.
// A record is { uint8 op; uint32 payloadSize; arguments; payload }. Backends and the validator implement
// CommandSink, so a new backend does not read the bytes itself.
#pragma once
#include "Rhi.h"

namespace bf2rhi {
namespace stream {

enum : uint8_t {
    OpBeginPass, OpEndPass, OpViewport, OpScissor, OpClear, OpPipeline, OpStencilReference, OpBlendFactor,
    OpVertexBuffer, OpIndexBuffer, OpConstants, OpTexture, OpSampler, OpDraw, OpDrawIndexed, OpUpdateBuffer,
    OpUpdateTexture, OpCopyTexture, OpBeginQuery, OpEndQuery, OpDispatch, OpDrawIndexedIndirect, OpDrawIndexedInstanced,
    OpConstantsAt, OpDispatchTextures, OpForeign, OpReadTexture
};

// Objects are stored as indices into CommandList::objects(); -1 is "none".
struct Pass {
    int32_t color[MaxTargets];
    uint32_t face[MaxTargets], level[MaxTargets], colorCount;
    int32_t depth, shadingRate;
    float clear[MaxTargets][4], clearDepth;
    uint8_t load[MaxTargets], store[MaxTargets], depthLoad, depthStore, clearStencil, depthReadOnly, rateFor;
};
struct Clear { uint32_t flags; float rgba[4]; float depth; uint8_t stencil; };
struct Bind { int32_t object; };
struct VertexBuffer { uint32_t stream, offset, stride; int32_t object; };
struct IndexBuffer { uint32_t wide, offset; int32_t object; };
struct Slot { uint8_t stage; uint32_t slot; int32_t object; };
struct ConstantsAt { uint8_t stage; uint32_t slot, size; uint64_t gpu; const void* data; };
struct Draw { uint32_t count, first; int32_t baseVertex; };
struct UpdateBuffer { int32_t object; uint32_t offset, discard; };
struct UpdateTexture { int32_t object; Region region; uint32_t rowPitch, slicePitch; };
struct ReadTexture { int32_t query, texture; };
struct CopyTexture { int32_t destination, source; Region to, from; };
struct Dispatch { int32_t pipeline; int32_t srv[MaxComputeSrv], uav[MaxComputeUav]; uint32_t groups[3], constantCount; };   // the constants follow as payload
struct DispatchTextures { int32_t pipeline; int32_t read[MaxComputeTextures], write[MaxComputeImages]; uint32_t writeLevel[MaxComputeImages], groups[3], constantSize[2]; };   // both blocks follow as payload
struct Foreign { int32_t work; int32_t read[MaxForeignRead], write[MaxForeignWrite]; };   // the values follow as payload
struct DrawInstanced { uint32_t count, instances, first; int32_t baseVertex; };
struct DrawIndirect { int32_t object; uint32_t offset, maxCount; };

} // namespace stream

// What a sink gets for CommandList::dispatchTextures.
struct TextureDispatch {
    Pipeline* pipeline;
    Texture* read[MaxComputeTextures];
    Texture* write[MaxComputeImages];
    uint32_t writeLevel[MaxComputeImages], groups[3], constantSize[2];
    const void* constants[2];
};
struct PassTarget { Texture* texture; uint32_t face, level; LoadOp load; StoreOp store; const float* clear; };
struct PassTargets {
    PassTarget color[MaxTargets];
    uint32_t colorCount;
    Texture* depth;
    LoadOp depthLoad;
    StoreOp depthStore;
    float clearDepth;
    uint8_t clearStencil;
    bool depthReadOnly;
    Texture* shadingRate;
    uint8_t rateFor;
};

// The objects are those of the list and stay alive as long as it does.
struct CommandSink {
    virtual ~CommandSink() = default;
    virtual void beginPass(const PassTargets& pass) = 0;
    virtual void endPass() = 0;
    virtual void viewport(const Viewport& viewport) = 0;
    virtual void scissor(const Rect& rect) = 0;
    virtual void clear(uint32_t flags, const float rgba[4], float depth, uint8_t stencil) = 0;
    virtual void pipeline(Pipeline* pipeline) = 0;
    virtual void stencilReference(uint8_t value) = 0;
    virtual void blendFactor(const float rgba[4]) = 0;
    virtual void vertexBuffer(uint32_t stream, Buffer* buffer, uint32_t offset, uint32_t stride) = 0;
    virtual void indexBuffer(Buffer* buffer, bool wide, uint32_t offset) = 0;
    virtual void constants(Stage stage, uint32_t slot, const void* data, uint32_t size) = 0;
    // BF2_DX_CBDIRECT: constants that stand outside the list. A sink that has no use for the address takes them like any others.
    virtual void constantsAt(Stage stage, uint32_t slot, const void* data, uint64_t gpu, uint32_t size) { (void)gpu; constants(stage, slot, data, size); }
    virtual void texture(Stage stage, uint32_t slot, Texture* texture) = 0;
    virtual void sampler(Stage stage, uint32_t slot, Sampler* sampler) = 0;
    virtual void draw(uint32_t vertices, uint32_t firstVertex) = 0;
    virtual void drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex) = 0;
    virtual void updateBuffer(Buffer* buffer, uint32_t offset, const void* data, uint32_t size, bool discard) = 0;
    virtual void updateTexture(Texture* texture, const Region& region, const void* data, uint32_t rowPitch,
                               uint32_t slicePitch) = 0;
    virtual void copyTexture(Texture* destination, const Region& to, Texture* source, const Region& from) = 0;
    virtual void beginQuery(Query* query) = 0;
    virtual void endQuery(Query* query) = 0;
    // The two real backends override it. For the scanners it is the end of a query like any other.
    virtual void readTexture(Query* query, Texture* texture) { (void)texture; endQuery(query); }
    // Backends without compute never get here: their device refuses Storage buffers and compute pipelines. The default says so once instead of dropping the command silently.
    virtual void dispatch(Pipeline* pipeline, Buffer* const* srv, Buffer* const* uav, const uint32_t* constants, uint32_t constantCount, const uint32_t groups[3]);
    virtual void dispatchTextures(const TextureDispatch& dispatch);
    virtual void foreign(ForeignWork* work, Texture* const* read, Texture* const* write, const void* values, uint32_t size);
    virtual void drawIndexedIndirect(Buffer* arguments, uint32_t offset, uint32_t maxCount);
    // The two real backends override it. The default is for the scanners and the validator, which look at a draw once whatever its instance count.
    virtual void drawIndexedInstanced(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t baseVertex) { (void)instances; drawIndexed(indices, firstIndex, baseVertex); }
};

// Calls the sink once per command, and endPass for a pass the list left open. False for an unknown command.
bool replay(const CommandList& list, CommandSink& sink);

} // namespace bf2rhi
