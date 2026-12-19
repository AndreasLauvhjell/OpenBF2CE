// [CHOSEN, not recovered] DX11 renderer: the D3D11 backend of bf2rhi. Loads d3d11.dll and dxgi.dll at run time, so
// an image that runs on D3D9 has no new import.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../RhiCommandStream.h"
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace bf2rhi {
namespace {

using Microsoft::WRL::ComPtr;
using namespace stream;

struct FormatInfo { DXGI_FORMAT resource, view, depth; uint32_t bytes; bool block; };

FormatInfo formatInfo(Format f)
{
    const DXGI_FORMAT none = DXGI_FORMAT_UNKNOWN;
    switch (f) {
    case Format::RGBA8: return { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, none, 4, false };
    case Format::BGRA8: return { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, none, 4, false };
    case Format::BGRX8: return { DXGI_FORMAT_B8G8R8X8_UNORM, DXGI_FORMAT_B8G8R8X8_UNORM, none, 4, false };
    case Format::B5G6R5: return { DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G6R5_UNORM, none, 2, false };
    case Format::BGR5A1: return { DXGI_FORMAT_B5G5R5A1_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM, none, 2, false };
    case Format::BGRA4: return { DXGI_FORMAT_B4G4R4A4_UNORM, DXGI_FORMAT_B4G4R4A4_UNORM, none, 2, false };
    case Format::R8: return { DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_UNORM, none, 1, false };
    case Format::RG8: return { DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_UNORM, none, 2, false };
    case Format::A8: return { DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_A8_UNORM, none, 1, false };
    case Format::R16: return { DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16_UNORM, none, 2, false };
    case Format::RG16: return { DXGI_FORMAT_R16G16_UNORM, DXGI_FORMAT_R16G16_UNORM, none, 4, false };
    case Format::RGBA16: return { DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_UNORM, none, 8, false };
    case Format::R16F: return { DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_R16_FLOAT, none, 2, false };
    case Format::RG16F: return { DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R16G16_FLOAT, none, 4, false };
    case Format::RGBA16F: return { DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, none, 8, false };
    case Format::R32F: return { DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, none, 4, false };
    case Format::RG32F: return { DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32_FLOAT, none, 8, false };
    case Format::RGBA32F: return { DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, none, 16, false };
    case Format::RG8Snorm: return { DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R8G8_SNORM, none, 2, false };
    case Format::RGBA8Snorm: return { DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_SNORM, none, 4, false };
    case Format::BC1: return { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM, none, 8, true };
    case Format::BC2: return { DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM, none, 16, true };
    case Format::BC3: return { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM, none, 16, true };
    // depth formats are typeless so that shaders can sample them (shadow maps)
    case Format::D16: return { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_D16_UNORM, 2, false };
    case Format::D24S8: return { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R24_UNORM_X8_TYPELESS,
                                 DXGI_FORMAT_D24_UNORM_S8_UINT, 4, false };
    case Format::D32F: return { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_D32_FLOAT, 4, false };
    default: return { none, none, none, 0, false };
    }
}

DXGI_FORMAT vertexFormat(Format f)
{
    switch (f) {
    case Format::Float1: return DXGI_FORMAT_R32_FLOAT;
    case Format::Float2: return DXGI_FORMAT_R32G32_FLOAT;
    case Format::Float3: return DXGI_FORMAT_R32G32B32_FLOAT;
    case Format::Float4: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case Format::UByte4: return DXGI_FORMAT_R8G8B8A8_UINT;
    case Format::UByte4N: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case Format::Short2: return DXGI_FORMAT_R16G16_SINT;
    case Format::Short4: return DXGI_FORMAT_R16G16B16A16_SINT;
    case Format::Short2N: return DXGI_FORMAT_R16G16_SNORM;
    case Format::Short4N: return DXGI_FORMAT_R16G16B16A16_SNORM;
    case Format::BGRA8Vertex: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case Format::Half2: return DXGI_FORMAT_R16G16_FLOAT;
    case Format::Half4: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case Format::UShort2N: return DXGI_FORMAT_R16G16_UNORM;
    case Format::UShort4N: return DXGI_FORMAT_R16G16B16A16_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

struct D3D11Buffer : Buffer { ComPtr<ID3D11Buffer> buffer; };
struct D3D11Texture : Texture {
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11ShaderResourceView> view;
    std::vector<ComPtr<ID3D11RenderTargetView>> targets; // face * levels + level
    std::vector<ComPtr<ID3D11DepthStencilView>> depths;
};
struct D3D11Shader : Shader {
    ComPtr<ID3D11VertexShader> vertex;
    ComPtr<ID3D11PixelShader> pixel;
    std::vector<uint8_t> code;
};
struct D3D11Pipeline : Pipeline {
    ShaderRef vertex, pixel;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth;
    ComPtr<ID3D11BlendState> blend;
    D3D11_PRIMITIVE_TOPOLOGY topology;
};
struct D3D11Sampler : Sampler { ComPtr<ID3D11SamplerState> state; };
struct D3D11Query : Query { ComPtr<ID3D11Query> query; bool ended = false; };

class D3D11Device final : public Device {
public:
    bool init(const DeviceDesc& desc, std::string& error);

    BufferRef createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial) override;
    TextureRef createTexture(const TextureDesc& desc) override;
    ShaderRef createShader(Stage stage, const void* bytecode, size_t size) override;
    PipelineRef createPipeline(const PipelineDesc& desc) override;
    SamplerRef createSampler(const SamplerState& state) override;
    void submit(const CommandList& list) override;
    QueryRef createQuery(QueryKind kind) override;
    bool queryData(const QueryRef& query, void* out, uint32_t size, bool flush) override;
    bool readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out) override;
    bool readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out) override;
    TextureRef createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen) override;
    TextureRef resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen) override;
    bool present(uint32_t interval) override;
    const std::string& adapterName() const override { return adapter_; }
    std::string lastError() const override;
    std::vector<std::string> debugMessages() override;

