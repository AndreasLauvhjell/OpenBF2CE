// [CHOSEN, not recovered] DX11/DX12 renderer: the depth of the solid things first (openbf2.gfx.depthFirst 1 or BF2_DX_DEPTHFIRST=1, off by default). No graphics API here.
//
// The engine draws the ground, then the houses and things over it, then plants. With the shaders of 2026 a pixel costs far more than a corner, and a pixel that is covered later was worked out for
// nothing. The lists of the world pass (Device::depthWindow in d9) are kept until all of them are there. Then every draw of a solid thing goes to the graphics card once without a pixel shader:
// it writes only the depth. After that the lists follow as they are. The card leaves out each pixel that is behind the depth it has already.
//
// The picture stays the same: the depth in front is written a few steps too far away, so a pixel is left out only when it is behind a solid pixel that the lists draw too. That one would have
// covered it. Everything that can break this rule (see build) makes the lists go out as before.
//
// Solid: depth test Less or LessEqual with depth write, no stencil, no blending, all colours, and a pixel shader that neither drops pixels nor writes a depth. A shader whose only `clip`
// is the one of OpenBF2_LodFade.hlsli counts as solid when its switch (OBF2LodFade.w) is off in the draw.
//
// BF2_DX_DEPTHFIRST_CUT=1 (off by default): things with holes too (leaves, fences). They keep their pixel shader in front, without a colour target: the driver of the card throws away what only
// makes the colour, if it does that work. If it does not, this costs more than it saves. Whether the holes are bit for bit the same as in the real draw is up to the driver as well.
#pragma once
#include "RhiCommandStream.h"
#include "RhiDepthFirstSwitch.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace bf2rhi {

inline bool depthFirstCut()
{
    static const bool on = [] { const char* const e = std::getenv("BF2_DX_DEPTHFIRST_CUT"); return e && std::atoi(e) != 0; }();
    return on;
}

// The description of Pipeline::depthOnly for `desc`: how far behind the real depth, in steps of the depth buffer. A negative number is wrong on purpose: solid things then go missing, which proves that the
// depth is really there first.
inline PipelineDesc depthTwinOf(const PipelineDesc& desc)
{
    static const int steps = [] { const char* const e = std::getenv("BF2_DX_DEPTHFIRST_STEPS"); return e ? std::atoi(e) : 4; }();
    PipelineDesc twin = desc;
    if (desc.pixel && desc.pixel->cuts != ShaderCuts::Always) twin.pixel.reset();
    twin.blend = BlendState();
    for (Format& format : twin.colorFormats) format = Format::Unknown;
    twin.raster.depthBias += static_cast<float>(steps) / depthBiasScale(desc.depthFormat == Format::D16, formatIsFloatDepth(desc.depthFormat));
    return twin;
}

// Device-independent facts of a pipeline, and its twin that writes only depth. PipelineCache calls it for each pipeline that it makes.
inline void addDepthTwin(Device& device, const PipelineDesc& desc, Pipeline& pipeline)
{
    DrawFacts& f = pipeline.facts;
    if (desc.pixel && desc.pixel->cuts == ShaderCuts::Gated) {      // BF2_DX_EARLYDEPTH needs it for every pipeline
        f.gated = true;
        f.gateSlot = desc.pixel->gateSlot;
        f.gateOffset = desc.pixel->gateOffset;
    }
    f.depthWrite = desc.depth.test && desc.depth.write;
    const BlendState& b = desc.blend;
    const bool replaces = !b.enable || (b.src == Blend::One && b.dst == Blend::Zero && b.srcAlpha == Blend::One && b.dstAlpha == Blend::Zero && b.op == BlendOp::Add && b.opAlpha == BlendOp::Add);
    if (!b.alphaToCoverage && desc.samples <= 1 && desc.pixel) {
        if (desc.pixel->soft) f.coarse = desc.pixel->soft;
        else if (f.depthWrite && replaces && desc.pixel->cuts != ShaderCuts::Always) f.coarse = CoarseSolid;
    }
    f.known = true;      // also when the switch is off: it may go on later, and a pipeline without a twin is then only a thing that does not go in front
    f.depthTest = desc.depth.test;
    f.stencil = desc.depth.stencil;
    f.compare = desc.depth.compare;
    for (int i = 0; i < 4; ++i) if (desc.colorFormats[i] != Format::Unknown && (desc.blend.writeMask[i] & 8)) f.writesAlpha = true;
    if (!f.depthWrite || f.stencil || (f.compare != Compare::Less && f.compare != Compare::LessEqual) || !desc.vertex || !desc.pixel || desc.depthFormat == Format::Unknown) return;
    if (!replaces || b.alphaToCoverage || desc.raster.fill != Fill::Solid || desc.vertex->bindings.textures) return;
    const bool holes = desc.pixel->cuts == ShaderCuts::Always;
    if (holes && !(depthFirstCut() && desc.pixel->colourOnly)) return;
    bool colour = false;
    for (int i = 0; i < 4; ++i) {
        if (desc.colorFormats[i] == Format::Unknown) continue;
        if ((b.writeMask[i] & 7) != 7) return;
        if (!(b.writeMask[i] & 8)) f.keepsAlpha = true;
        colour = true;
    }
    if (!colour || !depthFirstMode()) return;
    pipeline.depthOnly = device.createPipeline(depthTwinOf(desc));
}

