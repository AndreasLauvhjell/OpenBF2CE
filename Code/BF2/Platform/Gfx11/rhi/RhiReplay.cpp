// [CHOSEN, not recovered] DX11 renderer: the one decoder of a bf2rhi::CommandList. No graphics API here.
#include "RhiCommandStream.h"
#include <cstdio>
#include <cstring>

namespace bf2rhi {

using namespace stream;

void CommandSink::dispatch(Pipeline*, Buffer* const*, Buffer* const*, const uint32_t*, uint32_t, const uint32_t[3])
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: a compute dispatch reached a backend without compute (the command is dropped; the caller must check Device::supportsCompute)\n"); }
}
void CommandSink::drawIndexedIndirect(Buffer*, uint32_t, uint32_t)
{
    static bool said = false;
    if (!said) { said = true; std::fprintf(stderr, "bf2rhi: an indirect draw reached a backend without it (the command is dropped)\n"); }
}

bool replay(const CommandList& list, CommandSink& sink)
{
    const std::vector<uint8_t>& data = list.data();
    const auto& objects = list.objects();
    auto object = [&](int32_t index) { return index < 0 ? nullptr : objects[index].get(); };
    auto buffer = [&](int32_t i) { return static_cast<Buffer*>(object(i)); };
    auto texture = [&](int32_t i) { return static_cast<Texture*>(object(i)); };
    bool inPass = false;

    for (size_t at = 0; at < data.size();) {
        const uint8_t op = data[at++];
        uint32_t size;
        std::memcpy(&size, &data[at], sizeof size);
        at += sizeof size;
        auto read = [&](auto& arguments) -> const uint8_t* {
            std::memcpy(&arguments, &data[at], sizeof arguments);
            const uint8_t* payload = data.data() + at + sizeof arguments;
            at += sizeof arguments + size;
            return payload;
        };
        switch (op) {
        case OpBeginPass: {
            Pass a;
            read(a);
            PassTargets p = {};
            p.colorCount = a.colorCount;
            for (uint32_t i = 0; i < MaxTargets; ++i)
                p.color[i] = { texture(a.color[i]), a.face[i], a.level[i], static_cast<LoadOp>(a.load[i]),
                               static_cast<StoreOp>(a.store[i]), a.clear[i] };
            p.depth = texture(a.depth);
            p.depthLoad = static_cast<LoadOp>(a.depthLoad);
            p.depthStore = static_cast<StoreOp>(a.depthStore);
            p.clearDepth = a.clearDepth;
            p.clearStencil = a.clearStencil;
            p.depthReadOnly = a.depthReadOnly != 0;
            inPass = true;
            sink.beginPass(p);
            break;
        }
        case OpEndPass: {
            uint8_t unused;
            read(unused);
            inPass = false;
            sink.endPass();
            break;
        }
        case OpViewport: { Viewport v; read(v); sink.viewport(v); break; }
        case OpScissor: { Rect r; read(r); sink.scissor(r); break; }
        case OpClear: { Clear a; read(a); sink.clear(a.flags, a.rgba, a.depth, a.stencil); break; }
        case OpPipeline: { Bind a; read(a); sink.pipeline(static_cast<Pipeline*>(object(a.object))); break; }
        case OpStencilReference: { uint8_t value; read(value); sink.stencilReference(value); break; }
        case OpBlendFactor: { struct { float v[4]; } a; read(a); sink.blendFactor(a.v); break; }
        case OpVertexBuffer: {
            VertexBuffer a;
            read(a);
            sink.vertexBuffer(a.stream, buffer(a.object), a.offset, a.stride);
            break;
        }
        case OpIndexBuffer: {
            IndexBuffer a;
            read(a);
            sink.indexBuffer(buffer(a.object), a.wide != 0, a.offset);
            break;
        }
        case OpConstants: {
            Slot a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            sink.constants(static_cast<Stage>(a.stage), a.slot, payload, length);
            break;
        }
        case OpConstantsAt: {
            ConstantsAt a;
            read(a);
            sink.constantsAt(static_cast<Stage>(a.stage), a.slot, a.data, a.gpu, a.size);
            break;
        }
        case OpTexture: {
            Slot a;
            read(a);
            sink.texture(static_cast<Stage>(a.stage), a.slot, texture(a.object));
            break;
        }
        case OpSampler: {
            Slot a;
            read(a);
            sink.sampler(static_cast<Stage>(a.stage), a.slot, static_cast<Sampler*>(object(a.object)));
            break;
        }
        case OpDraw: { Draw a; read(a); sink.draw(a.count, a.first); break; }
        case OpDrawIndexed: { Draw a; read(a); sink.drawIndexed(a.count, a.first, a.baseVertex); break; }
        case OpUpdateBuffer: {
            UpdateBuffer a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            sink.updateBuffer(buffer(a.object), a.offset, payload, length, a.discard != 0);
            break;
        }
        case OpUpdateTexture: {
            UpdateTexture a;
            const uint8_t* payload = read(a);
            sink.updateTexture(texture(a.object), a.region, payload, a.rowPitch, a.slicePitch);
            break;
        }
        case OpCopyTexture: {
            CopyTexture a;
            read(a);
            sink.copyTexture(texture(a.destination), a.to, texture(a.source), a.from);
            break;
        }
        case OpDispatch: {
            Dispatch a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            Buffer* srv[MaxComputeSrv];
            Buffer* uav[MaxComputeUav];
            for (uint32_t i = 0; i < MaxComputeSrv; ++i) srv[i] = buffer(a.srv[i]);
            for (uint32_t i = 0; i < MaxComputeUav; ++i) uav[i] = buffer(a.uav[i]);
            uint32_t constants[MaxComputeConstants] = {};
            if (length) std::memcpy(constants, payload, length < sizeof constants ? length : sizeof constants);
            inPass = false;
            sink.dispatch(static_cast<Pipeline*>(object(a.pipeline)), srv, uav, constants, a.constantCount, a.groups);
            break;
        }
        case OpDrawIndexedInstanced: { DrawInstanced a; read(a); sink.drawIndexedInstanced(a.count, a.instances, a.first, a.baseVertex); break; }
        case OpDrawIndexedIndirect: { DrawIndirect a; read(a); sink.drawIndexedIndirect(buffer(a.object), a.offset, a.maxCount); break; }
        case OpBeginQuery:
        case OpEndQuery: {
            Bind a;
            read(a);
            Query* q = static_cast<Query*>(object(a.object));
            if (op == OpBeginQuery) sink.beginQuery(q);
            else sink.endQuery(q);
            break;
        }
        default:
            return false;
        }
    }
    if (inPass) sink.endPass();
    return true;
}

} // namespace bf2rhi
