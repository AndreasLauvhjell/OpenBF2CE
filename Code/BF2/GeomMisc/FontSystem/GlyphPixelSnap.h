#pragma once

// [CHOSEN, not recovered] Whole-pixel menu glyph placement at fractional font scales, part of the
// 4:3 menu viewport deviation (issue #45, https://github.com/kr4uzi/OpenBF2/issues/45).
//
// Retail (RendDX9 0x100A4BF0 layout, 0x100A3DE0 draw) lays a run out in whole .dif font units and
// scales the glyph quads by the font scale (output width over 800 or 1024) with a linear filter.
// At a scale other than 1 the quads land at fractional pixels. The 4:3 menu viewport makes such
// scales the common case (1066/1024 on a 1280x800 panel, 2400/1024 on a Retina display).
//
// SwiffFont.cpp keeps retail's layout (pen, kerning, cells, measuring, line breaking, alignment)
// and only replaces the final quad position when the scale is not 1:
// - each glyph's own scaled origin x rounds independently to r(x) = floor(x + 0.5), with ties
//   toward positive infinity. There is no carried error, word centring or dependence on later
//   glyphs or word boundaries, so typing cannot move an existing glyph whose layout is unchanged;
// - for finite scaled origins in the output int range, r(x) <= x + 0.5 < r(x) + 1, hence
//   -0.5 < r(x) - x <= 0.5: every origin stays within half a device pixel for any run length
//   and scale. Adjacent spacing changes by e(next) - e(current), strictly between -1 and 1
//   pixels. Glyph widths stay unchanged, so gaps and overlaps change by that same amount.
//   Rounding is monotonic. Whole-number scales retain the exact whole-font-unit origins;
//   Equal font-unit steps can differ by one pixel: 7 units at scale 1.25 give gaps 9 9 8 9;
// - the quad's top uses the same rounding, and each quad starts half a pixel before its pixel
//   (the D3D9 pixel-centre convention retail's -0.5 font-unit bias has at scale 1).
// Scale 1 (800 and 1024 wide menus) keeps the shipped arithmetic unchanged; the caller does not
// call these functions there. Content-free check: Code/Tests/glyph_pixel_snap_policy.cpp.

#include <cmath>

namespace dice { namespace hfe { namespace geom { namespace glyphsnap {

inline int roundPixel(double value) { return static_cast<int>(std::floor(value + 0.5)); }

// lefts[i]: the laid-out cell left in font units (whole numbers from the retail layout).
// out[i]: the cell's independently rounded pixel left relative to the run origin.
inline void snapLefts(const float* lefts, unsigned int n, float scale, int* out)
{
    const double s = scale;
    for (unsigned int i = 0; i < n; ++i)
        out[i] = roundPixel(static_cast<double>(lefts[i]) * s);
}

// The quad's left or top edge in font units for a whole pixel: half a pixel before it, divided
// back by the scale so the shipped vertex transform (which multiplies by the scale) places it.
inline float quadEdge(int pixel, float scale)
{
    return static_cast<float>((static_cast<double>(pixel) - 0.5) / static_cast<double>(scale));
}

} } } }