private:
    bool check(HRESULT hr, const char* what);
    TextureRef wrap(ID3D11Texture2D* texture, const TextureDesc& desc);
    bool createViews(D3D11Texture& texture);

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> chain_;
    ComPtr<ID3D11InfoQueue> messages_;
    ComPtr<ID3D11Buffer> constants_[2][MaxConstantSlots];
    uint32_t constantSize_[2][MaxConstantSlots] = {};
    std::string adapter_;
    mutable std::mutex errorLock_;
    std::string error_;
};

bool D3D11Device::check(HRESULT hr, const char* what)
{
    if (SUCCEEDED(hr)) return true;
    char text[160];
    std::snprintf(text, sizeof text, "%s failed (0x%08lx)", what, static_cast<unsigned long>(hr));
    std::lock_guard<std::mutex> lock(errorLock_);
    error_ = text;
    return false;
}

std::string D3D11Device::lastError() const
{
    std::lock_guard<std::mutex> lock(errorLock_);
    return error_;
}

bool D3D11Device::init(const DeviceDesc& desc, std::string& error)
{
    HMODULE module = LoadLibraryW(L"d3d11.dll");
    auto create = module ? reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(GetProcAddress(module, "D3D11CreateDevice"))
                         : nullptr;
    if (!create) {
        error = "d3d11.dll is not available";
        return false;
    }
    // Keep the caller's x87 control word: the game simulation depends on it.
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    if (desc.debugLayer) flags |= D3D11_CREATE_DEVICE_DEBUG;
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    const D3D_DRIVER_TYPE type = desc.software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    HRESULT hr = create(nullptr, type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, &device_, nullptr, &context_);
    if (hr == E_INVALIDARG)
        hr = create(nullptr, type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, &device_, nullptr, &context_);
    if (FAILED(hr)) {
        check(hr, "D3D11CreateDevice");
        error = lastError();
        return false;
    }
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC info = {};
    if (SUCCEEDED(device_.As(&dxgi)) && SUCCEEDED(dxgi->GetAdapter(&adapter)) && SUCCEEDED(adapter->GetDesc(&info))) {
        for (const wchar_t* c = info.Description; *c; ++c) adapter_ += *c < 128 ? static_cast<char>(*c) : '?';
    }
    if (desc.debugLayer) device_.As(&messages_);
    return true;
}

BufferRef D3D11Device::createBuffer(BufferKind kind, uint32_t size, bool dynamic, const void* initial)
{
    auto out = std::make_shared<D3D11Buffer>();
    out->size = size;
    out->kind = kind;
    out->dynamic = dynamic;
    D3D11_BUFFER_DESC d = {};
    d.ByteWidth = kind == BufferKind::Constant ? (size + 15u) & ~15u : size;
    d.Usage = dynamic ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_DEFAULT;
    d.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    d.BindFlags = kind == BufferKind::Vertex ? D3D11_BIND_VERTEX_BUFFER
                : kind == BufferKind::Index ? D3D11_BIND_INDEX_BUFFER : D3D11_BIND_CONSTANT_BUFFER;
    const D3D11_SUBRESOURCE_DATA data = { initial, 0, 0 };
    if (!check(device_->CreateBuffer(&d, initial ? &data : nullptr, &out->buffer), "CreateBuffer")) return nullptr;
    return out;
}

