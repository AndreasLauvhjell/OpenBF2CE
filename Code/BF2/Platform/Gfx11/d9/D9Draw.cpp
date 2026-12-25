// [CHOSEN, not recovered] DX11 renderer: shaders, vertex input, pipeline state and draws of the D3D9 shaped layer.
#include "D9Device.h"
#include "../EnhancedJitter.h"
#include "../InputLatency.h"   // bf2inputlat::qpcNow (chunk timing)
#include "../SelfCheck.h"   // [TEMP] the =2 self checks announce themselves and count
#include <intrin.h>   // __rdtsc, __cpuid, _umul128 (perfNow)
#include "../../../RendDX9/DrawList.h"
#include "../fx/Sm5Link.h"
#include "LinkAhead.h"
#include "../rhi/SlowStep.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <thread>
#include <chrono>
#include <unordered_set>
#include <mutex>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <future>
#include <set>
#include <string>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <wrl/client.h>

namespace bf2d9 {
thread_local Device::TranslateScope* Device::scope_ = nullptr;   // BF2_DX_PARALLELX: set only while a worker translates a range

using Microsoft::WRL::ComPtr;

namespace {

float asFloat(DWORD v) { float f; std::memcpy(&f, &v, 4); return f; }

ComPtr<ID3D11ShaderReflection> reflectShader(const bf2fx::Bytes& code)
{
    ComPtr<ID3D11ShaderReflection> r;
    D3DReflect(code.data(), code.size(), IID_ID3D11ShaderReflection, reinterpret_cast<void**>(r.GetAddressOf()));
    return r;
}

// Constant buffer size and the (D3D9 stage, texture register) pairs of a linked pixel shader. The sampler register
// is the D3D9 stage; textures pair with samplers by the FX or translator naming.
void describePixel(const bf2fx::Bytes& code, PixelShader::Linked& out)
{
    const ComPtr<ID3D11ShaderReflection> r = reflectShader(code);
    if (!r) return;
    D3D11_SHADER_DESC desc = {};
    r->GetDesc(&desc);
    std::vector<std::pair<std::string, UINT>> samplers, textures;
    for (UINT i = 0; i < desc.BoundResources; ++i) {
        D3D11_SHADER_INPUT_BIND_DESC b = {};
        r->GetResourceBindingDesc(i, &b);
        if (b.Type == D3D_SIT_SAMPLER) samplers.emplace_back(b.Name, b.BindPoint);
        if (b.Type == D3D_SIT_TEXTURE) textures.emplace_back(b.Name, b.BindPoint);
        if (b.Type == D3D_SIT_CBUFFER && b.BindPoint == 0) {
            D3D11_SHADER_BUFFER_DESC buffer = {};
            r->GetConstantBufferByName(b.Name)->GetDesc(&buffer);
            out.constantSize = buffer.Size;
            out.usesDeviceRegisters = !std::strcmp(b.Name, "BF2Ps1");
        }
    }
    for (const auto& t : textures) {
        uint32_t stage = t.second;
        for (const auto& s : samplers) {
            // D3DCompile names the two halves of a legacy sampler alike; the translator uses bf2_s<n> and bf2_t<n>
            std::string name = s.first;
            if (name.compare(0, 5, "bf2_s") == 0) name[4] = 't';
            if (name == t.first) stage = s.second;
        }
        out.slots.emplace_back(stage, t.second);
    }
}

const char* declUsage(BYTE usage)
{
    static const char* kNames[] = { "POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL", "PSIZE", "TEXCOORD",
                                    "TANGENT", "BINORMAL", "TESSFACTOR", "POSITIONT", "COLOR", "FOG", "DEPTH", "SAMPLE" };
    return usage < sizeof kNames / sizeof kNames[0] ? kNames[usage] : "TEXCOORD";
}

bool declFormat(BYTE type, bf2rhi::Format& out, uint32_t& bytes)
{
    using bf2rhi::Format;
    switch (type) {
    case D3DDECLTYPE_FLOAT1: out = Format::Float1; bytes = 4; return true;
    case D3DDECLTYPE_FLOAT2: out = Format::Float2; bytes = 8; return true;
    case D3DDECLTYPE_FLOAT3: out = Format::Float3; bytes = 12; return true;
    case D3DDECLTYPE_FLOAT4: out = Format::Float4; bytes = 16; return true;
    case D3DDECLTYPE_D3DCOLOR: out = Format::BGRA8Vertex; bytes = 4; return true;
    case D3DDECLTYPE_UBYTE4: out = Format::UByte4; bytes = 4; return true;
    case D3DDECLTYPE_UBYTE4N: out = Format::UByte4N; bytes = 4; return true;
    // [CHOSEN, not recovered] D3D11 has no signed normalised 10:10:10:2 vertex format, so DEC3N/UDEC3 are read as a placeholder
    // here and converted to four floats on the CPU together with the integer types (convertStream).
    case D3DDECLTYPE_DEC3N:
    case D3DDECLTYPE_UDEC3: out = Format::Float4; bytes = 4; return true;
    case D3DDECLTYPE_SHORT2: out = Format::Short2; bytes = 4; return true;
    case D3DDECLTYPE_SHORT4: out = Format::Short4; bytes = 8; return true;
    case D3DDECLTYPE_SHORT2N: out = Format::Short2N; bytes = 4; return true;
    case D3DDECLTYPE_SHORT4N: out = Format::Short4N; bytes = 8; return true;
    case D3DDECLTYPE_USHORT2N: out = Format::UShort2N; bytes = 4; return true;
    case D3DDECLTYPE_USHORT4N: out = Format::UShort4N; bytes = 8; return true;
    case D3DDECLTYPE_FLOAT16_2: out = Format::Half2; bytes = 4; return true;
    case D3DDECLTYPE_FLOAT16_4: out = Format::Half4; bytes = 8; return true;
    default: return false;
    }
}

std::vector<D3DVERTEXELEMENT9> fvfElements(DWORD fvf)
{
    std::vector<D3DVERTEXELEMENT9> out;
    WORD offset = 0;
    auto add = [&](BYTE type, BYTE usage, BYTE index, WORD size) {
        out.push_back({ 0, offset, type, D3DDECLMETHOD_DEFAULT, usage, index });
        offset = static_cast<WORD>(offset + size);
    };
    const DWORD position = fvf & D3DFVF_POSITION_MASK;
    if (position == D3DFVF_XYZRHW) add(D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITIONT, 0, 16);
    else if (position == D3DFVF_XYZW) add(D3DDECLTYPE_FLOAT4, D3DDECLUSAGE_POSITION, 0, 16);
    else if (position) {
        add(D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_POSITION, 0, 12);
        if (position >= D3DFVF_XYZB1) { // blend weights
            const int betas = static_cast<int>((position - D3DFVF_XYZB1) / 2) + 1;
            offset = static_cast<WORD>(offset + betas * 4);
        }
    }
    if (fvf & D3DFVF_NORMAL) add(D3DDECLTYPE_FLOAT3, D3DDECLUSAGE_NORMAL, 0, 12);
    if (fvf & D3DFVF_PSIZE) add(D3DDECLTYPE_FLOAT1, D3DDECLUSAGE_PSIZE, 0, 4);
    if (fvf & D3DFVF_DIFFUSE) add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 0, 4);
    if (fvf & D3DFVF_SPECULAR) add(D3DDECLTYPE_D3DCOLOR, D3DDECLUSAGE_COLOR, 1, 4);
    const DWORD count = (fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT;
    for (DWORD i = 0; i < count; ++i) {
        static const BYTE kTypes[] = { D3DDECLTYPE_FLOAT2, D3DDECLTYPE_FLOAT3, D3DDECLTYPE_FLOAT4, D3DDECLTYPE_FLOAT1 };
        static const WORD kSizes[] = { 8, 12, 16, 4 };
        const DWORD kind = (fvf >> (16 + i * 2)) & 3;
        add(kTypes[kind], D3DDECLUSAGE_TEXCOORD, static_cast<BYTE>(i), kSizes[kind]);
    }
    return out;
}

uint32_t vertexCount(D3DPRIMITIVETYPE type, UINT primitives)
{
    switch (type) {
    case D3DPT_POINTLIST: return primitives;
    case D3DPT_LINELIST: return primitives * 2;
    case D3DPT_LINESTRIP: return primitives + 1;
    case D3DPT_TRIANGLELIST: return primitives * 3;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN: return primitives + 2;
    default: return 0;
    }
}

// The layout of the two constant buffers the layer itself fills for vertex shaders (slot b1).
struct VertexDraw { float halfPixel[2]; float pad[2]; float clip[6][4]; };

} // namespace

// ------------------------------------------------------------------------------------------------ shaders

VertexShader* Device::createVertex(const bf2fx::Bytes& code)
{
    D9_DEVICE_LOCK();
    VertexShader* v = new VertexShader;
    v->code = code;
    v->shader = gpuRef_->createShader(bf2rhi::Stage::Vertex, code.data(), code.size());
    std::string error;
    if (!v->shader || !bf2gfx11::vertexOutputs(code, v->outputs, error)) {
        log("vertex shader: %s %s", gpuRef_->lastError().c_str(), error.c_str());
        v->Release();
        return nullptr;
    }
    v->layout = bf2gfx11::layoutText(v->outputs);
    if (const ComPtr<ID3D11ShaderReflection> r = reflectShader(code)) {
        D3D11_SHADER_DESC desc = {};
        r->GetDesc(&desc);
        for (UINT i = 0; i < desc.InputParameters; ++i) {
            D3D11_SIGNATURE_PARAMETER_DESC p = {};
            r->GetInputParameterDesc(i, &p);
            if (p.SystemValueType == D3D_NAME_UNDEFINED)
                v->inputs.push_back({ p.SemanticName, p.SemanticIndex,
                                      p.ComponentType == D3D_REGISTER_COMPONENT_UINT32 || p.ComponentType == D3D_REGISTER_COMPONENT_SINT32 });
        }
        D3D11_SHADER_BUFFER_DESC buffer = {};
        if (SUCCEEDED(r->GetConstantBufferByIndex(0)->GetDesc(&buffer))) v->constantSize = buffer.Size;
    }
    return v;
}

PixelShader* Device::createPixel(const bf2fx::Bytes& code, std::shared_ptr<const bf2gfx11::PixelSource> source)
{
    D9_DEVICE_LOCK();
    PixelShader* p = new PixelShader;
    p->code = code;
    p->source = std::move(source);
    return p;
}

// The engine passes what its compile call returned. The layer's D3DXCompileShader returns DXBC with the source
// kept for pixel shaders, registered in compiledSources().
HRESULT Device::CreateVertexShader(const DWORD* function, IDirect3DVertexShader9** out)
{
    D9_DEVICE_LOCK();
    if (!function || !out) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!findCompiled(function, code, source)) {
        stub("IDirect3DDevice9::CreateVertexShader (D3D9 byte code)");
        return D3DERR_INVALIDCALL;
    }
    *out = createVertex(code);
    if (*out) static_cast<VertexShader*>(*out)->source = findCompiledVertex(code);   // BF2_DX_INSTANCE: null unless the switch kept it
    return *out ? D3D_OK : D3DERR_INVALIDCALL;
}

HRESULT Device::CreatePixelShader(const DWORD* function, IDirect3DPixelShader9** out)
{
    D9_DEVICE_LOCK();
    if (!function || !out) return D3DERR_INVALIDCALL;
    bf2fx::Bytes code;
    std::shared_ptr<const bf2gfx11::PixelSource> source;
    if (!findCompiled(function, code, source) || !source) {
        stub("IDirect3DDevice9::CreatePixelShader (D3D9 byte code)");
        return D3DERR_INVALIDCALL;
    }
    *out = createPixel(code, source);
    return D3D_OK;
}

HRESULT Device::SetVertexShader(IDirect3DVertexShader9* shader)
{
    D9_STATE_LOCK();
    touch(state.vertexShader);
    bindState(state.vertexShader, static_cast<VertexShader*>(shader));
    return D3D_OK;
}