class DepthFirst {
public:
    struct Counts { unsigned draws = 0, solid = 0, holes = 0, cut = 0, changed = 0; };     // solid: all that went in front, with holes or without; cut: the lod change is on; changed: a buffer or texture that these lists write

    // `lists` in the order in which they go out. True: `out` holds the depth of their solid draws into `depth` and goes out right before lists[before]. False: nothing to gain, or not
    // allowed; `why` says it (null = no solid draw).
    bool build(const CommandList* const* lists, size_t count, const Texture* depth, CommandList& out, size_t& before, Counts& counts, const char*& why)
    {
        // A solid pixel that leaves the alpha alone does not cover the alpha of a draw behind it. If the window has both, only the ones that write alpha count as solid.
        needAlpha_ = false;
        bool good = tryBuild(lists, count, depth, out, before, counts, why);
        if (!good && !why && mixedAlpha_) { needAlpha_ = true; good = tryBuild(lists, count, depth, out, before, counts, why); }
        return good;
    }

private:
    bool tryBuild(const CommandList* const* lists, size_t count, const Texture* depth, CommandList& out, size_t& before, Counts& counts, const char*& why)
    {
        mixedAlpha_ = writesAlpha_ = keepsAlpha_ = false;
        out.reset();
        why = nullptr;
        counts = Counts();
        before = count;
        out_ = &out;
        depth_ = depth;
        colour_ = nullptr;
        written_.clear();
        now_ = State();
        sent_ = State();
        started_ = inside_ = drew_ = read_ = false;
        for (size_t i = 0; i < count; ++i) {
            if (!scan(*lists[i], counts, why)) { out.reset(); return false; }
            if (before == count && drew_) before = i;
            if (before == count) { written_.clear(); read_ = false; }       // this list goes out in front of the depth
            else if (read_) { why = "a shader or a copy reads the depth"; out.reset(); return false; }
        }
        out.endPass();
        mixedAlpha_ = writesAlpha_ && keepsAlpha_;
        if (mixedAlpha_) { out.reset(); return false; }
        return counts.solid != 0 && before != count;
    }

    using ObjectRef = std::shared_ptr<Object>;
    struct Constants { const void* data = nullptr; uint64_t gpu = 0; uint32_t size = 0; bool at = false; };
    struct Stream { const ObjectRef* buffer = nullptr; uint32_t offset = 0, stride = 0; };
    // Pointers into the lists, which live longer than this object uses them.
    struct State {
        const ObjectRef* pipeline = nullptr;
        const ObjectRef* index = nullptr;
        bool wide = false;
        uint32_t indexOffset = 0;
        Stream streams[MaxStreams];
        Constants vertex[MaxConstantSlots], pixel[MaxConstantSlots];
        const ObjectRef* textures[MaxTextures] = {};      // of the pixel shader
        const ObjectRef* samplers[MaxTextures] = {};
        Viewport viewport;
        Rect scissor;
        bool hasViewport = false, hasScissor = false;
    };

    static bool same(const Constants& a, const Constants& b) { return a.size == b.size && (a.data == b.data || (a.size && std::memcmp(a.data, b.data, a.size) == 0)); }
    static const Object* objectOf(const ObjectRef* ref) { return ref ? ref->get() : nullptr; }
    bool isWritten(const ObjectRef* buffer) const { return buffer && std::find(written_.begin(), written_.end(), buffer->get()) != written_.end(); }

