// [CHOSEN, not recovered] BF2_DX_REVDEPTH=1 (off by default; DX11 and DX12 only): reversed 32-bit float depth for the world.
// Design: META/notes/graphics/dx12/reversed-depth-design-2026-12-23.md. The depth buffers of the world (every D3DFMT_D24S8 / INTZ / DF24 surface) become
// D32_FLOAT_S8X24 and hold 1 at the near plane and 0 at the far plane; shadow maps (D16, D24X8) keep their own depth. The layer (d9 / bf2rhi) turns the compare,
// the clear value and the bias signs for a pass whose depth format is D32FS8; the engine builds its projection with near = 1 (RenderView::rebuildProjection).
// D3D9 never sets the flag, so it keeps the retail depth. One header, so every consumer (engine, layer, shader thread) asks the same place.
#pragma once
#include <atomic>

namespace bf2depth {

// Set once by the layer when the device is created (D3dxDispatch.cpp), before any depth surface or projection exists. Header-only: engine and layer
// are one module (RendDX9.dll), so this is one flag.
inline std::atomic<bool>& reversedFlag() { static std::atomic<bool> flag{ false }; return flag; }
inline bool reversed() { return reversedFlag().load(std::memory_order_relaxed); }
inline void setReversed(bool on) { reversedFlag().store(on, std::memory_order_relaxed); }

// A depth value as the buffer stores it, for the value D3D9 would store: near is 1 and far is 0 when reversed.
inline float toStored(float d3d9Depth) { return reversed() ? 1.0f - d3d9Depth : d3d9Depth; }

// Linear view distance from a stored depth. n = near plane, farFromNear = far measured from near (RenderView convention: far plane = n + farFromNear).
// D3D9 depth d = F/(F-n) * (1 - n/z) with F = n + farFromNear; reversed depth d' = n*(F-z)/(z*(F-n)).
inline float linearize(float stored, float n, float farFromNear)
{
    const float F = n + farFromNear;
    if (reversed()) return n * F / (n + stored * farFromNear);   // from d' = n/z * (F-z)/(F-n)  =>  z = n*F / (n + d'*(F-n))
    return n * F / (F - stored * farFromNear);                   // z = n*F / (F - d*(F-n))
}

// The constant depth bias of D3D9 (a part of the whole range, the same at every distance) for a world matrix with row vectors, when depth is reversed. The bias of the pipeline cannot do it there:
// it counts steps of the float, and those are tiny far away, so -1e-5 lifts a road at 100 m by 1 mm in place of 2.4 m, and the ground of a simpler level comes through. Does nothing when depth is not reversed.
inline void addBias(float (&matrix)[16], float bias)
{
    if (!reversed()) return;
    for (int row = 0; row < 4; ++row) matrix[row * 4 + 2] -= bias * matrix[row * 4 + 3];
}

} // namespace bf2depth