HRESULT Device::GetVertexShader(IDirect3DVertexShader9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.vertexShader;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

HRESULT Device::SetPixelShader(IDirect3DPixelShader9* shader)
{
    D9_STATE_LOCK();
    touch(state.pixelShader);
    bindState(state.pixelShader, static_cast<PixelShader*>(shader));
    return D3D_OK;
}

HRESULT Device::GetPixelShader(IDirect3DPixelShader9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.pixelShader;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

// ------------------------------------------------------------------------------------------------ vertex input

HRESULT VertexDeclaration::GetDeclaration(D3DVERTEXELEMENT9* out, UINT* count)
{
    if (!count) return D3DERR_INVALIDCALL;
    *count = static_cast<UINT>(elements.size() + 1);
    if (out) {
        std::copy(elements.begin(), elements.end(), out);
        out[elements.size()] = D3DDECL_END();
    }
    return D3D_OK;
}

HRESULT VertexDeclaration::GetDevice(IDirect3DDevice9** out)
{
    device->AddRef();
    *out = device;
    return D3D_OK;
}

HRESULT Device::CreateVertexDeclaration(const D3DVERTEXELEMENT9* elements, IDirect3DVertexDeclaration9** out)
{
    D9_DEVICE_LOCK();
    if (!elements || !out) return D3DERR_INVALIDCALL;
    VertexDeclaration* d = new VertexDeclaration;
    d->device = home();
    for (; elements->Stream != 0xFF; ++elements) d->elements.push_back(*elements);
    if (std::getenv("BF2_DX_DECLLOG")) { // [TEMP]
        std::string text;
        char b[64];
        for (const D3DVERTEXELEMENT9& e : d->elements) { std::snprintf(b, sizeof b, " s%u+%u t%u u%u.%u", e.Stream, e.Offset, e.Type, e.Usage, e.UsageIndex); text += b; }
        std::fprintf(stderr, "[TEMP decl]%s\n", text.c_str());
    }
    *out = d;
    return D3D_OK;
}

HRESULT Device::SetVertexDeclaration(IDirect3DVertexDeclaration9* declaration)
{
    D9_STATE_LOCK();
    touch(state.declaration);
    touch(state.fvf);
    bindState(state.declaration, static_cast<VertexDeclaration*>(declaration));
    state.fvf = 0;
    return D3D_OK;
}

HRESULT Device::GetVertexDeclaration(IDirect3DVertexDeclaration9** out)
{
    D9_DEVICE_LOCK();
    if (!out) return D3DERR_INVALIDCALL;
    *out = state.declaration;
    if (*out) (*out)->AddRef();
    return D3D_OK;
}

VertexDeclaration* Device::declarationForFvf(DWORD fvf)
{
    D9_DEVICE_LOCK();
    auto& d = fvfDeclarations_[std::to_string(fvf)];
    if (!d) {
        d.reset(new VertexDeclaration);
        d->device = home();
        d->elements = fvfElements(fvf);
    }
    return d.get();
}

HRESULT Device::SetFVF(DWORD fvf)
{
    D9_STATE_LOCK();
    if (!fvf) return D3D_OK;
    touch(state.declaration);
    touch(state.fvf);
    state.fvf = fvf;
    bindState(state.declaration, declarationForFvf(fvf));
    return D3D_OK;
}

bf2rhi::BufferRef Device::scratch(bf2rhi::BufferKind kind, const void* data, uint32_t size, uint32_t& offset)
{
    D9_DEVICE_LOCK();
    const int i = kind == bf2rhi::BufferKind::Vertex ? 0 : 1;
    if (placeOn_ && size && scratchPlace_[i].take(*this, kind, size, i ? 256u << 10 : 1u << 20)) {
        PlaceRing& ring = scratchPlace_[i];
        std::memcpy(ring.at(), data, size);
        ring.used = size;
        offset = ring.base;
        return ring.now.buffer;
    }
    uint32_t at = (scratchUsed_[i] + 15) & ~15u;
    bool discard = false;
    if (!scratch_[i] || at + size > scratchSize_[i]) {
        if (!scratch_[i] || size > scratchSize_[i]) {
            uint32_t want = i ? 1u << 20 : 4u << 20;
            while (want < size) want *= 2;
            scratch_[i] = gpuRef_->createBuffer(kind, want, true, nullptr);
            scratchSize_[i] = want;
        }
        at = 0;
        discard = true;
    }
    list_.updateBuffer(scratch_[i], at, data, size, discard || at == 0);
    scratchUsed_[i] = at + size;
    offset = at;
    return scratch_[i];
}

// ------------------------------------------------------------------------------------------------ pipeline state

bf2rhi::SamplerRef Device::samplerFor(const DWORD (&s)[14])
{
    D9_DEVICE_LOCK();
    static const bool noFast = std::getenv("BF2_DX_NOSAMPLERFAST") != nullptr;
    SamplerSlot* slotCache = nullptr;
    if (!noFast) {
        const DWORD* const base = &state.sampler[0][0];
        const DWORD* const at = &s[0];
        if (at >= base && at < base + kStages * 14 && static_cast<size_t>(at - base) % 14 == 0) {
            slotCache = &samplerSlot_[static_cast<size_t>(at - base) / 14];
            if (slotCache->valid && std::memcmp(slotCache->key, s, sizeof s) == 0) return slotCache->ref;
        }
    }
    return samplerBuild(s, slotCache);
}

// The part of samplerFor that needs no device lock: the string key, the map and the sampler creation. The translation of deferred draws calls it
// from the submit thread with the sampler state of its packet.
bf2rhi::SamplerRef Device::samplerBuild(const DWORD (&s)[14], SamplerSlot* slotCache)
{
    std::string key(reinterpret_cast<const char*>(s), sizeof s);
    static const bool noSamplerCache = std::getenv("BF2_DX_B_NOSAMPLERCACHE") != nullptr; // [TEMP bisect] sampler cache off
    if (noSamplerCache) samplers_.erase(key);
    auto& out = samplers_[key];
    if (out) {
        if (slotCache) { std::memcpy(slotCache->key, s, sizeof s); slotCache->ref = out; slotCache->valid = true; }
        return out;
    }
    bf2rhi::SamplerState d;
    auto filter = [](DWORD v) {
        if (v == D3DTEXF_ANISOTROPIC) return bf2rhi::Filter::Anisotropic;
        return v == D3DTEXF_LINEAR || v > D3DTEXF_ANISOTROPIC ? bf2rhi::Filter::Linear : bf2rhi::Filter::Point;
    };
    auto address = [](DWORD v) {
        switch (v) {
        case D3DTADDRESS_MIRROR: return bf2rhi::Address::Mirror;
        case D3DTADDRESS_CLAMP: return bf2rhi::Address::Clamp;
        case D3DTADDRESS_BORDER: return bf2rhi::Address::Border;
        case D3DTADDRESS_MIRRORONCE: return bf2rhi::Address::MirrorOnce;
        default: return bf2rhi::Address::Wrap;
        }
    };
    d.u = address(s[D3DSAMP_ADDRESSU]);
    d.v = address(s[D3DSAMP_ADDRESSV]);
    d.w = address(s[D3DSAMP_ADDRESSW]);
    d.min = filter(s[D3DSAMP_MINFILTER]);
    d.mag = filter(s[D3DSAMP_MAGFILTER]);
    d.mip = filter(s[D3DSAMP_MIPFILTER]);
    d.anisotropy = static_cast<uint8_t>(std::max<DWORD>(1, std::min<DWORD>(16, s[D3DSAMP_MAXANISOTROPY])));
    d.lodBias = asFloat(s[D3DSAMP_MIPMAPLODBIAS]);
    d.minLod = static_cast<float>(s[D3DSAMP_MAXMIPLEVEL]);
    d.noMips = s[D3DSAMP_MIPFILTER] == D3DTEXF_NONE;
    static const bool forceMip0 = std::getenv("BF2_DX_FORCEMIP0") != nullptr;   // [TEMP] every sampler reads level 0 only (trunk test); RETIRE-WHEN: trunk mip fault closed
    if (forceMip0) d.noMips = true;
    const DWORD c = s[D3DSAMP_BORDERCOLOR];
    d.border[0] = ((c >> 16) & 255) / 255.0f;
    d.border[1] = ((c >> 8) & 255) / 255.0f;
    d.border[2] = (c & 255) / 255.0f;
    d.border[3] = (c >> 24) / 255.0f;
    out = gpuRef_->createSampler(d);
    if (slotCache && out) { std::memcpy(slotCache->key, s, sizeof s); slotCache->ref = out; slotCache->valid = true; }
    return out;
}

// samplerFor for the translation: the per-stage cache is keyed by the stage index, not by the address inside `state`.
bf2rhi::SamplerRef Device::samplerCached(uint32_t stage, const DWORD (&s)[14])
{
    static const bool noFast = std::getenv("BF2_DX_NOSAMPLERFAST") != nullptr;
    SamplerSlot* slotCache = noFast || stage >= kStages ? nullptr : &samplerSlot_[stage];
    if (slotCache && slotCache->valid && std::memcmp(slotCache->key, s, sizeof s) == 0) return slotCache->ref;
    return samplerBuild(s, slotCache);
}

std::vector<std::string>& diagDraws(int slot)
{
    static std::vector<std::string> v[2];
    return v[slot];
}

static bool& dumpedFlag() { static bool f = false; return f; }
std::string& diagTechnique()
{
    static thread_local std::string name;   // "this thread" (the header says so): context threads no longer write one shared string
    return name;
}

unsigned& diagDrawIndex()
{
    static thread_local unsigned n = 0;   // per thread: context workers draw at the same time (diagnostic numbers only)
    return n;
}

bool diagEnabled()
{
    static const bool on = std::getenv("BF2_DX_BLACKWATCH") != nullptr;
    return on;
}

namespace {
struct PerfBlock {
    alignas(64) PerfCounters counted;             // written by its thread only
    alignas(64) PerfCounters gathered;            // what perfGather() has taken so far
    PerfBlock* next = nullptr;
};
std::atomic<PerfBlock*> g_perfBlocks{ nullptr };  // never freed: a thread may still count while the process ends
}

PerfCounters& perfStats()
{
    static thread_local PerfBlock* mine = nullptr;
    if (!mine) {
        // over-allocated by hand: C++14 has no aligned new
        void* const memory = std::calloc(1, sizeof(PerfBlock) + 64);
        if (!memory) throw std::bad_alloc();
        mine = new (reinterpret_cast<void*>((reinterpret_cast<uintptr_t>(memory) + 63) & ~uintptr_t(63))) PerfBlock;
        mine->next = g_perfBlocks.load(std::memory_order_relaxed);
        while (!g_perfBlocks.compare_exchange_weak(mine->next, mine, std::memory_order_release, std::memory_order_relaxed)) {}
    }
    return mine->counted;
}

PerfStats& perfTotals()
{
    static PerfStats stats;
    return stats;
}

void perfGather()
{
    using Row = unsigned long long;
    static_assert(sizeof(PerfCounters) % sizeof(Row) == 0, "PerfCounters holds counters only");
    Row* const total = reinterpret_cast<Row*>(static_cast<PerfCounters*>(&perfTotals()));
    for (PerfBlock* b = g_perfBlocks.load(std::memory_order_acquire); b; b = b->next) {
        const volatile Row* const now = reinterpret_cast<const volatile Row*>(&b->counted);
        Row* const before = reinterpret_cast<Row*>(&b->gathered);
        for (size_t i = 0; i < sizeof(PerfCounters) / sizeof(Row); ++i) {
            const Row value = now[i];
            total[i] += value - before[i];
            before[i] = value;
        }
    }
}

std::mutex& perfTechniqueLock()
{
    static std::mutex lock;
    return lock;
}

void perfCountTechnique(const std::string& name)
{
    std::lock_guard<std::mutex> guard(perfTechniqueLock());
    ++perfTotals().techniques[name];
}

bool Device::chunkDue()
{
    if (!chunkDraws_) return false;
    if (chunkCount_ == 0 && chunkTicks_) chunkOpened_ = bf2inputlat::qpcNow();
    ++chunkCount_;
    bool due = chunkCount_ >= (firstPiece_ ? chunkFirst_ : chunkDraws_);
    if (!due && chunkTicks_ && chunkCount_ >= 8 && bf2inputlat::qpcNow() - chunkOpened_ >= chunkTicks_) due = true;
    if (!due || list_.empty()) return false;
    // Contexts open: no piece, except BF2_DX_CTXOWNERCHUNK with ordered contexts (their places are fixed in the queue, a piece goes behind them like the seal at an open does).
    return !activeChildren_.load(std::memory_order_relaxed) || (ownerChunk_ && ordered_ && !owner_);
}

bool perfOn()
{
    static const bool on = std::getenv("BF2_DX_PERF") != nullptr && std::getenv("BF2_DX_NOPERF") == nullptr;   // the same test as perfNow()
    return on;
}

unsigned long long perfNow()
{
    // [CHOSEN, not recovered] 2026-12-23: the counters are OFF by default (about 11 000 clock reads per frame cost 0.4 ms on the draw thread, 20 % of it). BF2_DX_PERF=1 turns the
    // perf lines on; every perf time reads 0 otherwise, the counts stay. BF2_DX_NOPERF=1 still forces them off. Every DX11/DX12 FPS number before this change carries that cost, D3D9 does not.
    static const bool off = std::getenv("BF2_DX_PERF") == nullptr || std::getenv("BF2_DX_NOPERF") != nullptr;
    if (off) return 0;
#if defined(_M_X64)
    // [CHOSEN, not recovered] The sampler of 2026-12-23 put 70 % of the draw thread's ntdll time (about 20 % of the thread) into RtlQueryPerformanceCounter: this
    // function is called 20-30 times per draw. With an invariant TSC the time stamp counter is read instead (a few ns) and scaled to the units of
    // QueryPerformanceFrequency, so every caller keeps its numbers. BF2_DX_QPC=1 = the old clock (also used when the CPU has no invariant TSC).
    struct TscClock {
        bool usable = false;
        unsigned long long scale = 0;   // QPC ticks per TSC tick, 32.32 fixed point
        TscClock()
        {
            int info[4] = {};
            __cpuid(info, 0x80000000);
            if (static_cast<unsigned>(info[0]) < 0x80000007u) return;
            __cpuid(info, 0x80000007);
            if (!(info[3] & (1 << 8))) return;                    // invariant TSC
            if (std::getenv("BF2_DX_QPC") != nullptr) return;
            LARGE_INTEGER hz, q0, q1;
            QueryPerformanceFrequency(&hz);
            QueryPerformanceCounter(&q0);
            const unsigned long long t0 = __rdtsc();
            do { QueryPerformanceCounter(&q1); } while (q1.QuadPart - q0.QuadPart < hz.QuadPart / 100);   // 10 ms, once
            const unsigned long long t1 = __rdtsc();
            const unsigned long long dq = static_cast<unsigned long long>(q1.QuadPart - q0.QuadPart), dt = t1 - t0;
            if (!dt) return;
            unsigned long long hi, lo = _umul128(dq, 1ull << 32, &hi);   // dq << 32 (hi = 0 for a 10 ms span)
            (void)hi;
            scale = lo / dt;
            usable = scale != 0;
        }
    };
    static const TscClock clock;
    if (clock.usable) {
        unsigned long long high;
        const unsigned long long low = _umul128(__rdtsc(), clock.scale, &high);
        return (high << 32) | (low >> 32);
    }
#endif
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<unsigned long long>(t.QuadPart);
}

PixelShader::Linked* Device::linkPixel(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post)
{
    D9_DEVICE_LOCK();
    return linkPixelUnlocked(pixel, vertex, post);
}

PixelShader::Linked* Device::linkPixelUnlocked(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post)
{
    const unsigned alphaBits = post.alphaFunc & 15, fogBits = post.fog & 15;
    if (pixel.lastLinked && pixel.lastAlpha == alphaBits && pixel.lastFog == fogBits && pixel.lastLayout == vertex.layout)
        return pixel.lastLinked;
    // one key per draw: build it in a reused buffer, not in fresh strings
    static thread_local std::string key;
    key.assign(vertex.layout);
    key += '|';
    key += static_cast<char>('0' + (post.alphaFunc & 15));
    key += ',';
    key += static_cast<char>('0' + (post.fog & 15));
    auto found = pixel.linked.find(key);
    if (found != pixel.linked.end()) {
        if (!found->second.shader) return nullptr;
        pixel.lastLinked = &found->second; pixel.lastLayout = vertex.layout; pixel.lastAlpha = alphaBits; pixel.lastFog = fogBits;
        return &found->second;
    }
    PixelShader::Linked& out = pixel.linked[key];
    bf2fx::Bytes code;
    std::string error;
    if (!bf2gfx11::takeLinked(pixel.source, vertex.layout, post, code)) {
        const ULONGLONG started = GetTickCount64();
        const bf2rhi::SlowStep step("linking " + pixel.source->job.profile + " " + pixel.source->job.function + " in a draw");
        if (!bf2gfx11::linkPixelShader(*pixel.source, vertex.outputs, post, code, error, false, true)) {
            log("shader link %s: %s", pixel.source->job.function.c_str(), error.c_str());
            return nullptr;
        }
        bf2gfx11::noteLateLink(*pixel.source, post, static_cast<unsigned>(GetTickCount64() - started));
    }
    bf2gfx11::noteLink(*pixel.source, post);
    out.shader = gpuRef_->createShader(bf2rhi::Stage::Pixel, code.data(), code.size());
    describePixel(code, out);
    {   // [TEMP] BF2_DX_ROWMASK=1: which cb0 rows each linked pixel shader reads (input of the draw merge key); one line per link, RETIRE-WHEN the merge code uses it
        static const bool rowMask = std::getenv("BF2_DX_ROWMASK") != nullptr;
        if (rowMask) {
            std::string rowError;
            if (bf2gfx11::usedConstantRows(code, out.usedRows, out.rowsDynamic, rowError)) {
                uint32_t used = 0;
                for (const uint32_t w : out.usedRows) for (uint32_t b = 0; b < 32; ++b) used += (w >> b) & 1u;
                log("[TEMP rows] %s: cb0 %u rows (%u bytes), read %u%s", pixel.source->job.function.c_str(), out.constantSize / 16, out.constantSize, used, out.rowsDynamic ? ", dynamic index: all" : "");
            } else log("[TEMP rows] %s: %s", pixel.source->job.function.c_str(), rowError.c_str());
        }
    }
    if (out.constantSize > pixel.linkedConstantMax.load(std::memory_order_relaxed)) pixel.linkedConstantMax.store(out.constantSize, std::memory_order_relaxed);
    if (!out.shader) return nullptr;
    pixel.lastLinked = &out; pixel.lastLayout = vertex.layout; pixel.lastAlpha = alphaBits; pixel.lastFog = fogBits;
    return &out;
}

namespace {

bf2rhi::Compare compareOf(DWORD v) { return static_cast<bf2rhi::Compare>(v >= 1 && v <= 8 ? v - 1 : 7); }

bf2rhi::Blend blendOf(DWORD v)
{
    using B = bf2rhi::Blend;
    switch (v) {
    case D3DBLEND_ZERO: return B::Zero;
    case D3DBLEND_ONE: return B::One;
    case D3DBLEND_SRCCOLOR: return B::SrcColor;
    case D3DBLEND_INVSRCCOLOR: return B::InvSrcColor;
    case D3DBLEND_SRCALPHA: return B::SrcAlpha;
    case D3DBLEND_INVSRCALPHA: return B::InvSrcAlpha;
    case D3DBLEND_DESTALPHA: return B::DestAlpha;
    case D3DBLEND_INVDESTALPHA: return B::InvDestAlpha;
    case D3DBLEND_DESTCOLOR: return B::DestColor;
    case D3DBLEND_INVDESTCOLOR: return B::InvDestColor;
    case D3DBLEND_SRCALPHASAT: return B::SrcAlphaSat;
    case D3DBLEND_BLENDFACTOR: return B::Factor;
    case D3DBLEND_INVBLENDFACTOR: return B::InvFactor;
    default: return B::One;
    }
}

bf2rhi::StencilOp stencilOf(DWORD v)
{
    return static_cast<bf2rhi::StencilOp>(v >= 1 && v <= 8 ? v - 1 : 0);
}

template<class T> void append(std::string& key, const T& v)
{
    key.append(reinterpret_cast<const char*>(&v), sizeof v);
}

} // namespace

void Device::resetEmitted()
{
    em().pipeline = em().stencil = em().blendFactor = em().viewport = em().scissor = false;
    em().pipelineRef = nullptr;
    for (auto& stage : em().constantsSet) for (bool& b : stage) b = false;
    for (auto& stage : em().constBlock) for (const uint8_t*& b : stage) b = nullptr;
    resetEmittedTextures();
    for (int s = 0; s < 2; ++s)
        for (uint32_t i = 0; i < bf2rhi::MaxTextures; ++i) { em().samplersSet[s][i] = false; em().samplers[s][i] = nullptr; }
}

void Device::resetEmittedTextures()
{
    for (int s = 0; s < 2; ++s)
        for (uint32_t i = 0; i < bf2rhi::MaxTextures; ++i) { em().texturesSet[s][i] = false; em().textures[s][i] = nullptr; }
}

void Device::emitPipeline(const bf2rhi::PipelineRef& pipeline)
{
    if (elide_ && em().pipeline && em().pipelineRef == pipeline.get()) return;
    el().setPipeline(pipeline);
    em().pipeline = true;
    em().pipelineRef = pipeline.get();
}

void Device::emitStencilReference(uint8_t value)
{
    if (elide_ && em().stencil && em().stencilRef == value) return;
    el().setStencilReference(value);
    em().stencil = true;
    em().stencilRef = value;
}

void Device::emitBlendFactor(const float rgba[4])
{
    if (elide_ && em().blendFactor && !std::memcmp(em().factor, rgba, sizeof em().factor)) return;
    el().setBlendFactor(rgba);
    em().blendFactor = true;
    std::memcpy(em().factor, rgba, sizeof em().factor);
}

void Device::emitViewport(const bf2rhi::Viewport& viewport)
{
    if (elide_ && em().viewport && !std::memcmp(&em().viewportValue, &viewport, sizeof viewport)) return;
    el().setViewport(viewport);
    em().viewport = true;
    em().viewportValue = viewport;
}

void Device::emitScissor(const bf2rhi::Rect& rect)
{
    if (elide_ && em().scissor && !std::memcmp(&em().scissorValue, &rect, sizeof rect)) return;
    el().setScissor(rect);
    em().scissor = true;
    em().scissorValue = rect;
}

void Device::emitConstants(bf2rhi::Stage stage, uint32_t slot, const void* data, uint32_t size)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxConstantSlots) { el().setConstants(stage, slot, data, size); return; }
    if (em().constBlock[s][slot]) { em().constBlock[s][slot] = nullptr; em().constantsSet[s][slot] = false; }   // BF2_DX_CBDIRECT: the last constants of the slot are not in the list
    // [CHOSEN, not recovered] BF2_DX_CONSTREF=1|2 (off by default; 2 = also compares with the old copy): the bytes of the constants already stand in the list (setConstants copied them there),
    // so the emitted state remembers where (offset, size) and compares against the list instead of keeping a copy of its own: one copy less per changed block. The memory is valid while
    // the emit list is the same and the emitted state was not reset (resetEmitted does that whenever the list is new or emptied); the bounds check keeps a stale entry from reading outside.
    static const int constRef = [] { const char* e = std::getenv("BF2_DX_CONSTREF"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("CONSTREF"); return v; }();
    if (constRef) {
        bf2rhi::CommandList& list = el();
        const std::vector<uint8_t>& bytes = list.data();
        const bool same = elide_ && em().constantsSet[s][slot] && em().constSize[s][slot] == size && size_t(em().constAt[s][slot]) + size <= bytes.size() && !std::memcmp(bytes.data() + em().constAt[s][slot], data, size);
        if (constRef == 2) {
            std::vector<uint8_t>& old = em().constants[s][slot];
            const bool oldSame = elide_ && em().constantsSet[s][slot] && old.size() == size && !std::memcmp(old.data(), data, size);
            { static bf2selfcheck::Counter& chk = bf2selfcheck::get("CONSTREF"); chk.note(oldSame != same); }
            if (oldSame != same) { static std::atomic<unsigned> shown{ 0 }; if (shown.fetch_add(1) < 8) log("[CONSTREF check] slot %d/%u size %u: old answer %d, new answer %d", s, slot, size, oldSame ? 1 : 0, same ? 1 : 0); }
            old.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
        }
        if (same) return;
        list.setConstants(stage, slot, data, size);
        em().constAt[s][slot] = static_cast<uint32_t>(list.data().size() - size);
        em().constSize[s][slot] = size;
        em().constantsSet[s][slot] = true;
        return;
    }
    std::vector<uint8_t>& last = em().constants[s][slot];
    if (elide_ && em().constantsSet[s][slot] && last.size() == size && !std::memcmp(last.data(), data, size)) return;
    el().setConstants(stage, slot, data, size);
    last.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    em().constantsSet[s][slot] = true;
}

// [CHOSEN, not recovered] BF2_DX_CBDIRECT=1 (off by default, needs BF2_DX_FRAMEMEM): the list names the block in the job's arena instead of holding a copy of it. The arena stays with the job until the
// lists were submitted, and on D3D12, where the shaders read the block there, until the GPU is done with them (Job::gpuTicket).
void Device::emitConstantBlock(bf2rhi::Stage stage, uint32_t slot, const uint8_t* block, uint32_t size)
{
    uint64_t address = 0;
    if (!constDirect_ || slot >= bf2rhi::MaxConstantSlots || !xa() || !xa()->locate(block, address)) { emitConstants(stage, slot, block, size); return; }
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    Emitted& e = em();
    const uint8_t* const last = e.constBlock[s][slot];
    if (elide_ && e.constantsSet[s][slot] && last && e.constSize[s][slot] == size && (last == block || !std::memcmp(last, block, size))) return;
    el().setConstantsAt(stage, slot, block, address, size);
    e.constBlock[s][slot] = block;
    e.constSize[s][slot] = size;
    e.constantsSet[s][slot] = true;
}

void Device::emitTexture(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::TextureRef& texture)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxTextures) { el().setTexture(stage, slot, texture); return; }
    if (elide_ && em().texturesSet[s][slot] && em().textures[s][slot] == texture.get()) return;
    el().setTexture(stage, slot, texture);
    em().texturesSet[s][slot] = true;
    em().textures[s][slot] = texture.get();
}

void Device::emitSampler(bf2rhi::Stage stage, uint32_t slot, const bf2rhi::SamplerRef& sampler)
{
    const int s = stage == bf2rhi::Stage::Vertex ? 0 : 1;
    if (slot >= bf2rhi::MaxTextures) { el().setSampler(stage, slot, sampler); return; }
    if (elide_ && em().samplersSet[s][slot] && em().samplers[s][slot] == sampler.get()) return;
    el().setSampler(stage, slot, sampler);
    em().samplersSet[s][slot] = true;
    em().samplers[s][slot] = sampler.get();
}