    // The draw also counts for the rule "covered later by the same lists", so what it cannot promise ends the whole thing (false).
    bool draw(Counts& counts, const char*& why, bool& solid)
    {
        solid = false;
        if (!inside_) return true;
        drew_ = true;
        ++counts.draws;
        const Pipeline* const p = now_.pipeline ? static_cast<const Pipeline*>(now_.pipeline->get()) : nullptr;
        if (!p) return true;
        const DrawFacts& f = p->facts;
        if (!f.known) { why = "a pipeline without facts"; return false; }
        if (f.stencil) { why = "a draw with stencil"; return false; }
        if (f.depthTest && f.compare != Compare::Less && f.compare != Compare::LessEqual && f.compare != Compare::Equal && f.compare != Compare::Never
            && !(f.compare == Compare::Always && !f.depthWrite)) { why = "a depth test that is not Less, LessEqual or Equal"; return false; }
        writesAlpha_ = writesAlpha_ || f.writesAlpha;
        if (!p->depthOnly || (needAlpha_ && f.keepsAlpha)) return true;
        if (f.gated) {
            const Constants& c = now_.pixel[f.gateSlot < MaxConstantSlots ? f.gateSlot : 0];
            float gate = 2.0f;
            if (c.data && f.gateOffset + sizeof gate <= c.size) std::memcpy(&gate, static_cast<const uint8_t*>(c.data) + f.gateOffset, sizeof gate);
            if (!(gate <= 1.5f)) { ++counts.cut; return true; }
        }
        bool changed = isWritten(now_.index);
        for (const Stream& s : now_.streams) changed = changed || isWritten(s.buffer);
        const uint32_t reads = p->depthOnly->pixelBindings.textures;      // 0 without a pixel shader
        for (uint32_t i = 0; i < MaxTextures && !changed; ++i) changed = (reads >> i & 1u) && isWritten(now_.textures[i]);
        if (changed) { ++counts.changed; return true; }
        if (p->depthOnly->pixelBindings.textures || p->depthOnly->pixelBindings.constants) ++counts.holes;
        ++counts.solid;
        keepsAlpha_ = keepsAlpha_ || f.keepsAlpha;
        solid = true;
        send(*p);
        return true;
    }

