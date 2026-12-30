// [CHOSEN, not recovered] DX11 renderer: the render hardware interface between the D3D9-shaped layer (and later the
// render passes themselves) and the graphics API. D3D11 implements it now, D3D12 later.
//
// Rules that keep multithreading and D3D12 possible (notes: META dx12-readiness.md):
//  - A CommandList is plain recorded data. It can be filled on any thread, one thread per list, and holds no API
//    object. Constants are copied into the list when they are set.
//  - All state a draw needs is in the list or in an immutable object. A list starts from the default state, so lists
//    can be recorded independently and submitted in any chosen order.
//  - Draws and clears happen inside a pass. Copies and texture updates happen outside; recording one ends the pass.
//  - Every texture rests in the shader-read state (the back buffer in the present state) between passes and copies,
//    so a backend derives all barriers from one list alone, in any submission order.
//  - Only Device::submit and Device::present touch the immediate context. One thread calls them.
//  - Creating resources and state objects is allowed from any thread.
#pragma once
#include "RhiSteady.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace bf2rhi {

enum class Format : uint8_t {
    Unknown, RGBA8, BGRA8, BGRX8, B5G6R5, BGR5A1, BGRA4, R8, RG8, A8, R16, RG16, RGBA16, R16F, RG16F, RGBA16F,
    R32F, RG32F, RGBA32F, RG8Snorm, RGBA8Snorm, BC1, BC2, BC3, D16, D24S8, D32F,
    D32FS8,   // BF2_DX_REVDEPTH: D32_FLOAT_S8X24, the world depth buffer when depth is reversed (1 near, 0 far); see Core/DepthMode.h
    // vertex attribute formats
    Float1, Float2, Float3, Float4, UByte4, UByte4N, Short2, Short4, Short2N, Short4N, BGRA8Vertex, Half2, Half4, UShort2N, UShort4N,
    // textures a compute shader writes (UsageStorage) or a table it reads
    R32Uint, R16Snorm,
    R8Uint,   // the rates of coarse shading (UsageShadingRate)
    // block formats that Direct3D 9 does not have (Platform/Gfx/BlockFormats.h). At the end, because the numbers above are stored in the pipeline files.
    BC4, BC4Snorm, BC5, BC5Snorm, BC6HU, BC6HS, BC7,
    RGB10A2   // the swap chain with HDR10 (Device::setHdrOutput)
};

enum class Stage : uint8_t { Vertex, Pixel };
// Storage: a raw (byte address) buffer a compute shader reads and writes and a draw can read as indirect arguments. BF2_DX12_COMPUTE; D3D12 only (see Device::supportsCompute).
enum class BufferKind : uint8_t { Vertex, Index, Constant, Storage };
enum class Topology : uint8_t { PointList, LineList, LineStrip, TriangleList, TriangleStrip };
enum class Compare : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
enum class StencilOp : uint8_t { Keep, Zero, Replace, IncrSat, DecrSat, Invert, Incr, Decr };
enum class Blend : uint8_t {
    Zero, One, SrcColor, InvSrcColor, SrcAlpha, InvSrcAlpha, DestAlpha, InvDestAlpha, DestColor, InvDestColor,
    SrcAlphaSat, Factor, InvFactor
};
enum class BlendOp : uint8_t { Add, Subtract, RevSubtract, Min, Max };
enum class Cull : uint8_t { None, Front, Back };
enum class Fill : uint8_t { Wireframe, Solid };
enum class Filter : uint8_t { Point, Linear, Anisotropic };
enum class Address : uint8_t { Wrap, Mirror, Clamp, Border, MirrorOnce };

struct RasterState {
    Cull cull = Cull::Back;          // clockwise triangles are front facing, as in D3D9's default
    Fill fill = Fill::Solid;
    bool scissor = false;
    float depthBias = 0.0f, slopeBias = 0.0f; // D3D9 units: fraction of the depth range
};
struct StencilFace {
    StencilOp fail = StencilOp::Keep, depthFail = StencilOp::Keep, pass = StencilOp::Keep;
    Compare compare = Compare::Always;
};
struct DepthState {
    bool test = true, write = true;
    Compare compare = Compare::LessEqual;
    bool stencil = false;
    uint8_t readMask = 0xFF, writeMask = 0xFF;
    StencilFace front, back;
};
struct BlendState {
    bool enable = false;
    Blend src = Blend::One, dst = Blend::Zero, srcAlpha = Blend::One, dstAlpha = Blend::Zero;
    BlendOp op = BlendOp::Add, opAlpha = BlendOp::Add;
    uint8_t writeMask[4] = { 0xF, 0xF, 0xF, 0xF }; // bit 0 red .. bit 3 alpha, per render target
    bool alphaToCoverage = false;                  // coverage from the pixel shader's alpha (only meaningful on a multisampled target)
};
struct SamplerState {
    Filter min = Filter::Point, mag = Filter::Point, mip = Filter::Point;
    Address u = Address::Wrap, v = Address::Wrap, w = Address::Wrap;
    bool noMips = false;       // D3D9 MIPFILTER none
    uint8_t anisotropy = 1;
    float lodBias = 0.0f, minLod = 0.0f;
    float border[4] = { 0, 0, 0, 0 };
};