// Records everything a draw needs except the vertex data: pipeline, constants, textures and targets.
bool Device::prepareDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, DWORD fvf)
{
    D9_DEVICE_LOCK();
    {   // [TEMP dx thread] which threads draw on this device (BF2_DX_THREADLOG), RETIRE-WHEN the overlapped draw is safe
        static const bool threadLog = std::getenv("BF2_DX_THREADLOG") != nullptr;
        if (threadLog) {
            static std::set<unsigned long> threads;
            const unsigned long id = GetCurrentThreadId();
            if (threads.insert(id).second) std::fprintf(stderr, "[TEMP dx thread] draw from thread %lu (frame %u)\n", id, perfTotals().frames);
        }
    }
    {   // [TEMP bisect] BF2_DX_B_SKIP=a-b: draws a..b of every frame are not drawn (count flashes per range to find the draw)
        static unsigned skipA = 0, skipB = 0;
        static const bool have = [] {
            const char* t = std::getenv("BF2_DX_B_SKIP");
            return t && std::sscanf(t, "%u-%u", &skipA, &skipB) == 2;
        }();
        const unsigned index = diagDrawIndex()++;
        if (have && index >= skipA && index <= skipB) return false;
    }
    PerfCounters& perf = perfStats();
    const unsigned long long started = perfNow();
    ++perf.draws;
    if (::dice::hfe::dx9rend::drawListPlayDepth() > 0) ++perf.listDraws;
    {   // [TEMP] BF2_DX_TARGETLOG=1: draws per frame by render target (size, D3DFORMAT), printed with the technique counts
        static const bool targetLog = std::getenv("BF2_DX_TARGETLOG") != nullptr;
        if (targetLog && targets_[0].image && !targets_[0].image->data.empty()) {
            const Level& l = targets_[0].image->data[targets_[0].level];
            char key[64];
            std::snprintf(key, sizeof key, "RT_fmt%u_%ux%u", unsigned(targets_[0].image->d3dFormat), unsigned(l.width), unsigned(l.height));
            perfCountTechnique(key);
        }
    }
    struct Done {
        PerfCounters& p; unsigned long long t;
        ~Done() { p.prepare += perfNow() - t; }
    } done{ perf, started };
    if (!declaration || !targets_[0].image) { ++perf.dropTarget; return false; }
    if (msaaMismatch("draw")) { ++perf.dropTarget; return false; }
    const DWORD (&rs)[256] = state.render;

    VertexShader* vs = state.vertexShader;
    if (!vs) vs = fixedVertex(*declaration);
    PixelShader* ps = state.pixelShader;
    if (!ps) ps = fixedPixel();
    if (!vs || !ps) { ++perf.dropShader; return false; }

    static const bool traceStates = std::getenv("BF2_DX_TRACE") != nullptr; // the [TEMP dx alpha] logs cost a set lookup and a string per draw
    if (traceStates) {   // [TEMP dx alpha] one line per distinct alpha/blend/depth state combination, RETIRE-WHEN RW-undergrowth-dx11
        static std::set<unsigned long long> seen;
        const unsigned long long key = (rs[D3DRS_ALPHATESTENABLE] ? 1ull : 0) | (uint64_t(rs[D3DRS_ALPHAFUNC] & 15) << 1) |
                                       (uint64_t(rs[D3DRS_ALPHAREF] & 255) << 5) | (rs[D3DRS_ALPHABLENDENABLE] ? 1ull << 13 : 0) |
                                       (rs[D3DRS_ZENABLE] ? 1ull << 14 : 0) | (rs[D3DRS_ZWRITEENABLE] ? 1ull << 15 : 0) |
                                       (uint64_t(rs[D3DRS_CULLMODE] & 3) << 16);
        if (seen.insert(key).second)
            std::fprintf(stderr, "[TEMP dx alpha] atest %lu func %lu ref %lu | blend %lu src %lu dst %lu | z %lu zw %lu | cull %lu\n",
                         rs[D3DRS_ALPHATESTENABLE], rs[D3DRS_ALPHAFUNC], rs[D3DRS_ALPHAREF], rs[D3DRS_ALPHABLENDENABLE],
                         rs[D3DRS_SRCBLEND], rs[D3DRS_DESTBLEND], rs[D3DRS_ZENABLE], rs[D3DRS_ZWRITEENABLE], rs[D3DRS_CULLMODE]);
    }
    bf2gfx11::PostProcess post;
    if (rs[D3DRS_ALPHATESTENABLE] && rs[D3DRS_ALPHAFUNC] != D3DCMP_ALWAYS) post.alphaFunc = rs[D3DRS_ALPHAFUNC];
    // D3D9 does not fog the output of a ps_3_0 shader
    const bool sm3 = ps->source && ps->source->job.profile.compare(0, 4, "ps_3") == 0;
    if (rs[D3DRS_FOGENABLE] && !sm3) {
        const DWORD table = rs[D3DRS_FOGTABLEMODE];
        post.fog = table == D3DFOG_LINEAR ? 2 : table == D3DFOG_EXP ? 3 : table == D3DFOG_EXP2 ? 4 : 1;
    }
    if (deferred_) return captureDraw(type, declaration, vs, ps, post);
    const unsigned long long linkStart = perfNow();
    PixelShader::Linked* linked = linkPixel(*ps, *vs, post);
    perf.link += perfNow() - linkStart;
    if (!linked) { ++perf.dropLink; return false; }

    // targets
    if (chunkDue()) enqueue(false, 0);   // see chunkDraws_
    const bf2rhi::PassDesc& pass = drawPassRef();
    const bf2rhi::TextureRef& depth = pass.depth;
    usePass(pass);

    // pipeline
    bf2rhi::PipelineDesc d;
    d.vertex = vs->shader;
    d.pixel = linked->shader;
    d.topology = type == D3DPT_POINTLIST ? bf2rhi::Topology::PointList
               : type == D3DPT_LINELIST ? bf2rhi::Topology::LineList
               : type == D3DPT_LINESTRIP ? bf2rhi::Topology::LineStrip
               : type == D3DPT_TRIANGLESTRIP ? bf2rhi::Topology::TriangleStrip : bf2rhi::Topology::TriangleList;

    uint32_t missing = 0;
    uint32_t extra[kStreams] = {};
    for (uint32_t s = 0; s < kStreams; ++s) converted_[s].clear();
    capturedPlan_ = 0;
    // BF2_DX_NOPLAN=1 builds the layout for every draw as before.
    static const bool noPlan = std::getenv("BF2_DX_NOPLAN") != nullptr;
    static thread_local std::string planKey;
    planKey.clear();
    planKey.append(reinterpret_cast<const char*>(&vs->serial), sizeof vs->serial);
    planKey.append(reinterpret_cast<const char*>(&declaration->serial), sizeof declaration->serial);
    planKey.append(reinterpret_cast<const char*>(state.streamStride), sizeof state.streamStride);
    const ElementPlan* plan = nullptr;
    if (!noPlan) {
        auto found = elementPlans_.find(planKey);
        if (found != elementPlans_.end()) plan = &found->second;
    }
    if (plan) {
        d.elements = plan->elements;
        missing = plan->missing;
        for (uint32_t s = 0; s < kStreams; ++s) { extra[s] = plan->extra[s]; converted_[s] = plan->converted[s]; }
    }
    if (!plan) d.elements.reserve(vs->inputs.size());   // one allocation instead of several growth steps
    if (!plan) for (const InputElement& input : vs->inputs) {
        const D3DVERTEXELEMENT9* element = nullptr;
        for (const D3DVERTEXELEMENT9& e : declaration->elements) {
            const bool position = input.semantic == "POSITION" && e.Usage == D3DDECLUSAGE_POSITIONT;
            if ((position || !_stricmp(input.semantic.c_str(), declUsage(e.Usage))) && e.UsageIndex == input.index) {
                element = &e;
                break;
            }
        }
        bf2rhi::VertexElement out = { input.semantic.c_str(), input.index, kStreams, 0, bf2rhi::Format::Float4 };
        uint32_t bytes = 0;
        bf2rhi::Format format;
        if (element && declFormat(element->Type, format, bytes)) {
            out.stream = element->Stream;
            out.offset = element->Offset;
            out.format = format;
            { // [TEMP] BF2_DX_NORMSWAP=1: D3DCOLOR normals read with swapped red/blue (experiment)
                static const bool swap = std::getenv("BF2_DX_NORMSWAP") != nullptr;
                if (swap && element->Type == D3DDECLTYPE_D3DCOLOR && element->Usage == D3DDECLUSAGE_NORMAL) out.format = bf2rhi::Format::UByte4N;
            }
            // [CHOSEN, not recovered] UBYTE4 (the nametag BLENDINDICES) hangs the AMD GPU on D3D12 once it holds real
            // values (device hung in the nametag draw, 2026-12-21); there it stays as before (integer bits, read as 0).
            static const bool d3d12 = [] { const char* v = std::getenv("BF2_GFX_DX12"); return v && v[0] == '1'; }();
            bool integer = element->Type == D3DDECLTYPE_SHORT2 || element->Type == D3DDECLTYPE_SHORT4 ||
                                 element->Type == D3DDECLTYPE_UBYTE4 || element->Type == D3DDECLTYPE_DEC3N ||
                                 element->Type == D3DDECLTYPE_UDEC3;
            // [CHOSEN, not recovered] D3D12 only: BLENDINDICES/UBYTE4 with real values hang the AMD GPU in the nametag draw
            // (device hung, 2026-12-21, cause not found); there they keep the old reading (integer bits, read as 0). The
            // positions and texture coordinates of trees, grass and undergrowth are converted on D3D12 too.
            // BF2_DX12_CONVERT=all converts those as well (debugging).
            static const char* const convertMode = std::getenv("BF2_DX12_CONVERT");
            if (d3d12 && !(convertMode && convertMode[0] == 'a') &&
                (element->Type == D3DDECLTYPE_UBYTE4 || element->Usage == D3DDECLUSAGE_BLENDINDICES)) integer = false;
            // A vertex shader that declares the input as int/uint (nametag BLENDINDICES) gets the UBYTE4 bytes as integers (UINT
            // vertex format). Converting them to floats would make it read float bit patterns as huge indices (an out-of-range
            // constant read: zeros on D3D11, a GPU hang on D3D12). Elements it declares as float are still converted.
            if (input.integer && element->Type == D3DDECLTYPE_UBYTE4) integer = false;
            static const bool noConversion = std::getenv("BF2_DX_NOCONV") != nullptr; // [TEMP dx sync]
            if (integer && !noConversion && element->Stream < kStreams && state.streamStride[element->Stream]) {
                const uint32_t width = element->Type == D3DDECLTYPE_SHORT2 ? 8 : 16;
                out.offset = state.streamStride[element->Stream] + extra[element->Stream];
                out.format = element->Type == D3DDECLTYPE_SHORT2 ? bf2rhi::Format::Float2 : bf2rhi::Format::Float4;
                converted_[element->Stream].push_back({ element->Offset, out.offset, static_cast<BYTE>(element->Type) });
                extra[element->Stream] += width;
            }
        } else {
            ++missing; // D3D9 feeds zeros for data the vertex format does not have
        }
        d.elements.push_back(out);
    }
    if (!plan && !noPlan) {
        if (elementPlans_.size() > 4096) { elementPlans_.clear(); lastPlan_ = nullptr; }   // shaders and declarations come and go; plans are cheap to rebuild
        ElementPlan& made = elementPlans_[planKey];
        made.elements = d.elements;
        made.missing = missing;
        for (uint32_t s = 0; s < kStreams; ++s) { made.extra[s] = extra[s]; made.converted[s] = converted_[s]; }
    }
    if (traceStates) {   // [TEMP dx alpha] distinct vertex input layouts: semantic/index:format@stream+offset (stride), RETIRE-WHEN RW-undergrowth-dx11
        std::string text;
        for (const bf2rhi::VertexElement& e : d.elements) {
            char one[96];
            std::snprintf(one, sizeof one, " %s%u:%d@%u+%u", e.semantic, e.semanticIndex, static_cast<int>(e.format), e.stream, e.offset);
            text += one;
        }
        static std::set<std::string> layouts;
        if (layouts.insert(text).second) std::fprintf(stderr, "[TEMP dx alpha] layout (missing %u):%s | stride0 %u\n", missing, text.c_str(), state.streamStride[0]);
    }

    for (uint32_t s = 0; s < kStreams; ++s) convertedStride_[s] = state.streamStride[s] + extra[s];

    d.raster.fill = rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? bf2rhi::Fill::Wireframe : bf2rhi::Fill::Solid;
    // D3D9 names the winding to discard; here clockwise is front.
    d.raster.cull = rs[D3DRS_CULLMODE] == D3DCULL_CCW ? bf2rhi::Cull::Back
                  : rs[D3DRS_CULLMODE] == D3DCULL_CW ? bf2rhi::Cull::Front : bf2rhi::Cull::None;
    d.raster.scissor = rs[D3DRS_SCISSORTESTENABLE] != 0;
    d.raster.depthBias = asFloat(rs[D3DRS_DEPTHBIAS]);
    d.raster.slopeBias = asFloat(rs[D3DRS_SLOPESCALEDEPTHBIAS]);

    d.depth.test = depth && rs[D3DRS_ZENABLE] != 0;
    d.depth.write = d.depth.test && rs[D3DRS_ZWRITEENABLE] != 0;
    d.depth.compare = compareOf(rs[D3DRS_ZFUNC]);
    d.depth.stencil = depth && rs[D3DRS_STENCILENABLE] != 0;
    d.depth.readMask = static_cast<uint8_t>(rs[D3DRS_STENCILMASK]);
    d.depth.writeMask = static_cast<uint8_t>(rs[D3DRS_STENCILWRITEMASK]);
    d.depth.front = { stencilOf(rs[D3DRS_STENCILFAIL]), stencilOf(rs[D3DRS_STENCILZFAIL]),
                      stencilOf(rs[D3DRS_STENCILPASS]), compareOf(rs[D3DRS_STENCILFUNC]) };
    d.depth.back = d.depth.front;
    if (rs[D3DRS_TWOSIDEDSTENCILMODE])
        d.depth.back = { stencilOf(rs[D3DRS_CCW_STENCILFAIL]), stencilOf(rs[D3DRS_CCW_STENCILZFAIL]),
                         stencilOf(rs[D3DRS_CCW_STENCILPASS]), compareOf(rs[D3DRS_CCW_STENCILFUNC]) };

    d.blend.enable = rs[D3DRS_ALPHABLENDENABLE] != 0;
    if (d.blend.enable) {
        d.blend.src = blendOf(rs[D3DRS_SRCBLEND]);
        d.blend.dst = blendOf(rs[D3DRS_DESTBLEND]);
        d.blend.op = static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOP] >= 1 && rs[D3DRS_BLENDOP] <= 5
                                                      ? rs[D3DRS_BLENDOP] - 1 : 0);
        const bool separate = rs[D3DRS_SEPARATEALPHABLENDENABLE] != 0;
        d.blend.srcAlpha = separate ? blendOf(rs[D3DRS_SRCBLENDALPHA]) : d.blend.src;
        d.blend.dstAlpha = separate ? blendOf(rs[D3DRS_DESTBLENDALPHA]) : d.blend.dst;
        d.blend.opAlpha = separate && rs[D3DRS_BLENDOPALPHA] >= 1 && rs[D3DRS_BLENDOPALPHA] <= 5
                              ? static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOPALPHA] - 1) : d.blend.op;
    }
    const DWORD writes[4] = { rs[D3DRS_COLORWRITEENABLE], rs[D3DRS_COLORWRITEENABLE1], rs[D3DRS_COLORWRITEENABLE2],
                              rs[D3DRS_COLORWRITEENABLE3] };
    for (int i = 0; i < 4; ++i) {
        d.blend.writeMask[i] = static_cast<uint8_t>(writes[i] & 15);
        // an X8 target keeps alpha 1, so blending with destination alpha behaves as on D3D9
        if (targets_[i].image && targets_[i].image->d3dFormat == D3DFMT_X8R8G8B8) d.blend.writeMask[i] &= 7;
    }

    for (uint32_t i = 0; i < pass.colorCount; ++i)
        if (pass.color[i].texture) d.colorFormats[i] = pass.color[i].texture->format;
    // Transparency AA (alpha to coverage): the engine turns it on with a vendor render state, D3DRS_ADAPTIVETESS_Y = 'ATOC' (NVIDIA) or
    // D3DRS_POINTSIZE = 'A2M1' (AMD), only while the target is multisampled. Named policy, BF2_DX_A2C=0 disables.
    {
        static const bool a2cOff = [] { const char* v = std::getenv("BF2_DX_A2C"); return v && v[0] == '0' && !v[1]; }();
        const bool multisampled = pass.colorCount && pass.color[0].texture && pass.color[0].texture->samples > 1;
        if (multisampled && !a2cOff &&
            (rs[D3DRS_ADAPTIVETESS_Y] == 0x434F5441u /* 'ATOC' */ || rs[D3DRS_POINTSIZE] == 0x314D3241u /* 'A2M1' */))
            d.blend.alphaToCoverage = true;
    }
    if (depth) d.depthFormat = depth->format;
    if (pass.colorCount && pass.color[0].texture) d.samples = pass.color[0].texture->samples;
    else if (depth) d.samples = depth->samples;
    const unsigned long long pipelineStart = perfNow();
    static const bool noPipeCache = std::getenv("BF2_DX_B_NOPIPECACHE") != nullptr; // [TEMP bisect] pipeline cache off: a new pipeline per draw
    if (noPipeCache) pipelines_.clear();
    const bf2rhi::PipelineRef pipeline = pipelines_.get(*gpuRef_, d);
    perf.pipeline += perfNow() - pipelineStart;
    if (!pipeline) {
        log("pipeline: %s", gpuRef_->lastError().c_str());
        ++perf.dropPipeline;
        return false;
    }
    emitPipeline(pipeline);
    emitStencilReference(static_cast<uint8_t>(rs[D3DRS_STENCILREF]));
    const DWORD bf = rs[D3DRS_BLENDFACTOR];
    const float factor[4] = { ((bf >> 16) & 255) / 255.0f, ((bf >> 8) & 255) / 255.0f, (bf & 255) / 255.0f,
                              (bf >> 24) / 255.0f };
    emitBlendFactor(factor);
    if (missing) list_.setVertexBuffer(kStreams, zeros_, 0, 0);

    // viewport: D3D9 places pixel centres on whole coordinates, half a pixel up and left of D3D11
    const D3DVIEWPORT9& v = state.viewport;
    bf2rhi::Viewport viewport;
    viewport.x = v.X + 0.5f;
    viewport.y = v.Y + 0.5f;
    bf2gfx11::enhanced::addJitter(rs, v.Width, v.Height, viewport.x, viewport.y);        // dx12-enhanced: temporalAA
    viewport.width = static_cast<float>(v.Width);
    viewport.height = static_cast<float>(v.Height);
    viewport.minDepth = v.MinZ;
    viewport.maxDepth = v.MaxZ;
    emitViewport(viewport);
    if (d.raster.scissor)
        emitScissor({ state.scissor.left, state.scissor.top, state.scissor.right, state.scissor.bottom });

    // vertex constants
    if (vs->constantSize) {
        if (const std::vector<uint8_t>* block = effectBlock(vs, vs->effectConstants, vs->constants)) {
            emitConstants(bf2rhi::Stage::Vertex, 0, block->data(), static_cast<uint32_t>(block->size()));
        } else {
            emitConstants(bf2rhi::Stage::Vertex, 0, state.vertexF,
                               std::min<uint32_t>(vs->constantSize, sizeof state.vertexF));
        }
    }
    // pixel constants
    if (linked->constantSize) {
        if (linked->usesDeviceRegisters) {
            emitConstants(bf2rhi::Stage::Pixel, 0, state.pixelF, 8 * 16);
        } else if (const std::vector<uint8_t>* block = effectBlock(ps, ps->effectConstants, ps->constants)) {
            emitConstants(bf2rhi::Stage::Pixel, 0, block->data(), static_cast<uint32_t>(block->size()));
        } else {
            emitConstants(bf2rhi::Stage::Pixel, 0, state.pixelF,
                               std::min<uint32_t>(linked->constantSize, sizeof state.pixelF));
        }
    }
    if (!post.none()) {
        const DWORD c = rs[D3DRS_FOGCOLOR];
        bf2gfx11::PostConstants p = {};
        p.fogColor[0] = ((c >> 16) & 255) / 255.0f;
        p.fogColor[1] = ((c >> 8) & 255) / 255.0f;
        p.fogColor[2] = (c & 255) / 255.0f;
        p.alphaRef = static_cast<float>(rs[D3DRS_ALPHAREF] & 255);
        p.fogStart = asFloat(rs[D3DRS_FOGSTART]);
        p.fogEnd = asFloat(rs[D3DRS_FOGEND]);
        p.fogDensity = asFloat(rs[D3DRS_FOGDENSITY]);
        emitConstants(bf2rhi::Stage::Pixel, 1, &p, sizeof p);
    }

    // textures. One that is a target of the pass cannot be read at the same time and reads as zero.
    static const bool noReadable = std::getenv("BF2_DX_B_NOREADABLE") != nullptr; // [TEMP bisect] bind the texture even if it is a pass target
    auto readable = [&pass](const bf2rhi::TextureRef& t) -> const bf2rhi::TextureRef& {   // by reference: no reference-count pair per texture slot per draw
        static const bf2rhi::TextureRef none;
        if (noReadable) return t;
        for (uint32_t i = 0; i < pass.colorCount; ++i)
            if (t && pass.color[i].texture == t) return none;
        return t == pass.depth && !pass.depthReadOnly ? none : t;
    };
    auto bind = [this, &readable](bf2rhi::Stage stage, uint32_t slot, uint32_t d3dStage) {
        BaseTexture* t = fromInterface(state.textures[d3dStage]);
        if (t && t->image->texture && !t->image->mipLogged) {   // [TEMP] BF2_DX_MIPLOG
            static const bool mipLog = std::getenv("BF2_DX_MIPLOG") != nullptr;
            t->image->mipLogged = true;
            if (mipLog) {
                const Image& im = *t->image;
                const uint32_t total = im.faces * im.levels;
                const uint64_t full = total >= 64 ? ~0ull : (1ull << total) - 1;
                std::fprintf(stderr, "[TEMP mip] image %p fmt %u %ux%u levels %u faces %u usage 0x%lx uploaded mask 0x%llx of 0x%llx%s\n",
                             static_cast<const void*>(&im), unsigned(im.d3dFormat), unsigned(im.data.empty() ? 0 : im.data[0].width),
                             unsigned(im.data.empty() ? 0 : im.data[0].height), unsigned(im.levels), unsigned(im.faces),
                             static_cast<unsigned long>(im.usage), static_cast<unsigned long long>(im.uploadedMask),
                             static_cast<unsigned long long>(full), im.uploadedMask == full ? "" : "  MISSING LEVELS");
            }
        }
        const bf2rhi::TextureRef texture = t && t->image->texture ? t->image->texture : nullptr;
        emitTexture(stage, slot, readable(texture));
        emitSampler(stage, slot, samplerFor(state.sampler[d3dStage]));
    };
    for (const auto& s : linked->slots) {
        if (s.first >= 16) continue;
        BaseTexture* t = fromInterface(state.textures[s.first]);
        emitTexture(bf2rhi::Stage::Pixel, s.second,
                         readable(t && t->image->texture ? t->image->texture : black_));
        emitSampler(bf2rhi::Stage::Pixel, s.first, samplerFor(state.sampler[s.first]));
    }
    for (uint32_t i = 0; i < 4; ++i)
        if (state.textures[kVertexStage0 + i]) bind(bf2rhi::Stage::Vertex, i, kVertexStage0 + i);
    if (diagEnabled()) {   // [TEMP] what this draw binds: shaders, textures (null = black), constant blocks, vertex buffer cache state
        std::string line;
        char b[160];
        std::snprintf(b, sizeof b, "draw %u vs %p ps %p", unsigned(diagDraws(0).size()), static_cast<void*>(vs), static_cast<void*>(ps));
        line += b;
        for (const auto& s : linked->slots) {
            BaseTexture* t = fromInterface(state.textures[s.first]);
            const bool ok = t && t->image->texture;
            std::snprintf(b, sizeof b, " t%u=%s(%p)", unsigned(s.first), ok ? "ok" : (t ? "NOGPU" : "NULL"), t ? static_cast<const void*>(t->image.get()) : nullptr);   // image pointer = the [TEMP mip] line's "image"
            line += b;
        }
        auto zeros = [](const uint8_t* p, size_t n) { size_t z = 0; for (size_t i = 0; i + 3 < n; i += 4) { float f; std::memcpy(&f, p + i, 4); if (f == 0.0f) ++z; } return z; };
        const uint8_t* vc = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
        const size_t vn = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
        const uint8_t* pc = linked->usesDeviceRegisters ? reinterpret_cast<const uint8_t*>(state.pixelF) : (ps->effectConstants ? ps->constants.data() : reinterpret_cast<const uint8_t*>(state.pixelF));
        const size_t pn = linked->usesDeviceRegisters ? 8 * 16 : (ps->effectConstants ? ps->constants.size() : std::min<size_t>(linked->constantSize, sizeof state.pixelF));
        line += " tech=" + diagTechnique();
        { std::string d = " decl="; for (const auto& e : declaration->elements) d += std::to_string(e.Type) + "/" + std::to_string(e.Usage) + "/" + std::to_string(e.UsageIndex) + " "; line += d; }
        {   // [TEMP] BF2_DX_CONSTDUMP=<technique substring>: all constants of the first 4 draws of each matching technique
            static const char* const want = std::getenv("BF2_DX_CONSTDUMP");
            static std::map<std::string, int> shown;
            // '#N' = every distinct vertex shader whose constant block holds N float4 (first 3 draws each), else a technique substring
            const bool byCount = want && want[0] == '#';
            if (want && want[0] == '*') {   // one line per distinct vertex shader: technique and constant block size
                static std::set<const void*> listed;
                if (listed.insert(vs).second) {
                    std::string t = "[CONSTLIST] tech=" + diagTechnique() + " vsVec4=" + std::to_string((vs->effectConstants ? vs->constants.size() : vs->constantSize) / 16) +
                                    " psVec4=" + std::to_string((ps->effectConstants ? ps->constants.size() : 0) / 16) + " decl=";
                    for (const auto& e : declaration->elements) t += std::to_string(e.Type) + "/" + std::to_string(e.Usage) + "/" + std::to_string(e.UsageIndex) + " ";
                    std::fprintf(stderr, "%s\n", t.c_str());
                }
            }
            static std::map<const void*, int> shownVs;
            const size_t vecs = (vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF)) / 16;
            bool byValue = false;   // '@r,g,b': first 3 draws per vertex shader whose constants hold a vec4 close to (r,g,b)
            if (want && want[0] == '@') {
                float k[3] = {};
                std::sscanf(want + 1, "%f,%f,%f", &k[0], &k[1], &k[2]);
                const uint8_t* vc0 = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
                const size_t vcn = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
                for (size_t i = 0; i + 15 < vcn && !byValue; i += 16) {
                    float f[3]; std::memcpy(f, vc0 + i, 12);
                    byValue = std::fabs(f[0] - k[0]) < 0.003f && std::fabs(f[1] - k[1]) < 0.003f && std::fabs(f[2] - k[2]) < 0.003f;
                }
                byValue = byValue && shownVs[vs]++ < 3;
            }
            if (byValue) { /* falls through to the dump below via the condition */ }
            if (want && (byValue || (want[0] != '@' && (byCount ? (vecs == size_t(std::atoi(want + 1)) && declaration->elements.size() >= 2 && declaration->elements[0].Type == D3DDECLTYPE_SHORT4 && declaration->elements[1].Type == D3DDECLTYPE_D3DCOLOR && shownVs[vs]++ < 3)
                                 : (diagTechnique().find(want) != std::string::npos && shown[diagTechnique()]++ < 4))))) {
                const uint8_t* v0 = vs->effectConstants ? vs->constants.data() : reinterpret_cast<const uint8_t*>(state.vertexF);
                const size_t vn0 = vs->effectConstants ? vs->constants.size() : std::min<size_t>(vs->constantSize, sizeof state.vertexF);
                const uint8_t* p0 = linked->usesDeviceRegisters ? reinterpret_cast<const uint8_t*>(state.pixelF) : (ps->effectConstants ? ps->constants.data() : reinterpret_cast<const uint8_t*>(state.pixelF));
                const size_t pn0 = linked->usesDeviceRegisters ? 8 * 16 : (ps->effectConstants ? ps->constants.size() : std::min<size_t>(linked->constantSize, sizeof state.pixelF));
                std::string text = "[CONSTDUMP " + diagTechnique() + "] vs:";
                for (size_t i = 0; i + 3 < vn0; i += 4) { float f; std::memcpy(&f, v0 + i, 4); char t[32]; std::snprintf(t, sizeof t, " %g", f); text += t; }
                text += " | ps:";
                for (size_t i = 0; i + 3 < pn0; i += 4) { float f; std::memcpy(&f, p0 + i, 4); char t[32]; std::snprintf(t, sizeof t, " %g", f); text += t; }
                std::fprintf(stderr, "%s\n", text.c_str());
                dumpedFlag() = true;
            }
        }
        std::snprintf(b, sizeof b, " vsConst %zu floats %zu zero, psConst %zu floats %zu zero%s", vn / 4, zeros(vc, vn), pn / 4, zeros(pc, pn), vs->effectConstants ? " (effect)" : "");
        line += b;
        {   // post-process state the shader link emulates: alpha test and fog (a NaN or end==start here darkens a whole draw)
            auto f = [](DWORD v) { float x; std::memcpy(&x, &v, 4); return x; };
            std::snprintf(b, sizeof b, " | fogTable=%lu fogVertex=%lu", rs[D3DRS_FOGTABLEMODE], rs[D3DRS_FOGVERTEXMODE]);
            line += b;
            std::snprintf(b, sizeof b, " | post none=%d alphaTest=%lu ref=%lu func=%lu fog=%lu start=%g end=%g dens=%g color=%08lx blend=%lu",
                          post.none() ? 1 : 0, rs[D3DRS_ALPHATESTENABLE], rs[D3DRS_ALPHAREF], rs[D3DRS_ALPHAFUNC], rs[D3DRS_FOGENABLE],
                          f(rs[D3DRS_FOGSTART]), f(rs[D3DRS_FOGEND]), f(rs[D3DRS_FOGDENSITY]), rs[D3DRS_FOGCOLOR], rs[D3DRS_ALPHABLENDENABLE]);
            line += b;
        }
        if (dumpedFlag()) { dumpedFlag() = false; std::fprintf(stderr, "[CONSTDUMP-LINE] %s\n", line.c_str()); }
        diagDraws(0).push_back(line);
    }
    return true;
}