    void send(const Pipeline& p)
    {
        CommandList& out = *out_;
        if (!started_) {
            PassDesc pass;
            pass.depth = depthRef_;
            out.beginPass(pass);
            started_ = true;
        }
        if (objectOf(sent_.pipeline) != objectOf(now_.pipeline)) out.setPipeline(p.depthOnly);
        sent_.pipeline = now_.pipeline;
        if (now_.hasViewport && (!sent_.hasViewport || std::memcmp(&sent_.viewport, &now_.viewport, sizeof(Viewport)))) { out.setViewport(now_.viewport); sent_.viewport = now_.viewport; sent_.hasViewport = true; }
        if (now_.hasScissor && (!sent_.hasScissor || std::memcmp(&sent_.scissor, &now_.scissor, sizeof(Rect)))) { out.setScissor(now_.scissor); sent_.scissor = now_.scissor; sent_.hasScissor = true; }
        for (uint32_t i = 0; i < MaxStreams; ++i) {
            const Stream& s = now_.streams[i];
            Stream& t = sent_.streams[i];
            if (objectOf(s.buffer) == objectOf(t.buffer) && s.offset == t.offset && s.stride == t.stride) continue;
            out.setVertexBuffer(i, s.buffer ? std::static_pointer_cast<Buffer>(*s.buffer) : BufferRef(), s.offset, s.stride);
            t = s;
        }
        if (objectOf(now_.index) != objectOf(sent_.index) || now_.wide != sent_.wide || now_.indexOffset != sent_.indexOffset) {
            out.setIndexBuffer(now_.index ? std::static_pointer_cast<Buffer>(*now_.index) : BufferRef(), now_.wide, now_.indexOffset);
            sent_.index = now_.index; sent_.wide = now_.wide; sent_.indexOffset = now_.indexOffset;
        }
        for (uint32_t i = 0; i < MaxConstantSlots; ++i) {
            if (!(p.vertexBindings.constants >> i & 1u) || !now_.vertex[i].data) continue;
            const Constants& c = now_.vertex[i];
            if (sent_.vertex[i].data && same(sent_.vertex[i], c)) continue;
            if (c.at) out.setConstantsAt(Stage::Vertex, i, c.data, c.gpu, c.size); else out.setConstants(Stage::Vertex, i, c.data, c.size);
            sent_.vertex[i] = c;
        }
        const ShaderBindings& pixel = p.depthOnly->pixelBindings;
        for (uint32_t i = 0; i < MaxConstantSlots; ++i) {
            const Constants& c = now_.pixel[i];
            if (!(pixel.constants >> i & 1u) || !c.data || (sent_.pixel[i].data && same(sent_.pixel[i], c))) continue;
            if (c.at) out.setConstantsAt(Stage::Pixel, i, c.data, c.gpu, c.size); else out.setConstants(Stage::Pixel, i, c.data, c.size);
            sent_.pixel[i] = c;
        }
        for (uint32_t i = 0; i < MaxTextures; ++i) {
            if ((pixel.textures >> i & 1u) && objectOf(now_.textures[i]) != objectOf(sent_.textures[i])) {
                out.setTexture(Stage::Pixel, i, now_.textures[i] ? std::static_pointer_cast<Texture>(*now_.textures[i]) : TextureRef());
                sent_.textures[i] = now_.textures[i];
            }
            if ((pixel.samplers >> i & 1u) && now_.samplers[i] && objectOf(now_.samplers[i]) != objectOf(sent_.samplers[i])) {
                out.setSampler(Stage::Pixel, i, std::static_pointer_cast<Sampler>(*now_.samplers[i]));
                sent_.samplers[i] = now_.samplers[i];
            }
        }
    }
    void noteWritten(const Object* object) { if (object && std::find(written_.begin(), written_.end(), object) == written_.end()) written_.push_back(object); }