bool D3D11Device::createViews(D3D11Texture& t)
{
    const FormatInfo f = formatInfo(t.format);
    const uint32_t faces = t.cube ? 6 : 1;
    ComPtr<ID3D11Texture3D> volume;
    if (t.depth <= 1) {
        D3D11_SHADER_RESOURCE_VIEW_DESC v = {};
        v.Format = f.view;
        v.ViewDimension = t.cube ? D3D11_SRV_DIMENSION_TEXTURECUBE : D3D11_SRV_DIMENSION_TEXTURE2D;
        v.Texture2D.MipLevels = t.levels; // same member layout for the cube view
        if (!check(device_->CreateShaderResourceView(t.resource.Get(), &v, &t.view), "CreateShaderResourceView"))
            return false;
    } else if (!check(device_->CreateShaderResourceView(t.resource.Get(), nullptr, &t.view), "CreateShaderResourceView"))
        return false;
    for (uint32_t face = 0; face < faces; ++face) {
        for (uint32_t level = 0; level < t.levels; ++level) {
            if (t.renderTarget) {
                D3D11_RENDER_TARGET_VIEW_DESC v = {};
                v.Format = f.view;
                if (t.cube) {
                    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
                    v.Texture2DArray.MipSlice = level;
                    v.Texture2DArray.FirstArraySlice = face;
                    v.Texture2DArray.ArraySize = 1;
                } else {
                    v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
                    v.Texture2D.MipSlice = level;
                }
                t.targets.emplace_back();
                if (!check(device_->CreateRenderTargetView(t.resource.Get(), &v, &t.targets.back()),
                           "CreateRenderTargetView")) return false;
            }
            if (t.depthStencil) {
                D3D11_DEPTH_STENCIL_VIEW_DESC v = {};
                v.Format = f.depth;
                if (t.cube) {
                    v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
                    v.Texture2DArray.MipSlice = level;
                    v.Texture2DArray.FirstArraySlice = face;
                    v.Texture2DArray.ArraySize = 1;
                } else {
                    v.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
                    v.Texture2D.MipSlice = level;
                }
                t.depths.emplace_back();
                if (!check(device_->CreateDepthStencilView(t.resource.Get(), &v, &t.depths.back()),
                           "CreateDepthStencilView")) return false;
            }
        }
    }
    return true;
}

TextureRef D3D11Device::createTexture(const TextureDesc& desc)
{
    const FormatInfo f = formatInfo(desc.format);
    if (f.resource == DXGI_FORMAT_UNKNOWN) {
        check(E_INVALIDARG, "texture format");
        return nullptr;
    }
    auto out = std::make_shared<D3D11Texture>();
    out->width = desc.width;
    out->height = desc.height;
    out->depth = desc.depth;
    out->levels = desc.levels;
    out->format = desc.format;
    out->cube = desc.cube;
    out->renderTarget = desc.renderTarget;
    out->depthStencil = desc.depthStencil;
    UINT bind = D3D11_BIND_SHADER_RESOURCE;
    if (desc.renderTarget) bind |= D3D11_BIND_RENDER_TARGET;
    if (desc.depthStencil) bind |= D3D11_BIND_DEPTH_STENCIL;
    if (desc.depth > 1) {
        D3D11_TEXTURE3D_DESC d = { desc.width, desc.height, desc.depth, desc.levels, f.resource,
                                   D3D11_USAGE_DEFAULT, bind, 0, 0 };
        ComPtr<ID3D11Texture3D> t;
        if (!check(device_->CreateTexture3D(&d, nullptr, &t), "CreateTexture3D")) return nullptr;
        out->resource = t;
    } else {
        D3D11_TEXTURE2D_DESC d = {};
        d.Width = desc.width;
        d.Height = desc.height;
        d.MipLevels = desc.levels;
        d.ArraySize = desc.cube ? 6 : 1;
        d.Format = f.resource;
        d.SampleDesc.Count = 1;
        d.BindFlags = bind;
        d.MiscFlags = desc.cube ? D3D11_RESOURCE_MISC_TEXTURECUBE : 0;
        ComPtr<ID3D11Texture2D> t;
        if (!check(device_->CreateTexture2D(&d, nullptr, &t), "CreateTexture2D")) return nullptr;
        out->resource = t;
    }
    if (!createViews(*out)) return nullptr;
    return out;
}

ShaderRef D3D11Device::createShader(Stage stage, const void* bytecode, size_t size)
{
    auto out = std::make_shared<D3D11Shader>();
    out->stage = stage;
    const uint8_t* bytes = static_cast<const uint8_t*>(bytecode);
    out->code.assign(bytes, bytes + size);
    const HRESULT hr = stage == Stage::Vertex ? device_->CreateVertexShader(bytecode, size, nullptr, &out->vertex)
                                              : device_->CreatePixelShader(bytecode, size, nullptr, &out->pixel);
    if (!check(hr, "CreateShader")) return nullptr;
    return out;
}