// Objects behind opaque, reference counted handles. Release by dropping the last reference; a command list keeps what
// it uses alive (a D3D12 backend additionally keeps them until the GPU fence of the frame passes).
// `id` is never reused, so caches can key on it.
struct Object {
    Object();
    virtual ~Object() = default;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    const uint64_t id;
};
// [CHOSEN, not recovered] BF2_DX_CBDIRECT: ordinary (cached) memory of the process that the GPU can read too, see Device::createHostMemory. `gpu`: the address of its first byte for the GPU.
struct HostMemory : Object { uint8_t* cpu = nullptr; uint64_t gpu = 0; uint32_t size = 0; };
struct Buffer : Object { uint32_t size = 0; BufferKind kind = BufferKind::Vertex; bool dynamic = false; };
// What a texture is for, declared at creation. Copying from and to it is always allowed.
enum : uint32_t { UsageSampled = 1, UsageRenderTarget = 2, UsageDepthStencil = 4, UsagePresent = 8,
                 UsageShadingRate = 32, // PassDesc::shadingRate; only when Device::shadingRateTile() is not 0
                 UsageStorage = 16 };   // a compute shader writes it (Device::supportsTextureCompute); single-sample 2D textures only

inline bool formatHasStencil(Format f) { return f == Format::D24S8 || f == Format::D32FS8; }
inline bool formatIsFloatDepth(Format f) { return f == Format::D32F || f == Format::D32FS8; }
inline bool formatHasFewChannels(Format f) { return f == Format::R8 || f == Format::RG8 || f == Format::R16 || f == Format::RG16 || f == Format::R16F || f == Format::RG16F || f == Format::R32F || f == Format::RG32F; }
inline bool formatIsReversedDepth(Format f) { return f == Format::D32FS8; }   // the one place that says which depth buffers hold near = 1
// BF2_DX_REVDEPTH: what the layer turns round for a pass or pipeline whose depth format is reversed. Stencil compares are not depth compares: they stay.
inline Compare reverseDepthCompare(Compare c)
{
    switch (c) {
    case Compare::Less: return Compare::Greater;
    case Compare::LessEqual: return Compare::GreaterEqual;
    case Compare::Greater: return Compare::Less;
    case Compare::GreaterEqual: return Compare::LessEqual;
    default: return c;   // Never, Equal, NotEqual, Always
    }
}
inline Compare depthCompareFor(Compare c, Format depthFormat) { return formatIsReversedDepth(depthFormat) ? reverseDepthCompare(c) : c; }
inline float depthBiasSign(Format depthFormat) { return formatIsReversedDepth(depthFormat) ? -1.0f : 1.0f; }
inline float depthClearFor(float z, Format depthFormat) { return formatIsReversedDepth(depthFormat) ? 1.0f - z : z; }

// D3D9 depth bias is a fraction of the depth range; D3D10+ counts the smallest step of the buffer: 2^16 (D16), 2^24 (D24), and for
// float depth 2^23 (the largest mantissa step below 1.0). [CHOSEN, not recovered] matches the D3D9 reference for fixed-point buffers.
inline float depthBiasScale(int depthFormatIsD16, int depthFormatIsFloat)
{
    return depthFormatIsD16 ? 65536.0f : depthFormatIsFloat ? 8388608.0f : 16777216.0f;
}
// Integer steps for the rasterizer state. A non-zero D3D9 bias never rounds to zero (the engine's -1e-5 on a 16-bit shadow map is
// less than one step; D3D9 hardware still applies a fraction, so round away from zero).
inline int depthBiasSteps(float bias, int isD16, int isFloat)
{
    const float steps = bias * depthBiasScale(isD16, isFloat);
    return static_cast<int>(steps < 0.0f ? -static_cast<int>(-steps + 0.999f) : static_cast<int>(steps + 0.999f));
}
struct Texture : Object {
    uint32_t width = 0, height = 0, depth = 1, levels = 1;
    Format format = Format::Unknown;
    bool cube = false;
    uint32_t usage = UsageSampled;
    uint32_t samples = 1; // multisampled render target or depth buffer (no mips, not sampled); copyTexture from it resolves
};
// The registers a shader reads, one bit per slot. A D3D12 backend builds its descriptor tables from this.
struct ShaderBindings {
    uint32_t constants = 0, textures = 0, samplers = 0;
    uint32_t constantSize[4] = { 0, 0, 0, 0 }; // bytes each constant buffer declares
};
// BF2_DX_DEPTHFIRST (RhiDepthFirst.h): can a pixel shader drop pixels or write a depth of its own? Gated: only when the float at byte `gateOffset` of constant buffer `gateSlot` is above 1.5.
enum class ShaderCuts : uint8_t { Never, Always, Gated };
// Coarse shading (PassDesc::shadingRate): what a draw is. Each kind has its own switch.
enum CoarseKind : uint8_t { CoarseSolid = 1, CoarseSmoke = 2, CoarseWater = 4 };
struct Shader : Object {
    Stage stage = Stage::Vertex;
    ShaderBindings bindings;
    ShaderCuts cuts = ShaderCuts::Always;
    uint8_t soft = 0;                 // CoarseSmoke, CoarseWater: a pixel shader of the 2026 set for smoke and dust, or for water. 0 = something else
    bool colourOnly = false;          // it was read, and its outputs are SV_Target alone: no depth, no coverage
    uint32_t gateSlot = 0, gateOffset = 0;
    uint64_t content[2] = { 0, 0 };   // the checksum of the byte code (RhiPipelineAhead.h: shaderChecksum), 0 = none
    std::shared_ptr<Shader> early;    // BF2_DX_EARLYDEPTH: the same with the depth test in front. EarlyDepthMaker's thread only
    std::shared_ptr<Shader> instanced;   // BF2_DX_INSTANCE (RhiInstanced.h): the same for a group of draws, whose constants stand instancedRows apart. InstanceMaker's thread only
    uint32_t instancedRows = 0;
    virtual const std::vector<uint8_t>* byteCode() const { return nullptr; }
};
using BufferRef = std::shared_ptr<Buffer>;
using TextureRef = std::shared_ptr<Texture>;
using ShaderRef = std::shared_ptr<Shader>;

