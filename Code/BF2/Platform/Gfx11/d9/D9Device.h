// [CHOSEN, not recovered] DX11 renderer: IDirect3D9 and IDirect3DDevice9 of the D3D9 shaped layer.
#pragma once
#include "D9Internal.h"
#include "D9CoarseShading.h"
#include "D9FullScreen.h"
#include "D9HdrOutput.h"
#include "FrameFinishWatch.h"
#include "../DrawRunApi.h"
#include "../fx/Sm5Compiler.h"
#include "../rhi/RhiDepthFirst.h"
#include "../rhi/RhiPipelineAhead.h"
#include "../rhi/RhiPipelineCache.h"
#include "../../../Core/Mt/SpinSignal.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace bf2d9 {

// ------------------------------------------------------------------------------------------------ shaders

// `integer`: the vertex shader declares this input as int/uint (the nametag's int4 BLENDINDICES): D3D9 UBYTE4 data must then reach it as
// integers, not converted to floats.
struct InputElement { std::string semantic; uint32_t index; bool integer = false; };

// GetFunction of the shader interfaces: the D3D11 byte code.
inline HRESULT functionBytes(const bf2fx::Bytes& code, void* out, UINT* size)
{
    if (!size) return D3DERR_INVALIDCALL;
    if (!out) {
        *size = static_cast<UINT>(code.size());
        return D3D_OK;
    }
    if (*size < code.size()) return D3DERR_INVALIDCALL;
    std::memcpy(out, code.data(), code.size());
    return D3D_OK;
}

// [CHOSEN, not recovered] BF2_DX_FRAMEMEM=1 (deferred draws only, off by default): effect constant blocks are packed into per-job memory and the draw packets point at
// them, instead of vector -> shader vector -> packet vector copies. See META/notes/graphics/dx12/frame-memory-design-2026-12-23.md for the lifetime rules.
// Arena header: never freed (headers are pooled and reused), so a block can ask after its arena even when the arena object is gone. `generation` goes up at every reset and when the arena
// is destroyed: a FrameBlock names (header, generation) and is readable exactly while the two still match, whichever device wrote or reads it.
struct ArenaHeader { std::atomic<uint64_t> generation{ 1 }; };
ArenaHeader* acquireArenaHeader();
void releaseArenaHeader(ArenaHeader* header);   // bumps the generation first
// A FrameBlock lives in the arena of one job. `epoch` (the writing device's Device::frameEpoch_) only says how recently it was packed (frameBlockFresh); whether the memory is still there is the header.
struct FrameBlock {
    const uint8_t* data = nullptr;
    uint32_t size = 0;                        // 0: no block (the shader's vector is the source)
    uint64_t epoch = 0;
    const ArenaHeader* header = nullptr;
    uint64_t generation = 0;
    bool readable() const { return header && header->generation.load(std::memory_order_acquire) == generation; }
};
// Bump memory in pages that never move: a pointer stays valid until reset(). Written by the draw thread only; read by the thread that consumes the job.
// [CHOSEN, not recovered] BF2_DX_CBDIRECT=1: with `gpu` set the pages are memory that shaders read in place (Device::createHostMemory), so a constant block is written once and never copied again.
// The arena may then be reset only when the GPU is done with the job (LimboEntry::ticket).
class FrameArena {
public:
    explicit FrameArena(bf2rhi::Device* gpu = nullptr) : gpu_(gpu), header_(acquireArenaHeader()) {}
    ~FrameArena() { releaseArenaHeader(header_); }
    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;
    const ArenaHeader* header() const { return header_; }
    uint64_t generation() const { return header_->generation.load(std::memory_order_acquire); }
    uint8_t* alloc(size_t bytes) { return take(bytes, 64); }
    // A block that a constant buffer slot may point at: the GPU wants multiples of 256.
    uint8_t* allocBlock(size_t bytes) { return take(bytes, gpu_ ? 256 : 64); }
    // The vertex constants of draws that follow each other. BF2_DX_INSTANCE: they stand one right behind the other, so that a group of draws can read them as one array; everything else goes elsewhere.
    uint8_t* allocVertexBlock(size_t bytes)
    {
        const size_t need = (bytes + 255) & ~size_t(255);
        if (!gpu_ || !bf2rhi::instanceGroup() || need > kLane / 4) return allocBlock(bytes);
        if (laneLeft_ < need) { lane_ = allocBlock(kLane); laneLeft_ = kLane; }
        uint8_t* const at = lane_;
        lane_ += need;
        laneLeft_ -= need;
        return at;
    }
    // True when `at` lies in this arena. `gpu`: its address for shaders, 0 when the page is ordinary memory.
    bool locate(const uint8_t* at, uint64_t& gpu) const
    {
        for (const Page& p : pages_)
            if (at >= p.base && at < p.base + p.size) { gpu = p.host ? p.host->gpu + static_cast<uint64_t>(at - p.base) : 0; return true; }
        gpu = 0;
        return false;
    }
    // All pointers handed out so far become invalid. BF2_DX_FRAMEMEM_POISON=1 fills the memory with 0xDD first, so a late reader shows itself.
    void reset(bool poison)
    {
        header_->generation.fetch_add(1, std::memory_order_acq_rel);   // before the memory is touched: every block of this arena stops being readable
        for (Page& p : pages_) { if (poison) std::memset(p.base, 0xDD, p.used); p.used = 0; }
        cursor_ = 0;
        lane_ = nullptr;
        laneLeft_ = 0;
    }
    size_t capacity() const { size_t n = 0; for (const Page& p : pages_) n += p.size; return n; }
private:
    static const size_t kPage = size_t(256) * 1024, kLane = size_t(32) * 1024;
    struct Page { std::unique_ptr<uint8_t[]> mem; std::shared_ptr<bf2rhi::HostMemory> host; uint8_t* base = nullptr; size_t size = 0, used = 0; };
    uint8_t* take(size_t bytes, size_t alignment)   // alignment: a power of two
    {
        const size_t need = (bytes + alignment - 1) & ~(alignment - 1);
        while (cursor_ < pages_.size()) {
            Page& p = pages_[cursor_];
            const size_t from = (p.used + alignment - 1) & ~(alignment - 1);
            if (from <= p.size && p.size - from >= need) { p.used = from + need; return p.base + from; }
            ++cursor_;
        }
        Page p;
        p.size = need > kPage ? need : kPage;
        if (gpu_) p.host = gpu_->createHostMemory(static_cast<uint32_t>(p.size));
        if (p.host) {
            p.base = p.host->cpu;
        } else {   // no such memory in this backend: the translation copies the blocks as before
            p.mem.reset(new uint8_t[p.size + 64]);
            p.base = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(p.mem.get()) + 63) & ~uintptr_t(63));
        }
        p.used = need;
        pages_.push_back(std::move(p));
        cursor_ = pages_.size() - 1;
        return pages_.back().base;
    }
    bf2rhi::Device* gpu_;
    std::vector<Page> pages_;
    size_t cursor_ = 0;
    uint8_t* lane_ = nullptr;      // allocVertexBlock: the rest of its piece
    size_t laneLeft_ = 0;
    ArenaHeader* header_;
};

// Moves when a vertex or pixel shader goes away: what threads remember about shaders by address (Device::linkShared) is not valid any more.
inline std::atomic<uint32_t>& shadersGone() { static std::atomic<uint32_t> n{ 1 }; return n; }

class VertexShader final : public Com<Stub_IDirect3DVertexShader9, IDirect3DVertexShader9> {
public:
    ~VertexShader() override { shadersGone().fetch_add(1, std::memory_order_acq_rel); }
    const uint64_t serial = nextSerial();
    FrameBlock frameBlock;                    // BF2_DX_FRAMEMEM: the block the effect packed last (size 0: use `constants`)
    bf2fx::Bytes code;                        // DXBC
    bf2rhi::ShaderRef shader;
    std::vector<bf2gfx11::Varying> outputs;
    std::vector<InputElement> inputs;
    std::string layout;                       // identifies the output signature for pixel shader linking
    // Constant buffer filled by an effect. Without one the device registers are the buffer (register(cN) source).
    bool effectConstants = false;
    std::vector<uint8_t> constants;
    uint32_t constantSize = 0;
    HRESULT STDMETHODCALLTYPE GetFunction(void* out, UINT* size) override { return functionBytes(code, out, size); }
};

class PixelShader final : public Com<Stub_IDirect3DPixelShader9, IDirect3DPixelShader9> {
public:
    ~PixelShader() override { shadersGone().fetch_add(1, std::memory_order_acq_rel); }
    // The largest constant buffer of any link of this shader, 0 = not linked yet (written by the translating thread, read by the capturing thread).
    // captureDraw copies only that many device registers for a shader without an effect block. [CHOSEN, not recovered]
    std::atomic<uint32_t> linkedConstantMax{ 0 };
    FrameBlock frameBlock;                    // BF2_DX_FRAMEMEM: see VertexShader
    bf2fx::Bytes code;                        // DXBC as compiled
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    bool effectConstants = false;
    std::vector<uint8_t> constants;

    struct Linked {
        bf2rhi::ShaderRef shader;
        std::vector<std::pair<uint32_t, uint32_t>> slots; // (D3D9 stage, texture register)
        uint32_t constantSize = 0;
        bool usesDeviceRegisters = false;     // asm block: cbuffer bf2_c is c0..c7
        std::vector<uint32_t> usedRows;       // [CHOSEN, not recovered] rows of cb0 the pixel shader reads (bit per 16 bytes); filled with BF2_DX_ROWMASK=1
        bool rowsDynamic = false;             // a read with a run time index: all rows count
    };
    std::map<std::string, Linked> linked;     // vertex layout + post process
    // Last successful lookup of linked: the same vertex layout + alpha test + fog again costs one string compare, no key and no map search.
    std::string lastLayout;
    unsigned lastAlpha = 0, lastFog = 0;
    Linked* lastLinked = nullptr;
    HRESULT STDMETHODCALLTYPE GetFunction(void* out, UINT* size) override { return functionBytes(code, out, size); }
};
// Q1: the key of a device shader in the per-context constant blocks (the address of the shader object itself, the same where the effect packs and where D9Draw reads).
inline const void* shaderKey(IUnknown* object, bool vertex)
{
    return vertex ? static_cast<const void*>(static_cast<VertexShader*>(static_cast<IDirect3DVertexShader9*>(object)))
                  : static_cast<const void*>(static_cast<PixelShader*>(static_cast<IDirect3DPixelShader9*>(object)));
}

