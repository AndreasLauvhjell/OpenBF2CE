// [CHOSEN, not recovered] The name tag side of the PiP scope tag modes (openbf2.renderer.pipScopeTags).
//
// openbf2.renderer.pipScopeTags is owned by the PiP scope code (RendDX9/PipScope.h): 0 off, 1 soldier name tags
// follow the lens, 2 every tag and 3D icon follows it, 3 the name tag code draws its own second copy in the lens
// (this file and NameTagRenderer::draw's lens pass). Only mode 3 is handled here.
//
// This header is the ONE place that talks to the PiP code. Without it (BF2_NAMETAG_LENS_PIPSCOPE 0, the default) the
// mode is 0 and there is no lens: the name tags behave exactly as before and nothing in Geom includes PipScope.h.
// SEAM: the branch that carries pipScopeGetTagsMode() and pipScopeGetLens() (PiP commit f26224838 and later) sets
// BF2_NAMETAG_LENS_PIPSCOPE to 1 (here, or as a compiler definition) and nothing else changes.

#ifndef GEOM_NAMETAGLENS_H
#define GEOM_NAMETAGLENS_H

#include <cmath>

#ifndef BF2_NAMETAG_LENS_PIPSCOPE
#define BF2_NAMETAG_LENS_PIPSCOPE 1
#endif

#if BF2_NAMETAG_LENS_PIPSCOPE
#include "../RendDX9/PipScope.h"
#endif

namespace dice {
namespace hfe {
namespace geom {

/// The lens as the name tag code reads it. Same meaning as dx9rend::PipScopeLens: the lens picture is square (aspect 1);
/// a world point d = point - position has camera tangents (tx, ty) = (dot(d, right), dot(d, up)) / dot(d, forward), lies
/// at centre + (tx, ty) / tan * radius pixels (origin bottom left) and is inside the disc when tx^2 + ty^2 <= tan^2.
struct NametagLensView
{
    float axes[12];     ///< the lens camera: right, up, forward, position (three floats each)
    float tan;          ///< tangent of the angle from the lens axis to its rim
    float centreX;      ///< disc centre, pixels from the left of the screen
    float centreY;      ///< disc centre, pixels from the bottom of the screen
    float radius;       ///< disc radius, pixels
    float width;        ///< screen, pixels
    float height;
};

/// openbf2.renderer.pipScopeTags; 0 without the PiP code.
inline int nametagLensMode()
{
#if BF2_NAMETAG_LENS_PIPSCOPE
    return dx9rend::pipScopeGetTagsMode();
#else
    return 0;
#endif
}

/// A consistent copy of the lens shown now. False when no lens shows or its data is stale (the PiP side answers false
/// after 250 ms without a new composite), and always false without the PiP code. Safe from any thread.
inline bool nametagLensGet(NametagLensView& out)
{
#if BF2_NAMETAG_LENS_PIPSCOPE
    dx9rend::PipScopeLens lens;
    if (!dx9rend::pipScopeGetLens(lens) || !lens.shown)
        return false;
    for (int i = 0; i < 12; ++i)
        out.axes[i] = lens.axes[i];
    out.tan     = lens.tan;
    out.centreX = lens.centreX;
    out.centreY = lens.centreY;
    out.radius  = lens.radius;
    out.width   = lens.width;
    out.height  = lens.height;
    return out.tan > 0.0f && out.radius > 0.0f && out.width > 0.0f && out.height > 0.0f;
#else
    (void)out;
    return false;
#endif
}

/// Where the lens shows a world point. Returns false when the point is behind the lens camera or outside the disc.
/// ndcX/ndcY: -1..1, y up, as NametagManager::projectToScreen gives them, snapped to the centre of a pixel the same way.
inline bool nametagLensProject(const NametagLensView& lens, const float* world, float& ndcX, float& ndcY)
{
    const float dx = world[0] - lens.axes[9];
    const float dy = world[1] - lens.axes[10];
    const float dz = world[2] - lens.axes[11];
    const float forward = dx * lens.axes[6] + dy * lens.axes[7] + dz * lens.axes[8];
    if (!(forward > 0.0f))
        return false;
    const float tx = (dx * lens.axes[0] + dy * lens.axes[1] + dz * lens.axes[2]) / forward;
    const float ty = (dx * lens.axes[3] + dy * lens.axes[4] + dz * lens.axes[5]) / forward;
    if (!(tx * tx + ty * ty <= lens.tan * lens.tan))
        return false;
    const float pixelX = lens.centreX + tx / lens.tan * lens.radius;
    const float pixelY = lens.centreY + ty / lens.tan * lens.radius;
    // The pixel-centre snap of NametagManager::projectOntoView, on the screen size the lens was placed with.
    ndcX = (std::floor(pixelX) + 0.5f) * (2.0f / lens.width) - 1.0f;
    ndcY = (std::floor(pixelY) + 0.5f) * (2.0f / lens.height) - 1.0f;
    return true;
}

/// Whether a main-view screen place (ndc, y up) lies on the lens disc.
inline bool nametagLensCovers(const NametagLensView& lens, float ndcX, float ndcY)
{
    const float pixelX = (ndcX + 1.0f) * 0.5f * lens.width;
    const float pixelY = (ndcY + 1.0f) * 0.5f * lens.height;
    const float ox = pixelX - lens.centreX;
    const float oy = pixelY - lens.centreY;
    return ox * ox + oy * oy < lens.radius * lens.radius;
}

} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_NAMETAGLENS_H