// ------------------------------------------------------------------------------------------------ deferred draws

// The vertex input layout of a draw (see ElementPlan). Draw thread only.
const Device::ElementPlan& Device::planFor(VertexShader& vs, const VertexDeclaration& declaration)
{
    static const bool noPlan = std::getenv("BF2_DX_NOPLAN") != nullptr;
    if (!noPlan && lastPlan_ && lastPlanVs_ == vs.serial && lastPlanDecl_ == declaration.serial && !std::memcmp(lastPlanStrides_, state.streamStride, sizeof lastPlanStrides_)) return *lastPlan_;
    static thread_local std::string planKey;
    planKey.clear();
    planKey.append(reinterpret_cast<const char*>(&vs.serial), sizeof vs.serial);
    planKey.append(reinterpret_cast<const char*>(&declaration.serial), sizeof declaration.serial);
    planKey.append(reinterpret_cast<const char*>(state.streamStride), sizeof state.streamStride);
    if (!noPlan) {
        if (lastPlan_ && lastPlanKey_ == planKey) return *lastPlan_;   // consecutive draws mostly share vertex shader, declaration and strides: one compare, no hash
        auto found = elementPlans_.find(planKey);
        if (found != elementPlans_.end()) { lastPlanKey_ = planKey; lastPlan_ = &found->second; lastPlanVs_ = vs.serial; lastPlanDecl_ = declaration.serial; std::memcpy(lastPlanStrides_, state.streamStride, sizeof lastPlanStrides_); return found->second; }
    }
    ElementPlan made;
    made.elements.reserve(vs.inputs.size());
    for (const InputElement& input : vs.inputs) {
        const D3DVERTEXELEMENT9* element = nullptr;
        for (const D3DVERTEXELEMENT9& e : declaration.elements) {
            const bool position = input.semantic == "POSITION" && e.Usage == D3DDECLUSAGE_POSITIONT;
            if ((position || !_stricmp(input.semantic.c_str(), declUsage(e.Usage))) && e.UsageIndex == input.index) {
                element = &e;
                break;
            }
        }
        bf2rhi::VertexElement out = { input.semantic.c_str(), input.index, kStreams, 0, bf2rhi::Format::Float4 };
        uint32_t bytes = 0;
        bf2rhi::Format format;
        if (element && declFormat(element->Type, format, bytes)) {
            out.stream = element->Stream;
            out.offset = element->Offset;
            out.format = format;
            { // [TEMP] BF2_DX_NORMSWAP=1: D3DCOLOR normals read with swapped red/blue (experiment)
                static const bool swap = std::getenv("BF2_DX_NORMSWAP") != nullptr;
                if (swap && element->Type == D3DDECLTYPE_D3DCOLOR && element->Usage == D3DDECLUSAGE_NORMAL) out.format = bf2rhi::Format::UByte4N;
            }
            // [CHOSEN, not recovered] UBYTE4 (the nametag BLENDINDICES) hangs the AMD GPU on D3D12 once it holds real
            // values (device hung in the nametag draw, 2026-12-21); there it stays as before (integer bits, read as 0).
            static const bool d3d12 = [] { const char* v = std::getenv("BF2_GFX_DX12"); return v && v[0] == '1'; }();
            bool integer = element->Type == D3DDECLTYPE_SHORT2 || element->Type == D3DDECLTYPE_SHORT4 ||
                                 element->Type == D3DDECLTYPE_UBYTE4 || element->Type == D3DDECLTYPE_DEC3N ||
                                 element->Type == D3DDECLTYPE_UDEC3;
            // [CHOSEN, not recovered] D3D12 only: BLENDINDICES/UBYTE4 with real values hang the AMD GPU in the nametag draw
            // (device hung, 2026-12-21, cause not found); there they keep the old reading (integer bits, read as 0). The
            // positions and texture coordinates of trees, grass and undergrowth are converted on D3D12 too.
            // BF2_DX12_CONVERT=all converts those as well (debugging).
            static const char* const convertMode = std::getenv("BF2_DX12_CONVERT");
            if (d3d12 && !(convertMode && convertMode[0] == 'a') &&
                (element->Type == D3DDECLTYPE_UBYTE4 || element->Usage == D3DDECLUSAGE_BLENDINDICES)) integer = false;
            // A vertex shader that declares the input as int/uint (nametag BLENDINDICES) gets the UBYTE4 bytes as integers (UINT
            // vertex format). Converting them to floats would make it read float bit patterns as huge indices (an out-of-range
            // constant read: zeros on D3D11, a GPU hang on D3D12). Elements it declares as float are still converted.
            if (input.integer && element->Type == D3DDECLTYPE_UBYTE4) integer = false;
            static const bool noConversion = std::getenv("BF2_DX_NOCONV") != nullptr; // [TEMP dx sync]
            if (integer && !noConversion && element->Stream < kStreams && state.streamStride[element->Stream]) {
                const uint32_t width = element->Type == D3DDECLTYPE_SHORT2 ? 8 : 16;
                out.offset = state.streamStride[element->Stream] + made.extra[element->Stream];
                out.format = element->Type == D3DDECLTYPE_SHORT2 ? bf2rhi::Format::Float2 : bf2rhi::Format::Float4;
                made.converted[element->Stream].push_back({ element->Offset, out.offset, static_cast<BYTE>(element->Type) });
                made.extra[element->Stream] += width;
            }
        } else {
            ++made.missing; // D3D9 feeds zeros for data the vertex format does not have
        }
        made.elements.push_back(out);
    }
    if (noPlan) {
        scratchPlan_ = std::move(made);
        return scratchPlan_;
    }
    if (elementPlans_.size() > 4096) { elementPlans_.clear(); lastPlan_ = nullptr; }
    ElementPlan& stored = elementPlans_[planKey];
    stored = std::move(made);
    return stored;
}

// Draw thread: copies what the translation of this draw reads and records where in the list it goes. Returns false when nothing was recorded.
// BF2_DX_FRAMEMEM: points the packet at a facade block (this job's epoch), or copies a still readable older block into the job arena; false = stale, the caller falls back to the vector.
bool Device::frameTakeBlock(FrameBlock& b, const uint8_t*& ptr, uint32_t& size)
{
    if (b.readable()) {   // the memory is still there (header and generation match), on this device or another
        if (arena_ && b.header == arena_->header()) { ptr = b.data; size = b.size; return true; }   // in the arena of this job: the packet points at it
        uint8_t* const c = frameAlloc(b.size); std::memcpy(c, b.data, b.size); ptr = c; size = b.size;
        b = frameMake(c, b.size);   // the shader goes on with the copy: a long row of draws without a commit must not outlive the first block
        return true;
    }
    static uint64_t expired = 0;   // must stay 0 in a good run: any other number means a wrong picture
    if (++expired == 1 || expired % 1000 == 0) std::fprintf(stderr, "[DX frame memory] EXPIRED constant block #%llu (generation %llu, %u bytes, contexts %s, epoch %llu of %llu): zero block used\n", (unsigned long long)expired,
        (unsigned long long)b.generation, b.size, contextsRecording() ? "recording" : "closed", (unsigned long long)b.epoch, (unsigned long long)frameEpoch_);
    uint8_t* const z = frameAlloc(b.size); std::memset(z, 0, b.size); ptr = z; size = b.size; return true;
}

