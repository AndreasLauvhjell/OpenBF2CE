// [CHOSEN, not recovered] dx12-enhanced: the way from the passes of the enhanced shaders (RendDX9/EnhancedCompute.inl) to a compute shader with textures. D3D12 only. No engine types here.
// The body belongs to the DX11/DX12 layer (d9/). Until it is there computeAvailable() answers false, and every pass draws with its pixel shader as before: compute is a faster way to the same picture, never the only one.
//
// Of a shader:  cs_5_0, no compatibility mode, entry "main".  cbuffer b0, b1.  Texture2D t0 to t15, point clamp sampler s0, linear clamp sampler s1.  RWTexture2D u0 to u7, one level each.
// These are the places of bf2rhi::ComputeTextureBindings.
#pragma once
#include <cstdint>
#include <string>

struct IDirect3DDevice9;
struct IDirect3DBaseTexture9;

namespace bf2gfx11 {

// Extra usage bit for IDirect3DDevice9::CreateTexture, beside D3DUSAGE_RENDERTARGET: a compute shader may write it too. Where compute is not possible the bit is ignored. Only for A16B16G16R16F,
// A32B32G32R32F, G16R16F, R32F and R16F, one level.
enum : uint32_t { kUsageComputeWrite = 0x20000000u };

struct ComputeCall {
    const char* name = nullptr;                             // the key of the shader: the name that computeGiveText was called with
    IDirect3DBaseTexture9* read[16] = {};                   // null reads as 0. A depth texture is read as one float
    IDirect3DBaseTexture9* write[8] = {};                   // made with kUsageComputeWrite, not in `read` of the same call
    const void* constants[2] = { nullptr, nullptr };        // copied. Up to 2048 bytes each
    uint32_t constantSize[2] = { 0, 0 };
    uint32_t groups[3] = { 1, 1, 1 };
};

// Any thread. False for good on DX9, DX11 and on a card that cannot do it.
bool computeAvailable(IDirect3DDevice9* device);
// Hands over the finished text of one shader. It is compiled on a thread of its own and kept in the shader store. A second call with another text (shader zip changed) replaces it.
void computeGiveText(const char* name, std::string&& text);
// Draw thread. True when compute() can run this shader now. False while it is compiled, and for good after a failure, which is in the log once.
bool computeReady(IDirect3DDevice9* device, const char* name);
// Draw thread, outside a drawing context, between two draws. The next draw sees what was written. False: nothing was written, and the caller draws with its pixel shader.
bool compute(IDirect3DDevice9* device, const ComputeCall& call);

} // namespace bf2gfx11