struct VertexElement {
    const char* semantic;
    uint32_t semanticIndex, stream, offset;
    Format format;
};
struct PipelineDesc {
    ShaderRef vertex, pixel;          // pixel may be empty (depth only)
    std::vector<VertexElement> elements;
    RasterState raster;
    DepthState depth;
    BlendState blend;
    Topology topology = Topology::TriangleList;
    // formats of the pass the pipeline draws into
    Format colorFormats[4] = { Format::Unknown, Format::Unknown, Format::Unknown, Format::Unknown };
    Format depthFormat = Format::Unknown;
    uint32_t samples = 1;             // sample count of the pass the pipeline draws into
};
// BF2_DX_INSTANCE: what a pipeline was made from. The shaders of the description are empty: these two do not keep them.
struct PipelineSource {
    PipelineDesc desc;
    std::weak_ptr<Shader> vertex, pixel;
};
// BF2_DX_DEPTHFIRST: what a pipeline does with the depth, and with which constant its pixel shader starts to drop pixels.
struct DrawFacts {
    bool known = false, depthTest = false, depthWrite = false, stencil = false, gated = false;
    uint8_t coarse = 0;    // CoarseKind: PassDesc::shadingRate may count for it. Solid = it drops no pixel while its gate is off
    bool writesAlpha = false, keepsAlpha = false;   // some target gets alpha / the solid pixel leaves the alpha that is there (a target without alpha, or alpha masked)
    Compare compare = Compare::Always;
    uint32_t gateSlot = 0, gateOffset = 0;
};
struct Pipeline : Object {
    bool compute = false;   // made by createComputePipeline: only CommandList::dispatch takes it
    bool textureCompute = false;   // made by createTextureComputePipeline: only CommandList::dispatchTextures takes it
    Format colorFormats[4] = { Format::Unknown, Format::Unknown, Format::Unknown, Format::Unknown };
    Format depthFormat = Format::Unknown;
    uint32_t samples = 1;
    ShaderBindings vertexBindings, pixelBindings;
    DrawFacts facts;
    std::shared_ptr<Pipeline> early;       // BF2_DX_EARLYDEPTH (RhiEarlyDepth.h): the same with the depth test in front of the pixel shader, for draws whose gate is off. Read it only after earlyReady
    std::atomic<bool> earlyReady{ false };
    // BF2_DX_INSTANCE (RhiInstanced.h): the same for a group of draws. Read `instanced` and its rows only when the state is Ready
    enum : int { NotAsked, Asked, Ready, Never };
    std::shared_ptr<PipelineSource> source;   // what it was made from; empty when the switch is off
    std::shared_ptr<Pipeline> instanced;
    uint32_t instancedRows = 0;
    std::atomic<int> instancedState{ NotAsked };
    std::shared_ptr<Pipeline> depthOnly;   // draws only the depth; empty when this pipeline does not draw a solid thing, or the switch is off
};
enum class QueryKind : uint8_t { Occlusion, Event, Timestamp, TimestampDisjoint,
                                 Picture };   // the pixels of a small texture for the processor, some frames later: Device::createPictureQuery, CommandList::readTexture
// [CHOSEN, not recovered] issued/played: an Event query is reused (the engine's fence ring). Its End is only played on the submit thread, later than the draw thread records it,
// and until then the backend still holds the answer of the round before ("done"). issued is raised when End is recorded (CommandList::endQuery), played when the backend
// plays it; unplayed() is true in between, and every answer is "not done" then. A recorded End that is never played (a list dropped by a reset) stops counting after 2 s.
struct Query : Object {
    QueryKind kind = QueryKind::Event;
    std::atomic<uint32_t> issued{ 0 };
    mutable std::atomic<uint32_t> played{ 0 };   // mutable: unplayed() heals it when the 2 s safety fires
    std::atomic<long long> issuedAt{ 0 };   // steady clock, nanoseconds
    static long long now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    bool unplayed() const
    {
        if (issued.load(std::memory_order_acquire) == played.load(std::memory_order_acquire)) return false;
        if (now() - issuedAt.load(std::memory_order_relaxed) < 2000000000LL) return true;
        // the safety: an End that was recorded and never played. One line each time it fires; it must be 0 in a good run.
        played.store(issued.load(std::memory_order_acquire), std::memory_order_release);
        std::fprintf(stderr, "[TEMP query] an End was recorded and not played for 2 s: the query is released (safety fired)\n");
        return false;
    }
};
using QueryRef = std::shared_ptr<Query>;
struct Sampler : Object {};
using PipelineRef = std::shared_ptr<Pipeline>;
using SamplerRef = std::shared_ptr<Sampler>;

