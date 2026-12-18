// [INFERRED] Pure arithmetic extracted from Terrain::applyFrameConstants for shared checks.
#ifndef BF2_GEOM_TERRAINARITHMETIC_H
#define BF2_GEOM_TERRAINARITHMETIC_H
#include "../Platform/X87Compat.h"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace dice { namespace hfe { namespace terrainarith {

#if defined(_MSC_VER) && defined(_M_IX86)
// [CHOSEN, not recovered] The legacy x86 numeric alias is binary64. These render operations
// round to binary32 individually, including when MSVC emits SSE rather than x87 arithmetic.
namespace fp {
using Real = float;
using Operand = double;
template<class T> inline Operand wideExact(T value) { return static_cast<double>(value); }
inline Real add(Operand a, Operand b) { return static_cast<float>(a + b); }
inline Real sub(Operand a, Operand b) { return static_cast<float>(a - b); }
inline Real mul(Operand a, Operand b) { return static_cast<float>(a * b); }
inline Real div(Operand a, Operand b) { return static_cast<float>(a / b); }
inline Real abs(Real a) { return std::fabs(a); }
inline float store(Operand a) { return static_cast<float>(a); }
inline Real squareRoot(Operand a) { return static_cast<float>(std::sqrt(a)); }
inline bool less(Operand a, Operand b) { return bf2x87::less(a, b); }
inline bool greater(Operand a, Operand b) { return bf2x87::greater(a, b); }
inline bool lessEqual(Operand a, Operand b) { return bf2x87::lessEqual(a, b); }
}
#else
namespace fp = bf2x87;
#endif

// RendDX9 0x100E0A28..0x100E0A44: FSUBR, FADD and FMUL before the float store.
inline float shadowExtrusion(float sunY, float scale)
{
    return fp::store(fp::mul(fp::add(fp::sub(0.64300001f, -sunY), 1.0f), scale));
}

// RendDX9 0x101C5ED7..0x101C5EE5 and 0x101C5F74..0x101C5F82.
inline fp::Real boxCornerSquared(float x, float y, float z, bool fromCentre)
{
    using namespace fp;
    return fromCentre ? add(add(mul(z, z), mul(y, y)), mul(x, x))
                      : add(add(mul(x, x), mul(y, y)), mul(z, z));
}

// RendDX9 0x100E5A80..0x100E5BFB: the corner-specific plane association.
inline fp::Real cornerPlane(float x, float y, float z, const float* plane, int corner)
{
    using namespace fp;
    const Real xx = mul(x, plane[0]), yy = mul(y, plane[1]), zz = mul(z, plane[2]);
    return add(corner >= 2 && corner < 4 ? add(add(yy, zz), xx) : add(add(yy, xx), zz),
               plane[3]);
}

// RendDX9 0x100E5C50..0x100E5CD1: nearest point of the XZ box, square root, then height.
inline fp::Real lodDistanceToBox(const float* camera, const float* lower, const float* upper,
                                 float height)
{
    using namespace fp;
    Real delta[2];
    for (int i = 0; i < 2; ++i)
    {
        const int axis = 2 * i;
        if (less(camera[axis], lower[axis]))
            delta[i] = sub(camera[axis], lower[axis]);
        else if (less(upper[axis], camera[axis]))
            delta[i] = sub(upper[axis], camera[axis]);
        else
            delta[i] = 0.0f; // RendDX9 0x100E5C5B: unordered also keeps zero.
    }
    return add(squareRoot(add(mul(delta[1], delta[1]), mul(delta[0], delta[0]))), height);
}

// RendDX9 0x100E5CD7..0x100E5D3C: FILD stays exact at the first comparison.
inline int selectLod(fp::Real distance, int threshold, float factor)
{
    using namespace fp;
    if (lessEqual(distance, wideExact(threshold)))
        return 0;
    return lessEqual(distance, mul(wideExact(threshold), factor)) ? 1 : 2;
}

// RendDX9 0x100E70BE..0x100E70E2: two rounded multiplies, FISTP qword, low dword.
inline int frameLodDistance(float zoom, int viewDistance)
{
    const fp::Real distance = fp::mul(fp::mul(zoom, fp::wideExact(viewDistance)), 0.75);
    const std::uint32_t low = static_cast<std::uint32_t>(bf2x87::integer<std::int64_t>(distance));
    std::int32_t result;
    std::memcpy(&result, &low, sizeof(result));
    return result;
}

// RendDX9 0x1018A623..0x1018A72A: exact FILD, then individually rounded operations.
inline fp::Real patchCoordinate(int coordinate, float scale)
{
    return fp::mul(fp::wideExact(coordinate), scale);
}
inline float patchCentre(int size, float scale, float origin)
{
    return fp::store(fp::add(fp::mul(patchCoordinate(size, scale), 0.5f), origin));
}