// [CHOSEN, not recovered] BF2_DX_PACKREF=1|2: see DrawPacket::byIndex. 2 = a packet also keeps the reference counted pointers and translateDraw checks that the entry it reads is the same object.
static int packRefMode()
{
    static const int mode = [] { const char* e = std::getenv("BF2_DX_PACKREF"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("PACKREF"); return v; }();
    return mode;
}

// [CHOSEN, not recovered] BF2_DX_CTXPACK=1 (off by default). (1) A drawing context makes the same small packets as the draw thread (BF2_DX_PACKREF, PACKSTATE, SMALLPACKET follow their own switches): before,
// each of its packets carried the 2 KB of render and sampler states and up to 20 + 17 counted references, and the counters of one texture went back and forth between all threads that draw with it.
// The stamps in the shared objects belong to the draw thread, so a context remembers the place of an object in a table of its own. (2) On every thread a job holds each shader once, not once per draw.
static bool ctxPack()
{
    static const bool on = [] { const char* e = std::getenv("BF2_DX_CTXPACK"); return e && e[0] == '1'; }();
    return on;
}

template <class Ref>
uint32_t Device::refLocal(std::vector<Ref>& refs, const Ref& object)
{
    const void* const key = object.get();
    LocalRef& at = localRefs_[(reinterpret_cast<uintptr_t>(key) >> 4 ^ reinterpret_cast<uintptr_t>(key) >> 12) % kLocalRefs];
    if (at.key == key && at.serial == refSerial_ && at.index < refs.size() && refs[at.index].get() == object.get()) return at.index;
    at.key = key;
    at.serial = refSerial_;
    at.index = static_cast<uint32_t>(refs.size());   // two objects of one place in the table: a second entry, the packets that name the first one stay right
    refs.push_back(object);
    return at.index;
}

void Device::holdForJob(Held* object)
{
    if (ctxPack()) {
        LocalRef& at = heldSeen_[(reinterpret_cast<uintptr_t>(object) >> 4 ^ reinterpret_cast<uintptr_t>(object) >> 10) % kHeldSeen];
        if (at.key == object && at.serial == refSerial_) return;   // in held_ since the job began
        at.key = object;
        at.serial = refSerial_;
    }
    object->hold();
    held_.push_back(object);
}

uint32_t Device::refTexture(Image& image)
{
    if (owner_) return refLocal(texRefs_, image.texture);
    if (image.refStamp == refSerial_ && image.refIndex < texRefs_.size() && texRefs_[image.refIndex].get() == image.texture.get()) return image.refIndex;
    image.refStamp = refSerial_;
    image.refIndex = static_cast<uint32_t>(texRefs_.size());
    texRefs_.push_back(image.texture);
    return image.refIndex;
}

uint32_t Device::refBuffer(BufferData* host, const bf2rhi::BufferRef& buffer)
{
    if (!buffer) return DrawPacket::kNoRef;
    if (owner_) return refLocal(bufRefs_, buffer);
    if (host && host->refStamp == refSerial_ && host->refIndex < bufRefs_.size() && bufRefs_[host->refIndex].get() == buffer.get()) return host->refIndex;
    const uint32_t at = static_cast<uint32_t>(bufRefs_.size());
    bufRefs_.push_back(buffer);
    if (host) { host->refStamp = refSerial_; host->refIndex = at; }
    return at;
}

// [CHOSEN, not recovered] BF2_DX_SMALLPACKET=1|2 (off by default; 2 = every shortcut also checked against the full path through SelfCheck.h)
static int smallPacketMode()
{
    static const int v = [] { const char* e = std::getenv("BF2_DX_SMALLPACKET"); const int m = e ? std::atoi(e) : 0; if (m == 2) bf2selfcheck::get("SMALLPACKET"); return m; }();
    return v;
}

static int packStateMode()
{
    static const int mode = [] { const char* e = std::getenv("BF2_DX_PACKSTATE"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("PACKSTATE"); return v; }();
    return mode;
}

static const DWORD (&packetRender(const DrawPacket& k, const std::vector<RenderSnap>& snaps))[256]
{
    if (!k.snapState) return k.render;
    const DWORD (&r)[256] = snaps[k.renderIdx].v;
    if (packStateMode() == 2) {
        static bf2selfcheck::Counter& chk = bf2selfcheck::get("PACKSTATE");
        const bool differs = std::memcmp(r, k.render, sizeof k.render) != 0;
        chk.note(differs);
        if (differs) std::fprintf(stderr, "[PACKSTATE check] the render states of an entry differ from the packet's own copy\n");
    }
    return r;
}

static const DWORD (&packetSampler(const DrawPacket& k, const std::vector<SamplerSnap>& snaps, uint32_t stage))[14]
{
    if (!k.snapState) return k.sampler[stage];
    const DWORD (&r)[14] = snaps[k.samplerIdx].v[stage];
    if (packStateMode() == 2) {
        static bf2selfcheck::Counter& chk = bf2selfcheck::get("PACKSTATE");
        const bool differs = std::memcmp(r, k.sampler[stage], sizeof r) != 0;
        chk.note(differs);
        if (differs) std::fprintf(stderr, "[PACKSTATE check] the sampler states of stage %u differ from the packet's own copy\n", stage);
    }
    return r;
}

static const bf2rhi::TextureRef& packetTexture(const DrawPacket& k, uint32_t s, const std::vector<bf2rhi::TextureRef>& refs)
{
    if (!k.byIndex) return k.texture[s];
    static const bf2rhi::TextureRef none;
    const bf2rhi::TextureRef& r = k.textureIdx[s] < refs.size() ? refs[k.textureIdx[s]] : none;
    if (packRefMode() == 2) {
        static bf2selfcheck::Counter& chk = bf2selfcheck::get("PACKREF");
        chk.note(r.get() != k.texture[s].get());
        if (r.get() != k.texture[s].get()) std::fprintf(stderr, "[PACKREF check] texture slot %u: the entry is not the object the packet captured\n", s);
    }
    return r;
}

static const bf2rhi::BufferRef& packetStream(const DrawPacket& k, uint32_t s, const std::vector<bf2rhi::BufferRef>& refs)
{
    if (!k.byIndex) return k.stream[s].buffer;
    static const bf2rhi::BufferRef none;
    const bf2rhi::BufferRef& r = k.stream[s].bufferIdx < refs.size() ? refs[k.stream[s].bufferIdx] : none;
    if (packRefMode() == 2) {
        static bf2selfcheck::Counter& chk = bf2selfcheck::get("PACKREF");
        chk.note(r.get() != k.stream[s].buffer.get());
        if (r.get() != k.stream[s].buffer.get()) std::fprintf(stderr, "[PACKREF check] vertex stream %u: the entry is not the buffer the packet captured\n", s);
    }
    return r;
}

static const bf2rhi::BufferRef& packetIndexBuffer(const DrawPacket& k, const std::vector<bf2rhi::BufferRef>& refs)
{
    if (!k.byIndex) return k.indexBuffer;
    static const bf2rhi::BufferRef none;
    const bf2rhi::BufferRef& r = k.indexBufferIdx < refs.size() ? refs[k.indexBufferIdx] : none;
    if (packRefMode() == 2) {
        static bf2selfcheck::Counter& chk = bf2selfcheck::get("PACKREF");
        chk.note(r.get() != k.indexBuffer.get());
        if (r.get() != k.indexBuffer.get()) std::fprintf(stderr, "[PACKREF check] index buffer: the entry is not the buffer the packet captured\n");
    }
    return r;
}

bool Device::captureDraw(D3DPRIMITIVETYPE type, VertexDeclaration* declaration, VertexShader* vs, PixelShader* ps, const bf2gfx11::PostProcess& post)
{
    const ElementPlan& plan = planFor(*vs, *declaration);
    if (capturedPlan_ != plan.serial) {   // the strides are part of what a plan is made for
        for (uint32_t s = 0; s < kStreams; ++s) {
            converted_[s] = plan.converted[s];
            convertedStride_[s] = state.streamStride[s] + plan.extra[s];
        }
        capturedPlan_ = plan.serial;
    }
    if (chunkDue()) { if (owner_) contextPiece(); else enqueue(false, 0); }   // see chunkDraws_
    if (packetCount_ == packets_.size()) packets_.emplace_back();
    DrawPacket& k = packets_[packetCount_];
    for (DrawPacket::Stream& s : k.stream) { s.buffer.reset(); s.set = false; s.bufferIdx = DrawPacket::kNoRef; }
    k.indexBuffer.reset();
    k.indexBufferIdx = DrawPacket::kNoRef;
    k.byIndex = packRefMode() != 0 && (!owner_ || ctxPack());
    k.indexSet = false;
    k.indexed = false;
    k.clearRun();
    if (!run_.check) run_.open = false;   // BF2_DX_DRAWRUN: another draw ends the run
    k.count = k.first = 0;
    k.base = 0;
    k.vs = vs;
    k.ps = ps;
    k.type = type;
    k.post = post;
    k.missing = plan.missing;
    // [CHOSEN, not recovered] BF2_DX_CAPFAST=1|2 (off by default; 2 = also checks every skipped copy): a recycled packet that already holds the same plan's element list, the same textures
    // keeps them: draw N of a frame usually repeats draw N of the frame before. Each skip saves a vector copy or a pair of atomic reference-count operations.
    static const int capFast = [] { const char* e = std::getenv("BF2_DX_CAPFAST"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("CAPFAST"); return v; }();
    if (capFast && k.elementsFrom == plan.serial) {
        const bool differs = capFast == 2 && (k.elements.size() != plan.elements.size() || (!plan.elements.empty() && std::memcmp(k.elements.data(), plan.elements.data(), plan.elements.size() * sizeof plan.elements[0])));
        if (capFast == 2) { static bf2selfcheck::Counter& chk = bf2selfcheck::get("CAPFAST"); chk.note(differs); }
        if (differs) {
            std::fprintf(stderr, "[CAPFAST check] the element list of a recycled packet differs from plan %llu\n", static_cast<unsigned long long>(plan.serial));
            k.elements.assign(plan.elements.begin(), plan.elements.end());
        }
    } else {
        k.elements.assign(plan.elements.begin(), plan.elements.end());
        k.elementsFrom = plan.serial;
    }
    k.snapState = packStateMode() != 0 && (!owner_ || ctxPack());
    if (k.snapState) {
        // [CHOSEN, not recovered] BF2_DX_SMALLPACKET=1|2 (off by default; 2 = also compares what the version skipped): the array compare against the last snapshot (1 KB render, 1.1 KB sampler, plus the same again read from the snapshot)
        // only runs when a version counter moved since the draw before. The snapshot list of a job starts empty, so the first draw of a job always compares and copies.
        const int smallPacket = smallPacketMode();
        const bool renderSkip = smallPacket && !renderSnaps_.empty() && renderSeen_ == renderVersion_;
        const bool samplerSkip = smallPacket && !samplerSnaps_.empty() && samplerSeen_ == samplerVersion_;
        bool renderDiffers = !renderSkip && (renderSnaps_.empty() || std::memcmp(renderSnaps_.back().v, state.render, sizeof state.render));
        bool samplerDiffers = !samplerSkip && (samplerSnaps_.empty() || std::memcmp(samplerSnaps_.back().v, state.sampler, sizeof state.sampler));
        if (smallPacket == 2) {
            static bf2selfcheck::Counter& chk = bf2selfcheck::get("SMALLPACKET");
            if (renderSkip) { const bool d = std::memcmp(renderSnaps_.back().v, state.render, sizeof state.render) != 0; chk.note(d); if (d) { renderDiffers = true; log("[SMALLPACKET check] render states changed without a version change"); } }
            if (samplerSkip) { const bool d = std::memcmp(samplerSnaps_.back().v, state.sampler, sizeof state.sampler) != 0; chk.note(d); if (d) { samplerDiffers = true; log("[SMALLPACKET check] sampler states changed without a version change"); } }
        }
        if (renderDiffers) {
            renderSnaps_.emplace_back();
            std::memcpy(renderSnaps_.back().v, state.render, sizeof state.render);
        }
        renderSeen_ = renderVersion_;
        k.renderIdx = static_cast<uint32_t>(renderSnaps_.size() - 1);
        if (samplerDiffers) {
            samplerSnaps_.emplace_back();
            std::memcpy(samplerSnaps_.back().v, state.sampler, sizeof state.sampler);
        }
        samplerSeen_ = samplerVersion_;
        k.samplerIdx = static_cast<uint32_t>(samplerSnaps_.size() - 1);
    }
    if (!k.snapState || packStateMode() == 2) {
        std::memcpy(k.render, state.render, sizeof k.render);
        std::memcpy(k.sampler, state.sampler, sizeof k.sampler);
    }
    k.viewport = state.viewport;
    k.scissor = state.scissor;
    // Step a (BF2_DX_SMALLPACKET): when no SetTexture changed a value since the draw before and the reference lists still belong to the same job, the 20 job-list indices of the draw before are the answer: 80 bytes copied
    // instead of 20 refTexture() calls. =2 also runs refTexture() and compares. (PACKREF=2 keeps its own object copy, so it takes the full path.)
    const int smallMode = smallPacketMode();
    const bool reuseTex = smallMode && k.byIndex && packRefMode() != 2 && lastTexSerial_ == refSerial_ && textureSeen_ == textureVersion_;
    for (uint32_t s = 0; s < kStages; ++s) {
        if (reuseTex) {
            if (smallMode == 2) {
                static bf2selfcheck::Counter& chk = bf2selfcheck::get("SMALLPACKET");
                BaseTexture* const tt = fromInterface(state.textures[s]);
                const uint32_t full = (tt && tt->image->texture) ? refTexture(*tt->image) : DrawPacket::kNoRef;
                chk.note(full != lastTexIdx_[s]);
                if (full != lastTexIdx_[s]) { std::fprintf(stderr, "[SMALLPACKET check] texture slot %u: reused index differs from the full path\n", s); k.textureIdx[s] = full; continue; }
            }
            k.textureIdx[s] = lastTexIdx_[s];
            if (k.texture[s]) k.texture[s].reset();
            continue;
        }
        BaseTexture* t = fromInterface(state.textures[s]);
        const bf2rhi::TextureRef* const want = (t && t->image->texture) ? &t->image->texture : nullptr;
        if (k.byIndex) {
            k.textureIdx[s] = want ? refTexture(*t->image) : DrawPacket::kNoRef;
            if (packRefMode() == 2) { if (want) k.texture[s] = *want; else k.texture[s].reset(); }
            else if (k.texture[s]) k.texture[s].reset();
        } else if (capFast) {
            if (want ? k.texture[s].get() != want->get() : k.texture[s] != nullptr) {
                if (want) k.texture[s] = *want; else k.texture[s].reset();
            }
        } else if (want) k.texture[s] = *want;
        else k.texture[s].reset();
    }
    if (smallMode && k.byIndex) {
        for (uint32_t s = 0; s < kStages; ++s) lastTexIdx_[s] = k.textureIdx[s];
        lastTexSerial_ = refSerial_;
        textureSeen_ = textureVersion_;
    }
    for (uint32_t i = 0; i < 4; ++i) k.vertexStageBound[i] = state.textures[kVertexStage0 + i] != nullptr;
    k.x8Mask = 0;
    for (uint32_t i = 0; i < 4; ++i)
        if (targets_[i].image && targets_[i].image->d3dFormat == D3DFMT_X8R8G8B8) k.x8Mask |= static_cast<uint8_t>(1u << i);
    k.vertexData.clear();
    k.vertexBlock = nullptr; k.vertexBlockSize = 0; k.pixelBlock = nullptr; k.pixelBlockSize = 0;
    // [CHOSEN, not recovered] BF2_DX_FRAMEMEM: a block the facade packed into the job arena is referenced, not copied (older readable block: one copy into this job's arena).
    // A context takes the block of its own slot (the shader object's block belongs to the owner thread); it lives in this context's arena, so it cannot be too old.
    auto contextBlock = [this](const void* shader, const uint8_t*& ptr, uint32_t& size) {
        const ContextConstants* const slot = frameMem_ ? constantSlotIfAny(shader) : nullptr;
        if (!slot || !slot->held || !slot->fsize) return false;
        ptr = slot->fdata; size = slot->fsize; return true;
    };
    const bool vsFrame = owner_ ? contextBlock(vs, k.vertexBlock, k.vertexBlockSize)
                                : frameMem_ && vs->effectConstants && vs->frameBlock.size && frameTakeBlock(vs->frameBlock, k.vertexBlock, k.vertexBlockSize);
    const bool psFrame = owner_ ? contextBlock(ps, k.pixelBlock, k.pixelBlockSize)
                                : frameMem_ && ps->effectConstants && ps->frameBlock.size && frameTakeBlock(ps->frameBlock, k.pixelBlock, k.pixelBlockSize);
    const std::vector<uint8_t>* const vsBlock = vsFrame ? nullptr : effectBlock(vs, vs->effectConstants, vs->constants);
    const std::vector<uint8_t>* const psBlock = psFrame ? nullptr : effectBlock(ps, ps->effectConstants, ps->constants);
    if (vs->constantSize && !vsFrame) {
        if (vsBlock) {
            k.vertexData.assign(vsBlock->begin(), vsBlock->end());
        } else {
            const uint8_t* regs = reinterpret_cast<const uint8_t*>(state.vertexF);
            k.vertexData.assign(regs, regs + std::min<size_t>(vs->constantSize, sizeof state.vertexF));
        }
    }
    k.pixelEffectBlock = psBlock != nullptr || psFrame;
    k.pixelEffect.clear();
    if (psBlock) k.pixelEffect.assign(psBlock->begin(), psBlock->end());
    {
        const uint8_t* regs = reinterpret_cast<const uint8_t*>(state.pixelF);
        size_t bytes = (psBlock || (capFast && psFrame)) ? size_t(8 * 16) : sizeof state.pixelF;   // BF2_DX_CAPFAST: a frame-memory block is an effect block too, 8 registers are what the linked shader reads from the device
        static const bool fullRegisters = std::getenv("BF2_DX_FULLREGS") != nullptr;   // old path: always the whole register file
        if (!psBlock && !(capFast && psFrame) && !fullRegisters) {
            // [CHOSEN, not recovered] Only the registers the linked shader's constant buffer holds (0 until the first link: then the whole file).
            const size_t known = ps->linkedConstantMax.load(std::memory_order_relaxed);
            if (known) bytes = std::min(bytes, std::max<size_t>(8 * 16, (known + 15) & ~size_t(15)));
        }
        k.pixelRegisters.assign(regs, regs + bytes);
    }
    pending_ = &k;   // finishDraw queues it once the draw call has bound its buffers
    return true;
}

// The vertex/index bindings and the draw command of a draw: written into the list at once, or (deferred) into the packet that
// prepareDraw started, which finishDraw then queues. Not elided: a DISCARD rename of a dynamic buffer needs the bind after the update.
void Device::bindStreamBuffer(uint32_t stream, const bf2rhi::BufferRef& buffer, uint32_t offset, uint32_t stride, BufferData* host)
{
    if (!pending_) { list_.setVertexBuffer(stream, buffer, offset, stride); return; }
    DrawPacket::Stream& s = pending_->stream[stream];
    if (pending_->byIndex) { s.bufferIdx = refBuffer(host, buffer); if (packRefMode() == 2) s.buffer = buffer; }
    else s.buffer = buffer;
    s.offset = offset;
    s.stride = stride;
    s.set = true;
}

void Device::bindIndexBuffer(const bf2rhi::BufferRef& buffer, bool wide, uint32_t offset, BufferData* host)
{
    if (!pending_) { list_.setIndexBuffer(buffer, wide, offset); return; }
    if (pending_->byIndex) { pending_->indexBufferIdx = refBuffer(host, buffer); if (packRefMode() == 2) pending_->indexBuffer = buffer; }
    else pending_->indexBuffer = buffer;
    pending_->indexWide = wide;
    pending_->indexOffset = offset;
    pending_->indexSet = true;
}

void Device::drawArrays(uint32_t vertices, uint32_t first)
{
    if (!pending_) { list_.draw(vertices, first); return; }
    pending_->indexed = false;
    pending_->count = vertices;
    pending_->first = first;
    pending_->base = 0;
}

void Device::drawIndexedList(uint32_t indices, uint32_t first, int32_t base)
{
    if (!pending_) { list_.drawIndexed(indices, first, base); return; }
    pending_->indexed = true;
    pending_->count = indices;
    pending_->first = first;
    pending_->base = base;
}

// Deferred: the draw is complete; queue its packet at the end of the list so far (after the buffer updates it depends on). A raw command
// that ended the pass in between (a non-dynamic buffer update) is answered by opening the pass again before the draw.
void Device::finishDraw()
{
    pixelProbe();   // [TEMP] BF2_DX_PIXEL
    if (!pending_) return;
    DrawPacket* const packet = pending_;
    pending_ = nullptr;
    usePass(drawPassRef());
    DeferredItem item;
    item.kind = DeferredItem::Draw;
    item.inQuery = queriesOpen_ != 0;
    item.passOpenBefore = list_.inPass();
    item.offset = static_cast<uint32_t>(list_.data().size());
    item.index = static_cast<uint32_t>(packetCount_);
    items_.push_back(item);
    ++packetCount_;
    holdForJob(static_cast<Held*>(packet->vs));
    holdForJob(static_cast<Held*>(packet->ps));
}

// ------------------------------------------------------------------------------------------------ draw runs
// [CHOSEN, not recovered] BF2_DX_DRAWRUN, see DrawRunApi.h. The caller guarantees that between runOpen and the last runDraw nothing else happens on this thread than what the records say
// (parameter values, streams, index buffer), so the packet of the first draw plus the records is exactly what the normal path would have captured. =2 proves it draw by draw (runCompare).
struct Device::RunCheck {
    const uint8_t* block[2]; uint32_t size[2];
    const void* texture[kStages];
    struct Stream { const void* buffer; uint32_t offset, stride; bool set; } stream[kStreams];
    const void* index; bool wide, indexed;
    uint32_t count, first; int32_t base;
    const void* vs; const void* ps;
    DWORD render[256], sampler[kStages][14];
    D3DVIEWPORT9 viewport; RECT scissor;
};

bool Device::runOpen(unsigned draws, bool check, const void* const shader[2], const unsigned char* block[2], unsigned size[2])
{
    static const uint32_t kMost = [] { const char* e = std::getenv("BF2_DX_DRAWRUNMAX"); return static_cast<uint32_t>(std::max(1, e ? std::atoi(e) : 64)); }();   // draws per packet: a longer run would hold back the piece for the translate thread (BF2_DX_CHUNK)
    D9_DEVICE_LOCK();   // another thread may record an upload or send the list
    run_.open = false;
    run_.check = false;
    if (!deferred_ || !frameMem_ || !arena_ || pending_ || !draws || !packetCount_ || items_.empty()) return false;
    const DeferredItem& last = items_.back();
    if (last.kind != DeferredItem::Draw || last.index != packetCount_ - 1 || last.offset != list_.data().size()) return false;
    DrawPacket& k = packets_[packetCount_ - 1];
    if (k.indexed != k.indexSet || k.runCount || k.type == D3DPT_TRIANGLEFAN) return false;
    if (shader[0] != static_cast<IUnknown*>(static_cast<IDirect3DVertexShader9*>(k.vs)) || shader[1] != static_cast<IUnknown*>(static_cast<IDirect3DPixelShader9*>(k.ps))) return false;   // not the shaders of the open pass
    // The records name whole blocks in the arena. A packet that carries its constants as a copy (the owner thread while contexts record, frameMemDevice) gets them put there now.
    auto intoArena = [this](const std::vector<uint8_t>& bytes, const uint8_t*& ptr, uint32_t& bytesOut) {
        uint8_t* const to = arena_->allocBlock(bytes.size());
        std::memcpy(to, bytes.data(), bytes.size());
        ptr = to; bytesOut = static_cast<uint32_t>(bytes.size());
    };
    if (k.vs->constantSize && !k.vertexBlock) {
        if (k.vertexData.empty() || !effectBlock(k.vs, k.vs->effectConstants, k.vs->constants)) return false;   // device registers, not the block of an effect
        intoArena(k.vertexData, k.vertexBlock, k.vertexBlockSize);
    }
    if (k.pixelEffectBlock && !k.pixelBlock) {
        if (k.pixelEffect.empty()) return false;
        intoArena(k.pixelEffect, k.pixelBlock, k.pixelBlockSize);
    }
    for (uint32_t i = 0; i < kStreams; ++i)
        if (state.streams[i] && !converted_[i].empty() && (state.streams[i]->data.usage & D3DUSAGE_DYNAMIC)) return false;   // converted for each draw (bindRangedStream)
    run_.packet = packetCount_ - 1;
    run_.type = k.type;
    run_.indexed = k.indexed;
    run_.most = std::min<uint32_t>(draws, kMost);
    run_.count = 0;
    run_.size[0] = k.vertexBlock ? k.vertexBlockSize : 0;
    run_.size[1] = k.pixelBlock ? k.pixelBlockSize : 0;
    run_.draws = reinterpret_cast<RunDraw*>(arena_->alloc(run_.most * sizeof(RunDraw)));
    run_.check = check;
    run_.open = true;
    block[0] = k.vertexBlock; size[0] = run_.size[0];
    block[1] = k.pixelBlock; size[1] = run_.size[1];
    if (!check) { k.run = run_.draws; return true; }
    if (!runCheck_) runCheck_ = std::make_shared<RunCheck>();
    RunCheck& c = *runCheck_;
    c.block[0] = k.vertexBlock; c.block[1] = k.pixelBlock; c.size[0] = run_.size[0]; c.size[1] = run_.size[1];
    for (uint32_t s = 0; s < kStages; ++s) c.texture[s] = packetTexture(k, s, texRefs_).get();
    for (uint32_t s = 0; s < kStreams; ++s) c.stream[s] = { packetStream(k, s, bufRefs_).get(), k.stream[s].offset, k.stream[s].stride, k.stream[s].set };
    c.index = packetIndexBuffer(k, bufRefs_).get(); c.wide = k.indexWide; c.indexed = k.indexed;
    c.vs = k.vs; c.ps = k.ps;
    std::memcpy(c.render, packetRender(k, renderSnaps_), sizeof c.render);
    for (uint32_t s = 0; s < kStages; ++s) std::memcpy(c.sampler[s], packetSampler(k, samplerSnaps_, s), sizeof c.sampler[s]);
    c.viewport = k.viewport; c.scissor = k.scissor;
    return true;
}

bool Device::runDraw(const bf2drawrun::Draw& draw)
{
    D9_DEVICE_LOCK();   // the textures and buffers are read as captureDraw reads them; another thread may record an upload or send the list, which ends the run
    if (!run_.open || (!run_.check && run_.count == run_.most) || draw.type != static_cast<unsigned>(run_.type) || draw.indexed != run_.indexed || !draw.primitives) return false;
    if (!run_.check && items_.back().offset != list_.data().size()) { run_.open = false; return false; }   // an upload since the first draw (a buffer locked with DISCARD): it would come after the records
    const uint64_t generation = openGen_;
    DrawPacket* const k = run_.check ? nullptr : &packets_[run_.packet];
    RunCheck* const c = run_.check ? runCheck_.get() : nullptr;
    RunDraw r = {};
    r.indexBuffer = DrawPacket::kNoRef;
    r.block[0] = draw.block[0];
    r.block[1] = draw.block[1];
    // Streams first: only they can still refuse.
    const bf2rhi::BufferRef* buffers[bf2drawrun::kMaxStreams];   // the buffer of the stream, or its entry in `converted`
    BufferData* hosts[bf2drawrun::kMaxStreams];
    RunStream streams[bf2drawrun::kMaxStreams];
    for (uint32_t i = 0; i < draw.streams; ++i) {
        const auto& from = draw.stream[i];
        if (from.stream >= kStreams || !from.buffer || from.stride != state.streamStride[from.stream]) return false;   // the element layout of the packet depends on the strides
        BufferData& data = static_cast<VertexBuffer*>(from.buffer)->data;
        streams[i] = { from.stream, 0, from.offset, from.stride };
        uint32_t base;
        buffers[i] = &data.bound(*this, base);
        streams[i].offset += base;
        hosts[i] = &data;
        if (!converted_[from.stream].empty() && from.stride && data.memory.size() >= from.stride) {
            if (data.usage & D3DUSAGE_DYNAMIC) return false;
            const bf2rhi::BufferRef& converted = convertedCopy(from.stream, data, from.stride, false);
            if (!converted) return false;   // the normal path converts it now, the next frame finds it
            buffers[i] = &converted;
            hosts[i] = nullptr;
            streams[i].stride = convertedStride_[from.stream];
            streams[i].offset = from.offset / from.stride * streams[i].stride;
        }
        if (owner_) data.ctxStamp.mark(generation);   // as SetStreamSource
    }
    IndexBuffer* const indices = static_cast<IndexBuffer*>(draw.indices);
    if (indices && (!indices->data.buffer || !draw.indexed)) return false;
    uint32_t indexBase = 0;
    const bf2rhi::BufferRef* const indexNow = indices ? &indices->data.bound(*this, indexBase) : nullptr;
    if (indices) indexBase /= indices->format == D3DFMT_INDEX32 ? 4u : 2u;   // places start at multiples of 256 bytes
    if (c) {   // =2: what the packet of the normal path must hold
        for (int s = 0; s < 2; ++s) if (draw.block[s]) c->block[s] = draw.block[s];
        for (uint32_t i = 0; i < draw.textures; ++i) {
            BaseTexture* const t = fromInterface(draw.texture[i].texture);
            c->texture[draw.texture[i].stage] = t ? t->image->texture.get() : nullptr;
        }
        for (uint32_t i = 0; i < draw.streams; ++i) c->stream[streams[i].stream] = { buffers[i]->get(), streams[i].offset, streams[i].stride, true };
        if (indices) { c->index = indexNow->get(); c->wide = indices->format == D3DFMT_INDEX32; }
        c->count = vertexCount(run_.type, draw.primitives); c->first = draw.start + indexBase; c->base = draw.base;
        return true;
    }
    if (draw.streams) {
        RunStream* const to = reinterpret_cast<RunStream*>(arena_->alloc(draw.streams * sizeof(RunStream)));
        for (uint32_t i = 0; i < draw.streams; ++i) {
            to[i] = streams[i];
            if (k->byIndex) { to[i].ref = refBuffer(hosts[i], *buffers[i]); continue; }
            to[i].ref = static_cast<uint32_t>(k->runBuffers.size());
            k->runBuffers.push_back(*buffers[i]);
        }
        r.streams = to;
        r.streamCount = draw.streams;
    }
    if (draw.textures) {
        RunTexture* const to = reinterpret_cast<RunTexture*>(arena_->alloc(draw.textures * sizeof(RunTexture)));
        for (uint32_t i = 0; i < draw.textures; ++i) {
            BaseTexture* const t = fromInterface(draw.texture[i].texture);
            to[i] = { draw.texture[i].stage, DrawPacket::kNoRef };
            if (!t || !t->image) continue;
            if (owner_) t->image->ctxStamp.mark(generation);   // as SetTexture
            if (!t->image->texture) continue;
            if (k->byIndex) { to[i].ref = refTexture(*t->image); continue; }
            to[i].ref = static_cast<uint32_t>(k->runTextures.size());
            k->runTextures.push_back(t->image->texture);
        }
        r.textures = to;
        r.textureCount = draw.textures;
    }
    if (indices) {
        if (owner_) indices->data.ctxStamp.mark(generation);   // as SetIndices
        r.indexWide = indices->format == D3DFMT_INDEX32;
        if (k->byIndex) r.indexBuffer = refBuffer(&indices->data, *indexNow);
        else {
            r.indexBuffer = static_cast<uint32_t>(k->runBuffers.size());
            k->runBuffers.push_back(*indexNow);
        }
    }
    r.count = vertexCount(run_.type, draw.primitives);
    r.first = draw.start + indexBase;
    r.base = draw.base;
    run_.draws[run_.count++] = r;
    k->runCount = run_.count;
    ++chunkCount_;   // the piece for the translate thread is due after as many draws as before
    PerfCounters& perf = perfStats();
    ++perf.draws;
    ++perf.runDraws;
    if (::dice::hfe::dx9rend::drawListPlayDepth() > 0) ++perf.listDraws;
    return true;
}

bool Device::runCompare()
{
    static bf2selfcheck::Counter& chk = bf2selfcheck::get("DRAWRUN");
    if (!run_.open || !run_.check || !runCheck_) return true;
    const char* what = nullptr;
    char where[96] = "";
    // A packet names its constant block in the arena or carries a copy of it (the owner thread while contexts record): the same bytes either way.
    auto sameBlock = [&where](const uint8_t* block, uint32_t blockSize, const std::vector<uint8_t>& copy, const uint8_t* record, uint32_t recordSize) {
        const uint8_t* const now = block ? block : copy.data();
        const uint32_t size = block ? blockSize : static_cast<uint32_t>(copy.size());
        if (size != recordSize) { std::snprintf(where, sizeof where, " (%u bytes against %u)", recordSize, size); return false; }
        for (uint32_t i = 0; i + 4 <= size; i += 4)
            if (std::memcmp(now + i, record + i, 4)) {
                float a, b;
                std::memcpy(&a, record + i, 4); std::memcpy(&b, now + i, 4);
                std::snprintf(where, sizeof where, " (byte %u of %u: %g against %g)", i, size, a, b);
                return false;
            }
        return true;
    };
    if (!packetCount_ || packetCount_ > packets_.size()) what = "no packet";
    else {
        const RunCheck& c = *runCheck_;
        const DrawPacket& k = packets_[packetCount_ - 1];
        if (k.vs != c.vs || k.ps != c.ps) what = "shader";
        else if (c.size[0] && !sameBlock(k.vertexBlock, k.vertexBlockSize, k.vertexData, c.block[0], c.size[0])) what = "vertex constants";
        else if (c.size[1] && !sameBlock(k.pixelBlock, k.pixelBlockSize, k.pixelEffect, c.block[1], c.size[1])) what = "pixel constants";
        else if (k.count != c.count || k.first != c.first || k.base != c.base || k.indexed != c.indexed) what = "index range";
        else if (packetIndexBuffer(k, bufRefs_).get() != c.index || k.indexWide != c.wide) what = "index buffer";
        else if (std::memcmp(packetRender(k, renderSnaps_), c.render, sizeof c.render)) what = "render states";
        else if (std::memcmp(&k.viewport, &c.viewport, sizeof c.viewport) || std::memcmp(&k.scissor, &c.scissor, sizeof c.scissor)) what = "viewport or scissor";
        for (uint32_t s = 0; s < kStages && !what; ++s) {
            if (packetTexture(k, s, texRefs_).get() != c.texture[s]) {
                what = "texture";
                const bf2rhi::Texture* const now = packetTexture(k, s, texRefs_).get();
                const bf2rhi::Texture* const record = static_cast<const bf2rhi::Texture*>(c.texture[s]);
                std::snprintf(where, sizeof where, " (stage %u: %ux%u%s against %ux%u%s)", s, record ? record->width : 0u, record ? record->height : 0u, record && record->cube ? " cube" : "",
                              now ? now->width : 0u, now ? now->height : 0u, now && now->cube ? " cube" : "");
            }
            else if (std::memcmp(packetSampler(k, samplerSnaps_, s), c.sampler[s], sizeof c.sampler[s])) what = "sampler states";
        }
        for (uint32_t s = 0; s < kStreams && !what; ++s)
            if (k.stream[s].set != c.stream[s].set || (c.stream[s].set && (packetStream(k, s, bufRefs_).get() != c.stream[s].buffer || k.stream[s].offset != c.stream[s].offset || k.stream[s].stride != c.stream[s].stride))) what = "vertex stream";
    }
    chk.note(what != nullptr);
    if (what) {
        static std::atomic<unsigned> shown{ 0 };
        if (shown.fetch_add(1) < 16) std::fprintf(stderr, "[DRAWRUN check] %s: the record and the normal path differ%s\n", what, where);
    }
    return !what;
}

void Device::invalidateEmitted()
{
    if (!deferred_) { resetEmitted(); return; }
    DeferredItem item;
    item.kind = DeferredItem::Invalidate;
    item.passOpenBefore = list_.inPass();
    item.offset = static_cast<uint32_t>(list_.data().size());
    items_.push_back(item);
}

// Submit thread (or whoever translates): the second half of prepareDraw, from a packet. Mirrors prepareDraw; keep the two in step until the
// old path is retired.
bool Device::translateDraw(const DrawPacket& packet, bf2rhi::CommandList& out, const std::vector<bf2rhi::TextureRef>& texRefs, const std::vector<bf2rhi::BufferRef>& bufRefs,
                        const std::vector<RenderSnap>& renderSnaps, const std::vector<SamplerSnap>& samplerSnaps, const InstanceDraw* instance)
{
    const PacketView v(packet);
    VertexShader* vs = v.vs;
    PixelShader* ps = v.ps;
    const DWORD (&rs)[256] = packetRender(v.packet, renderSnaps);
    PixelShader::Linked* linked;
    {   // BF2_DX_PARALLELX: the link cache is shared by the workers of one run
        linked = xActive_.load(std::memory_order_acquire) ? linkShared(*ps, *vs, v.post) : linkPixelUnlocked(*ps, *vs, v.post);
    }
    if (!linked) return false;
    const bf2rhi::PassDesc& pass = xp();
    const bf2rhi::TextureRef& depth = pass.depth;
    const bf2rhi::ShaderRef& vsShader = instance ? instance->shader : vs->shader;   // BF2_DX_INSTANCE: the variant for a group

    // [CHOSEN, not recovered] BF2_DX_PIPELAST=1|2 (off by default; 2 = also builds the description and compares): a draw whose pipeline inputs equal those of the draw before on this thread
    // (shaders, element list plan, topology, the render states a pipeline reads, the pass targets) takes the same pipeline: no description, no vector copy, no lock, no hash lookup.
    // Each thread keeps the last draw of 64 places in a small table: the lists of one frame go back and forth between a few pipelines, and with several contexts every miss was a lock and
    // four counts that all of them share.
    static const int pipeLast = [] { const char* e = std::getenv("BF2_DX_PIPELAST"); const int v = e ? std::atoi(e) : 0; if (v == 2) bf2selfcheck::get("PIPELAST"); return v; }();
    struct PipeKey {
        const void* vs; const void* shader; uint64_t elementsFrom; uint32_t type, x8Mask, colorCount;   // vs and shader: the RHI shaders, which PipeLast keeps alive (an address is never reused while it is compared)
        uint32_t color[4], depthFormat, samples; DWORD rs[34];   // what the pipeline reads from the pass: the formats and the sample count, not the texture objects
        bool operator==(const PipeKey& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
    };
    struct PipeLast { PipeKey key; bf2rhi::PipelineRef ref; bf2rhi::ShaderRef vsRef, psRef; bool valid = false; };
    static thread_local PipeLast kept[64];
    const uint32_t place = pipeLast ? (static_cast<uint32_t>(reinterpret_cast<uintptr_t>(vsShader.get()) >> 4) * 2654435761u ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(linked->shader.get()) >> 4) * 0x85EBCA6Bu
        ^ static_cast<uint32_t>(v.elementsFrom) * 0x9E3779B1u ^ (rs[D3DRS_CULLMODE] * 4u + rs[D3DRS_ALPHABLENDENABLE] * 2u + rs[D3DRS_ZWRITEENABLE]) * 0xC2B2AE3Du) >> 26 : 0u;
    PipeLast& last = kept[place];
    PipeKey key;
    bool reuse = false;
    if (pipeLast) {
        std::memset(&key, 0, sizeof key);   // padding too: the key is compared as bytes
        key.vs = vsShader.get(); key.shader = linked->shader.get(); key.elementsFrom = v.elementsFrom; key.type = static_cast<uint32_t>(v.type); key.x8Mask = v.x8Mask; key.colorCount = pass.colorCount;
        for (uint32_t i = 0; i < pass.colorCount && i < 4; ++i) key.color[i] = pass.color[i].texture ? static_cast<uint32_t>(pass.color[i].texture->format) : 0xFFFFFFFFu;
        key.depthFormat = depth ? static_cast<uint32_t>(depth->format) : 0xFFFFFFFFu;
        key.samples = pass.colorCount && pass.color[0].texture ? pass.color[0].texture->samples : 1u;
        const D3DRENDERSTATETYPE used[34] = { D3DRS_FILLMODE, D3DRS_CULLMODE, D3DRS_SCISSORTESTENABLE, D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE,
            D3DRS_ZFUNC, D3DRS_STENCILENABLE, D3DRS_STENCILMASK, D3DRS_STENCILWRITEMASK, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS, D3DRS_STENCILFUNC,
            D3DRS_TWOSIDEDSTENCILMODE, D3DRS_CCW_STENCILFAIL, D3DRS_CCW_STENCILZFAIL, D3DRS_CCW_STENCILPASS, D3DRS_CCW_STENCILFUNC, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
            D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_SEPARATEALPHABLENDENABLE, D3DRS_SRCBLENDALPHA, D3DRS_DESTBLENDALPHA, D3DRS_BLENDOPALPHA, D3DRS_COLORWRITEENABLE,
            D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2, D3DRS_COLORWRITEENABLE3, D3DRS_ADAPTIVETESS_Y, D3DRS_POINTSIZE };
        for (int i = 0; i < 34; ++i) key.rs[i] = rs[used[i]];
        reuse = last.valid && v.elementsFrom && last.key == key;
    }
    bf2rhi::PipelineRef made;   // stays empty when the last pipeline is taken: no reference count changes then
    if (!reuse || pipeLast == 2) {
    bf2rhi::PipelineDesc d;
    d.vertex = vsShader;
    d.pixel = linked->shader;
    d.topology = v.type == D3DPT_POINTLIST ? bf2rhi::Topology::PointList
               : v.type == D3DPT_LINELIST ? bf2rhi::Topology::LineList
               : v.type == D3DPT_LINESTRIP ? bf2rhi::Topology::LineStrip
               : v.type == D3DPT_TRIANGLESTRIP ? bf2rhi::Topology::TriangleStrip : bf2rhi::Topology::TriangleList;
    d.elements = v.elements;
    d.raster.fill = rs[D3DRS_FILLMODE] == D3DFILL_WIREFRAME ? bf2rhi::Fill::Wireframe : bf2rhi::Fill::Solid;
    // D3D9 names the winding to discard; here clockwise is front.
    d.raster.cull = rs[D3DRS_CULLMODE] == D3DCULL_CCW ? bf2rhi::Cull::Back
                  : rs[D3DRS_CULLMODE] == D3DCULL_CW ? bf2rhi::Cull::Front : bf2rhi::Cull::None;
    d.raster.scissor = rs[D3DRS_SCISSORTESTENABLE] != 0;
    d.raster.depthBias = asFloat(rs[D3DRS_DEPTHBIAS]);
    d.raster.slopeBias = asFloat(rs[D3DRS_SLOPESCALEDEPTHBIAS]);

    d.depth.test = depth && rs[D3DRS_ZENABLE] != 0;
    d.depth.write = d.depth.test && rs[D3DRS_ZWRITEENABLE] != 0;
    d.depth.compare = compareOf(rs[D3DRS_ZFUNC]);
    d.depth.stencil = depth && rs[D3DRS_STENCILENABLE] != 0;
    d.depth.readMask = static_cast<uint8_t>(rs[D3DRS_STENCILMASK]);
    d.depth.writeMask = static_cast<uint8_t>(rs[D3DRS_STENCILWRITEMASK]);
    d.depth.front = { stencilOf(rs[D3DRS_STENCILFAIL]), stencilOf(rs[D3DRS_STENCILZFAIL]),
                      stencilOf(rs[D3DRS_STENCILPASS]), compareOf(rs[D3DRS_STENCILFUNC]) };
    d.depth.back = d.depth.front;
    if (rs[D3DRS_TWOSIDEDSTENCILMODE])
        d.depth.back = { stencilOf(rs[D3DRS_CCW_STENCILFAIL]), stencilOf(rs[D3DRS_CCW_STENCILZFAIL]),
                         stencilOf(rs[D3DRS_CCW_STENCILPASS]), compareOf(rs[D3DRS_CCW_STENCILFUNC]) };

    d.blend.enable = rs[D3DRS_ALPHABLENDENABLE] != 0;
    if (d.blend.enable) {
        d.blend.src = blendOf(rs[D3DRS_SRCBLEND]);
        d.blend.dst = blendOf(rs[D3DRS_DESTBLEND]);
        d.blend.op = static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOP] >= 1 && rs[D3DRS_BLENDOP] <= 5
                                                      ? rs[D3DRS_BLENDOP] - 1 : 0);
        const bool separate = rs[D3DRS_SEPARATEALPHABLENDENABLE] != 0;
        d.blend.srcAlpha = separate ? blendOf(rs[D3DRS_SRCBLENDALPHA]) : d.blend.src;
        d.blend.dstAlpha = separate ? blendOf(rs[D3DRS_DESTBLENDALPHA]) : d.blend.dst;
        d.blend.opAlpha = separate && rs[D3DRS_BLENDOPALPHA] >= 1 && rs[D3DRS_BLENDOPALPHA] <= 5
                              ? static_cast<bf2rhi::BlendOp>(rs[D3DRS_BLENDOPALPHA] - 1) : d.blend.op;
    }
    const DWORD writes[4] = { rs[D3DRS_COLORWRITEENABLE], rs[D3DRS_COLORWRITEENABLE1], rs[D3DRS_COLORWRITEENABLE2],
                              rs[D3DRS_COLORWRITEENABLE3] };
    for (int i = 0; i < 4; ++i) {
        d.blend.writeMask[i] = static_cast<uint8_t>(writes[i] & 15);
        // an X8 target keeps alpha 1, so blending with destination alpha behaves as on D3D9
        if ((v.x8Mask >> i) & 1) d.blend.writeMask[i] &= 7;
    }

    for (uint32_t i = 0; i < pass.colorCount; ++i)
        if (pass.color[i].texture) d.colorFormats[i] = pass.color[i].texture->format;
    // Transparency AA (alpha to coverage): the engine turns it on with a vendor render state, D3DRS_ADAPTIVETESS_Y = 'ATOC' (NVIDIA) or
    // D3DRS_POINTSIZE = 'A2M1' (AMD), only while the target is multisampled. Named policy, BF2_DX_A2C=0 disables.
    {
        static const bool a2cOff = [] { const char* v = std::getenv("BF2_DX_A2C"); return v && v[0] == '0' && !v[1]; }();
        const bool multisampled = pass.colorCount && pass.color[0].texture && pass.color[0].texture->samples > 1;
        if (multisampled && !a2cOff &&
            (rs[D3DRS_ADAPTIVETESS_Y] == 0x434F5441u /* 'ATOC' */ || rs[D3DRS_POINTSIZE] == 0x314D3241u /* 'A2M1' */))
            d.blend.alphaToCoverage = true;
    }
    if (depth) d.depthFormat = depth->format;
    if (pass.colorCount && pass.color[0].texture) d.samples = pass.color[0].texture->samples;
    made = pipelines_.get(*gpuRef_, d);
    if (reuse) { static bf2selfcheck::Counter& chk = bf2selfcheck::get("PIPELAST"); chk.note(made.get() != last.ref.get()); }
    if (reuse && made.get() != last.ref.get()) {
        static std::atomic<unsigned> shown{ 0 };
        if (shown.fetch_add(1) < 8) log("[PIPELAST check] the pipeline of the draw before differs from the one built for this draw");
    }
    }   // !reuse || check
    if (pipeLast && made) { last.key = key; last.ref = made; last.vsRef = vsShader; last.psRef = linked->shader; last.valid = true; }
    const bf2rhi::PipelineRef& pipeline = made ? made : reuse ? last.ref : made;
    if (!pipeline) {
        log("pipeline: %s", gpuRef_->lastError().c_str());
        return false;
    }
    emitPipeline(pipeline);
    emitStencilReference(static_cast<uint8_t>(rs[D3DRS_STENCILREF]));
    const DWORD bf = rs[D3DRS_BLENDFACTOR];
    const float factor[4] = { ((bf >> 16) & 255) / 255.0f, ((bf >> 8) & 255) / 255.0f, (bf & 255) / 255.0f, (bf >> 24) / 255.0f };
    emitBlendFactor(factor);
    if (v.missing) out.setVertexBuffer(kStreams, zeros_, 0, 0);

    const D3DVIEWPORT9& vp = v.viewport;
    bf2rhi::Viewport viewport;
    viewport.x = vp.X + 0.5f;
    viewport.y = vp.Y + 0.5f;
    bf2gfx11::enhanced::addJitter(rs, vp.Width, vp.Height, viewport.x, viewport.y);        // dx12-enhanced: temporalAA
    viewport.width = static_cast<float>(vp.Width);
    viewport.height = static_cast<float>(vp.Height);
    viewport.minDepth = vp.MinZ;
    viewport.maxDepth = vp.MaxZ;
    emitViewport(viewport);
    if (rs[D3DRS_SCISSORTESTENABLE]) emitScissor({ v.scissor.left, v.scissor.top, v.scissor.right, v.scissor.bottom });

    if (vs->constantSize) {
        if (v.vertexBlock) emitConstantBlock(bf2rhi::Stage::Vertex, 0, v.vertexBlock, v.vertexBlockSize);
        else emitConstants(bf2rhi::Stage::Vertex, 0, v.vertexData.data(), static_cast<uint32_t>(v.vertexData.size()));
    }
    if (instance) emitConstants(bf2rhi::Stage::Vertex, 3, instance->rows, instance->bytes);   // cbuffer OBF2Inst : register(b3) of the variant
    if (linked->constantSize) {
        if (linked->usesDeviceRegisters) {
            emitConstants(bf2rhi::Stage::Pixel, 0, v.pixelRegisters.data(), 8 * 16);
        } else if (v.pixelEffectBlock) {
            if (v.pixelBlock) emitConstantBlock(bf2rhi::Stage::Pixel, 0, v.pixelBlock, v.pixelBlockSize);
            else emitConstants(bf2rhi::Stage::Pixel, 0, v.pixelEffect.data(), static_cast<uint32_t>(v.pixelEffect.size()));
        } else {
            emitConstants(bf2rhi::Stage::Pixel, 0, v.pixelRegisters.data(),
                          static_cast<uint32_t>(std::min<size_t>(linked->constantSize, v.pixelRegisters.size())));
        }
    }
    if (!v.post.none()) {
        const DWORD c = rs[D3DRS_FOGCOLOR];
        bf2gfx11::PostConstants p = {};
        p.fogColor[0] = ((c >> 16) & 255) / 255.0f;
        p.fogColor[1] = ((c >> 8) & 255) / 255.0f;
        p.fogColor[2] = (c & 255) / 255.0f;
        p.alphaRef = static_cast<float>(rs[D3DRS_ALPHAREF] & 255);
        p.fogStart = asFloat(rs[D3DRS_FOGSTART]);
        p.fogEnd = asFloat(rs[D3DRS_FOGEND]);
        p.fogDensity = asFloat(rs[D3DRS_FOGDENSITY]);
        emitConstants(bf2rhi::Stage::Pixel, 1, &p, sizeof p);
    }

    static const bool noReadable = std::getenv("BF2_DX_B_NOREADABLE") != nullptr;
    auto readable = [&pass](const bf2rhi::TextureRef& t) -> const bf2rhi::TextureRef& {   // by reference: no reference-count pair per texture slot per draw
        static const bf2rhi::TextureRef none;
        if (noReadable) return t;
        for (uint32_t i = 0; i < pass.colorCount; ++i)
            if (t && pass.color[i].texture == t) return none;
        return t == pass.depth && !pass.depthReadOnly ? none : t;
    };
    bf2rhi::SamplerRef heldSampler;
    const bool several = xActive_.load(std::memory_order_acquire);
    auto samplerOf = [this, &heldSampler, several](uint32_t stage, const DWORD (&state)[14]) -> const bf2rhi::SamplerRef& {   // the sampler of the draw before by reference, as readable() above
        if (several) return samplerShared(stage, state);
        const SamplerSlot& slot = samplerSlot_[stage];
        if (slot.valid && std::memcmp(slot.key, state, sizeof state) == 0) return slot.ref;
        heldSampler = samplerCached(stage, state);
        return heldSampler;
    };
    for (const auto& s : linked->slots) {
        if (s.first >= 16) continue;
        const bf2rhi::TextureRef& t = packetTexture(v.packet, s.first, texRefs);
        emitTexture(bf2rhi::Stage::Pixel, s.second, readable(t ? t : black_));
        emitSampler(bf2rhi::Stage::Pixel, s.first, samplerOf(s.first, packetSampler(v.packet, samplerSnaps, s.first)));
    }
    for (uint32_t i = 0; i < 4; ++i) {
        if (!v.vertexStageBound(i)) continue;
        emitTexture(bf2rhi::Stage::Vertex, i, readable(packetTexture(v.packet, kVertexStage0 + i, texRefs)));
        emitSampler(bf2rhi::Stage::Vertex, i, samplerOf(kVertexStage0 + i, packetSampler(v.packet, samplerSnaps, kVertexStage0 + i)));
    }
    for (uint32_t s = 0; s < kStreams; ++s)
        if (v.streamSet(s)) out.setVertexBuffer(s, packetStream(v.packet, s, bufRefs), v.streamOffset(s), v.streamStride(s));
    if (v.indexSet) out.setIndexBuffer(packetIndexBuffer(v.packet, bufRefs), v.indexWide, v.indexOffset);
    if (instance) out.drawIndexedInstanced(v.count, instance->instances, v.first, v.base);
    else if (v.indexed) out.drawIndexed(v.count, v.first, v.base);
    else out.draw(v.count, v.first);
    // [CHOSEN, not recovered] BF2_DX_DRAWRUN: the draws that were recorded as changes to this one. Pipeline, states, samplers, targets, viewport and everything a record does not name stay as they are.
    const std::vector<bf2rhi::TextureRef>& runTextures = packet.byIndex ? texRefs : packet.runTextures;
    const std::vector<bf2rhi::BufferRef>& runBuffers = packet.byIndex ? bufRefs : packet.runBuffers;
    static const bf2rhi::BufferRef noBuffer;
    for (uint32_t d = 0; d < packet.runCount; ++d) {
        const RunDraw& r = packet.run[d];
        if (r.block[0] && vs->constantSize) emitConstantBlock(bf2rhi::Stage::Vertex, 0, r.block[0], v.vertexBlockSize);
        if (r.block[1] && linked->constantSize && !linked->usesDeviceRegisters) emitConstantBlock(bf2rhi::Stage::Pixel, 0, r.block[1], v.pixelBlockSize);
        for (uint32_t t = 0; t < r.textureCount; ++t) {
            static const bf2rhi::TextureRef none;
            const bf2rhi::TextureRef& texture = r.textures[t].ref < runTextures.size() ? runTextures[r.textures[t].ref] : none;
            for (const auto& s : linked->slots)
                if (s.first == r.textures[t].stage) emitTexture(bf2rhi::Stage::Pixel, s.second, readable(texture ? texture : black_));
        }
        for (uint32_t t = 0; t < r.streamCount; ++t) out.setVertexBuffer(r.streams[t].stream, r.streams[t].ref < runBuffers.size() ? runBuffers[r.streams[t].ref] : noBuffer, r.streams[t].offset, r.streams[t].stride);
        if (r.indexBuffer != DrawPacket::kNoRef) out.setIndexBuffer(runBuffers[r.indexBuffer], r.indexWide != 0, 0);
        if (v.indexed) out.drawIndexed(r.count, r.first, r.base);
        else out.draw(r.count, r.first);
    }
    return true;
}

const bf2rhi::SamplerRef& Device::samplerShared(uint32_t stage, const DWORD (&s)[14])
{
    struct Kept { uint64_t device = 0; DWORD key[14]; bf2rhi::SamplerRef ref; };
    static thread_local Kept kept[kStages];
    static thread_local bf2rhi::SamplerRef other;
    Kept* const k = stage < kStages ? &kept[stage] : nullptr;
    if (k && k->device == cacheSerial_ && k->ref && std::memcmp(k->key, s, sizeof s) == 0) return k->ref;
    bf2rhi::SamplerRef& out = k ? k->ref : other;
    {
        std::lock_guard<std::mutex> shared(translateMutex_);
        out = samplerCached(stage, s);
    }
    if (k) { k->device = cacheSerial_; std::memcpy(k->key, s, sizeof s); }
    return out;
}

PixelShader::Linked* Device::linkShared(PixelShader& pixel, VertexShader& vertex, const bf2gfx11::PostProcess& post)
{
    struct Kept { const void* pixel; const void* vertex; uint32_t gone, post; uint64_t device; PixelShader::Linked* linked; };
    static thread_local Kept kept[256] = {};
    const uint32_t gone = shadersGone().load(std::memory_order_acquire), postBits = post.alphaFunc * 16u + post.fog;
    const uint32_t mixed = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&pixel) >> 4) * 2654435761u ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&vertex) >> 4) * 0x85EBCA6Bu ^ postBits * 0x9E3779B1u;
    Kept& k = kept[mixed >> 24];
    if (k.pixel == &pixel && k.vertex == &vertex && k.gone == gone && k.post == postBits && k.device == cacheSerial_) return k.linked;
    PixelShader::Linked* linked;
    {
        std::lock_guard<std::mutex> shared(translateMutex_);
        linked = linkPixelUnlocked(pixel, vertex, post);
    }
    if (linked) k = { &pixel, &vertex, gone, postBits, cacheSerial_, linked };   // map nodes keep their place as long as the shader lives
    return linked;
}