class VertexDeclaration final : public Com<Stub_IDirect3DVertexDeclaration9, IDirect3DVertexDeclaration9> {
public:
    const uint64_t serial = nextSerial();
    std::vector<D3DVERTEXELEMENT9> elements;  // without the end marker
    HRESULT STDMETHODCALLTYPE GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count) override;
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    Device* device = nullptr;
};

class Query final : public Com<Stub_IDirect3DQuery9, IDirect3DQuery9> {
public:
    D3DQUERYTYPE type = D3DQUERYTYPE_EVENT;
    bf2rhi::QueryRef query;
    Device* device = nullptr;
    bool flushed = false;
    uint64_t issuedFrame = 0;   // Device::frameCount at the last Issue
    unsigned polls = 0;   // BF2_DX_FASTQUERY: polls of the last Event wait
    HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice9** out) override;
    D3DQUERYTYPE STDMETHODCALLTYPE GetType() override { return type; }
    DWORD STDMETHODCALLTYPE GetDataSize() override;
    HRESULT STDMETHODCALLTYPE Issue(DWORD flags) override;
    HRESULT STDMETHODCALLTYPE GetData(void* out, DWORD size, DWORD flags) override;
};

// ------------------------------------------------------------------------------------------------ state

enum : uint32_t { kStages = 20, kVertexStage0 = 16, kStreams = 8 };

constexpr uint32_t kContextSlots = 28;   // openbf2.mt.drawContexts: recording contexts of one owner device (RendDX9/DrawListContexts.cpp has the same number of workers)

struct State {
    DWORD render[256] = {};
    DWORD sampler[kStages][14] = {};
    DWORD stage[8][33] = {};
    IDirect3DBaseTexture9* textures[kStages] = {};
    VertexBuffer* streams[kStreams] = {};
    UINT streamOffset[kStreams] = {}, streamStride[kStreams] = {};
    IndexBuffer* indices = nullptr;
    VertexDeclaration* declaration = nullptr;
    DWORD fvf = 0;
    VertexShader* vertexShader = nullptr;
    PixelShader* pixelShader = nullptr;
    float vertexF[256][4] = {};
    float pixelF[224][4] = {};
    int vertexI[16][4] = {}, pixelI[16][4] = {};
    BOOL vertexB[16] = {}, pixelB[16] = {};
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    float clipPlane[6][4] = {};
    D3DMATERIAL9 material = {};
    std::map<DWORD, D3DMATRIX> transforms;
    std::map<DWORD, D3DLIGHT9> lights;
    std::map<DWORD, BOOL> lightEnabled;
};

// A state block holds either the whole state (D3DSBT_ALL) or the values set between Begin and EndStateBlock. The
// mask then has one byte for every byte of State; the three maps at its end are taken as whole objects.
class StateBlock final : public Com<Stub_IDirect3DStateBlock9, IDirect3DStateBlock9> {
public:
    StateBlock(Device* device);
    ~StateBlock() override;
    HRESULT STDMETHODCALLTYPE Capture() override;
    HRESULT STDMETHODCALLTYPE Apply() override;
    void record(State values, std::vector<uint8_t> mask);

private:
    void take(State& to, const State& from) const;

    Device* device_;
    State state_;
    std::vector<uint8_t> mask_; // empty: everything
};

// ------------------------------------------------------------------------------------------------ device

// Shaders the layer's D3DXCompileShader produced. CreateVertexShader/CreatePixelShader receive the same bytes.
void compiledMemory(size_t& count, size_t& bytes);   // BF2_DX_MEMLOG: the registry of compiled shaders (byte code only)
void registerCompiled(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source);
bool findCompiled(const DWORD* function, bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource>& source);

class Direct3D final : public Com<Stub_IDirect3D9, IDirect3D9> {
public:
    UINT STDMETHODCALLTYPE GetAdapterCount() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER9* out) override;
    UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT adapter, D3DFORMAT format) override;
    HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT adapter, D3DFORMAT format, UINT mode, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, BOOL) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type,
                                                D3DFORMAT format) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE type,
                                                         DWORD* quality) override;
    HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override;
    HRESULT STDMETHODCALLTYPE CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9* out) override;
    HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT) override;
    HRESULT STDMETHODCALLTYPE CreateDevice(UINT adapter, D3DDEVTYPE type, HWND window, DWORD behavior,
                                           D3DPRESENT_PARAMETERS* parameters, IDirect3DDevice9** out) override;
    bool debugLayer = false, d3d12 = false, gpuValidation = false;
};

class SwapChain;

// [CHOSEN, not recovered] Deferred draws (BF2_DX_DEFER=1, needs and switches on the submit thread). The draw thread records a draw as a
// DrawPacket: a copy of everything the translation reads (render states, samplers, textures, constant blocks, vertex layout) plus the
// pointers of the two shaders, which it holds until the frame is done. The submit thread does the rest (pixel shader link, pipeline lookup,
// state, constants, textures) while it builds the list: the draw thread's own list holds only what depends on live data (vertex and index
// buffer binds, the draws themselves, buffer and texture updates, queries, copies). Items say where in that list the submit thread inserts
// what; see Device::expand.
// [CHOSEN, not recovered] BF2_DX_PACKSTATE=1|2 (off by default; 2 = packets also keep their own copy and translate compares): the render and sampler states a draw saw are kept once per job, a new entry
// only when they differ from the last one. A packet names its entries by index. The draw thread owns the lists until enqueue() hands them to the job.
struct RenderSnap { DWORD v[256]; };
struct SamplerSnap { DWORD v[kStages][14]; };
// [CHOSEN, not recovered] BF2_DX_DRAWRUN (DrawRunApi.h): a draw recorded as a change to the draw before. The records stand in the job arena behind the packet they belong to (DrawPacket::run),
// their references in the packet (runTextures, runBuffers); plain data, so nothing has to be destroyed.
struct RunTexture { uint32_t stage, ref; };
struct RunStream { uint32_t stream, ref, offset, stride; };
struct RunDraw {
    const uint8_t* block[2];                  // vertex, pixel: the whole new constant block, null = as before (the sizes are those of the packet)
    const RunTexture* textures;
    const RunStream* streams;
    uint32_t textureCount, streamCount;
    uint32_t indexBuffer;                     // runBuffers, kNoRef = as before
    uint32_t indexWide;
    uint32_t count, first;
    int32_t base;
};
struct DrawPacket {
    VertexShader* vs = nullptr;
    PixelShader* ps = nullptr;
    D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST;
    bf2gfx11::PostProcess post;
    uint32_t missing = 0;
    uint8_t x8Mask = 0;                       // bit i: colour target i is an X8R8G8B8 image
    std::vector<bf2rhi::VertexElement> elements;
    uint64_t elementsFrom = 0;                // BF2_DX_CAPFAST: serial of the ElementPlan that `elements` was copied from (0: unknown)
    DWORD render[256];
    DWORD sampler[kStages][14];
    bf2rhi::TextureRef texture[kStages];      // empty when the stage has no GPU texture
    // [CHOSEN, not recovered] BF2_DX_PACKREF=1|2 (off by default; 2 = both ways, translate compares): byIndex packets hold no reference counted pointers; they name entries of the job's lists
    // (texRefs, bufRefs), each object once per job. kNoRef = nothing bound. A context keeps the old way (its objects are shared with the owner thread).
    static constexpr uint32_t kNoRef = 0xFFFFFFFFu;
    bool byIndex = false;
    bool snapState = false;                   // BF2_DX_PACKSTATE: render/sampler are not copied here, renderIdx/samplerIdx name the job's entries
    uint32_t renderIdx = 0, samplerIdx = 0;
    uint32_t textureIdx[kStages];
    uint32_t indexBufferIdx = kNoRef;
    bool vertexStageBound[4] = {};            // vertex texture stages that have a texture bound at all
    D3DVIEWPORT9 viewport = {};
    RECT scissor = {};
    std::vector<uint8_t> vertexData;          // what goes to vertex constant slot 0
    std::vector<uint8_t> pixelEffect;         // the pixel shader's effect block (when it has one)
    const uint8_t* vertexBlock = nullptr;     // BF2_DX_FRAMEMEM: when set, the constants live in the job's arena and vertexData is not used
    uint32_t vertexBlockSize = 0;
    const uint8_t* pixelBlock = nullptr;      // likewise for pixelEffect
    uint32_t pixelBlockSize = 0;
    std::vector<uint8_t> pixelRegisters;      // the device registers c0.. the pixel shader may read
    bool pixelEffectBlock = false;
    // what the draw call bound and drew
    struct Stream { bf2rhi::BufferRef buffer; uint32_t bufferIdx = 0xFFFFFFFFu; uint32_t offset = 0, stride = 0; bool set = false; };
    Stream stream[kStreams];
    bf2rhi::BufferRef indexBuffer;
    bool indexSet = false, indexWide = false, indexed = false;
    uint32_t indexOffset = 0, count = 0, first = 0;
    int32_t base = 0;
    // BF2_DX_DRAWRUN: the draws that follow this one as changes
    const RunDraw* run = nullptr;
    uint32_t runCount = 0;
    std::vector<bf2rhi::TextureRef> runTextures;   // only when the packet is not byIndex: the run of a byIndex packet names entries of the job's lists too
    std::vector<bf2rhi::BufferRef> runBuffers;
    void clearRun() { run = nullptr; runCount = 0; runTextures.clear(); runBuffers.clear(); }
};
// [CHOSEN, not recovered] BF2_DX_SMALLPACKET step c: the one reader translateDraw works from. Every packet kind fills it; translateDraw has a single path. It holds references into the packet,
// so it must not outlive it. Textures, streams and the index buffer are asked for by slot (they live in the job lists, or in the packet when it is not byIndex).
struct PacketView {
    explicit PacketView(const DrawPacket& k)
        : packet(k), vs(k.vs), ps(k.ps), type(k.type), post(k.post), missing(k.missing), x8Mask(k.x8Mask), elementsFrom(k.elementsFrom), elements(k.elements),
          viewport(k.viewport), scissor(k.scissor), vertexBlock(k.vertexBlock), vertexBlockSize(k.vertexBlockSize), vertexData(k.vertexData), pixelEffectBlock(k.pixelEffectBlock),
          pixelBlock(k.pixelBlock), pixelBlockSize(k.pixelBlockSize), pixelEffect(k.pixelEffect), pixelRegisters(k.pixelRegisters), indexSet(k.indexSet), indexWide(k.indexWide),
          indexed(k.indexed), indexOffset(k.indexOffset), count(k.count), first(k.first), base(k.base) {}
    const DrawPacket& packet;                 // the full packet; a small packet will not have one, its fields below come from its own storage
    VertexShader* vs; PixelShader* ps;
    D3DPRIMITIVETYPE type;
    const bf2gfx11::PostProcess& post;
    bool missing; uint8_t x8Mask;
    uint64_t elementsFrom;
    const std::vector<bf2rhi::VertexElement>& elements;
    const D3DVIEWPORT9& viewport;
    const RECT& scissor;
    const uint8_t* vertexBlock; uint32_t vertexBlockSize;
    const std::vector<uint8_t>& vertexData;
    bool pixelEffectBlock;
    const uint8_t* pixelBlock; uint32_t pixelBlockSize;
    const std::vector<uint8_t>& pixelEffect;
    const std::vector<uint8_t>& pixelRegisters;
    bool indexSet, indexWide, indexed;
    uint32_t indexOffset, count, first;
    int32_t base;
    bool vertexStageBound(uint32_t i) const { return packet.vertexStageBound[i]; }
    bool streamSet(uint32_t s) const { return packet.stream[s].set; }
    uint32_t streamOffset(uint32_t s) const { return packet.stream[s].offset; }
    uint32_t streamStride(uint32_t s) const { return packet.stream[s].stride; }
};
struct DeferredItem {