    bool scan(const CommandList& list, Counts& counts, const char*& why)
    {
        using namespace stream;
        const std::vector<uint8_t>& data = list.data();
        const std::vector<ObjectRef>& objects = list.objects();
        const auto object = [&objects](int32_t i) -> const ObjectRef* { return i < 0 ? nullptr : &objects[i]; };
        now_ = State();             // a list starts from the default state
        inside_ = false;
        for (size_t at = 0; at < data.size();) {
            const uint8_t op = data[at++];
            uint32_t size;
            std::memcpy(&size, &data[at], sizeof size);
            at += sizeof size;
            const auto read = [&](auto& arguments) -> const uint8_t* {
                std::memcpy(&arguments, &data[at], sizeof arguments);
                const uint8_t* const payload = data.data() + at + sizeof arguments;
                at += sizeof arguments + size;
                return payload;
            };
            bool solid = false;
            switch (op) {
            case OpBeginPass: {
                Pass a;
                read(a);
                const Object* const depth = objectOf(object(a.depth));
                const Object* const colour = a.colorCount ? objectOf(object(a.color[0])) : nullptr;
                inside_ = depth && depth == depth_;
                std::fill(std::begin(now_.textures), std::end(now_.textures), nullptr);      // as in the backends
                if (!inside_) {
                    for (uint32_t i = 0; i < a.colorCount; ++i) noteWritten(objectOf(object(a.color[i])));
                    noteWritten(depth);
                }
                if (!inside_) {
                    if (colour && colour == colour_) { why = "a pass draws into the picture without the depth"; return false; }
                    break;
                }
                if (static_cast<LoadOp>(a.depthLoad) != LoadOp::Load) { why = "the depth is cleared"; return false; }
                if (!colour || a.colorCount != 1) { why = "a pass with another set of targets"; return false; }
                if (colour_ && colour != colour_) { why = "a second picture with the same depth"; return false; }
                colour_ = colour;
                depthRef_ = std::static_pointer_cast<Texture>(*object(a.depth));
                break;
            }
            case OpEndPass: { uint8_t unused; read(unused); inside_ = false; break; }
            case OpViewport: read(now_.viewport); now_.hasViewport = true; break;
            case OpScissor: read(now_.scissor); now_.hasScissor = true; break;
            case OpClear: { Clear a; read(a); if (inside_) { why = "a clear"; return false; } break; }
            case OpPipeline: { Bind a; read(a); now_.pipeline = object(a.object); break; }
            case OpStencilReference: { uint8_t value; read(value); break; }
            case OpBlendFactor: { float v[4]; read(v); break; }
            case OpVertexBuffer: { VertexBuffer a; read(a); if (a.stream < MaxStreams) now_.streams[a.stream] = { object(a.object), a.offset, a.stride }; break; }
            case OpIndexBuffer: { IndexBuffer a; read(a); now_.index = object(a.object); now_.wide = a.wide != 0; now_.indexOffset = a.offset; break; }
            case OpConstants: {
                Slot a;
                const uint32_t length = size;
                const uint8_t* const payload = read(a);
                if (a.slot < MaxConstantSlots) (static_cast<Stage>(a.stage) == Stage::Vertex ? now_.vertex : now_.pixel)[a.slot] = { payload, 0, length, false };
                break;
            }
            case OpConstantsAt: {
                ConstantsAt a;
                read(a);
                if (a.slot < MaxConstantSlots) (static_cast<Stage>(a.stage) == Stage::Vertex ? now_.vertex : now_.pixel)[a.slot] = { a.data, a.gpu, a.size, true };
                break;
            }
            case OpTexture: {
                Slot a;
                read(a);
                const Object* const texture = objectOf(object(a.object));
                if (texture && texture == depth_) read_ = true;
                if (texture && texture == colour_) { why = "a shader reads the picture"; return false; }
                if (static_cast<Stage>(a.stage) == Stage::Pixel && a.slot < MaxTextures) now_.textures[a.slot] = object(a.object);
                break;
            }
            case OpSampler: { Slot a; read(a); if (static_cast<Stage>(a.stage) == Stage::Pixel && a.slot < MaxTextures) now_.samplers[a.slot] = object(a.object); break; }
            case OpDraw: { Draw a; read(a); if (!draw(counts, why, solid)) return false; if (solid) out_->draw(a.count, a.first); break; }
            case OpDrawIndexed: { Draw a; read(a); if (!draw(counts, why, solid)) return false; if (solid) out_->drawIndexed(a.count, a.first, a.baseVertex); break; }
            case OpDrawIndexedInstanced: { DrawInstanced a; read(a); if (!draw(counts, why, solid)) return false; if (solid) out_->drawIndexedInstanced(a.count, a.instances, a.first, a.baseVertex); break; }
            case OpDrawIndexedIndirect: { DrawIndirect a; read(a); if (inside_) { why = "an indirect draw"; return false; } break; }
            case OpUpdateBuffer: { UpdateBuffer a; read(a); noteWritten(objectOf(object(a.object))); break; }
            case OpUpdateTexture: { UpdateTexture a; read(a); noteWritten(objectOf(object(a.object))); break; }
            case OpCopyTexture: {
                CopyTexture a;
                read(a);
                const Object* const from = objectOf(object(a.source));
                const Object* const to = objectOf(object(a.destination));
                if (from == depth_) read_ = true;
                if (to == depth_ || (colour_ && (to == colour_ || from == colour_))) { why = "a copy of the picture or into the depth"; return false; }
                noteWritten(to);
                break;
            }
            case OpDispatch: { Dispatch a; read(a); why = "a compute shader"; return false; }
            case OpDispatchTextures: { DispatchTextures a; read(a); why = "a compute shader"; return false; }
            case OpForeign: { Foreign a; read(a); why = "work of another library"; return false; }
            case OpBeginQuery: { Bind a; read(a); why = "a count of pixels"; return false; }
            case OpEndQuery: { Bind a; read(a); break; }
            case OpReadTexture: { ReadTexture a; read(a); why = "a picture for the processor"; return false; }
            default: why = "an unknown command"; return false;
            }
        }
        return true;
    }

    CommandList* out_ = nullptr;
    const Object* depth_ = nullptr;
    const Object* colour_ = nullptr;
    TextureRef depthRef_;
    std::vector<const Object*> written_;
    bool needAlpha_ = false, writesAlpha_ = false, keepsAlpha_ = false, mixedAlpha_ = false;
    State now_, sent_;
    bool started_ = false, inside_ = false, drew_ = false, read_ = false;     // read_: the depth itself was read
};

} // namespace bf2rhi