// ------------------------------------------------------------------------------------------------ instancing
// [CHOSEN, not recovered] BF2_DX_INSTANCE=1|2 (off by default; 2 = also checks every group; needs BF2_DX_DEFER like the rest of the translate path): draws that follow each other and differ only in the
// vertex shader constants are translated as ONE instanced draw. The vertex shader gets a variant (Sm5Compiler buildInstancedVertex): the constants that differ come from a constant array
// (OBF2Inst, b3) indexed by SV_InstanceID; the effect files are not touched. A group needs: the same vertex and pixel shader, the same render and sampler states, textures, vertex and
// index streams and index range, the same pixel shader constants, the same viewport and scissor, opaque (no blending, depth test and write on). Instances are drawn in order, so the picture is
// the one of the single draws. Only draws that are neighbours after the engine's own sort are joined; "resortable" counts the draws that an equal earlier draw of the same job could
// have joined if the queue were sorted (not done). =2: every group is checked: each instance's stored rows equal the packed block of its draw, and every other row of every block
// equals the first draw's ("[INSTANCE check]" must show 0 differences). A variant is built on a helper thread; until it is ready the draws are plain.
namespace {
int instanceMode()
{
    static const int v = [] { const char* e = std::getenv("BF2_DX_INSTANCE"); const int n = e ? std::atoi(e) : 0; if (n == 2) bf2selfcheck::get("INSTANCE"); return n; }();
    return v;
}
enum InstWhy { IwNoSource, IwNotIndexed, IwBlend, IwNoDepth, IwSlot3, IwBlockSize, IwNever, IwAlone, IwNoVariant, IwTooManyRows, IwCount };
const char* const kInstWhy[IwCount] = { "no vertex source", "not indexed", "blending", "no depth write", "vs uses b3", "constant block size", "variant failed", "no equal neighbour", "variant building", "rows do not fit" };
struct InstStats {
    std::atomic<uint64_t> draws{ 0 }, groups{ 0 }, joined{ 0 }, instances{ 0 }, resortable{ 0 }, built{ 0 }, failed{ 0 }, ignoredRows{ 0 }, why[IwCount];
};
InstStats& instStats() { static InstStats s; return s; }
void instReport()
{
    InstStats& s = instStats();
    uint64_t lastDraws = 0;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        const uint64_t d = s.draws.load();
        if (d == lastDraws) continue;
        lastDraws = d;
        std::string refused;
        for (int i = 0; i < IwCount; ++i) refused += std::string(i ? ", " : "") + kInstWhy[i] + " " + std::to_string(s.why[i].load());
        std::fprintf(stderr, "[INSTANCE] draws seen %llu, groups %llu, draws joined %llu (= instances %llu, saved %llu draws), resortable %llu, variants built %llu failed %llu, rows ignored (unused constants) %llu; refused: %s\n",
                     static_cast<unsigned long long>(d), static_cast<unsigned long long>(s.groups.load()), static_cast<unsigned long long>(s.joined.load()), static_cast<unsigned long long>(s.instances.load()),
                     static_cast<unsigned long long>(s.instances.load() - s.groups.load()), static_cast<unsigned long long>(s.resortable.load()), static_cast<unsigned long long>(s.built.load()),
                     static_cast<unsigned long long>(s.failed.load()), static_cast<unsigned long long>(s.ignoredRows.load()), refused.c_str());
    }
}
struct Span { const uint8_t* data; uint32_t size; };
Span vertexSpan(const DrawPacket& k) { return k.vertexBlock ? Span{ k.vertexBlock, k.vertexBlockSize } : Span{ k.vertexData.data(), static_cast<uint32_t>(k.vertexData.size()) }; }
Span pixelSpan(const DrawPacket& k)
{
    if (!k.pixelEffectBlock) return Span{ k.pixelRegisters.data(), static_cast<uint32_t>(k.pixelRegisters.size()) };
    return k.pixelBlock ? Span{ k.pixelBlock, k.pixelBlockSize } : Span{ k.pixelEffect.data(), static_cast<uint32_t>(k.pixelEffect.size()) };
}
bool sameBytes(const Span& a, const Span& b) { return a.size == b.size && (!a.size || !std::memcmp(a.data, b.data, a.size)); }
} // namespace