// [CHOSEN, not recovered] Compute (BF2_DX12_COMPUTE, D3D12): one self-contained dispatch. The compute root signature is fixed: constants b0 = up to 16 dwords as root constants, ByteAddressBuffer t0-t3, RWByteAddressBuffer u0-u3
// (root descriptors: no descriptor heap, no textures in this first version). A buffer may not be both srv and uav of one dispatch. A dispatch is outside a pass.
enum : uint32_t { MaxComputeSrv = 4, MaxComputeUav = 4, MaxComputeConstants = 16 };
struct ComputeBindings {
    BufferRef srv[MaxComputeSrv], uav[MaxComputeUav];
    const uint32_t* constants = nullptr;
    uint32_t constantCount = 0;
};
// [CHOSEN, not recovered] A dispatch that reads and writes textures (D3D12). Its root signature is fixed: constants b0 and b1 (copied, at most MaxComputeBlock bytes each), Texture2D t0-t15,
// RWTexture2D u0-u7 (one level each), samplers s0 = point clamp and s1 = linear clamp. A texture may not be read and written by the same dispatch. An empty place reads as zero, and a
// write to it is dropped. Depth textures are read as one float. A dispatch is outside a pass, and the next command sees what it wrote.
enum : uint32_t { MaxComputeTextures = 16, MaxComputeImages = 8, MaxComputeBlock = 2048 };
struct ComputeTextureBindings {
    TextureRef read[MaxComputeTextures], write[MaxComputeImages];
    uint32_t writeLevel[MaxComputeImages] = {};
    const void* constants[2] = { nullptr, nullptr };
    uint32_t constantSize[2] = { 0, 0 };
};
// [CHOSEN, not recovered] Work that code outside this layer records with the native API, in its place among the commands of a list (CommandList::foreign, D3D12 only): a library of a graphics card
// maker that wants the native command list. The object is made once and may be recorded in each frame.
struct ForeignWork : Object {
    // `device` = ID3D12Device*, `list` = ID3D12GraphicsCommandList* (open, no pass), `textures` = ID3D12Resource* or null, in the order of the call. Textures to read come and go in
    // PIXEL_SHADER_RESOURCE | NON_PIXEL_SHADER_RESOURCE, textures to write in UNORDERED_ACCESS. Heaps, root signature, pipeline and targets may be changed: the layer sets its own again.
    // Runs on the submit thread, once each time it was recorded, later than the recording: `values` is a copy of the bytes given then. It must not close, reset or submit the list.
    virtual void record(void* device, void* list, void* const* read, void* const* write, const void* values, uint32_t size) = 0;
};
enum : uint32_t { MaxForeignRead = 8, MaxForeignWrite = 4, MaxForeignValues = 1024 };
struct ForeignCall {
    std::shared_ptr<ForeignWork> work;
    TextureRef read[MaxForeignRead], write[MaxForeignWrite];   // write: UsageStorage
    const void* values = nullptr;
    uint32_t size = 0;
};
// One record of DrawIndexedIndirect arguments, as D3D12_DRAW_INDEXED_ARGUMENTS.
struct DrawIndexedArguments { uint32_t indexCount, instanceCount, firstIndex; int32_t baseVertex; uint32_t firstInstance; };

struct TextureDesc {
    uint32_t width = 1, height = 1, depth = 1, levels = 1;
    Format format = Format::RGBA8;
    bool cube = false;
    uint32_t usage = UsageSampled;
    uint32_t samples = 1; // 2..8: multisampled render target / depth buffer; a backend that cannot do it ignores this (see supportedSamples)
};
struct Region { uint32_t level = 0, face = 0, x = 0, y = 0, z = 0, width = 0, height = 0, depth = 1; };
struct Viewport { float x = 0, y = 0, width = 0, height = 0, minDepth = 0, maxDepth = 1; };
struct Rect { int32_t left = 0, top = 0, right = 0, bottom = 0; };

enum : uint32_t { FramesInFlight = 2 };
enum : uint32_t { MaxTargets = 4, MaxStreams = 9, MaxTextures = 16, MaxConstantSlots = 4 };
enum : uint32_t { ClearColor = 1, ClearDepth = 2, ClearStencil = 4 };

enum class LoadOp : uint8_t { Load, Clear, DontCare };
enum class StoreOp : uint8_t { Store, DontCare };