PipelineRef D3D11Device::createPipeline(const PipelineDesc& desc)
{
    auto vertex = std::static_pointer_cast<D3D11Shader>(desc.vertex);
    if (!vertex) return nullptr;
    auto out = std::make_shared<D3D11Pipeline>();
    out->vertex = desc.vertex;
    out->pixel = desc.pixel;

    std::vector<D3D11_INPUT_ELEMENT_DESC> elements;
    for (const VertexElement& e : desc.elements) {
        elements.push_back({ e.semantic, e.semanticIndex, vertexFormat(e.format), e.stream, e.offset,
                             D3D11_INPUT_PER_VERTEX_DATA, 0 });
    }
    if (!elements.empty() &&
        !check(device_->CreateInputLayout(elements.data(), static_cast<UINT>(elements.size()), vertex->code.data(),
                                          vertex->code.size(), &out->layout), "CreateInputLayout")) return nullptr;

    D3D11_RASTERIZER_DESC r = {};
    r.FillMode = desc.raster.fill == Fill::Solid ? D3D11_FILL_SOLID : D3D11_FILL_WIREFRAME;
    r.CullMode = desc.raster.cull == Cull::None ? D3D11_CULL_NONE
               : desc.raster.cull == Cull::Front ? D3D11_CULL_FRONT : D3D11_CULL_BACK;
    r.ScissorEnable = desc.raster.scissor;
    r.DepthClipEnable = TRUE;
    // D3D9 bias is a fraction of the depth range; D3D11 counts 24-bit depth steps.
    r.DepthBias = static_cast<INT>(desc.raster.depthBias * 16777216.0f);
    r.SlopeScaledDepthBias = desc.raster.slopeBias;
    if (!check(device_->CreateRasterizerState(&r, &out->raster), "CreateRasterizerState")) return nullptr;

    auto compare = [](Compare c) { return static_cast<D3D11_COMPARISON_FUNC>(static_cast<int>(c) + 1); };
    auto stencil = [](StencilOp op) { return static_cast<D3D11_STENCIL_OP>(static_cast<int>(op) + 1); };
    D3D11_DEPTH_STENCIL_DESC d = {};
    d.DepthEnable = desc.depth.test;
    d.DepthWriteMask = desc.depth.write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = compare(desc.depth.compare);
    d.StencilEnable = desc.depth.stencil;
    d.StencilReadMask = desc.depth.readMask;
    d.StencilWriteMask = desc.depth.writeMask;
    d.FrontFace = { stencil(desc.depth.front.fail), stencil(desc.depth.front.depthFail),
                    stencil(desc.depth.front.pass), compare(desc.depth.front.compare) };
    d.BackFace = { stencil(desc.depth.back.fail), stencil(desc.depth.back.depthFail), stencil(desc.depth.back.pass),
                   compare(desc.depth.back.compare) };
    if (!check(device_->CreateDepthStencilState(&d, &out->depth), "CreateDepthStencilState")) return nullptr;

    static const D3D11_BLEND kBlend[] = {
        D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_SRC_COLOR, D3D11_BLEND_INV_SRC_COLOR, D3D11_BLEND_SRC_ALPHA,
        D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_DEST_ALPHA, D3D11_BLEND_INV_DEST_ALPHA, D3D11_BLEND_DEST_COLOR,
        D3D11_BLEND_INV_DEST_COLOR, D3D11_BLEND_SRC_ALPHA_SAT, D3D11_BLEND_BLEND_FACTOR,
        D3D11_BLEND_INV_BLEND_FACTOR };
    // Colour factors are not allowed on the alpha channel; D3D9 used the matching alpha factor there.
    auto alpha = [](Blend b) {
        switch (b) {
        case Blend::SrcColor: return Blend::SrcAlpha;
        case Blend::InvSrcColor: return Blend::InvSrcAlpha;
        case Blend::DestColor: return Blend::DestAlpha;
        case Blend::InvDestColor: return Blend::InvDestAlpha;
        case Blend::SrcAlphaSat: return Blend::One;
        default: return b;
        }
    };
    D3D11_BLEND_DESC b = {};
    b.IndependentBlendEnable = TRUE;
    for (uint32_t i = 0; i < 8; ++i) {
        D3D11_RENDER_TARGET_BLEND_DESC& t = b.RenderTarget[i];
        t.BlendEnable = desc.blend.enable;
        t.SrcBlend = kBlend[static_cast<int>(desc.blend.src)];
        t.DestBlend = kBlend[static_cast<int>(desc.blend.dst)];
        t.SrcBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.srcAlpha))];
        t.DestBlendAlpha = kBlend[static_cast<int>(alpha(desc.blend.dstAlpha))];
        t.BlendOp = static_cast<D3D11_BLEND_OP>(static_cast<int>(desc.blend.op) + 1);
        t.BlendOpAlpha = static_cast<D3D11_BLEND_OP>(static_cast<int>(desc.blend.opAlpha) + 1);
        t.RenderTargetWriteMask = desc.blend.writeMask[i < MaxTargets ? i : 0];
    }
    if (!check(device_->CreateBlendState(&b, &out->blend), "CreateBlendState")) return nullptr;

    static const D3D11_PRIMITIVE_TOPOLOGY kTopology[] = {
        D3D11_PRIMITIVE_TOPOLOGY_POINTLIST, D3D11_PRIMITIVE_TOPOLOGY_LINELIST, D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP,
        D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP };
    out->topology = kTopology[static_cast<int>(desc.topology)];
    return out;
}

