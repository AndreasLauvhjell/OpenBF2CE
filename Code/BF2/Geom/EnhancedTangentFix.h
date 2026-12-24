// Repair for model vertices whose tangent is (0,0,0) in the original files, or so small (or no number) that it is (0,0,0) once it is packed in 10 bits:
// all 12 of the Type 95 wheel are of that kind.
// D3D9 gets normalize(cross(tangent, normal)) = 0 there and draws a flat result; shader model 5
// gives no number and the triangle turns black. Used by the vertex buffer builders of
// StaticMeshTemplate and BundledMeshTemplate, for DX11/DX12 only (DX9 keeps the file data).
// [CHOSEN, not recovered] Not a retail behaviour.
#pragma once
#include <cmath>
#include "../Platform/Gfx11/Switch.h"

namespace dice { namespace hfe { namespace geom {

// Copies the 3 floats at `tangent` into `out`. If all of them are zero after packNormal (511 steps) and the DX11/DX12 renderer is
// active, `out` becomes a unit vector that stands on `normal`. Returns `out`.
inline const float* enhancedFixedTangent(const float* tangent, const float* normal, float out[3])
{
    out[0] = tangent[0]; out[1] = tangent[1]; out[2] = tangent[2];
    const float step = 1.0f / 511.0f;
    if (std::fabs(out[0]) >= step || std::fabs(out[1]) >= step || std::fabs(out[2]) >= step)      // false for something that is no number
        return out;
    if (!::bf2gfx11::active())
        return out;
    // cross(normal, axis) with the axis that is least aligned with the normal
    const float ax = std::fabs(normal[0]), ay = std::fabs(normal[1]), az = std::fabs(normal[2]);
    float c[3];
    if (ax <= ay && ax <= az)      { c[0] = 0.0f;       c[1] = normal[2];  c[2] = -normal[1]; }
    else if (ay <= az)             { c[0] = -normal[2]; c[1] = 0.0f;       c[2] = normal[0]; }
    else                           { c[0] = normal[1];  c[1] = -normal[0]; c[2] = 0.0f; }
    const float length = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]);
    if (!(length > 1e-6f))
        return out;                                  // a zero normal: nothing to stand on
    out[0] = c[0] / length; out[1] = c[1] / length; out[2] = c[2] / length;
    return out;
}

}}} // namespace dice::hfe::geom
