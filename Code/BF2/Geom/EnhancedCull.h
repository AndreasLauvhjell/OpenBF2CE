// [CHOSEN, not recovered] Culling on the graphics card: the data of tools/gfx11/enhanced-shaders/openbf2_cull.hlsl, and the same test on the processor. Nothing includes it yet, so it is not in the build. Not run.
//
// The processor hands over one CullObject per thing and one finished DrawIndexedArguments per draw. The compute shader sets how many instances of each draw are in the picture.
// Change the shader and this file together.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace dice { namespace hfe { namespace geom {

// 48 bytes, read by the shader at fixed places.
struct EnhancedCullObject
{
    float center[3];                // middle of the box, world
    float radius;                   // of a ball round the box
    float extent[3];                // half size of the box along the axes of the world. All 0: only the ball is tested
    float farthest;                 // drawn up to this distance from the camera to the nearest point of the ball, metres. 0 = no limit
    std::uint32_t draw;             // index of its DrawIndexedArguments
    std::uint32_t instance;         // number that the vertex shader needs to find the values of this thing (only for the entry csCullInstances)
    std::uint32_t unused[2];
};
static_assert(sizeof(EnhancedCullObject) == 48 && offsetof(EnhancedCullObject, extent) == 16 && offsetof(EnhancedCullObject, draw) == 32, "openbf2_cull.hlsl reads these places");

// 112 bytes, once per view (camera, or a shadow map).
struct EnhancedCullView
{
    float planes[6][4];             // a point is inside where dot(xyz, p) + w >= 0; xyz has length 1
    float eye[4];                   // position of the camera. xyz
};
static_assert(sizeof(EnhancedCullView) == 112, "openbf2_cull.hlsl reads these places");

// viewProjection as Direct3D 9 has it: clip = float4(p, 1) * M, row after row. Right for normal and for reversed depth, since both keep 0 <= z <= w. A projection without a far plane gives a plane
// without direction, which then holds nothing back.
inline void enhancedCullView(const float (&viewProjection)[16], const float (&eye)[3], EnhancedCullView& out)
{
    const float* const m = viewProjection;
    for (int p = 0; p < 6; ++p)
    {
        const int axis = p / 2;                                              // x, y, z
        float* const plane = out.planes[p];
        for (int row = 0; row < 4; ++row)
        {
            const float value = m[row * 4 + axis], w = m[row * 4 + 3];
            plane[row] = p == 4 ? value : (p & 1) ? w - value : w + value;   // left, right, bottom, top, z >= 0, z <= w
        }
        const float length = std::sqrt(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
        if (length < 1e-6f) { plane[0] = plane[1] = plane[2] = 0.0f; plane[3] = 1.0f; continue; }
        for (int i = 0; i < 4; ++i) plane[i] /= length;
    }
    out.eye[0] = eye[0]; out.eye[1] = eye[1]; out.eye[2] = eye[2]; out.eye[3] = 0.0f;
}

// True when some part of the thing can be in the picture. Never false for a thing that is in it.
inline bool enhancedCullVisible(const EnhancedCullView& view, const EnhancedCullObject& object)
{
    const float* const c = object.center;
    const float* const e = object.extent;
    const bool box = e[0] + e[1] + e[2] > 0.0f;
    if (object.farthest > 0.0f)
    {
        const float x = c[0] - view.eye[0], y = c[1] - view.eye[1], z = c[2] - view.eye[2];
        if (std::sqrt(x * x + y * y + z * z) - object.radius > object.farthest) return false;
    }
    for (int p = 0; p < 6; ++p)
    {
        const float* const n = view.planes[p];
        const float distance = n[0] * c[0] + n[1] * c[1] + n[2] * c[2] + n[3];
        float reach = object.radius;
        if (box) { const float size = std::fabs(n[0]) * e[0] + std::fabs(n[1]) * e[1] + std::fabs(n[2]) * e[2]; if (size < reach) reach = size; }
        if (distance < -reach - 0.001f * (1.0f + std::fabs(n[3]) * 0.001f)) return false;      // a little room for rounding
    }
    return true;
}

}}}