SamplerRef D3D11Device::createSampler(const SamplerState& s)
{
    D3D11_SAMPLER_DESC d = {};
    const bool anisotropic = s.min == Filter::Anisotropic || s.mag == Filter::Anisotropic;
    if (anisotropic) d.Filter = D3D11_FILTER_ANISOTROPIC;
    else d.Filter = static_cast<D3D11_FILTER>((s.min == Filter::Linear ? 0x10 : 0) |
                                              (s.mag == Filter::Linear ? 0x04 : 0) |
                                              (s.mip == Filter::Linear ? 0x01 : 0));
    auto address = [](Address a) { return static_cast<D3D11_TEXTURE_ADDRESS_MODE>(static_cast<int>(a) + 1); };
    d.AddressU = address(s.u);
    d.AddressV = address(s.v);
    d.AddressW = address(s.w);
    d.MipLODBias = s.lodBias;
    d.MaxAnisotropy = std::max<uint32_t>(1, std::min<uint32_t>(16, s.anisotropy));
    d.ComparisonFunc = D3D11_COMPARISON_NEVER;
    std::memcpy(d.BorderColor, s.border, sizeof d.BorderColor);
    d.MinLOD = s.minLod;
    d.MaxLOD = s.noMips ? s.minLod : D3D11_FLOAT32_MAX;
    auto out = std::make_shared<D3D11Sampler>();
    if (!check(device_->CreateSamplerState(&d, &out->state), "CreateSamplerState")) return nullptr;
    return out;
}

QueryRef D3D11Device::createQuery(QueryKind kind)
{
    auto out = std::make_shared<D3D11Query>();
    out->kind = kind;
    static const D3D11_QUERY kKinds[] = { D3D11_QUERY_OCCLUSION, D3D11_QUERY_EVENT, D3D11_QUERY_TIMESTAMP,
                                          D3D11_QUERY_TIMESTAMP_DISJOINT };
    const D3D11_QUERY_DESC d = { kKinds[static_cast<int>(kind)], 0 };
    if (!check(device_->CreateQuery(&d, &out->query), "CreateQuery")) return nullptr;
    return out;
}

bool D3D11Device::queryData(const QueryRef& query, void* out, uint32_t size, bool flush)
{
    auto q = std::static_pointer_cast<D3D11Query>(query);
    if (!q || !q->ended) return false;
    const UINT flags = flush ? 0 : D3D11_ASYNC_GETDATA_DONOTFLUSH;
    uint64_t data[2] = {};
    UINT expected = sizeof(uint64_t);
    if (q->kind == QueryKind::Event) expected = sizeof(BOOL);
    if (q->kind == QueryKind::TimestampDisjoint) expected = sizeof(D3D11_QUERY_DATA_TIMESTAMP_DISJOINT);
    if (context_->GetData(q->query.Get(), data, expected, flags) != S_OK) return false;
    if (out && size) std::memcpy(out, data, size < expected ? size : expected);
    return true;
}