size_t Device::instanceRun(Job& job, size_t first, size_t itemCount, bf2rhi::CommandList& out)
{
    if (job.packets[job.items[first].index].runCount) return 1;   // BF2_DX_DRAWRUN: its draws follow it, translateDraw writes them
    static std::once_flag started;
    std::call_once(started, [] { std::thread(instReport).detach(); });
    InstStats& st = instStats();
    st.draws.fetch_add(1, std::memory_order_relaxed);
    const DeferredItem& item0 = job.items[first];
    const DrawPacket& A = job.packets[item0.index];
    VertexShader* vs = A.vs;
    auto refuse = [&](InstWhy why) -> size_t { st.why[why].fetch_add(1, std::memory_order_relaxed); return 1; };
    if (!vs || !A.ps || !vs->source) return refuse(IwNoSource);
    if (!A.indexed || !A.indexSet) return refuse(IwNotIndexed);
    const DWORD (&rsA)[256] = packetRender(A, job.renderSnaps);
    if (rsA[D3DRS_ALPHABLENDENABLE]) return refuse(IwBlend);
    if (!rsA[D3DRS_ZENABLE] || !rsA[D3DRS_ZWRITEENABLE]) return refuse(IwNoDepth);
    if (!vs->shader || (vs->shader->bindings.constants & 8u)) return refuse(IwSlot3);
    const Span blockA = vertexSpan(A);
    if (blockA.size < 16 || (blockA.size & 15u) || !A.elementsFrom) return refuse(IwBlockSize);

    // "resortable": the same mesh range drawn earlier in this job (not a neighbour)
    static thread_local std::unordered_set<uint64_t> seen;
    if (!first) seen.clear();
    uint64_t key = reinterpret_cast<uintptr_t>(vs) * 1000003ull ^ reinterpret_cast<uintptr_t>(A.ps) * 998244353ull;
    key = key * 31 + reinterpret_cast<uintptr_t>(packetStream(A, 0, job.bufRefs).get()) + A.stream[0].offset;
    key = key * 31 + reinterpret_cast<uintptr_t>(packetIndexBuffer(A, job.bufRefs).get()) + A.first * 7ull + A.count * 13ull + static_cast<uint32_t>(A.base);
    const bool seenBefore = !seen.insert(key).second;

    // the neighbours that are equal in everything but the vertex constants
    std::vector<size_t> members(1, first);
    auto sameDraw = [&](const DrawPacket& B) -> bool {
        if (B.vs != A.vs || B.ps != A.ps || B.type != A.type || B.post.alphaFunc != A.post.alphaFunc || B.post.fog != A.post.fog || B.missing != A.missing || B.x8Mask != A.x8Mask) return false;
        if (B.elementsFrom != A.elementsFrom || !B.indexed || !B.indexSet || B.runCount) return false;
        if (B.indexWide != A.indexWide || B.indexOffset != A.indexOffset || B.count != A.count || B.first != A.first || B.base != A.base) return false;
        if (std::memcmp(packetRender(B, job.renderSnaps), rsA, sizeof rsA)) return false;
        if (std::memcmp(&B.viewport, &A.viewport, sizeof A.viewport) || std::memcmp(&B.scissor, &A.scissor, sizeof A.scissor)) return false;
        for (uint32_t s = 0; s < kStages; ++s) {
            if (packetTexture(B, s, job.texRefs).get() != packetTexture(A, s, job.texRefs).get()) return false;
            if (std::memcmp(packetSampler(B, job.samplerSnaps, s), packetSampler(A, job.samplerSnaps, s), sizeof(DWORD) * 14)) return false;
        }
        for (uint32_t s = 0; s < 4; ++s) if (B.vertexStageBound[s] != A.vertexStageBound[s]) return false;
        for (uint32_t s = 0; s < kStreams; ++s) {
            if (B.stream[s].set != A.stream[s].set) return false;
            if (!A.stream[s].set) continue;
            if (packetStream(B, s, job.bufRefs).get() != packetStream(A, s, job.bufRefs).get() || B.stream[s].offset != A.stream[s].offset || B.stream[s].stride != A.stream[s].stride) return false;
        }
        if (packetIndexBuffer(B, job.bufRefs).get() != packetIndexBuffer(A, job.bufRefs).get()) return false;
        if (B.pixelEffectBlock != A.pixelEffectBlock || !sameBytes(pixelSpan(A), pixelSpan(B))) return false;
        if (B.pixelRegisters.size() != A.pixelRegisters.size() || (!A.pixelRegisters.empty() && std::memcmp(B.pixelRegisters.data(), A.pixelRegisters.data(), A.pixelRegisters.size()))) return false;
        const Span b = vertexSpan(B);
        return b.size == blockA.size;
    };
    for (size_t j = first + 1; j < itemCount && members.size() < 256; ++j) {
        const DeferredItem& it = job.items[j];
        if (it.kind != DeferredItem::Draw || it.offset != item0.offset || it.passOpenBefore != item0.passOpenBefore || it.inQuery) break;
        if (!sameDraw(job.packets[it.index])) break;
        members.push_back(j);
    }
    if (members.size() < 2) { if (seenBefore) st.resortable.fetch_add(1, std::memory_order_relaxed); return refuse(IwAlone); }

    // the rows of $Globals that differ
    std::vector<uint32_t> diff;
    const uint32_t blockRows = blockA.size / 16;
    for (uint32_t r = 0; r < blockRows; ++r)
        for (size_t m = 1; m < members.size(); ++m) {
            const Span b = vertexSpan(job.packets[job.items[members[m]].index]);
            if (std::memcmp(b.data + r * 16, blockA.data + r * 16, 16)) { diff.push_back(r); break; }
        }

    if (diff.empty()) return refuse(IwAlone);   // identical draws: nothing for a variant to carry

    // the variant for the rows that ever differed in this shader
    std::shared_ptr<InstanceBuild> build;
    bf2rhi::ShaderRef shader;
    {
        std::lock_guard<std::mutex> lock(vs->instMutex);
        if (vs->instNever) return refuse(IwNever);
        bool subset = vs->instBuild != nullptr;
        for (uint32_t r : diff) subset = subset && std::find(vs->instRows.begin(), vs->instRows.end(), r) != vs->instRows.end();
        if (!subset) {
            if (vs->instRebuilds >= 4) { vs->instNever = true; return refuse(IwNever); }
            for (uint32_t r : diff) if (std::find(vs->instRows.begin(), vs->instRows.end(), r) == vs->instRows.end()) vs->instRows.push_back(r);
            std::sort(vs->instRows.begin(), vs->instRows.end());
            ++vs->instRebuilds;
            vs->instShader.reset();
            auto b = std::make_shared<InstanceBuild>();
            vs->instBuild = b;
            std::thread([b, source = vs->source, code = vs->code, rows = vs->instRows] {
                std::string error;
                bf2gfx11::InstanceVariant variant;
                const bool ok = bf2gfx11::buildInstancedVertex(*source, code, rows, variant, error);
                b->error = error;
                if (ok) b->variant = std::move(variant);
                b->state.store(ok ? 1 : 2, std::memory_order_release);
            }).detach();
            return refuse(IwNoVariant);
        }
        build = vs->instBuild;
        const int state = build->state.load(std::memory_order_acquire);
        if (state == 0) return refuse(IwNoVariant);
        if (state == 2) {
            vs->instNever = true;
            st.failed.fetch_add(1, std::memory_order_relaxed);
            log("[INSTANCE] no variant for vertex shader %llu: %s", static_cast<unsigned long long>(vs->serial), build->error.c_str());
            return refuse(IwNever);
        }
        if (!vs->instShader) {
            vs->instShader = gpuRef_->createShader(bf2rhi::Stage::Vertex, build->variant.code.data(), build->variant.code.size());
            if (!vs->instShader) { vs->instNever = true; log("[INSTANCE] variant shader: %s", gpuRef_->lastError().c_str()); return refuse(IwNever); }
            st.built.fetch_add(1, std::memory_order_relaxed);
        }
        shader = vs->instShader;
    }
    const std::vector<uint32_t>& stored = build->variant.rows;
    const uint32_t K = static_cast<uint32_t>(stored.size());
    if (!K || stored.back() >= blockRows) return refuse(IwTooManyRows);
    if (members.size() > build->variant.maxInstances) members.resize(build->variant.maxInstances);
    if (members.size() < 2) return refuse(IwAlone);

    static thread_local std::vector<uint8_t> rows;
    rows.resize(members.size() * K * 16);
    for (size_t m = 0; m < members.size(); ++m) {
        const Span b = vertexSpan(job.packets[job.items[members[m]].index]);
        for (uint32_t k = 0; k < K; ++k) std::memcpy(rows.data() + (m * K + k) * 16, b.data + stored[k] * 16, 16);
    }
    if (instanceMode() == 2) {
        static bf2selfcheck::Counter& check = bf2selfcheck::get("INSTANCE");
        for (size_t m = 0; m < members.size(); ++m) {
            const Span b = vertexSpan(job.packets[job.items[members[m]].index]);
            for (uint32_t r = 0; r < blockRows; ++r) {
                const auto at = std::lower_bound(stored.begin(), stored.end(), r);
                if (at != stored.end() && *at == r) check.note(std::memcmp(rows.data() + (m * K + static_cast<size_t>(at - stored.begin())) * 16, b.data + r * 16, 16) != 0);   // stored rows equal the block
                else if (std::find(diff.begin(), diff.end(), r) != diff.end()) st.ignoredRows.fetch_add(1, std::memory_order_relaxed);   // differs, but no used variable lives there: counted apart, not a difference
                else check.note(std::memcmp(b.data + r * 16, blockA.data + r * 16, 16) != 0);   // every other row equals the first draw's
            }
        }
        check.note(false);
    }
    InstanceDraw instance;
    instance.shader = shader;
    instance.rows = rows.data();
    instance.bytes = static_cast<uint32_t>(rows.size());
    instance.instances = static_cast<uint32_t>(members.size());
    if (!translateDraw(A, out, job.texRefs, job.bufRefs, job.renderSnaps, job.samplerSnaps, &instance)) return 1;   // nothing recorded: the draws stay plain
    st.groups.fetch_add(1, std::memory_order_relaxed);
    st.joined.fetch_add(members.size(), std::memory_order_relaxed);
    st.instances.fetch_add(members.size(), std::memory_order_relaxed);
    return members.size();
}

// [CHOSEN, not recovered] BF2_DX_PARALLELX=<2..4>: a run of consecutive draw items (no raw bytes between them, at least 2 * minimum) is split into ranges.
// Each worker translates its range into a list of its own with its own emitted state, so the list starts with the full state; a range inside an
// open pass begins with the same pass and Load operations (the pass continues). The lists replay in order: Job::parts. The link and sampler caches are
// shared and guarded by translateMutex_; the pipeline cache has its own mutex. Returns the list that continues after the run.
bf2rhi::CommandList* Device::translateRun(Job& job, size_t first, size_t last, bf2rhi::CommandList* out)
{
    const bool open = job.items[first].passOpenBefore;
    bf2rhi::PassDesc cont = xlPass_;
    for (auto& c : cont.color) c.load = bf2rhi::LoadOp::Load;
    cont.depthLoad = bf2rhi::LoadOp::Load;
    const size_t count = last - first;
    const size_t workers = std::max<size_t>(1, std::min<size_t>(xWorkers_, count / std::max<size_t>(1, xMinDraws_)));
    struct Range { Emitted emitted; bf2rhi::PassDesc pass; std::unique_ptr<bf2rhi::CommandList> list; };
    std::vector<Range> ranges(workers);
    auto work = [&](size_t w) {
        Range& r = ranges[w];
        r.pass = cont;
        r.list.reset(new bf2rhi::CommandList());
        TranslateScope scope{ &r.emitted, &r.pass, r.list.get(), job.arena.get() };
        scope_ = &scope;
        if (open) r.list->beginPass(r.pass);
        const size_t begin = first + count * w / workers, end = first + count * (w + 1) / workers;
        for (size_t i = begin; i < end; ++i) translateDraw(job.packets[job.items[i].index], *r.list, job.texRefs, job.bufRefs, job.renderSnaps, job.samplerSnaps);
        scope_ = nullptr;
    };
    xActive_.store(true, std::memory_order_release);
    std::vector<std::future<void>> futures;
    for (size_t w = 1; w < workers; ++w) futures.push_back(std::async(std::launch::async, [&work, w] { work(w); }));
    work(0);
    for (auto& f : futures) f.get();
    xActive_.store(xAlways_, std::memory_order_release);
    for (Range& r : ranges) job.parts.push_back(std::move(r.list));
    std::unique_ptr<bf2rhi::CommandList> next(new bf2rhi::CommandList());
    next->copyObjects(*out);
    bf2rhi::CommandList* result = next.get();
    job.parts.push_back(std::move(next));
    emitList_ = result;
    resetEmitted();
    if (open) result->beginPass(cont);
    return result;
}

// Submit thread: builds job.expanded from the draw thread's list and the deferred items (see DeferredItem).
void Device::expandStandalone(Job& job)
{
    Emitted emitted = Emitted();   // every flag false; expand() resets it again at the start
    bf2rhi::PassDesc pass;
    TranslateScope scope{ &emitted, &pass, &job.expanded, job.arena.get() };
    TranslateScope* const previous = scope_;
    scope_ = &scope;
    try { expand(job, true); } catch (...) { scope_ = previous; throw; }
    scope_ = previous;
    job.expandedDone = true;
}

void Device::expand(Job& job, bool standalone)
{
    if (job.expandedDone) return;   // translated on the recording thread (Q9)
    bf2rhi::CommandList* out = &job.expanded;
    out->reset();
    job.parts.clear();
    out->takeObjects(job.list);   // the object indices inside the copied bytes stay valid
    const std::vector<uint8_t>& bytes = job.list.data();
    setEmitList(out);
    resetEmitted();
    xp() = bf2rhi::PassDesc();
    xa() = job.arena.get();
    size_t at = 0;
    auto copyTo = [&](size_t end) {
        if (end > bytes.size()) end = bytes.size();
        if (end > at) { out->appendBytes(bytes.data() + at, end - at); at = end; }
    };
    const size_t itemCount = job.items.size();
    for (size_t i = 0; i < itemCount; ++i) {
        const DeferredItem& item = job.items[i];
        copyTo(item.offset);
        out->setInPass(item.passOpenBefore);
        switch (item.kind) {
        case DeferredItem::Pass:
            xp() = job.passes[item.index];
            out->beginPass(xp());
            resetEmittedTextures();   // a pass clears the texture bindings
            break;
        case DeferredItem::Invalidate:
            resetEmitted();
            break;
        case DeferredItem::Draw: {
            size_t end = i + 1;
            if (xWorkers_ > 1 && !standalone)
                while (end < itemCount && job.items[end].kind == DeferredItem::Draw && job.items[end].offset == item.offset &&
                       job.items[end].passOpenBefore == item.passOpenBefore && !job.items[end].inQuery) ++end;
            if (xWorkers_ > 1 && !standalone && !item.inQuery && end - i >= 2 * std::max<size_t>(1, xMinDraws_)) {
                out = translateRun(job, i, end, out);
                i = end - 1;
            } else {
                const size_t used = instanceMode() && !item.inQuery ? instanceRun(job, i, itemCount, *out) : 1;   // BF2_DX_INSTANCE
                if (used > 1) i += used - 1;
                else translateDraw(job.packets[item.index], *out, job.texRefs, job.bufRefs, job.renderSnaps, job.samplerSnaps);   // a failed translation records nothing: the draw is dropped
            }
            break;
        }
        }
    }
    copyTo(bytes.size());
    out->setInPass(job.list.inPass());
    bf2rhi::useEarlyDepth(job.expanded);
    for (auto& part : job.parts) bf2rhi::useEarlyDepth(*part);
    if (!scope_) emitList_ = &list_;
    for (size_t i = 0; i < job.packetCount; ++i) {
        DrawPacket& k = job.packets[i];
        for (bf2rhi::TextureRef& t : k.texture) t.reset();   // a stale reference would keep a resized swap chain alive
        for (DrawPacket::Stream& s : k.stream) s.buffer.reset();
        k.indexBuffer.reset();
        k.clearRun();
    }
    job.texRefs.clear();   // BF2_DX_PACKREF: one reference per distinct object, let go here
    job.bufRefs.clear();
    job.renderSnaps.clear();
    job.samplerSnaps.clear();
    job.passes.clear();
    job.items.clear();
    job.packetCount = 0;
}

// ------------------------------------------------------------------------------------------------ draws

namespace {

// A triangle fan as a list; D3D11 has no fans.
std::vector<uint32_t> fanIndices(UINT primitives)
{
    std::vector<uint32_t> out;
    out.reserve(static_cast<size_t>(primitives) * 3);
    for (UINT i = 0; i < primitives; ++i) {
        out.push_back(i + 1);
        out.push_back(i + 2);
        out.push_back(0);
    }
    return out;
}

} // namespace