    enum Kind : uint8_t { Draw, Pass, Invalidate } kind = Draw;
    bool passOpenBefore = false;              // the draw thread's list had an open pass at this point
    bool inQuery = false;                     // a Begin/End query was open at this draw: BF2_DX_PARALLELX never splits it from its End (a query cannot cross lists)
    uint32_t offset = 0;                      // byte position in the draw thread's list
    uint32_t index = 0;                       // DrawPacket (Draw) or PassDesc (Pass)
};

class Device final : public Com<Stub_IDirect3DDevice9, IDirect3DDevice9>, public bf2drawrun::Recorder {
public:
    // BF2_DX_DRAWRUN, see DrawRunApi.h
    bool runOpen(unsigned draws, bool check, const void* const shader[2], const unsigned char* block[2], unsigned size[2]) override;
    unsigned char* runMemory(unsigned bytes, bool vertex) override { return frameAlloc(bytes, vertex); }
    bool runDraw(const bf2drawrun::Draw& draw) override;
    bool runCompare() override;
    Device(Direct3D* parent, std::unique_ptr<bf2rhi::Device> gpu);
    // [CHOSEN, not recovered] M12c recording context (alternative B): a second Device that shares the owner's GPU backend, resources and D3D9 objects but
    // owns its own state, targets, list, items, packets and elision state. It records one engine list on a worker thread (beginChildFrame ... play ...
    // endChildFrame); the owner joins the finished recordings in slot order (joinChildren) and translates and submits them like any other job. It never
    // submits itself. Nothing creates one until the engine hook exists (BF2_DX_CONTEXTS, off by default); see META/notes/graphics/dx12/m12c-*.md.
    Device(Device& owner, uint32_t slot);
    ~Device() override;
    bool init(HWND window, D3DPRESENT_PARAMETERS& parameters);

    bf2rhi::Device& gpu() { return *gpuRef_; }
    // BF2_DX_FRAMEMEM: true when effect constants of this device are packed into the job's arena (deferred draws, not a recording context, switch on).
    bool frameMemOn() const { return frameMem_; }
    void stateReplaced() { ++renderVersion_; ++samplerVersion_; ++textureVersion_; ++viewVersion_; ++registerVersion_; }   // the whole state was assigned or rewritten behind SetRenderState/SetSamplerState
    bool onDrawThread() const { return drawThreadId_.load(std::memory_order_relaxed) == GetCurrentThreadId(); }   // the thread that last presented this device
    void markPresentThread() { drawThreadId_.store(GetCurrentThreadId(), std::memory_order_relaxed); }
    bool hasFrameArena() const { return arena_ != nullptr; }
    ContextConstants* constantSlotIfAny(const void* shader) { const auto it = constantSlots_.find(shader); return it == constantSlots_.end() ? nullptr : &it->second; }
    uint64_t frameEpoch() const { return frameEpoch_; }
    // The frames presented so far, counted on the owner at Present; a context reads its owner's. An arena lives 3 of these after its job came back (see trimLimbo).
    uint64_t frameCount() const { return (owner_ ? owner_->frameCount_ : frameCount_).load(std::memory_order_relaxed); }
    // The block the effect just packed at `block` (in this device's arena).
    FrameBlock frameMake(const uint8_t* block, uint32_t bytes) const { FrameBlock b; b.data = block; b.size = bytes; b.epoch = frameEpoch_; b.header = arena_->header(); b.generation = arena_->generation(); return b; }
    uint8_t* frameAlloc(size_t bytes, bool vertex) { return vertex ? arena_->allocVertexBlock(bytes) : arena_->allocBlock(bytes); }   // constant blocks
    // A block the effect may keep using at the next apply: written in this chunk or the one before.
    bool frameBlockFresh(const FrameBlock& b) const { return b.size != 0 && b.epoch + 1 >= frameEpoch_ && b.readable(); }
    bool frameTakeBlock(FrameBlock& b, const uint8_t*& ptr, uint32_t& size, bool vertex);
    // Submit thread (BF2_DX_ASYNCSUBMIT=1 turns it on): flush()/Present() hand the recorded list to it, so the draw thread does not
    // wait for the D3D11 replay and the swap chain present. Every use of the context from another thread goes through syncGpu()
    // (wait until the queue is empty) or gpuMutex() (one list at a time).
    void syncGpu();
    std::mutex& gpuMutex() { return gpuMutex_; }
    bf2rhi::CommandList& commands() { return list_; }
    // The device whose list the calling thread records into: the context bound to this thread when it belongs to this device, else this device.
    // Resource objects (queries, buffer and texture uploads) hold the owner and write through active().
    static Device* boundContext() { return t_context_; }
    ContextConstants* constantSlot(const void* shader) { return &constantSlots_[shader]; }
    ContextLocal* localSlot(const void* key) { return &locals_[key]; }
    void dropLocals();
    void closeLocals();
    uint64_t epoch() const { return epoch_; }
    // The effect block a draw of this device reads for a shader: a context's own, else the one inside the shader object (null: none, the device registers are the source).
    const std::vector<uint8_t>* effectBlock(const void* shader, bool held, const std::vector<uint8_t>& own) const {
        if (owner_) { const auto it = constantSlots_.find(shader); if (it != constantSlots_.end() && it->second.held) return &it->second.bytes; }
        return held ? &own : nullptr;
    }
    static void refuseInContext(const char* what);
    Device* ownerDevice() const { return owner_; }
    Device* home() { return owner_ ? owner_ : this; }   // what the objects a context creates call their device
    Device& active() { return (t_context_ && t_context_->owner_ == this) ? *t_context_ : *this; }
    static void bindContext(Device* context);   // this thread records into `context` (null: back to the main device)
    Device* context(uint32_t slot);             // the recording context of a slot, created at first use (owner thread)
    void placeContext(uint32_t slot);   // owner thread: the place of a context that was opened with placeLater is here (after what the owner has recorded so far)
    void placeAllContexts();            // owner thread: the same for every such context that has no place yet (a join, Present or Reset came first)
    void beginChildFrame(bool ordered = false, bool placeLater = false);                     // owner thread: the context starts from a copy of the owner's state and targets
    void endChildFrame();                       // worker thread: the recording becomes a job waiting for joinChildren
    void contextPiece();                        // worker thread (ordered contexts, BF2_DX_CTXCHUNK): the draws so far become a job in the reserved place; a new place follows it
    // Owner thread, never under a device lock: waits for every active context (slot order = the order of the engine's play sites) and queues their jobs
    // for translation and submission. flushOwnerFirst: what the owner has recorded so far goes first (a list that plays in the middle of the owner's
    // draws, such as sky or decals); false: the contexts come before the owner's draws of this chunk (shadows, which play first). The owner's next
    // draws open a new pass (the chunk hand-off of BF2_DX_CHUNK does the same). Returns the number of jobs queued.
    uint32_t joinChildren(bool flushOwnerFirst, uint32_t keepMask = 0, bool waitCarried = true);   // keepMask: ordered contexts of these slots are left recording (BF2_DX_CTXHUDLATE, BF2_DX_CTXFRAMELATE), see carriedMask_
    void retireCarried(uint32_t slot);   // owner thread: waits for the carried context of this slot and counts it as joined (before the slot opens again)
    // Owner thread: how many contexts have started and are not joined yet. While it is above 0 the owner hands nothing to the submit thread (no chunk
    // hand-off); flush, syncGpu, Present and Reset join first, outside every device lock. ownerIdle(): the owner has recorded nothing since its last hand-off.
    uint32_t activeChildren() const { return activeChildren_.load(std::memory_order_acquire); }
    void joinPending(bool keepCarried = false);   // keepCarried: a context carried over from the last frame stays (Present only)
    bool ownerIdle();
    // Owner thread, before a context opens while the owner has recorded draws: the contexts that are still open go first, then what the owner has recorded so
    // goes to the submit thread as a job of its own. False when the owner has no submit thread (a context only works with one).
    bool sealForContext();
    void releaseForReset();                     // context (owner thread, no worker active): drop targets, bound objects and the recording, so a reset can free the back buffer (audit G)
    bool resetting() const { return resetting_.load(std::memory_order_acquire); }   // owner: a Reset is running, no context may open
    uint32_t recordedPackets() const { return packetCount_; }   // [TEMP] counter for the per-list log
    void flush(const char* reason = "other"); // sends the recorded commands to the GPU; the reason is only for the log
    // Ordered contexts (openbf2.mt.drawContexts 3): an upload the owner makes while contexts are open must not run behind a context job that reads the resource.
    // True when the owner may put the write into a job before the first open place: no open context bound the resource in this set, and the owner has recorded nothing yet
    // (so no earlier owner command can see the new contents). BF2_DX_CTXEARLY=0 turns it off.
    bool uploadsGoEarly(const CtxStamp& stamp);
    // Under the shared lock, any thread: uploads that no draw follows yet go to the submit thread when there are more than 32 MB of them. A level load draws nothing for minutes, so all its
    // textures used to pile up in one list (its memory doubled as it grew, and the list, the translated copy and the upload pages were kept).
    void handOverUploads();
    void dropCopies();      // BF2_DX_DROPCOPY=1, at Present: the system memory copy of textures that nobody locked for 600 frames is given back, a part of the list per frame
    void noteDrawWork();                               // what draws had to wait for, every five seconds
    void memoryLog();       // BF2_DX_MEMLOG=1, at Present: every 10 s where the memory is
    void depthWindow(bool open);     // bf2gfx11::depthWindow
    bool askDepthPicture(const float worldToClip[16], unsigned serial);   // bf2gfx11::askDepthPicture
    void collectDepthPictures();     // draw thread: the ones that have come back
    bool framePace(unsigned ring);   // bf2gfx11::framePace
    // BF2_DX_LOCKPLACE, any thread. frameOpen: the number of the frame being recorded (the first is 1). framesDone: the last frame the GPU has finished, its present included.
    uint64_t frameOpen() const { return (owner_ ? owner_->frameOpen_ : frameOpen_).load(std::memory_order_acquire); }
    uint64_t framesDone();
    uint32_t viewIndex() const { return owner_ ? slot_ + 1 : onDrawThread() ? 0 : kContextSlots + 1; }   // BufferData::view; the last one: a loading thread that fills a buffer
    uint64_t viewEpoch() const { return owner_ ? epoch_ : frameOpen(); }       // changes with every recording of a context, and with every frame of the owner
    void queueEarly(bf2rhi::CommandList& list);   // owner thread: the list becomes a job in front of the first unfilled place