void D3D11Device::submit(const CommandList& list)
{
    ID3D11DeviceContext* c = context_.Get();
    c->ClearState();
    ID3D11RenderTargetView* targets[MaxTargets] = {};
    ID3D11DepthStencilView* depth = nullptr;
    uint32_t targetCount = 0;
    const D3D11Pipeline* pipeline = nullptr;
    UINT stencil = 0;
    float factor[4] = { 1, 1, 1, 1 };

    const std::vector<uint8_t>& data = list.data();
    const auto& objects = list.objects();
    auto object = [&](int32_t index) { return index < 0 ? nullptr : objects[index].get(); };
    auto buffer = [&](int32_t i) { auto* b = static_cast<D3D11Buffer*>(object(i)); return b ? b->buffer.Get() : nullptr; };
    auto texture = [&](int32_t i) { return static_cast<D3D11Texture*>(object(i)); };
    auto subresource = [](const D3D11Texture& t, const Region& r) { return r.face * t.levels + r.level; };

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
        case OpRenderTargets: {
            RenderTargets a;
            read(a);
            targetCount = a.count;
            for (uint32_t i = 0; i < MaxTargets; ++i) {
                D3D11Texture* t = texture(a.color[i]);
                targets[i] = t ? t->targets[a.face[i] * t->levels + a.level[i]].Get() : nullptr;
            }
            D3D11Texture* d = texture(a.depth);
            depth = d ? d->depths[0].Get() : nullptr;
            // a resource must not stay bound for reading while it is a target
            ID3D11ShaderResourceView* none[MaxTextures] = {};
            c->PSSetShaderResources(0, MaxTextures, none);
            c->VSSetShaderResources(0, MaxTextures, none);
            c->OMSetRenderTargets(targetCount, targets, depth);
            break;
        }
        case OpViewport: {
            Viewport v;
            read(v);
            const D3D11_VIEWPORT out = { v.x, v.y, v.width, v.height, v.minDepth, v.maxDepth };
            c->RSSetViewports(1, &out);
            break;
        }
        case OpScissor: {
            Rect r;
            read(r);
            const D3D11_RECT out = { r.left, r.top, r.right, r.bottom };
            c->RSSetScissorRects(1, &out);
            break;
        }
        case OpClear: {
            Clear a;
            read(a);
            if (a.flags & ClearColor)
                for (uint32_t i = 0; i < targetCount; ++i)
                    if (targets[i]) c->ClearRenderTargetView(targets[i], a.rgba);
            UINT flags = 0;
            if (a.flags & ClearDepth) flags |= D3D11_CLEAR_DEPTH;
            if (a.flags & ClearStencil) flags |= D3D11_CLEAR_STENCIL;
            if (flags && depth) c->ClearDepthStencilView(depth, flags, a.depth, a.stencil);
            break;
        }
        case OpPipeline: {
            Bind a;
            read(a);
            pipeline = static_cast<D3D11Pipeline*>(object(a.object));
            if (!pipeline) break;
            auto* vs = static_cast<D3D11Shader*>(pipeline->vertex.get());
            auto* ps = static_cast<D3D11Shader*>(pipeline->pixel.get());
            c->IASetInputLayout(pipeline->layout.Get());
            c->IASetPrimitiveTopology(pipeline->topology);
            c->VSSetShader(vs->vertex.Get(), nullptr, 0);
            c->PSSetShader(ps ? ps->pixel.Get() : nullptr, nullptr, 0);
            c->RSSetState(pipeline->raster.Get());
            c->OMSetDepthStencilState(pipeline->depth.Get(), stencil);
            c->OMSetBlendState(pipeline->blend.Get(), factor, 0xFFFFFFFF);
            break;
        }
        case OpStencilReference: {
            uint8_t value;
            read(value);
            stencil = value;
            if (pipeline) c->OMSetDepthStencilState(pipeline->depth.Get(), stencil);
            break;
        }
        case OpBlendFactor: {
            read(factor);
            if (pipeline) c->OMSetBlendState(pipeline->blend.Get(), factor, 0xFFFFFFFF);
            break;
        }
        case OpVertexBuffer: {
            VertexBuffer a;
            read(a);
            ID3D11Buffer* b = buffer(a.object);
            c->IASetVertexBuffers(a.stream, 1, &b, &a.stride, &a.offset);
            break;
        }
        case OpIndexBuffer: {
            IndexBuffer a;
            read(a);
            c->IASetIndexBuffer(buffer(a.object), a.wide ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, a.offset);
            break;
        }
        case OpConstants: {
            Slot a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            if (a.slot >= MaxConstantSlots || !length) break;
            ComPtr<ID3D11Buffer>& cb = constants_[a.stage][a.slot];
            const uint32_t rounded = (length + 15u) & ~15u;
            if (constantSize_[a.stage][a.slot] < rounded) {
                const D3D11_BUFFER_DESC d = { rounded, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER,
                                              D3D11_CPU_ACCESS_WRITE, 0, 0 };
                if (!check(device_->CreateBuffer(&d, nullptr, cb.ReleaseAndGetAddressOf()), "constant buffer")) break;
                constantSize_[a.stage][a.slot] = rounded;
            }
            D3D11_MAPPED_SUBRESOURCE map;
            if (!check(c->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map), "Map constants")) break;
            std::memcpy(map.pData, payload, length);
            c->Unmap(cb.Get(), 0);
            if (a.stage == static_cast<uint8_t>(Stage::Vertex)) c->VSSetConstantBuffers(a.slot, 1, cb.GetAddressOf());
            else c->PSSetConstantBuffers(a.slot, 1, cb.GetAddressOf());
            break;
        }
        case OpTexture: {
            Slot a;
            read(a);
            D3D11Texture* t = texture(a.object);
            ID3D11ShaderResourceView* view = t ? t->view.Get() : nullptr;
            if (a.stage == static_cast<uint8_t>(Stage::Vertex)) c->VSSetShaderResources(a.slot, 1, &view);
            else c->PSSetShaderResources(a.slot, 1, &view);
            break;
        }
        case OpSampler: {
            Slot a;
            read(a);
            auto* s = static_cast<D3D11Sampler*>(object(a.object));
            ID3D11SamplerState* state = s ? s->state.Get() : nullptr;
            if (a.stage == static_cast<uint8_t>(Stage::Vertex)) c->VSSetSamplers(a.slot, 1, &state);
            else c->PSSetSamplers(a.slot, 1, &state);
            break;
        }
        case OpDraw: {
            Draw a;
            read(a);
            c->Draw(a.count, a.first);
            break;
        }
        case OpDrawIndexed: {
            Draw a;
            read(a);
            c->DrawIndexed(a.count, a.first, a.baseVertex);
            break;
        }
        case OpUpdateBuffer: {
            UpdateBuffer a;
            const uint32_t length = size;
            const uint8_t* payload = read(a);
            auto* b = static_cast<D3D11Buffer*>(object(a.object));
            if (!b || !length || a.offset + length > b->size) break;
            if (b->dynamic) {
                D3D11_MAPPED_SUBRESOURCE map;
                const D3D11_MAP mode = a.discard ? D3D11_MAP_WRITE_DISCARD : D3D11_MAP_WRITE_NO_OVERWRITE;
                if (!check(c->Map(b->buffer.Get(), 0, mode, 0, &map), "Map buffer")) break;
                std::memcpy(static_cast<uint8_t*>(map.pData) + a.offset, payload, length);
                c->Unmap(b->buffer.Get(), 0);
            } else {
                const D3D11_BOX box = { a.offset, 0, 0, a.offset + length, 1, 1 };
                c->UpdateSubresource(b->buffer.Get(), 0, b->kind == BufferKind::Constant ? nullptr : &box, payload, 0, 0);
            }
            break;
        }
        case OpUpdateTexture: {
            UpdateTexture a;
            const uint8_t* payload = read(a);
            D3D11Texture* t = texture(a.object);
            if (!t) break;
            const Region& r = a.region;
            const bool block = formatInfo(t->format).block;
            const UINT right = block ? (r.x + r.width + 3) & ~3u : r.x + r.width;
            const UINT bottom = block ? (r.y + r.height + 3) & ~3u : r.y + r.height;
            const D3D11_BOX box = { r.x, r.y, r.z, right, bottom, r.z + r.depth };
            const bool whole = !r.x && !r.y && !r.z && r.width == std::max(1u, t->width >> r.level) &&
                               r.height == std::max(1u, t->height >> r.level);
            c->UpdateSubresource(t->resource.Get(), subresource(*t, r), whole ? nullptr : &box, payload, a.rowPitch,
                                 a.slicePitch);
            break;
        }
        case OpCopyTexture: {
            CopyTexture a;
            read(a);
            D3D11Texture* to = texture(a.destination);
            D3D11Texture* from = texture(a.source);
            if (!to || !from) break;
            if (!a.from.width) {
                c->CopySubresourceRegion(to->resource.Get(), subresource(*to, a.to), 0, 0, 0, from->resource.Get(),
                                         subresource(*from, a.from), nullptr);
            } else {
                const D3D11_BOX box = { a.from.x, a.from.y, a.from.z, a.from.x + a.from.width,
                                        a.from.y + a.from.height, a.from.z + a.from.depth };
                c->CopySubresourceRegion(to->resource.Get(), subresource(*to, a.to), a.to.x, a.to.y, a.to.z,
                                         from->resource.Get(), subresource(*from, a.from), &box);
            }
            break;
        }
        case OpBeginQuery:
        case OpEndQuery: {
            Bind a;
            read(a);
            auto* q = static_cast<D3D11Query*>(object(a.object));
            if (!q) break;
            if (op == OpBeginQuery) {
                q->ended = false;
                c->Begin(q->query.Get());
            } else {
                c->End(q->query.Get());
                q->ended = true;
            }
            break;
        }
        default:
            check(E_FAIL, "unknown command");
            return;
        }
    }
}