void Device::convertStream(uint32_t i, size_t first, size_t count, std::vector<uint8_t>& out)
{
    D9_DEVICE_LOCK();
    BufferData& data = state.streams[i]->data;
    const uint32_t stride = state.streamStride[i];
    const uint32_t target = convertedStride_[i];
    out.assign(count * target, 0);
    for (size_t v = 0; v < count; ++v) {
        const uint8_t* from = data.bytes(*this) + (first + v) * stride;
        uint8_t* to = out.data() + v * target;
        std::memcpy(to, from, stride);
        for (const ConvertedElement& c : converted_[i]) {
            float* f = reinterpret_cast<float*>(to + c.target);
            const uint8_t* src = from + c.source;
            if (c.type == D3DDECLTYPE_UBYTE4) {
                for (int k = 0; k < 4; ++k) f[k] = static_cast<float>(src[k]);
            } else if (c.type == D3DDECLTYPE_DEC3N || c.type == D3DDECLTYPE_UDEC3) {
                uint32_t bits;
                std::memcpy(&bits, src, 4);
                for (int k = 0; k < 3; ++k) {
                    const uint32_t raw = (bits >> (10 * k)) & 0x3FF;
                    if (c.type == D3DDECLTYPE_UDEC3) f[k] = static_cast<float>(raw);
                    else {
                        const int32_t signedValue = static_cast<int32_t>(raw << 22) >> 22; // sign extend 10 bits
                        f[k] = std::max(-1.0f, static_cast<float>(signedValue) / 511.0f);
                    }
                }
                f[3] = 1.0f;
            } else {
                const int n = c.type == D3DDECLTYPE_SHORT2 ? 2 : 4;
                for (int k = 0; k < n; ++k) {
                    int16_t value;
                    std::memcpy(&value, src + 2 * k, 2);
                    f[k] = static_cast<float>(value);
                }
            }
        }
    }
}

// A dynamic vertex buffer that is rewritten all the time: only the vertices of this draw are converted, into the
// scratch ring. Possible when it is the only stream. `shift` is the first vertex the draw no longer has to skip.
bool Device::bindRangedStream(uint32_t firstVertex, uint32_t vertexCount, uint32_t& shift)
{
    D9_DEVICE_LOCK();
    static const bool noRanged = std::getenv("BF2_DX_B_NORANGED") != nullptr; // [TEMP bisect] ranged dynamic stream path off
    if (noRanged) return false;
    bool any = false;
    for (uint32_t i = 0; i < kStreams; ++i) any = any || (state.streams[i] && !converted_[i].empty());
    if (!any || !vertexCount) return false;
    {   // A converted stream that is not dynamic is converted once per buffer (bindVertexStream); only a buffer that is
        // rewritten all the time is converted per draw. [CHOSEN, not recovered] BF2_DX_RANGEDALL=1 forces the per-draw path.
        static const bool rangedAll = std::getenv("BF2_DX_RANGEDALL") != nullptr;
        bool dynamic = rangedAll;
        for (uint32_t i = 0; i < kStreams && !dynamic; ++i)
            if (state.streams[i] && !converted_[i].empty() && (state.streams[i]->data.usage & D3DUSAGE_DYNAMIC)) dynamic = true;
        if (!dynamic) return false;
    }
    // every bound stream is copied for the same vertex range, so one base vertex serves them all
    for (uint32_t i = 0; i < kStreams; ++i) {
        if (!state.streams[i]) continue;
        const BufferData& data = state.streams[i]->data;
        const uint32_t stride = state.streamStride[i];
        if (!stride || data.memory.size() < stride) return false;
        if (state.streamOffset[i] / stride + static_cast<size_t>(firstVertex) >= data.memory.size() / stride) return false;
    }
    for (uint32_t i = 0; i < kStreams; ++i) {
        if (!state.streams[i]) continue;
        BufferData& data = state.streams[i]->data;
        const uint32_t stride = state.streamStride[i];
        const size_t begin = state.streamOffset[i] / stride + firstVertex;
        const size_t count = std::min<size_t>(vertexCount, data.memory.size() / stride - begin);
        std::vector<uint8_t> out;
        uint32_t target = stride;
        if (converted_[i].empty()) {
            out.assign(data.bytes(*this) + begin * stride, data.bytes(*this) + (begin + count) * stride);
        } else {
            target = convertedStride_[i];
            convertStream(i, begin, count, out);
        }
        uint32_t offset;
        const bf2rhi::BufferRef buffer = scratch(bf2rhi::BufferKind::Vertex, out.data(), static_cast<uint32_t>(out.size()), offset);
        bindStreamBuffer(i, buffer, offset, target);
    }
    shift = firstVertex;
    return true;
}

void Device::bindVertexStream(uint32_t i)
{
    D9_DEVICE_LOCK();
    VertexBuffer* vb = state.streams[i];
    if (!vb) return;
    const uint32_t stride = state.streamStride[i];
    BufferData& data = vb->data;
    if (converted_[i].empty() || !stride || data.memory.size() < stride) {
        uint32_t base;
        const bf2rhi::BufferRef& now = data.bound(*this, base);
        bindStreamBuffer(i, now, state.streamOffset[i] + base, stride, &data);
        return;
    }
    const uint32_t target = convertedStride_[i];
    bindStreamBuffer(i, convertedCopy(i, data, stride, true), state.streamOffset[i] / stride * target, target);
}

const bf2rhi::BufferRef& Device::convertedCopy(uint32_t i, BufferData& data, uint32_t stride, bool make)
{
    static const bf2rhi::BufferRef none;
    static const bool noConvCache = std::getenv("BF2_DX_B_NOCONVCACHE") != nullptr; // [TEMP bisect] converted VB cache off
    // [CHOSEN, not recovered] What this thread found for a buffer and an element plan stays right until the buffer is written (generation): the entries of `converted` keep their place, and an
    // entry is only made again for a new generation. So the normal case takes no lock and builds no key; several contexts draw the same few large buffers all the time.
    struct Known { uint64_t buffer, plan; uint32_t generation, stream; const bf2rhi::BufferRef* copy; };
    static thread_local Known known[1024] = {};   // a level draws some hundred pairs of buffer and layout; with 64 places most of them pushed each other out
    Known& last = known[(static_cast<uint32_t>(data.serial) * 2654435761u ^ static_cast<uint32_t>(capturedPlan_) * 0x9E3779B1u ^ i * 0x85EBCA6Bu) >> 22];
    if (capturedPlan_ && last.buffer == data.serial && last.plan == capturedPlan_ && last.generation == data.generation && last.stream == i && !noConvCache) return *last.copy;
    // Binary key in a reused buffer: no number-to-text conversion and no allocation per draw (the key is internal, it only has to be unique).
    static thread_local std::string key;
    key.assign(reinterpret_cast<const char*>(&stride), sizeof stride);
    for (const ConvertedElement& c : converted_[i]) {
        const uint32_t fields[3] = { static_cast<uint32_t>(c.source), static_cast<uint32_t>(c.target), static_cast<uint32_t>(c.type) };
        key.append(reinterpret_cast<const char*>(fields), sizeof fields);
    }
    // [CHOSEN, not recovered] BufferData::converted is shared by every thread that draws with the buffer (the draw thread and the context threads each hold only their own device lock), and so is
    // `retired`: one mutex for the lookup, the conversion and the hand-over. It is a leaf lock (the code under it only creates a buffer in the backend), so it may be taken under any device lock.
    // The converted data is the buffer's initial data, not an update in this thread's list: the contents then do not depend on which list reaches the GPU first.
    static std::mutex convertLock;
    std::lock_guard<std::mutex> convertGuard(convertLock);
    BufferData::Converted& slot = data.converted[key];
    if (!slot.buffer || slot.generation != data.generation || noConvCache) {
        if (!make) return none;
        {   // [TEMP dx conv] RETIRE-WHEN RW-undergrowth-dx11
            static unsigned n = 0, total = 0;
            ++total;
            if (n < 40 || total % 500 == 0) {
                ++n;
                std::fprintf(stderr, "[TEMP dx conv] #%u dynamic %d size %zu stride %u elements %zu generation %u\n", total,
                             (data.usage & D3DUSAGE_DYNAMIC) ? 1 : 0, data.memory.size(), stride, converted_[i].size(), data.generation);
            }
        }
        std::vector<uint8_t> out;
        convertStream(i, 0, data.memory.size() / stride, out);
        // keep the replaced copy alive for a while: the GPU may still read it (a few frames in flight)
        static std::deque<bf2rhi::BufferRef> retired;
        if (slot.buffer) retired.push_back(slot.buffer);
        while (retired.size() > 2048) retired.pop_front();
        slot.buffer = gpuRef_->createBuffer(bf2rhi::BufferKind::Vertex, static_cast<uint32_t>(out.size()), false, out.data());
        slot.generation = data.generation;
    }
    if (data.usage & D3DUSAGE_DYNAMIC) {   // may be written again while another context draws: this thread keeps what it found
        static thread_local bf2rhi::BufferRef found;
        found = slot.buffer;
        return found;
    }
    if (slot.buffer) last = { data.serial, capturedPlan_, data.generation, i, &slot.buffer };
    return slot.buffer;
}

static void drawStatsOther(UINT primitives, unsigned long long bytes, bool up);   // [TEMP] BF2_DX_DRAWSTATS
HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT primitives)
{
    sectionCount(ScDraw);
    D9_DEVICE_LOCK();
    if (!primitives) return D3DERR_INVALIDCALL;
    if (drawStatsOn()) drawStatsOther(primitives, 0, false);   // [TEMP] BF2_DX_DRAWSTATS
    if (!prepareDraw(type, state.declaration, state.fvf)) return D3D_OK;
    uint32_t shift = 0;
    if (!bindRangedStream(start, vertexCount(type, primitives), shift))
        for (uint32_t i = 0; i < kStreams; ++i) bindVertexStream(i);
    if (type == D3DPT_TRIANGLEFAN) {
        const std::vector<uint32_t> indices = fanIndices(primitives);
        uint32_t offset;
        const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices.data(),
                                             static_cast<uint32_t>(indices.size() * 4), offset);
        bindIndexBuffer(ib, true, offset);
        drawIndexedList(static_cast<uint32_t>(indices.size()), 0, static_cast<int32_t>(start - shift));
    } else {
        drawArrays(vertexCount(type, primitives), start - shift);
    }
    finishDraw();
    return D3D_OK;
}

// [TEMP] BF2_DX_DRAWSTATS=1, RETIRE-WHEN the GPU-driven plan has its numbers. For every indexed draw: the kind (label set by the engine from the current QueueProfiler title), and whether the
// draw has the same mesh and material as the draw before it of the same kind (vertex/index buffer, shader pair, textures, index range, declaration). Such a run could be one instanced draw
// (the per-instance matrices are shader constants, so they are not part of the key). Printed with the perf line, per frame. Costs a hash per draw: never in an FPS row.
namespace {
struct DrawStat {
    unsigned long long draws = 0, runs = 0, prims = 0, maxRun = 0, run = 0, last = 0;
    // What a sort by the new key would give (per frame, summed): groups = distinct (mesh, shader pair, declaration, textures, range); groupsNoTex = the same without the textures; meshes = distinct (buffers, range).
    unsigned long long groups = 0, groupsNoTex = 0, meshes = 0;
    unsigned long long dynamicDraws = 0;   // draws that read a vertex or index buffer made with D3DUSAGE_DYNAMIC (an upload heap on DX12: read over the bus at every draw)
    std::unordered_set<unsigned long long> frameGroups, frameNoTex, frameMeshes;
};
thread_local const char* t_drawLabel = nullptr;
std::mutex g_drawStatLock;
std::map<std::string, DrawStat>& drawStatMap() { static std::map<std::string, DrawStat> m; return m; }
}
bool drawStatsOn() { static const bool on = std::getenv("BF2_DX_DRAWSTATS") != nullptr; return on; }
namespace {
// [TEMP] BF2_DX_DRAWSTATS: the draws that are not indexed-from-a-buffer (DrawPrimitive, DrawPrimitiveUP, DrawIndexedPrimitiveUP): per label, the draws, primitives and user-pointer bytes.
struct OtherStat { unsigned long long draws = 0, prims = 0, bytes = 0, ups = 0; };
std::map<std::string, OtherStat>& otherStatMap() { static std::map<std::string, OtherStat> m; return m; }
}
static void drawStatsOther(UINT primitives, unsigned long long bytes, bool up)
{
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    OtherStat& o = otherStatMap()[t_drawLabel ? t_drawLabel : "(none)"];
    ++o.draws; o.prims += primitives; o.bytes += bytes; if (up) ++o.ups;
}
void drawLabelSet(const char* label) { t_drawLabel = label; }
static void drawStatsNote(const State& s, INT base, UINT startIndex, UINT primitives)
{
    unsigned long long hm = 1469598103934665603ull;   // the mesh: buffers and index range
    {
        auto mixm = [&hm](const void* p) { hm ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); hm *= 1099511628211ull; };
        mixm(s.indices); mixm(s.streams[0]);
        hm ^= (static_cast<unsigned long long>(startIndex) << 20) ^ primitives ^ (static_cast<unsigned long long>(static_cast<uint32_t>(base)) << 40); hm *= 1099511628211ull;
    }
    unsigned long long hn = hm;   // + shader pair and declaration, no textures
    {
        auto mixn = [&hn](const void* p) { hn ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); hn *= 1099511628211ull; };
        mixn(s.vertexShader); mixn(s.pixelShader); mixn(s.declaration);
    }
    unsigned long long h = 1469598103934665603ull;
    auto mix = [&h](const void* p) { h ^= static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(p)); h *= 1099511628211ull; };
    mix(s.indices); mix(s.streams[0]); mix(s.vertexShader); mix(s.pixelShader); mix(s.declaration);
    for (uint32_t i = 0; i < kStages; ++i) if (s.textures[i]) mix(s.textures[i]);
    h ^= (static_cast<unsigned long long>(startIndex) << 20) ^ primitives ^ (static_cast<unsigned long long>(static_cast<uint32_t>(base)) << 40); h *= 1099511628211ull;
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    DrawStat& d = drawStatMap()[t_drawLabel ? t_drawLabel : "(none)"];
    ++d.draws; d.prims += primitives;
    {
        const bool dynVertex = s.streams[0] && s.streams[0]->data.buffer && s.streams[0]->data.buffer->dynamic;
        const bool dynIndex = s.indices && s.indices->data.buffer && s.indices->data.buffer->dynamic;
        if (dynVertex || dynIndex) ++d.dynamicDraws;
    }
    d.frameGroups.insert(h); d.frameNoTex.insert(hn); d.frameMeshes.insert(hm);
    if (d.draws == 1 || h != d.last) { ++d.runs; d.run = 1; } else { ++d.run; }
    if (d.run > d.maxRun) d.maxRun = d.run;
    d.last = h;
}
// Present: closes the frame's distinct-key sets.
void drawStatsFrame()
{
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    for (auto& e : drawStatMap()) {
        DrawStat& d = e.second;
        d.groups += d.frameGroups.size(); d.groupsNoTex += d.frameNoTex.size(); d.meshes += d.frameMeshes.size();
        d.frameGroups.clear(); d.frameNoTex.clear(); d.frameMeshes.clear();
    }
}
void drawStatsReport(uint32_t frames)
{
    std::lock_guard<std::mutex> lock(g_drawStatLock);
    std::vector<std::pair<std::string, DrawStat>> all(drawStatMap().begin(), drawStatMap().end());
    std::sort(all.begin(), all.end(), [](const std::pair<std::string, DrawStat>& a, const std::pair<std::string, DrawStat>& b) { return a.second.draws > b.second.draws; });
    unsigned long long total = 0, runs = 0, groups = 0, groupsNoTex = 0, meshes = 0, dynamicDraws = 0;
    for (const auto& e : all) { dynamicDraws += e.second.dynamicDraws; total += e.second.draws; runs += e.second.runs; groups += e.second.groups; groupsNoTex += e.second.groupsNoTex; meshes += e.second.meshes; }
    const double f = frames ? static_cast<double>(frames) : 1.0;
    log("[TEMP dx drawstats] per frame: %.0f indexed draws, %.0f of them start a new mesh+material run (%.0f could join a run before them)", total / f, runs / f, (total - runs) / f);
    log("[TEMP dx drawstats] if sorted by key (per label, per frame): %.0f groups with textures, %.0f without textures, %.0f distinct meshes; joinable = %.0f / %.0f / %.0f of %.0f draws", groups / f, groupsNoTex / f, meshes / f, (total - groups) / f, (total - groupsNoTex) / f, (total - meshes) / f, total / f);
    log("[TEMP dx drawstats] draws that read a DYNAMIC (upload heap on DX12) vertex or index buffer: %.0f of %.0f per frame", dynamicDraws / f, total / f);
    for (size_t i = 0; i < all.size() && i < 14; ++i) {
        const DrawStat& d = all[i].second;
        log("[TEMP dx drawstats]   %-34s %7.1f draws  %7.1f runs  %6.1f prims/draw  longest run %llu", all[i].first.c_str(), d.draws / f, d.runs / f, d.draws ? static_cast<double>(d.prims) / d.draws : 0.0, d.maxRun);
    }
    {
        std::vector<std::pair<std::string, OtherStat>> other(otherStatMap().begin(), otherStatMap().end());
        std::sort(other.begin(), other.end(), [](const std::pair<std::string, OtherStat>& a, const std::pair<std::string, OtherStat>& b) { return a.second.draws > b.second.draws; });
        for (size_t i = 0; i < other.size() && i < 8; ++i)
            log("[TEMP dx drawstats] not indexed: %-30s %7.1f draws/frame  %6.1f prims/draw  %6.1f of them from user memory  %8.0f bytes/frame", other[i].first.c_str(), other[i].second.draws / f, other[i].second.draws ? static_cast<double>(other[i].second.prims) / other[i].second.draws : 0.0, other[i].second.ups / f, other[i].second.bytes / f);
        otherStatMap().clear();
    }
    drawStatMap().clear();
}

HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, INT base, UINT minVertex, UINT numVertices, UINT startIndex, UINT primitives)
{
    sectionCount(ScDraw);
    D9_DEVICE_LOCK();
    if (!primitives || !state.indices) { ++perfStats().dropIndices; return D3DERR_INVALIDCALL; }
    if (type == D3DPT_TRIANGLEFAN) {
        stub("IDirect3DDevice9::DrawIndexedPrimitive (triangle fan)");
        return D3DERR_INVALIDCALL;
    }
    if (!prepareDraw(type, state.declaration, state.fvf)) return D3D_OK;
    if (drawStatsOn()) drawStatsNote(state, base, startIndex, primitives);   // [TEMP] BF2_DX_DRAWSTATS
    uint32_t shift = 0;
    const bool ranged = base + static_cast<INT>(minVertex) >= 0 &&
                        bindRangedStream(static_cast<uint32_t>(base + static_cast<INT>(minVertex)), numVertices, shift);
    if (!ranged)
        for (uint32_t i = 0; i < kStreams; ++i) bindVertexStream(i);
    uint32_t indexBase;
    const bf2rhi::BufferRef& indexNow = state.indices->data.bound(*this, indexBase);
    const bool wideIndex = state.indices->format == D3DFMT_INDEX32;
    bindIndexBuffer(indexNow, wideIndex, 0, &state.indices->data);
    drawIndexedList(vertexCount(type, primitives), startIndex + indexBase / (wideIndex ? 4u : 2u), base - static_cast<INT>(shift));
    finishDraw();
    {   // [TEMP dx sync] RETIRE-WHEN RW-undergrowth-dx11
        static const bool each = std::getenv("BF2_DX_FLUSHEACH") != nullptr;
        if (each) {
            std::string conv;
            for (uint32_t k = 0; k < kStreams; ++k)
                if (state.streams[k]) conv += " s" + std::to_string(k) + ":stride" + std::to_string(state.streamStride[k]) + "/off" + std::to_string(state.streamOffset[k]) + "/mem" + std::to_string(state.streams[k]->data.memory.size()) + "/conv" + std::to_string(converted_[k].size());
            std::fprintf(stderr, "[TEMP dx trace] draw indexed prims %u base %d min %u num %u start %u ranged %d |%s | ib %zu\n", primitives, base,
                         minVertex, numVertices, startIndex, ranged ? 1 : 0, conv.c_str(), state.indices ? state.indices->data.memory.size() : 0);
            flush();
        }
    }
    return D3D_OK;
}

HRESULT Device::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT primitives, const void* data, UINT stride)
{
    D9_DEVICE_LOCK();
    if (!primitives || !data || !stride) return D3DERR_INVALIDCALL;
    const uint32_t count = vertexCount(type, primitives);
    if (drawStatsOn()) drawStatsOther(primitives, static_cast<unsigned long long>(count) * stride, true);   // [TEMP] BF2_DX_DRAWSTATS
    // D3D9 unbinds stream 0 after a user pointer draw
    if (prepareDraw(type, state.declaration, state.fvf)) {
        uint32_t offset;
        const bf2rhi::BufferRef vb = scratch(bf2rhi::BufferKind::Vertex, data, count * stride, offset);
        bindStreamBuffer(0, vb, offset, stride);
        if (type == D3DPT_TRIANGLEFAN) {
            const std::vector<uint32_t> indices = fanIndices(primitives);
            uint32_t at;
            const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices.data(),
                                                 static_cast<uint32_t>(indices.size() * 4), at);
            bindIndexBuffer(ib, true, at);
            drawIndexedList(static_cast<uint32_t>(indices.size()), 0, 0);
        } else {
            drawArrays(count, 0);
        }
        finishDraw();
    }
    SetStreamSource(0, nullptr, 0, 0);
    return D3D_OK;
}

HRESULT Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minVertex, UINT vertices, UINT primitives,
                                       const void* indices, D3DFORMAT format, const void* data, UINT stride)
{
    D9_DEVICE_LOCK();
    if (!primitives || !data || !indices || !stride || type == D3DPT_TRIANGLEFAN) return D3DERR_INVALIDCALL;
    const uint32_t count = vertexCount(type, primitives);
    if (drawStatsOn()) drawStatsOther(primitives, static_cast<unsigned long long>(vertices) * stride, true);   // [TEMP] BF2_DX_DRAWSTATS
    const bool wide = format == D3DFMT_INDEX32;
    if (prepareDraw(type, state.declaration, state.fvf)) {
        uint32_t offset, at;
        const bf2rhi::BufferRef vb = scratch(bf2rhi::BufferKind::Vertex, data, (minVertex + vertices) * stride, offset);
        const bf2rhi::BufferRef ib = scratch(bf2rhi::BufferKind::Index, indices, count * (wide ? 4 : 2), at);
        bindStreamBuffer(0, vb, offset, stride);
        bindIndexBuffer(ib, wide, at);
        drawIndexedList(count, 0, 0);
        finishDraw();
    }
    SetStreamSource(0, nullptr, 0, 0);
    SetIndices(nullptr);
    return D3D_OK;
}

} // namespace bf2d9