// RendDX9 0x1018BE64..0x1018BEAB, also in the diffuse and dynamic-light draws.
inline float unpackScale(float scale) { return fp::store(fp::mul(scale, 255.0f)); }
inline float baseUvScale(int patchSize) { return fp::store(fp::div(255.0f, fp::wideExact(patchSize))); }

// RendDX9 0x10144D56..0x10144D5F: FILD, distance scale, then road radius.
inline fp::Real roadDistanceLimit(int viewDistance, float distanceScale, float radius)
{
    return fp::add(fp::mul(fp::wideExact(viewDistance), distanceScale), radius);
}

// RendDX9 0x101453DB..0x10145400: fade start is retained until its final multiply.
inline void roadFade(int viewDistance, float distanceScale, float factor, float* out)
{
    using namespace fp;
    const Real distance = mul(wideExact(viewDistance), distanceScale);
    const Real start = mul(distance, factor);
    const Real inverse = div(1.0f, sub(distance, start));
    out[0] = store(inverse);
    out[1] = store(mul(inverse, start));
}

// RendDX9 0x100D96A0..0x100D96B1: the difference rounds before its absolute value and +1.
inline void cameraHeight(float cameraY, double terrainY, float& height, float& homogeneous)
{
    using namespace fp;
    const Real distance = fp::abs(sub(cameraY, wideExact(terrainY)));
    height = store(distance);
    homogeneous = store(add(distance, 1.0f));
}

// RendDX9 0x100D987B..0x100D9897: all constants are float memory operands.
inline float waterAlpha(float cameraY, float seaLevel, float multiplier, float offset)
{
    using namespace fp;
    return store(add(mul(mul(add(sub(20.0f, cameraY), seaLevel), 0.05f), multiplier), offset));
}

// RendDX9 0x100D9A1E..0x100D9AD0: three float spills, then retained far1 and reciprocals.
inline void morphLimits(float* out, int lodDistance, float factor0, float factor1,
                        float factor2, float factor3, bool squared)
{
    using namespace fp;
    const Operand lod = wideExact(lodDistance);
    const float near0 = store(mul(lod, factor0));
    const float far0 = store(mul(lod, factor1));
    const float near1 = store(mul(lod, factor2));
    const Real far1 = mul(lod, factor3);
    const Real inverse0 = div(1.0f, sub(far0, near0));
    if (squared)
    {
        const Real offset0 = mul(near0, inverse0);
        out[0] = store(mul(inverse0, inverse0));
        out[1] = store(mul(offset0, offset0));
        const Real inverse1 = div(1.0f, sub(far1, near1));
        const Real offset1 = mul(near1, inverse1);
        out[2] = store(mul(inverse1, inverse1));
        out[3] = store(mul(offset1, offset1));
        out[4] = out[5] = 0.0f;
    }
    else
    {
        out[0] = store(inverse0);
        out[1] = store(mul(inverse0, near0));
        const Real inverse1 = div(1.0f, sub(far1, near1));
        out[2] = store(inverse1);
        out[3] = store(mul(inverse1, near1));
        out[4] = out[5] = -1.0f;
    }
}

// RendDX9 0x100D9C9D..0x100D9CCB, repeated at 0x100D9D4D / 0x100D9EC9 / 0x100D9F4C.
inline void textureScaleOffset(unsigned int width, float* out)
{
    using namespace fp;
    std::int32_t signedWidth;
    std::memcpy(&signedWidth, &width, sizeof(signedWidth));
    Operand w = wideExact(signedWidth);
    if (signedWidth < 0)
        w = add(w, 4294967296.0f);
    out[0] = store(div(sub(w, 1.0f), w));
    out[1] = store(div(1.0f, add(w, w)));
}

// RendDX9 0x100D9DF5..0x100D9E29: divide twice, and multiply twice, in that order.
inline void surroundingTextureScale(int patchSize, float scaleX, float scaleY, float* out)
{
    using namespace fp;
    out[0] = store(div(div(1.0f, wideExact(patchSize)), scaleX));
    out[1] = store(mul(mul(scaleY, 400.0f), 0.00001537870048196055f));
    out[2] = out[0];
    out[3] = 0.0f;
}

// RendDX9 0x100D9E31..0x100D9E83: a retained quarter-scale divides both products.
inline void surroundingFarTiling(int patchCount, float scaleX, float sideX, float sideY,
                                 float top, float yOffset, float* out)
{
    using namespace fp;
    const Operand count = wideExact(patchCount);
    const Real quarter = mul(scaleX, 0.25f);
    out[0] = store(div(mul(count, sideX), quarter));
    out[1] = sideY;
    out[2] = store(div(mul(count, top), quarter));
    out[3] = yOffset;
}

}}} // namespace dice::hfe::terrainarith
#endif