bool D3D11Device::readTexture(const TextureRef& texture, uint32_t level, uint32_t face, std::vector<uint8_t>& out)
{
    auto t = std::static_pointer_cast<D3D11Texture>(texture);
    ComPtr<ID3D11Texture2D> source;
    if (!t || FAILED(t->resource.As(&source))) return false;
    D3D11_TEXTURE2D_DESC d;
    source->GetDesc(&d);
    d.Width = std::max(1u, t->width >> level);
    d.Height = std::max(1u, t->height >> level);
    d.MipLevels = d.ArraySize = 1;
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (!check(device_->CreateTexture2D(&d, nullptr, &staging), "staging texture")) return false;
    context_->CopySubresourceRegion(staging.Get(), 0, 0, 0, 0, source.Get(), face * t->levels + level, nullptr);
    D3D11_MAPPED_SUBRESOURCE map;
    if (!check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "Map staging")) return false;
    const FormatInfo f = formatInfo(t->format);
    const uint32_t columns = f.block ? (d.Width + 3) / 4 : d.Width, rows = f.block ? (d.Height + 3) / 4 : d.Height;
    out.resize(static_cast<size_t>(columns) * f.bytes * rows);
    for (uint32_t y = 0; y < rows; ++y)
        std::memcpy(&out[static_cast<size_t>(y) * columns * f.bytes],
                    static_cast<const uint8_t*>(map.pData) + static_cast<size_t>(y) * map.RowPitch, columns * f.bytes);
    context_->Unmap(staging.Get(), 0);
    return true;
}

