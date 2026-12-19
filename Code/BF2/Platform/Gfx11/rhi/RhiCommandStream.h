// [CHOSEN, not recovered] DX11 renderer: binary layout of a recorded bf2rhi::CommandList. Shared by the recorder and
// the backends. A record is { uint8 op; uint32 payloadSize; arguments; payload }.
#pragma once
#include "Rhi.h"

namespace bf2rhi {
namespace stream {

enum : uint8_t {
    OpRenderTargets, OpViewport, OpScissor, OpClear, OpPipeline, OpStencilReference, OpBlendFactor, OpVertexBuffer,
    OpIndexBuffer, OpConstants, OpTexture, OpSampler, OpDraw, OpDrawIndexed, OpUpdateBuffer, OpUpdateTexture,
    OpCopyTexture, OpBeginQuery, OpEndQuery
};

// Objects are stored as indices into CommandList::objects(); -1 is "none".
struct RenderTargets { int32_t color[MaxTargets]; uint32_t face[MaxTargets], level[MaxTargets], count; int32_t depth; };
struct Clear { uint32_t flags; float rgba[4]; float depth; uint8_t stencil; };
struct Bind { int32_t object; };
struct VertexBuffer { uint32_t stream, offset, stride; int32_t object; };
struct IndexBuffer { uint32_t wide, offset; int32_t object; };
struct Slot { uint8_t stage; uint32_t slot; int32_t object; };
struct Draw { uint32_t count, first; int32_t baseVertex; };
struct UpdateBuffer { int32_t object; uint32_t offset, discard; };
struct UpdateTexture { int32_t object; Region region; uint32_t rowPitch, slicePitch; };
struct CopyTexture { int32_t destination, source; Region to, from; };

} // namespace stream
} // namespace bf2rhi