struct PassColor {
    TextureRef texture; // may be empty
    uint32_t face = 0, level = 0;
    LoadOp load = LoadOp::Load;
    StoreOp store = StoreOp::Store;
    float clear[4] = { 0, 0, 0, 0 };
};
struct PassDesc {
    PassColor color[MaxTargets];
    uint32_t colorCount = 0;
    TextureRef depth; // may be empty
    LoadOp depthLoad = LoadOp::Load;
    StoreOp depthStore = StoreOp::Store;
    float clearDepth = 1.0f;
    uint8_t clearStencil = 0;
    // [CHOSEN, not recovered] Depth test only: the pass binds a read-only view of the depth texture (DX11 D3D11_DSV_READ_ONLY_DEPTH/STENCIL, DX12 DEPTH_READ state with a
    // read-only view), so the same texture may be read by a shader in this pass (soft particles). No depth/stencil writes, no depth clear. Only for a
    // single-sample depth texture created with both UsageDepthStencil and UsageSampled; a backend that cannot ignores it (the texture then reads as zero).
    bool depthReadOnly = false;
    // [CHOSEN, not recovered] Coarse shading: one R8Uint value for each square of Device::shadingRateTile() pixels, 0 = each pixel has its own colour, 1 = one colour for two pixels above each
    // other, 4 = for two beside each other, 5 = for 2 x 2 (D3D12_SHADING_RATE). It counts only for pipelines with a DrawFacts::coarse that is in shadingRateFor; the edges of a triangle stay exact. Empty: all fine.
    TextureRef shadingRate;
    uint8_t shadingRateFor = 0;       // CoarseKind, any of them
};

class CommandList {
public:
    CommandList() = default;
    CommandList(const CommandList&) = delete;
    CommandList& operator=(const CommandList&) = delete;

    void reset();
    bool empty() const { return data_.empty(); }
    // Hands the recorded commands to another list in O(1) (the d9 layer's submit thread takes a frame this way).
    void swap(CommandList& other) { data_.swap(other.data_); objects_.swap(other.objects_); std::swap(inPass_, other.inPass_); }

    // A pass binds its targets and ends an open pass. It clears the texture bindings; pipeline, buffers, samplers and
    // constants survive it.
    void beginPass(const PassDesc& pass);
    void endPass();
    bool inPass() const { return inPass_; }
    // [CHOSEN, not recovered] Splicing support for the d9 layer's deferred draws (BF2_DX_DEFER): the submit thread builds the final list from raw
    // byte ranges of the draw thread's list plus commands it records itself. The objects of the source list move over first, so every
    // object index in the copied bytes stays valid; the pass flag is set by the caller to what the draw thread recorded at that point.
    void takeObjects(CommandList& source) { objects_.swap(source.objects_); }
    // A list that continues another one in the same frame (BF2_DX_PARALLELX) shares its objects, so raw bytes copied from the draw thread's list stay valid.
    void copyObjects(const CommandList& source) { objects_ = source.objects_; }
    void appendBytes(const uint8_t* bytes, size_t size) { data_.insert(data_.end(), bytes, bytes + size); }
    void setInPass(bool open) { inPass_ = open; }
    void setViewport(const Viewport& viewport);
    void setScissor(const Rect& rect);
    // Clears the targets of the pass completely, restricted by nothing.
    void clear(uint32_t flags, const float rgba[4], float depth, uint8_t stencil);
    void setPipeline(const PipelineRef& pipeline);
    void setStencilReference(uint8_t value);
    void setBlendFactor(const float rgba[4]);
    void setVertexBuffer(uint32_t stream, const BufferRef& buffer, uint32_t offset, uint32_t stride);
    void setIndexBuffer(const BufferRef& buffer, bool wide, uint32_t offset);
    void setConstants(Stage stage, uint32_t slot, const void* data, uint32_t size);
    // [CHOSEN, not recovered] BF2_DX_CBDIRECT: the same without a copy into the list. `data` must stay as it is until the list was submitted; with a `gpu` address (0: none, else a multiple of 256
    // inside a HostMemory) until the GPU is done with it (Device::submittedTicket).
    void setConstantsAt(Stage stage, uint32_t slot, const void* data, uint64_t gpu, uint32_t size);
    void setTexture(Stage stage, uint32_t slot, const TextureRef& texture);
    void setSampler(Stage stage, uint32_t slot, const SamplerRef& sampler);
    // Compute (see ComputeBindings). The pipeline must come from Device::createComputePipeline. Ends an open pass.
    void dispatch(const PipelineRef& pipeline, const ComputeBindings& bindings, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ);
    // The same with textures (see ComputeTextureBindings). The pipeline must come from Device::createTextureComputePipeline.
    void dispatchTextures(const PipelineRef& pipeline, const ComputeTextureBindings& bindings, uint32_t groupsX, uint32_t groupsY, uint32_t groupsZ);
    void foreign(const ForeignCall& call);   // see ForeignWork. Ends an open pass
    // maxCount DrawIndexedArguments records from a Storage buffer, drawn with the bound pipeline, vertex and index buffers (inside a pass).
    void drawIndexedIndirect(const BufferRef& arguments, uint32_t offset, uint32_t maxCount);
    // BF2_DX_INSTANCE: one indexed draw of `instances` instances (SV_InstanceID 0..instances-1; no instance-rate stream, no firstInstance).
    void drawIndexedInstanced(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t baseVertex);
    void draw(uint32_t vertices, uint32_t firstVertex);
    void drawIndexed(uint32_t indices, uint32_t firstIndex, int32_t baseVertex);
    void updateBuffer(const BufferRef& buffer, uint32_t offset, const void* data, uint32_t size, bool discard);
    void updateTexture(const TextureRef& texture, const Region& region, const void* data, uint32_t rowPitch,
                       uint32_t slicePitch, uint32_t size);
    void copyTexture(const TextureRef& destination, const Region& to, const TextureRef& source, const Region& from);
    void beginQuery(const QueryRef& query); // not for Event and Timestamp
    void endQuery(const QueryRef& query);
    // [CHOSEN, not recovered] Copies `texture` (one level, one sample) into a query of createPictureQuery with the same size and format. Nobody waits: Device::queryPoll tells when the
    // graphics card is done, then Device::queryData gives the rows without gaps. Ends an open pass.
    void readTexture(const QueryRef& query, const TextureRef& texture);