bool D3D11Device::readBuffer(const BufferRef& buffer, std::vector<uint8_t>& out)
{
    auto b = std::static_pointer_cast<D3D11Buffer>(buffer);
    if (!b) return false;
    D3D11_BUFFER_DESC d;
    b->buffer->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;
    if (!check(device_->CreateBuffer(&d, nullptr, &staging), "staging buffer")) return false;
    context_->CopyResource(staging.Get(), b->buffer.Get());
    D3D11_MAPPED_SUBRESOURCE map;
    if (!check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "Map staging")) return false;
    out.assign(static_cast<const uint8_t*>(map.pData), static_cast<const uint8_t*>(map.pData) + b->size);
    context_->Unmap(staging.Get(), 0);
    return true;
}

TextureRef D3D11Device::wrap(ID3D11Texture2D* texture, const TextureDesc& desc)
{
    auto out = std::make_shared<D3D11Texture>();
    out->width = desc.width;
    out->height = desc.height;
    out->format = desc.format;
    out->renderTarget = true;
    out->resource = texture;
    out->targets.emplace_back();
    if (!check(device_->CreateRenderTargetView(texture, nullptr, &out->targets.back()), "back buffer view"))
        return nullptr;
    return out;
}

TextureRef D3D11Device::createSwapChain(void* window, uint32_t width, uint32_t height, bool fullscreen)
{
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    if (FAILED(device_.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return nullptr;
    DXGI_SWAP_CHAIN_DESC d = {};
    d.BufferDesc.Width = width;
    d.BufferDesc.Height = height;
    d.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; // no sRGB conversion, as D3D9
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 1;
    d.OutputWindow = static_cast<HWND>(window);
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    d.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    chain_.Reset();
    if (!check(factory->CreateSwapChain(device_.Get(), &d, &chain_), "CreateSwapChain")) return nullptr;
    factory->MakeWindowAssociation(d.OutputWindow, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
    return resizeSwapChain(width, height, fullscreen);
}

TextureRef D3D11Device::resizeSwapChain(uint32_t width, uint32_t height, bool fullscreen)
{
    if (!chain_) return nullptr;
    context_->ClearState();
    context_->Flush();
    chain_->SetFullscreenState(fullscreen, nullptr);
    if (!check(chain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH),
               "ResizeBuffers (is an old back buffer still referenced?)")) return nullptr;
    ComPtr<ID3D11Texture2D> back;
    if (!check(chain_->GetBuffer(0, IID_PPV_ARGS(&back)), "GetBuffer")) return nullptr;
    TextureDesc desc;
    desc.width = width;
    desc.height = height;
    desc.format = Format::BGRA8;
    return wrap(back.Get(), desc);
}

bool D3D11Device::present(uint32_t interval)
{
    return chain_ && check(chain_->Present(interval, 0), "Present");
}

std::vector<std::string> D3D11Device::debugMessages()
{
    std::vector<std::string> out;
    if (!messages_) return out;
    const UINT64 count = messages_->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        messages_->GetMessage(i, nullptr, &size);
        std::vector<uint8_t> storage(size);
        auto* m = reinterpret_cast<D3D11_MESSAGE*>(storage.data());
        if (SUCCEEDED(messages_->GetMessage(i, m, &size)) && m->Severity <= D3D11_MESSAGE_SEVERITY_WARNING)
            out.emplace_back(m->pDescription);
    }
    messages_->ClearStoredMessages();
    return out;
}

} // namespace

std::unique_ptr<Device> createD3D11Device(const DeviceDesc& desc, std::string& error)
{
    std::unique_ptr<D3D11Device> device(new D3D11Device);
    if (!device->init(desc, error)) return nullptr;
    return std::move(device);
}

} // namespace bf2rhi