    // For the effect layer: bind shaders and their constant blocks.
    State state;

    // Setters call this so that a state block being recorded knows what it holds.
    template<class T> void touch(const T& field)
    {
        if (recording_.empty()) return;
        const size_t at = reinterpret_cast<const uint8_t*>(&field) - reinterpret_cast<const uint8_t*>(&state);
        std::memset(recording_.data() + at, 1, sizeof field);
    }
    HRESULT STDMETHODCALLTYPE BeginStateBlock() override;
    HRESULT STDMETHODCALLTYPE EndStateBlock(IDirect3DStateBlock9** out) override;

    // Without its window (the game is closing), or with a full screen window that is minimised, a Reset cannot succeed: lost, as with D3D9.
    // Always D3D_OK made the engine try the Reset again without an end.
    HRESULT STDMETHODCALLTYPE TestCooperativeLevel() override
    {
        if (!window_) return D3D_OK;
        if (!IsWindow(window_) || (!parameters_.Windowed && IsIconic(window_))) return D3DERR_DEVICELOST;
        return turnFailed_ ? D3DERR_DEVICENOTRESET : D3D_OK;
    }
    UINT STDMETHODCALLTYPE GetAvailableTextureMem() override { return 0xFFF00000u; }
    HRESULT STDMETHODCALLTYPE EvictManagedResources() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D9** out) override;
    HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS9* out) override { return parent_->GetDeviceCaps(0, D3DDEVTYPE_HAL, out); }
    HRESULT STDMETHODCALLTYPE GetDisplayMode(UINT, D3DDISPLAYMODE* out) override;
    HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* out) override;
    HRESULT STDMETHODCALLTYPE SetCursorProperties(UINT, UINT, IDirect3DSurface9*) override { return D3D_OK; }
    void STDMETHODCALLTYPE SetCursorPosition(int, int, DWORD) override {}
    BOOL STDMETHODCALLTYPE ShowCursor(BOOL show) override;
    HRESULT STDMETHODCALLTYPE CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS*, IDirect3DSwapChain9**) override;
    HRESULT STDMETHODCALLTYPE GetSwapChain(UINT index, IDirect3DSwapChain9** out) override;
    UINT STDMETHODCALLTYPE GetNumberOfSwapChains() override { return 1; }
    HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS* parameters) override;
    HRESULT STDMETHODCALLTYPE Present(const RECT*, const RECT*, HWND, const RGNDATA*) override;
    HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** out) override;
    HRESULT STDMETHODCALLTYPE GetRasterStatus(UINT, D3DRASTER_STATUS* out) override;
    void STDMETHODCALLTYPE SetGammaRamp(UINT, DWORD, const D3DGAMMARAMP*) override;
    void STDMETHODCALLTYPE GetGammaRamp(UINT, D3DGAMMARAMP* out) override;

    HRESULT STDMETHODCALLTYPE CreateTexture(UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE CreateOffscreenPlainSurface(UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9**, HANDLE*) override;
    HRESULT STDMETHODCALLTYPE UpdateSurface(IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const POINT*) override;
    HRESULT STDMETHODCALLTYPE UpdateTexture(IDirect3DBaseTexture9*, IDirect3DBaseTexture9*) override;
    HRESULT STDMETHODCALLTYPE GetRenderTargetData(IDirect3DSurface9*, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetFrontBufferData(UINT, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE StretchRect(IDirect3DSurface9*, const RECT*, IDirect3DSurface9*, const RECT*, D3DTEXTUREFILTERTYPE) override;
    HRESULT STDMETHODCALLTYPE ColorFill(IDirect3DSurface9*, const RECT*, D3DCOLOR) override;

    HRESULT STDMETHODCALLTYPE SetRenderTarget(DWORD, IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetRenderTarget(DWORD, IDirect3DSurface9**) override;
    HRESULT STDMETHODCALLTYPE SetDepthStencilSurface(IDirect3DSurface9*) override;
    HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface9**) override;
    HRESULT STDMETHODCALLTYPE BeginScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE EndScene() override { return D3D_OK; }
    HRESULT STDMETHODCALLTYPE Clear(DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD) override;
    HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX*) override;
    HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX*) override;
    HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT9*) override;
    HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT9*) override;
    HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL9* m) override { if (m) { touch(state.material); state.material = *m; } return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL9* m) override { if (m) *m = state.material; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetLight(DWORD i, const D3DLIGHT9* l) override { if (l) { touch(state.lights); state.lights[i] = *l; } return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetLight(DWORD i, D3DLIGHT9* l) override { if (l) *l = state.lights[i]; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE LightEnable(DWORD i, BOOL on) override { touch(state.lightEnabled); state.lightEnabled[i] = on; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD i, BOOL* on) override { if (on) *on = state.lightEnabled[i]; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD, const float*) override;
    HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD, float*) override;
    HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, IDirect3DStateBlock9**) override;
    HRESULT STDMETHODCALLTYPE GetTexture(DWORD, IDirect3DBaseTexture9**) override;
    HRESULT STDMETHODCALLTYPE SetTexture(DWORD, IDirect3DBaseTexture9*) override;
    HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE GetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD*) override;
    HRESULT STDMETHODCALLTYPE SetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD) override;
    HRESULT STDMETHODCALLTYPE ValidateDevice(DWORD* passes) override { if (passes) *passes = 1; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE SetScissorRect(const RECT*) override;
    HRESULT STDMETHODCALLTYPE GetScissorRect(RECT*) override;
    HRESULT STDMETHODCALLTYPE SetSoftwareVertexProcessing(BOOL) override { return D3D_OK; }
    BOOL STDMETHODCALLTYPE GetSoftwareVertexProcessing() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE SetNPatchMode(float) override { return D3D_OK; }
    float STDMETHODCALLTYPE GetNPatchMode() override { return 0.0f; }
    HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT, const void*, UINT) override;
    HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT) override;
    HRESULT STDMETHODCALLTYPE CreateVertexDeclaration(const D3DVERTEXELEMENT9*, IDirect3DVertexDeclaration9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexDeclaration(IDirect3DVertexDeclaration9*) override;
    HRESULT STDMETHODCALLTYPE GetVertexDeclaration(IDirect3DVertexDeclaration9**) override;
    HRESULT STDMETHODCALLTYPE SetFVF(DWORD) override;
    HRESULT STDMETHODCALLTYPE GetFVF(DWORD* out) override { if (out) *out = state.fvf; return D3D_OK; }
    HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD*, IDirect3DVertexShader9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexShader(IDirect3DVertexShader9*) override;
    HRESULT STDMETHODCALLTYPE GetVertexShader(IDirect3DVertexShader9**) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantF(UINT, const float*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantF(UINT, float*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantI(UINT, const int*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantI(UINT, int*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetVertexShaderConstantB(UINT, const BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetVertexShaderConstantB(UINT, BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetStreamSource(UINT, IDirect3DVertexBuffer9*, UINT, UINT) override;
    HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer9**, UINT*, UINT*) override;
    HRESULT STDMETHODCALLTYPE SetStreamSourceFreq(UINT, UINT setting) override;
    HRESULT STDMETHODCALLTYPE GetStreamSourceFreq(UINT, UINT* setting) override;
    HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer9*) override;
    HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer9**) override;
    HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD*, IDirect3DPixelShader9**) override;
    HRESULT STDMETHODCALLTYPE SetPixelShader(IDirect3DPixelShader9*) override;
    HRESULT STDMETHODCALLTYPE GetPixelShader(IDirect3DPixelShader9**) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantF(UINT, const float*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantF(UINT, float*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantI(UINT, const int*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantI(UINT, int*, UINT) override;
    HRESULT STDMETHODCALLTYPE SetPixelShaderConstantB(UINT, const BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE GetPixelShaderConstantB(UINT, BOOL*, UINT) override;
    HRESULT STDMETHODCALLTYPE CreateQuery(D3DQUERYTYPE, IDirect3DQuery9**) override;

    // Shaders from DXBC the layer's compiler made. `source` is needed for pixel shaders to be linked.
    VertexShader* createVertex(const bf2fx::Bytes& code);
    PixelShader* createPixel(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source);

private:
    Device* owner_ = nullptr;                   // set on a recording context
    uint32_t slot_ = 0;
    static thread_local Device* t_context_;     // the context this thread records into
    std::vector<std::unique_ptr<Device>> contexts_;   // by slot (owner)
    DeviceLock lock_;                           // the lock of this context's thread (see deviceMutex)
    std::mutex childMutex_;                     // context: guards finished_/childDone_/childActive_
    ::dice::hfe::mt::SpinSignal childSignal_;
    bool childActive_ = false, childDone_ = false;
    std::atomic<uint32_t> activeChildren_{ 0 };   // owner: contexts started and not yet joined
    std::atomic<bool> resetting_{ false };
    struct Job;
    std::unique_ptr<Job> takeJob();     // owner thread: a clean job from free_ (or a new one), see recycleJob
    void recycleJob(Job& job);          // owner thread: drop the held list, arena to limbo_, reset every flag
    void trimLimbo();                   // owner thread: arenas two owner epochs old go to spare_
    void trimFree();                    // owner thread: safety limit for free_ and spare_
    std::unordered_map<const void*, ContextConstants> constantSlots_;   // context: the effect constant blocks of this recording (Q1)
    std::unordered_map<const void*, ContextLocal> locals_;   // context: effect state instances of this recording (Q1 step 3)
    uint64_t epoch_ = 0;   // context: the epoch number of its open (set on the owner thread)
    std::vector<std::weak_ptr<Image>> images_;   // owner, under the shared lock: every image that was made (BF2_DX_DROPCOPY, BF2_DX_MEMLOG; else empty)
    size_t imageCursor_ = 0;
    Job* placeholder_ = nullptr;                // context, ordered: its reserved job in the owner's queue_ (or in unplaced_)
    // Owner (queueMutex_): the jobs of a context that was opened ahead of its place in the frame (contextOpen placeLater), in order. placeContext puts them into queue_; until then they are
    // not counted in pendingJobs_.
    struct Unplaced { bool waiting = false; std::vector<std::unique_ptr<Job>> jobs; } unplaced_[kContextSlots];
    unsigned pendingJobs_ = 0;                  // owner: reserved jobs not filled yet (queueMutex_); they do not count against the queue limit
    bool ordered_ = false;                      // owner: the open contexts reserve their place (the seal does not wait for them)
    uint64_t presentsEnqueued_ = 0;             // owner: presents handed to the queue so far (the frame number of the next job, BF2_DX12_CTXRECORD)
    // BF2_DX_FRAMEFENCE, see bf2gfx11::framePace. presentsSent_ and presentTicket_: written by the submit thread under queueMutex_; handedAt_ (performance counter): draw thread only.
    static constexpr uint32_t kPaceFrames = 8;
    uint64_t presentsSent_ = 0;
    uint64_t presentTicket_[kPaceFrames] = {};
    long long handedAt_[kPaceFrames] = {};
    // The rule of BF2_DX_PACEMS (framePace), draw thread only: means over about 32 frames, in ticks of the performance counter.
    long long paceSpan_ = 0, paceWork_ = 0;       // from one hand-over to the next; the part of it in which the draw thread was not in framePace
    long long paceLeft_ = 0;                      // when framePace returned last
    bool paceDeep_ = true;                        // one frame more than the ring may stay unfinished
    bool paceMayStayOpen(long long now, long long span, long long budget);
    uint64_t framesDone_ = 0;                   // queueMutex_
    std::atomic<uint64_t> frameOpen_{ 1 };
    bool placeOn_ = false;
    PlaceRing scratchPlace_[2];
    uint64_t placeFrame_ = 0;                   // context: presentsEnqueued_ of the owner when this recording's place was reserved
    uint32_t carriedMask_ = 0;                  // owner: slots of ordered contexts that were not joined at the end of the last frame (one bit per slot)
    uint64_t openFrame_ = ~0ull;                // owner: presentsEnqueued_ when a context opened last
    uint64_t openGen_ = 0;                      // context: g_openGeneration of its open
    uint32_t creatingSamples_ = 1;   // sample count for the render target / depth images created now (back buffer and auto depth only)
    struct Target { ImageRef image; uint32_t face = 0, level = 0; Surface* surface = nullptr; };
    Surface* standaloneSurface(UINT width, UINT height, D3DFORMAT format, DWORD usage, D3DPOOL pool);
    ImageRef createImage(UINT width, UINT height, UINT depth, UINT faces, UINT levels, DWORD usage, D3DFORMAT format,
                         D3DPOOL pool);
    void setTarget(Target& target, IDirect3DSurface9* surface);
    void defaults();
    bool prepareDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, DWORD fvf);
    bool msaaMismatch(const char* what);   // a colour target and the depth buffer with different sample counts (D3D9 refuses the draw/clear)
    VertexDeclaration* declarationForFvf(DWORD fvf);
    bf2rhi::SamplerRef samplerFor(const DWORD (&s)[14]);
    PixelShader::Linked* linkPixel(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post);
    VertexShader* fixedVertex(const VertexDeclaration& declaration);
    PixelShader* fixedPixel();
    bf2rhi::BufferRef scratch(bf2rhi::BufferKind kind, const void* data, uint32_t size, uint32_t& offset);
    // integer vertex elements of the draw being prepared: where they are read and where the float copy goes
    struct ConvertedElement { uint32_t source, target; BYTE type; };
    std::vector<ConvertedElement> converted_[kStreams];
    uint64_t capturedPlan_ = 0;              // captureDraw: the plan that converted_ and convertedStride_ belong to, 0 = none
    uint32_t convertedStride_[kStreams] = {};
    uint32_t usedStreams_ = 0;               // bit per stream that the layout of the last prepared draw reads. The others can hold a buffer of an earlier draw: nothing reads it.
    // The vertex input layout of a draw depends only on the vertex shader, the declaration and the stream strides: built once.
    struct ElementPlan {
        uint64_t serial = nextSerial();           // BF2_DX_CAPFAST: a packet remembers which plan its element list came from (a pointer alone can be reused after elementPlans_.clear())
        std::vector<bf2rhi::VertexElement> elements;
        uint32_t missing = 0;
        uint32_t extra[kStreams] = {};
        std::vector<ConvertedElement> converted[kStreams];
    };
    std::unordered_map<std::string, ElementPlan> elementPlans_;
    std::string lastPlanKey_;             // planFor: the last hit (draw thread only); lastPlan_ = null after elementPlans_.clear()
    const ElementPlan* lastPlan_ = nullptr;
    unsigned long long lastPlanVs_ = 0, lastPlanDecl_ = 0;   // the inputs of lastPlan_: compared as plain data, no key string built for a repeat
    UINT lastPlanStrides_[kStreams] = {};
    void bindVertexStream(uint32_t stream);
    // The float copy of a vertex buffer whose integer elements the backend cannot read, for the layout of the last prepared draw (converted_). `make` false: only when it exists and is current.
    // `make` true converts it (stream `i` of the state must be this buffer then). The reference stays right until the buffer is written again or goes.
    const bf2rhi::BufferRef& convertedCopy(uint32_t i, BufferData& data, uint32_t stride, bool make);
    bool bindRangedStream(uint32_t firstVertex, uint32_t vertexCount, uint32_t& shift);
    void convertStream(uint32_t stream, size_t first, size_t count, std::vector<uint8_t>& out);
    bool blit(const ImageRef& from, uint32_t fromSub, const RECT& fromRect, Target& to, const RECT& toRect, bool linear);

    std::vector<uint8_t> recording_; // empty: no state block is being recorded
    std::unique_ptr<State> beforeRecording_;
    Direct3D* parent_;
    std::unique_ptr<bf2rhi::Device> gpu_;   // owned by the main device only
    bf2rhi::Device* gpuRef_ = nullptr;      // the GPU backend: gpu_.get() on the main device, the owner's on a recording context
    bf2rhi::CommandList list_;
    // [CHOSEN, not recovered] What prepareDraw has already put into list_ since the list started. A list starts from the default state; a pass
    // keeps pipeline, constants, samplers and the rest and clears only the texture bindings (rhi/Rhi.h). A draw therefore emits only what
    // differs from the last one, which shortens the recording on the draw thread and the replay on the submit thread. BF2_DX_NOELIDE=1 emits
    // everything for every draw as before. Every place that starts a list or writes state into list_ itself calls resetEmitted().
    struct Emitted {
        bool pipeline = false, stencil = false, blendFactor = false, viewport = false, scissor = false;
        // What the emit list holds now. Plain pointers: the list keeps every object it names, and this state is reset whenever the list is new or emptied (resetEmitted), so an address cannot be
        // used again while it is compared. (Reference counts that three threads change cost a cache miss each.)
        const bf2rhi::Pipeline* pipelineRef = nullptr;
        uint8_t stencilRef = 0;
        float factor[4] = {};
        bf2rhi::Viewport viewportValue;
        bf2rhi::Rect scissorValue;
        std::vector<uint8_t> constants[2][bf2rhi::MaxConstantSlots];
        bool constantsSet[2][bf2rhi::MaxConstantSlots] = {};
        const uint8_t* constBlock[2][bf2rhi::MaxConstantSlots] = {};   // BF2_DX_CBDIRECT: the block a slot points at (null: the constants were copied into the list)
        uint32_t constAt[2][bf2rhi::MaxConstantSlots] = {}, constSize[2][bf2rhi::MaxConstantSlots] = {};   // BF2_DX_CONSTREF: where the last constants of a slot stand in the emit list (an offset: the list memory moves when it grows)
        const bf2rhi::Texture* textures[2][bf2rhi::MaxTextures] = {};
        bool texturesSet[2][bf2rhi::MaxTextures] = {};
        const bf2rhi::Sampler* samplers[2][bf2rhi::MaxTextures] = {};
        bool samplersSet[2][bf2rhi::MaxTextures] = {};
    } emitted_;
    void resetEmitted();          // the list is new or something else wrote state into it
    void resetEmittedTextures();  // a pass began: the texture bindings are gone
    bool elide_ = true;
    void emitPipeline(const bf2rhi::PipelineRef& pipeline);
    void emitStencilReference(uint8_t value);
    void emitBlendFactor(const float rgba[4]);
    void emitViewport(const bf2rhi::Viewport& viewport);
    void emitScissor(const bf2rhi::Rect& rect);
    void emitConstants(bf2rhi::Stage stage, uint32_t slot, const void* data, uint32_t size);
    void emitConstantBlock(bf2rhi::Stage stage, uint32_t slot, const uint8_t* block, uint32_t size);   // a block in the arena of the job being translated
    void emitTexture(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::TextureRef& texture);
    void emitSampler(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::SamplerRef& sampler);
    struct Job {
        bool pending = false;                 // ordered contexts: the place of a context recording that has not ended; nothing behind it is taken until it is filled (queueMutex_)
        uint32_t window = 0;                  // BF2_DX_DEPTHFIRST: jobs with one number belong together (depthWindow), 0 = none; queueMutex_ once the job is in queue_
        bf2rhi::TextureRef windowDepth;
        bool expandedDone = false;            // Q9: the recording thread of a context translated the job already (job.expanded is final); expand() leaves it alone
        bf2rhi::CommandList list;             // what the draw thread recorded
        bool present = false;
        uint32_t interval = 0;
        unsigned startNumber = 0;             // openbf2.gfx.lowLatency: number of the presented frame (Core/Mt/LateStart.h), 0 = nobody asks
        long long inputStamp = 0;             // [TEMP] BF2_DX_INPUTLAT: the engine frame top time stamp of the presented frame
        // deferred draws
        std::vector<DeferredItem> items;
        std::vector<bf2rhi::PassDesc> passes;
        std::unique_ptr<FrameArena> arena;    // BF2_DX_FRAMEMEM: the constant blocks the packets of this job point at
        std::vector<DrawPacket> packets;      // the first packetCount are in use; the elements are reused
        std::vector<bf2rhi::TextureRef> texRefs;   // BF2_DX_PACKREF: what byIndex packets name
        std::vector<bf2rhi::BufferRef> bufRefs;
        std::vector<RenderSnap> renderSnaps;       // BF2_DX_PACKSTATE
        std::vector<SamplerSnap> samplerSnaps;
        size_t packetCount = 0;
        uint64_t gpuTicket = 0;               // BF2_DX_CBDIRECT: the GPU is done with the job when this ticket is (set by the submit thread)
        std::vector<Held*> held;              // dropped by the draw thread once the job is done
        bf2rhi::CommandList expanded;         // list + translation, built by the submit thread
        std::vector<std::unique_ptr<bf2rhi::CommandList>> parts;   // BF2_DX_PARALLELX: lists that follow `expanded`, replayed in order
        std::shared_ptr<bf2rhi::RecordedList> recorded;   // BF2_DX12_CTXRECORD: `expanded` as a native list that the context worker recorded; the submit thread only sends it (expanded stays for the case it cannot)
        uint64_t recordedFrame = 0;           // the frame (presents queued before the place) that list was recorded for
        std::atomic<int> recPhase{ 0 };       // BF2_DX12_RECWORKERS (written under recMutex_; atomic because BF2_DX12_EXECMERGE reads it under queueMutex_): 0 none, 1 waits for a recording thread, 2 recording, 3 done
        uint64_t frameId = 0;                 // the owner's pieces: presents queued before this job (set by enqueue); the translate thread records ahead for that frame
    };
    // Deferred draw state. The draw thread owns items_/passes_/packets_/held_ until enqueue() hands them to a job. emitted_, xlPass_,
    // pipelines_ and samplers_ belong to whoever translates: the submit thread when deferred_, else the draw thread.
    bool deferred_ = false;
    // [CHOSEN, not recovered] BF2_DX_SPLIT=1 (implies BF2_DX_DEFER): two submit stages. The translate thread expands a job (queue_ -> ready_), the
    // submit thread records it into the graphics API and presents (ready_ -> GPU). ready_ holds at most two jobs; the frame-ahead limit still
    // counts frames over both stages, so the delay is the same as with one thread.
    bool split_ = false;
    bool translateBusy_ = false, translateDone_ = false;   // translateDone_: the translate thread has left; the submit thread may then leave once ready_ is empty
    std::deque<std::unique_ptr<Job>> ready_;
    std::thread translateThread_;
    void translateMain();
    std::atomic<unsigned long long> translateTicks_{ 0 };   // time the translate thread spent expanding since the last perf line
    std::vector<DeferredItem> items_;
    std::vector<bf2rhi::PassDesc> passes_;
    std::vector<DrawPacket> packets_;
    size_t packetCount_ = 0;
    std::vector<Held*> held_;
    std::unique_ptr<Job> finished_;            // context: the finished recording, taken by joinChildren
    bf2rhi::PassDesc xlPass_;                 // pass of the translated list
    bf2rhi::CommandList* emitList_ = &list_;  // where emit*() writes
    // BF2_DX_PARALLELX: a worker translating a range of draws uses its own emitted state, pass and list (thread-local override).
    struct TranslateScope { Emitted* emitted; bf2rhi::PassDesc* pass; bf2rhi::CommandList* list; const FrameArena* arena; };
    static thread_local TranslateScope* scope_;
    Emitted& em() { return scope_ ? *scope_->emitted : emitted_; }
    bf2rhi::CommandList& el() { return scope_ ? *scope_->list : *emitList_; }
    bf2rhi::PassDesc& xp() { return scope_ ? *scope_->pass : xlPass_; }
    const FrameArena*& xa() { return scope_ ? scope_->arena : xlArena_; }
    const FrameArena* xlArena_ = nullptr;     // the arena of the job being translated: the memory its packets point at
    uint32_t queriesOpen_ = 0;                // draw thread: Begin issued without End
  public:
    void noteQuery(bool begin) { if (begin) ++queriesOpen_; else if (queriesOpen_) --queriesOpen_; }
  private:
    uint32_t xWorkers_ = 0, xMinDraws_ = 128;   // BF2_DX_PARALLELX=<2..4>, BF2_DX_PARALLELX_MIN=<draws per worker>
    std::atomic<bool> xActive_{ false };
    bool xAlways_ = false;   // Q9: xActive_ stays true
    std::mutex translateMutex_;
    // For several translating threads: each remembers its last answers, so the lock and the reference counts that all of them would change are only touched for something new.
    const bf2rhi::SamplerRef& samplerShared(uint32_t stage, const DWORD (&s)[14]);
    PixelShader::Linked* linkShared(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post);
    const uint64_t cacheSerial_ = nextSerial();   // names this device in what those threads remember
    bf2rhi::CommandList* translateRun(Job& job, size_t first, size_t last, bf2rhi::CommandList* out);
    bool captureDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, VertexShader* vs, PixelShader* ps, const bf2gfx11::PostProcess& post);
    bool translateDraw(const DrawPacket& packet, bf2rhi::CommandList& out, const std::vector<bf2rhi::TextureRef>& texRefs, const std::vector<bf2rhi::BufferRef>& bufRefs,
                       const std::vector<RenderSnap>& renderSnaps, const std::vector<SamplerSnap>& samplerSnaps);
    void expand(Job& job, bool standalone = false);
    // [CHOSEN, not recovered] Q9 (BF2_DX_CTXEXPAND=1): called on the thread that recorded a context, as owner_->expandStandalone(job): translates the job into job.expanded with an own emitted state, pass and
    // list (the TranslateScope of the PARALLELX workers), starting from a full state as every expand() does. The owner and the translate thread then only play it. Needs xActive_ (the shared caches lock).
    void expandStandalone(Job& job);
    void setEmitList(bf2rhi::CommandList* list) { if (scope_) scope_->list = list; else emitList_ = list; }
    void invalidateEmitted();                 // raw commands changed state behind the translation's back
    DrawPacket* pending_ = nullptr;           // the packet prepareDraw has filled and finishDraw has not queued yet (draw thread)
    // BF2_DX_DRAWRUN: the run that takes records now (the thread that records into this device)
    struct RunState { bool open = false, check = false, indexed = true; size_t packet = 0; D3DPRIMITIVETYPE type = D3DPT_TRIANGLELIST; RunDraw* draws = nullptr; uint32_t count = 0, most = 0; uint32_t size[2] = {}; } run_;
    struct RunCheck;                          // =2: what the records say a draw is, compared with the packet of the normal path
    std::shared_ptr<RunCheck> runCheck_;
    void bindStreamBuffer(uint32_t stream, const bf2rhi::BufferRef& buffer, uint32_t offset, uint32_t stride, BufferData* host = nullptr);   // host: whose refStamp names the entry (BF2_DX_PACKREF)
    void bindIndexBuffer(const bf2rhi::BufferRef& buffer, bool wide, uint32_t offset, BufferData* host = nullptr);
    // BF2_DX_PACKREF: the entry of an object in the reference lists of the job being recorded (put there on first use in this job)
    // BF2_DX_CTXOPENFAST=2
    struct OpenSnap { State state; Target targets[4], depth; uint64_t registers = 0, frame = 0; std::atomic<int> users{ 0 }; };   // users: contexts that have not copied it yet
    std::vector<std::unique_ptr<OpenSnap>> openSnaps_;   // owner
    uint64_t openSnapSweep_ = 0;
    OpenSnap* lastOpenSnap_ = nullptr;                   // owner: what a context that opens now may share when nothing changed
    OpenSnap* openFrom_ = nullptr;                       // context: opened, not started
    std::mutex lateMutex_;                               // owner: last holds that a worker found; the owner thread destroys the objects
    std::vector<Held*> late_;
    std::atomic<bool> lateDrops_{ false };
    OpenSnap* takeOpenSnap();
    void dropOpenSnaps();
    void dropLate();
    void startRecording();
    // BF2_DX_CTXPACK (D9Draw.cpp)
    struct LocalRef { const void* key = nullptr; uint64_t serial = 0; uint32_t index = 0; };
    // [CHOSEN, not recovered] A drawing context binds and unbinds the same few objects again and again, and other contexts do the same with the same objects. A hold that a slot of the state
    // lets go of stays here and the next bind of that object takes it over, so the shared count changes about once per object and recording. Every hold is real; the rest goes back at the end of
    // the recording (dropSpareHolds). BF2_DX_CTXHOLD=0 takes and gives every hold at the object itself.
    struct SpareHold { Held* object = nullptr; uint32_t count = 0; };
    static constexpr size_t kSpareHolds = 256;
    SpareHold spareHolds_[kSpareHolds];
    void bindHold(Held* now, Held* before);
    void dropSpareHolds();
    template<class T> void bindState(T*& slot, T* value)
    {
        if (slot == value) return;   // hold and drop would cancel
        bindHold(value, slot);
        slot = value;
    }
    static constexpr size_t kLocalRefs = 512, kHeldSeen = 256;
    LocalRef localRefs_[kLocalRefs], heldSeen_[kHeldSeen];
    template <class Ref> uint32_t refLocal(std::vector<Ref>& refs, const Ref& object);
    void holdForJob(Held* object);
    // The lists change places with those of `job`; what is recorded next names entries of new lists.
    void swapRefs(Job& job)
    {
        texRefs_.swap(job.texRefs); bufRefs_.swap(job.bufRefs); renderSnaps_.swap(job.renderSnaps); samplerSnaps_.swap(job.samplerSnaps);
        refSerial_ = nextSerial();
    }
    static void swapRefs(Job& a, Job& b) { a.texRefs.swap(b.texRefs); a.bufRefs.swap(b.bufRefs); a.renderSnaps.swap(b.renderSnaps); a.samplerSnaps.swap(b.samplerSnaps); }
    std::vector<bf2rhi::TextureRef> texRefs_;
    std::vector<bf2rhi::BufferRef> bufRefs_;
    std::vector<RenderSnap> renderSnaps_;     // BF2_DX_PACKSTATE
    std::vector<SamplerSnap> samplerSnaps_;
    uint64_t refSerial_ = nextSerial();       // names the lists above; a new one whenever they are handed to a job or let go
    uint32_t refTexture(Image& image);
    uint32_t refBuffer(BufferData* host, const bf2rhi::BufferRef& buffer);
    void resetRefs() { texRefs_.clear(); bufRefs_.clear(); renderSnaps_.clear(); samplerSnaps_.clear(); refSerial_ = nextSerial(); }
    void drawArrays(uint32_t vertices, uint32_t first);
    void drawIndexedList(uint32_t indices, uint32_t first, int32_t base);
    void finishDraw();
    void pixelProbe();
    const ElementPlan& planFor(VertexShader& vs, const VertexDeclaration& declaration);
    ElementPlan scratchPlan_;
    struct SamplerSlot;
    bf2rhi::SamplerRef samplerCached(uint32_t stage, const DWORD (&s)[14]);
    bf2rhi::SamplerRef samplerBuild(const DWORD (&s)[14], SamplerSlot* slotCache);
    PixelShader::Linked* linkPixelUnlocked(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post);

    void enqueue(bool present, uint32_t interval);
    void dumpFrameIfAsked();
    std::string queueState() const;
    void submitMain();
    // Submit thread: the depth list of a complete window (rhi/RhiDepthFirst.h). `before`: the number, among the lists of these jobs that are not empty, of the one it goes in front of.
    bool depthOfWindow(const std::vector<std::unique_ptr<Job>>& jobs, bf2rhi::CommandList& out, size_t& before);
    void giveWindow(Job& job) { job.window = openWindow_; job.windowDepth = openWindowDepth_; }
    uint32_t openWindow_ = 0, windowSerial_ = 0;         // owner thread: the window that is open, 0 = none
    bf2rhi::TextureRef openWindowDepth_;
    unsigned syncWaiters_ = 0;                           // queueMutex_: the submit thread keeps no window back while somebody waits for all jobs
    std::unique_ptr<bf2rhi::DepthFirst> depthFirst_;     // submit thread, like the next two
    unsigned windowsLate_ = 0;
    bf2rhi::CommandList depthList_;
    std::mutex gpuMutex_;                 // held by whoever uses the device context
    std::mutex queueMutex_;
    // Who may wait on queueMutex_: the draw thread (room, a frame slot, a drained queue), the translate thread (a filled job in queue_, room in ready_), the submit thread (a job for it).
    ::dice::hfe::mt::SpinSignal drawSignal_, translateSignal_, submitSignal_;
    unsigned handOffUs_ = 0;                  // BF2_DX_HANDOFF
    enum { WakeDraw = 1, WakeTranslate = 2, WakeSubmit = 4, WakeAll = 7 };
    void wake(unsigned who)
    {
        if (!handOffUs_) who = WakeAll;       // as one shared condition variable
        if (who & WakeTranslate) translateSignal_.notify();
        if (who & WakeSubmit) submitSignal_.notify();
        if (who & WakeDraw) drawSignal_.notify();
    }
    void wakeConsumers() { wake(split_ ? WakeTranslate : WakeSubmit); }   // queue_ got a job, or a reserved place was filled
    std::deque<std::unique_ptr<Job>> queue_;
    std::vector<std::unique_ptr<Job>> free_;
    // BF2_DX_FRAMEMEM (see frame-memory-design-2026-12-23.md). Draw thread only. arena_ takes the blocks of the chunk being recorded; enqueue() moves it into the job. A finished
    // job's arena waits two more enqueues in limbo_ before it is reset, because a shader may still hold a block of the previous chunks (the effect re-packs a block older than one chunk).
    bool frameMem_ = false;
    bool frameMemPoison_ = false;
    bool constDirect_ = false;                // [CHOSEN, not recovered] BF2_DX_CBDIRECT=1 (needs BF2_DX_FRAMEMEM): the lists name the constant blocks where they stand; D3D12 shaders read them there
    std::unique_ptr<FrameArena> newArena() { return std::unique_ptr<FrameArena>(new FrameArena(constDirect_ ? gpuRef_ : nullptr)); }
    uint64_t frameEpoch_ = 1;
    std::atomic<uint64_t> frameCount_{ 0 };   // owner: ++ at Present
    size_t limboBytes_ = 0;                   // owner: the bytes of the arenas in limbo_ (cap, see trimLimbo)
    std::unique_ptr<FrameArena> arena_;
    struct LimboEntry { std::unique_ptr<FrameArena> arena; uint64_t frame; size_t bytes; uint64_t ticket; };   // ticket: see Job::gpuTicket
    std::deque<LimboEntry> limbo_;   // arena + the frame count and epoch at its push: released when 3 frames were presented since (or at once past the cap, see trimLimbo)
    std::deque<std::unique_ptr<FrameArena>> spare_;
    std::vector<std::unique_ptr<Job>> jobStash_;   // owner thread: jobs taken from free_ and not used yet (takeJob)
    std::vector<std::unique_ptr<Job>> stock_;   // context: clean jobs for the pieces of one recording (filled by the owner at open, so the worker never touches free_)
    std::vector<std::unique_ptr<FrameArena>> arenaStock_;   // context: arenas for the pieces (from the owner's spare_ at open)
    size_t lastPieces_ = 0;                     // context: pieces the last recording used
    std::thread submitThread_;
    std::unique_ptr<FrameFinishWatch> finishWatch_;   // openbf2.gfx.lowLatency; made by the submit thread, ended before the GPU backend
    // [CHOSEN, not recovered] BF2_DX12_RECWORKERS=<0-3> (default 0, needs BF2_DX12_CTXRECORD=1 and SPLIT): threads that record the owner's translated pieces into native lists. The translate thread hands a piece over
    // (it keeps its place in ready_); the submit thread takes a piece that no thread has started on and records it the serial way, and waits only for a piece that is being recorded.
    std::mutex recMutex_;
    ::dice::hfe::mt::SpinSignal recSignal_;
    std::deque<Job*> recQueue_;
    std::vector<std::thread> recThreads_;
    bool recStop_ = false;
    void recordMain();
    void claimRecord(Job& job);                 // submit thread
    bool submitStop_ = false, submitBusy_ = false, async_ = false;
    // [CHOSEN, not recovered] Chunked hand-off (BF2_DX_CHUNK=<draws>, needs the submit thread, which it switches on): a list is
    // sent to the submit thread every <draws> draws, so the replay runs while the draw thread records the rest of the frame.
    // Off by default. A chunk ends at a draw boundary; the next chunk starts with a new pass (usePass sees no open pass).
    uint32_t chunkDraws_ = 0, chunkCount_ = 0;
    // [CHOSEN, not recovered] Pieces of a frame (all off unless BF2_DX_CHUNK is set). BF2_DX_CHUNK_FIRST=<draws>: size of the first piece of a frame (default a third of
    // BF2_DX_CHUNK, at least 8), so the translate and submit threads and the GPU start early. BF2_DX_CHUNKUS=<microseconds>: a piece with at least 8 draws is also handed over
    // when it has been open that long. BF2_DX_SPIN=<microseconds>: the translate and submit threads spin that long for the next piece before they sleep on the condition variable.
    uint32_t chunkFirst_ = 0;
    long long chunkTicks_ = 0, chunkOpened_ = 0;   // QueryPerformanceCounter ticks
    bool firstPiece_ = true;                       // draw thread: no piece of this frame has been handed over yet
    bool ownerChunk_ = false;                      // [CHOSEN, not recovered] BF2_DX_CTXOWNERCHUNK=1 (needs BF2_DX_CHUNK): the owner hands over pieces while ordered contexts are open
    std::atomic<bool> ownerRecordedOpen_{ false }; // owner: it queued commands behind an open context's place since the contexts opened (an early upload would go in front of them)
    unsigned spinUs_ = 0;
    std::atomic<unsigned long long> translateWaitTicks_{ 0 }, submitWaitTicks_{ 0 };   // QPC ticks spent waiting for a piece since the last perf line
    std::atomic<unsigned> translateSleeps_{ 0 }, submitSleeps_{ 0 }, piecesSent_{ 0 };   // sleeps on the condition variable, pieces handed over
    bool chunkDue();                               // draw thread: counts the draw about to be recorded; true when the open piece is to be handed over first
    // [CHOSEN, not recovered] Run-ahead limit in FRAMES (BF2_DX_FRAMEAHEAD=1..3, default 1): the draw thread may hand over the end of frame N
    // only when at most (limit - 1) earlier frames are still queued, so it is at most `limit` frames ahead of the submit thread (input delay).
    uint32_t frameAhead_ = 1;
    // [CHOSEN, not recovered] BF2_DX_SMALLPACKET=1|2: version counters of the render and sampler state arrays. A write that changes a value, and every whole-state assignment (stateReplaced), moves them; the capture of a draw
    // that sees the version it saw at the draw before skips the 1 KB and 1.1 KB compares against the last snapshot. =2 compares anyway and counts a compare that differs although the version did not move.
    uint64_t textureVersion_ = 1, textureSeen_ = 0, lastTexSerial_ = 0;   // step a: SetTexture (changed value) and stateReplaced move textureVersion_
    uint32_t lastTexIdx_[kStages] = {};
    uint64_t registerVersion_ = 1, registersFrom_ = 0, registersOwn_ = 0;   // the constant registers of `state`; context: the owner's and its own version at the last open (copyStateFast)
    uint64_t viewVersion_ = 1;   // step b: SetViewport, SetScissorRect, the reset in SetRenderTarget and stateReplaced move it (the small packet names viewport+scissor by one index)
    uint64_t renderVersion_ = 1, samplerVersion_ = 1, renderSeen_ = 0, samplerSeen_ = 0;
    std::atomic<DWORD> drawThreadId_{ 0 };   // set at every Present; the arena of the draw thread (frameAlloc) may only be used from this thread
    unsigned framesQueued_ = 0;                       // frames handed over and not yet presented; guarded by queueMutex_
    unsigned long long queuedSum_ = 0, queuedSamples_ = 0;   // measured at Present on the draw thread: frames still queued before the wait
    unsigned queuedMax_ = 0;
    unsigned long long stallTicks_ = 0;               // draw thread: time spent waiting inside enqueue() for the submit thread (frame or queue limit)
    std::atomic<unsigned long long> syncTicks_{ 0 }, syncCount_{ 0 };   // time and count of syncGpu() waits that really had to wait (read-backs, Reset, queries of the picture)
    std::atomic<bool> lastPresentOk_{ true };         // result of the submit thread's last present(), reported by the next Present()
    std::atomic<unsigned long long> consumerTicks_{ 0 };   // time the submit thread spent in gpu_->submit()/present() since the last perf line
    HWND window_ = nullptr;
    D3DPRESENT_PARAMETERS parameters_ = {};
    std::unique_ptr<FullScreenFocus> focus_;           // the device that owns the window
    std::atomic<bool> hidden_{ false };                // another program is in front of the full screen game
    std::atomic<bool> turnFailed_{ false };            // no swap chain after the return: Present asks for a Reset
    bool turnFullScreen(FullScreenFocus::Turn turn);
    Surface* backBuffer_ = nullptr;
    Surface* autoDepth_ = nullptr;
    bf2rhi::TextureRef swapTexture_;
    SwapChain* swapChain_ = nullptr;
    Target targets_[4];
    Target depth_;
    D3DGAMMARAMP gamma_ = {};
    HdrState hdr_;                            // the device that presents: openbf2.gfx.hdr, D9HdrOutput.cpp
    std::atomic<bool> newChain_{ false };     // full screen: a new swap chain was asked for
    void followHdr();                         // draw thread, start of Present: the switch, the screen, and the swap chain that they need
    void hdrArrived(const char* line);
    bf2rhi::PipelineRef hdrPipeline();
    void showPicture();                       // the back buffer goes into the swap chain
    CoarseShading coarse_;                    // the device that presents
    std::shared_ptr<struct DepthPictures> depthPictures_;   // D9DepthPicture.cpp; empty until the first one is asked for
    uint8_t ratesFor_ = 0;                    // what rates_ counts for: bf2rhi::CoarseKind
    bf2rhi::TextureRef rates_;                // coarse_.rates() for this frame; a context has its own copy
    std::unique_ptr<bf2rhi::PipelineAhead> pipelineAhead_;   // BF2_DX12_PIPEAHEAD, else empty; pipelines_ asks it
    bf2rhi::PipelineCache pipelines_;         // used by every translating thread and by blit()
    // Opens a pass for these targets unless the open pass already has them.
    void usePass(const bf2rhi::PassDesc& pass);
    bf2rhi::PassDesc targetPass() const; // the pass of SetRenderTarget and SetDepthStencilSurface
    // The pass of a draw: targetPass(), with the read-only depth view when the draw writes no depth or stencil and (it reads the bound depth texture, or the open pass already is
    // read-only). Otherwise exactly targetPass(). BF2_DX_NOREADONLYDEPTH=1 turns it off.
    bf2rhi::PassDesc drawPass() const;
    // [CHOSEN, not recovered] the pass of a draw, kept while its inputs are the same (five reference-counted copies and a walk over the textures per draw before).
    // BF2_DX_NOPASSCACHE=1 builds it every draw as before; BF2_DX_PASSCACHE=2 builds it every draw too and logs a difference to the kept one.
    const bf2rhi::PassDesc& drawPassRef();
    struct PassKey {
        const void* image[4] = {}; const void* texture[4] = {}; uint32_t face[4] = {}, level[4] = {};
        const void* depthImage = nullptr; const void* depthTexture = nullptr; bool zWrite = false, stencilWrites = false;
        bool operator==(const PassKey& o) const
        {
            for (int i = 0; i < 4; ++i)
                if (image[i] != o.image[i] || texture[i] != o.texture[i] || face[i] != o.face[i] || level[i] != o.level[i]) return false;
            return depthImage == o.depthImage && depthTexture == o.depthTexture && zWrite == o.zWrite && stencilWrites == o.stencilWrites;
        }
    };
    PassKey passKey_;
    bf2rhi::PassDesc passCache_;
    bool passCacheValid_ = false;
    bf2rhi::PassDesc pass_;              // the targets of the pass last opened
    std::map<std::string, bf2rhi::SamplerRef> samplers_;
    // [CHOSEN, not recovered] Last sampler state seen per D3D stage and its sampler: a draw that sets the same state again
    // costs one memcmp instead of a string key and a map lookup. BF2_DX_NOSAMPLERFAST=1 turns it off.
    struct SamplerSlot { DWORD key[14]; bf2rhi::SamplerRef ref; bool valid = false; };
    SamplerSlot samplerSlot_[kStages];
    std::map<std::string, std::unique_ptr<VertexDeclaration>> fvfDeclarations_;
    std::map<std::string, VertexShader*> fixedVertex_;
    std::map<std::string, PixelShader*> fixedPixel_;
    bf2rhi::BufferRef scratch_[2];
    uint32_t scratchSize_[2] = {}, scratchUsed_[2] = {};
    bf2rhi::BufferRef zeros_;
    bf2rhi::TextureRef black_;
    bf2rhi::ShaderRef blitVertex_, blitPixel_;
    bf2rhi::SamplerRef blitSampler_[2];
    std::vector<uint8_t> fixedConstants_;
    bf2gfx11::Sm5Backend compiler_;
};

// BF2_DX_FRAMEMEM: the device an effect packs constant blocks into on this thread (null: use the shader vectors). Owner device only, never while drawing contexts record.
Device* frameMemDevice(IDirect3DDevice9* device);

} // namespace bf2d9