    // Backend access.
    const std::vector<uint8_t>& data() const { return data_; }
    size_t memory() const { return data_.capacity() + objects_.capacity() * sizeof(objects_[0]); }
    const std::vector<std::shared_ptr<Object>>& objects() const { return objects_; }
    // Puts another object into the argument at byte `at` of data() (RhiEarlyDepth.h).
    void exchangeObject(size_t at, const std::shared_ptr<Object>& object);
    // Moves the references to the end of `out`: no reference count changes. The list must be reset before it is used again.
    void giveObjects(std::vector<std::shared_ptr<Object>>& out)
    {
        out.insert(out.end(), std::make_move_iterator(objects_.begin()), std::make_move_iterator(objects_.end()));
        objects_.clear();
    }

private:
    template<class T> void put(uint8_t op, const T& arguments, const void* payload = nullptr, uint32_t size = 0);
    int32_t keep(const std::shared_ptr<Object>& object);
    uint32_t recent_[256] = {};   // where an object was put last, by its address; an entry counts only if the object really stands there
    std::vector<uint8_t> data_;
    uint32_t roomy_ = 0;          // recordings in a row that used little of data_ (reset)
    std::vector<std::shared_ptr<Object>> objects_;
    bool inPass_ = false;
};

// openbf2.gfx.hdr: what Windows says about a screen. Nits = candela per square metre. 0 = not known.
struct ScreenLight {
    bool known = false;      // the screen was found
    bool hdr = false;        // it shows HDR now: the screen can do it and it is turned on in Windows
    float brightest = 0.0f;  // of a small bright spot
    float white = 0.0f;      // of the white of normal programs (only with hdr)
};

struct DeviceDesc {
    bool debugLayer = false;
    bool software = false; // WARP
    bool gpuValidation = false; // D3D12, with debugLayer
    void (*queueThreadStart)() = nullptr;   // BF2_DX12_QUEUETHREAD: runs on the queue thread now and then (which processors it may use)
};

// [CHOSEN, not recovered] BF2_DX12_CTXRECORD=1: a native command list that a context worker recorded ahead of the submit thread (see Device::recordAhead). Opaque to the caller; the object
// holds the backend's recorder and gives it back when it is destroyed.
struct RecordedList {
    virtual ~RecordedList() = default;
};

class Device {
public:
    virtual ~Device() = default;

    virtual BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) = 0;
    virtual TextureRef createTexture(const TextureDesc& desc) = 0;
    // Presented frames so far. A backend keeps FramesInFlight frames of transient data apart.
    virtual uint64_t frameNumber() const = 0;
    // The sample count a back buffer of `format` can really use: `requested` or the next lower supported one, 1 = none.
    virtual uint32_t supportedSamples(Format format, uint32_t requested) { (void)format; (void)requested; return 1; }
    virtual ShaderRef createShader(Stage stage, const void* bytecode, size_t size) = 0;
    virtual PipelineRef createPipeline(const PipelineDesc& desc) = 0;
    virtual SamplerRef createSampler(const SamplerState& state) = 0;
    // Shader model 6 (RhiSixTwin.h). 66 = the card and Windows take 6.6; below 60: none.
    virtual int shaderModel() const { return 0; }
    // Any thread: a second state for a pipeline that was made from `desc`, with these two shaders (DXIL) in place of its own.
    // `byNumber`: the pixel shader reads its textures as RhiTextureNumbers.h says; only where takesNumbers().
    virtual bool addSix(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel, bool byNumber) { (void)pipeline; (void)desc; (void)vertex; (void)pixel; (void)byNumber; return false; }
    virtual bool takesNumbers() const { return false; }
    // `to` draws with the second state of `from` as well, if there is one.
    virtual void shareSix(Pipeline& from, Pipeline& to) { (void)from; (void)to; }
    // Steady shaders (RhiSteady.h). watchSteady: before addSix, the constants of `pipeline` that may be written into a state of its own. Null: the backend has none. addSteady: that state, as the number
    // count() of the watch; `byNumber` is that of its second state. The caller calls accept() after it. Both on any thread, one at a time for each pipeline.
    virtual std::shared_ptr<SteadyWatch> watchSteady(Pipeline& pipeline, const std::vector<SteadyPart>& parts) { (void)pipeline; (void)parts; return nullptr; }
    virtual bool addSteady(Pipeline& pipeline, const PipelineDesc& desc, const std::vector<uint8_t>& vertex, const std::vector<uint8_t>& pixel) { (void)pipeline; (void)desc; (void)vertex; (void)pixel; return false; }
    // Any thread. Whole frames: the pipelines draw with their second state, or none does. True counts some frames later.
    virtual void useSix(bool on) { (void)on; }
    // Compute and Storage buffers: false/null where the backend has none (D3D11): the caller must refuse its switch, never go on without.
    virtual bool compilesPipelines() const { return false; }   // createPipeline compiles the shaders for the graphics card: worth doing ahead (RhiPipelineAhead.h)
    virtual bool supportsCompute() const { return false; }
    virtual PipelineRef createComputePipeline(const void* bytecode, size_t size) { (void)bytecode; (void)size; return nullptr; }
    // Compute with textures. False also when the card cannot read back every format it can write (typed UAV load), which image filters such as an upscaler need.
    virtual bool supportsTextureCompute() const { return false; }
    // Side of the square of pixels that one value of PassDesc::shadingRate stands for. 0: the card or the backend has no such picture (GeForce GTX 10, Radeon RX 5000, D3D11).
    virtual uint32_t shadingRateTile() const { return 0; }
    // Draws with a rate picture since the last call: all of them, and those for which it counted.
    virtual void takeCoarseDraws(unsigned long long& all, unsigned long long& coarse) { all = coarse = 0; }
    virtual bool supportsForeignWork() const { return false; }   // CommandList::foreign
    // The native device (ID3D12Device*), for code that makes its own objects before it records with ForeignWork. Null where that is not supported.
    virtual void* nativeDevice() { return nullptr; }
    virtual PipelineRef createTextureComputePipeline(const void* bytecode, size_t size) { (void)bytecode; (void)size; return nullptr; }

    // [CHOSEN, not recovered] BF2_DX_CBDIRECT. Memory the draw thread writes like any other and shaders read in place as constant buffers. Null: the backend has none (D3D11), the caller uses
    // ordinary memory. Any thread. Dropping the last reference is safe at any time; writing over data that a submitted list names is not before ticketDone().
    virtual std::shared_ptr<HostMemory> createHostMemory(uint32_t size) { (void)size; return nullptr; }
    // BF2_DX_LOCKPLACE: a vertex or index buffer in the same kind of memory, written by the CPU through `cpu` at any time. The caller keeps the bytes the GPU may still read. Null: not possible here.
    virtual BufferRef createHostBuffer(BufferKind kind, uint32_t size, uint8_t*& cpu) { (void)kind; (void)size; cpu = nullptr; return nullptr; }
    // Submit thread, after a submit: stands for everything given to the backend so far. ticketDone (any thread): the GPU has finished all of it. 0 is always done.
    virtual uint64_t submittedTicket() { return 0; }
    virtual bool ticketDone(uint64_t ticket) { (void)ticket; return true; }
    // Any thread: blocks up to `milliseconds` until the ticket is done (an OS wait, no spinning). False: this backend has no real tickets, so ticketDone says nothing about the GPU.
    virtual bool ticketWait(uint64_t ticket, uint32_t milliseconds) { (void)ticket; (void)milliseconds; return false; }

    virtual void submit(const CommandList& list) = 0;
    // The same for a list the caller resets next: a backend that keeps the objects until the GPU is done takes the references of the list instead of making its own.
    virtual void submitOwned(CommandList& list) { submit(list); }
    // Several lists in order. A backend that records lists in parallel overrides it; the result is the same as submit() one by one.
    virtual void submitBatch(const CommandList* const* lists, size_t count) { for (size_t i = 0; i < count; ++i) submit(*lists[i]); }
    // Lists the backend can record at the same time (0 = none): the caller sends batches only when this is above 0.
    virtual uint32_t parallelWorkers() const { return 0; }
    // [CHOSEN, not recovered] BF2_DX12_CTXRECORD=1 (D3D12 only, off by default): any thread may record a list into a native command list before the submit thread reaches it.
    // `frame` = presents the caller had queued before the list (the frame the list belongs to). Null: not possible now (switch off, the backend is not in that frame yet, the list
    // has queries, dynamic buffers or uploads); the caller sends the list the usual way. submitRecorded() runs on the submit thread, in the order of the lists; false: the frame had
    // moved on, nothing was sent, the caller submits the list the usual way.
    virtual bool recordsAhead() const { return false; }
    virtual std::shared_ptr<RecordedList> recordAhead(const CommandList& list, uint64_t frame) { (void)list; (void)frame; return nullptr; }
    virtual bool submitRecorded(RecordedList& recorded, uint64_t frame) { (void)recorded; (void)frame; return false; }
    // [CHOSEN, not recovered] BF2_DX12_EXECMERGE=1: like submitRecorded, but the native list is only collected (at most 8); flushRecorded() sends the collected lists with ONE ExecuteCommandLists and ONE Signal.
    // Submit thread only, under the caller's gpu mutex; the caller flushes before any other submit, before a present and at the end of its batch. Default: no merging.
    virtual bool submitRecordedMerge(RecordedList& recorded, uint64_t frame) { return submitRecorded(recorded, frame); }
    virtual void flushRecorded() {}
    // [CHOSEN, not recovered] BF2_DX12_EXECLAZY (D3D12): a finished list may stay in the open native list while the submit thread has more work waiting, so one ExecuteCommandLists carries several
    // lists. True: the caller has to call sendHeld() before it waits for work. Submit thread only, under the caller's gpu mutex.
    virtual bool holdsLists() const { return false; }
    // Where the submit thread's time went since the last call, in performance counter ticks: sending lists, the present call, waiting for the graphics card. False: the backend does not measure it.
    struct SubmitTimes { uint64_t execute = 0, present = 0, wait = 0, executes = 0, signals = 0; };
    virtual bool takeSubmitTimes(SubmitTimes& out) { (void)out; return false; }
    virtual void sendHeld() {}
    virtual QueryRef createQuery(QueryKind kind) = 0;
    virtual QueryRef createPictureQuery(uint32_t width, uint32_t height, Format format) { (void)width; (void)height; (void)format; return nullptr; }   // QueryKind::Picture
    // False while the result is not ready. Occlusion: uint64 samples. Event: int32 1. Timestamp: uint64.
    // TimestampDisjoint: { uint64 frequency; int32 disjoint; }. `flush` sends queued work to the GPU first.
    virtual bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) = 0;
    // [CHOSEN, not recovered] BF2_DX_FASTQUERY. Lock-free answer for an Event query that the backend can give from an atomic number alone:
    // 1 = done, 0 = not done yet, -1 = this call cannot tell (use queryData). Callable from any thread.
    virtual int queryPoll(const QueryRef& query) { (void)query; return -1; }
    // [TEMP] BF2_DX_INPUTLAT: frames the GPU has been given and not finished (0 = this backend cannot tell). Callable from the draw thread.
    virtual uint32_t framesNotFinished() { return 0; }
    // [TEMP] BF2_DX_INPUTLAT: how many presents the GPU has finished (the signal after each Present has passed); UINT64_MAX = this backend cannot tell. Callable from the draw thread.
    virtual uint64_t presentsFinished() { return UINT64_MAX; }
    // Blocks up to `milliseconds` until the Event query is done (an OS wait, no spinning). Callable from any thread; returns at once where unsupported.
    virtual void queryWait(const QueryRef& query, uint32_t milliseconds) { (void)query; (void)milliseconds; }
    // Waits for the GPU. `out` receives tightly packed rows.
    virtual bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) = 0;
    virtual bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) = 0;

    // The window's back buffer. resize() invalidates the returned texture.
    virtual TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) = 0;
    virtual TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) = 0;
    virtual bool present(uint32_t interval) = 0;
    // [CHOSEN, not recovered] openbf2.gfx.hdr. With true the next createSwapChain or resizeSwapChain makes an HDR10 chain: Format::RGB10A2, and Windows reads its numbers as SMPTE ST 2084 with
    // the colours of BT.2020. If Windows refuses, the texture has Format::BGRA8 as always: look at its format. False: the backend has no HDR.
    virtual bool setHdrOutput(bool on) { return !on; }
    // The screen that `monitor` (HMONITOR) names. `again` asks Windows, which takes some milliseconds; without it false comes back while the last answer still holds, and nothing is written.
    virtual bool screenLight(void* monitor, bool again, ScreenLight& out) { (void)monitor; (void)again; (void)out; return false; }
    // Alt+Tab out of full screen (d9/D9FullScreen.h). While hidden, present() ends the frame but shows nothing. Any thread, does not wait.
    virtual void hideWindow(bool hidden) { (void)hidden; }
    // True while a picture is on its way to the window. DXGI may need the thread of the window for it, so that thread must not wait for the end.
    virtual bool showing() { return false; }
    // The swap chain gives the screen back. Only a new swap chain can show something after it. On the thread of the window, with no work of another thread in between.
    virtual void leaveFullScreen() {}
    virtual bool inFullScreen() { return false; }

    virtual const std::string& adapterName() const = 0;
    // How the graphics card is doing, for the watchdog: any thread may keep it and ask, also when another thread hangs in the driver and while the device ends. Null: the backend has none.
    struct Health {
        virtual ~Health() = default;
        virtual std::string text() = 0;   // may block when the driver hangs
    };
    virtual std::shared_ptr<Health> health() { return nullptr; }
    // BF2_DX_MEMLOG: one line about the memory of the backend (graphics memory in use and allowed, upload memory kept). Any thread.
    virtual std::string memoryText() { return std::string(); }
    virtual std::string lastError() const = 0;
    // Messages of the debug layer since the last call (errors and warnings only).
    virtual std::vector<std::string> debugMessages() = 0;
};

std::unique_ptr<Device> createD3D11Device(const DeviceDesc& desc, std::string& error);
std::unique_ptr<Device> createD3D12Device(const DeviceDesc& desc, std::string& error);

} // namespace bf2rhi
