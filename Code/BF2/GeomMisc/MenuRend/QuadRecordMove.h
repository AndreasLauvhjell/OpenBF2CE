// [CHOSEN, not recovered] 004H "labelmove": what a quad recording needs to know to be replayed at another place.
// A moved replay is exact only when no quad of the recording was cut by its clip rect and the moved quads are still
// inside it. A second texture layer (the minimap mask) is mapped to the place inside the clip rect, so its uv moves
// by a fixed amount per pixel; all such quads of one recording must share that amount.

#ifndef GEOMMISC_QUADRECORDMOVE_H
#define GEOMMISC_QUADRECORDMOVE_H

namespace dice {
namespace hfe {
namespace geom {
namespace quadmove {

const float kMargin = 0.01f;

struct Bounds
{
    bool  blocked;
    bool  clipped;                          // some quad had a clip rect
    bool  second;                           // some quad had a second texture layer
    float ku, kv;                           // its uv change per pixel
    bool  unclipped;                        // some quad had no clip rect
    bool  mixedClip;                        // the clip rects differ
    float first[4];                         // the first clip rect
    float x0, y0, x1, y1;                   // of the recorded quads
    float cx0, cy0, cx1, cy1;               // common part of their clip rects

    Bounds() { reset(); }

    void reset()
    {
        blocked = false;
        clipped = false;
        second = false;
        ku = kv = 0.0f;
        unclipped = false;
        mixedClip = false;
        first[0] = first[1] = first[2] = first[3] = 0.0f;
        x0 = y0 = 1.0e30f;
        x1 = y1 = -1.0e30f;
        cx0 = cy0 = -1.0e30f;
        cx1 = cy1 = 1.0e30f;
    }

    void note(float x, float y)
    {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }

    // clip = {x, y, width, height}
    void noteClip(const float* clip)
    {
        for (int i = 0; i < 4; ++i)
        {
            if (!clipped)
                first[i] = clip[i];
            else if (first[i] != clip[i])
                mixedClip = true;
        }
        clipped = true;
        if (clip[0] > cx0) cx0 = clip[0];
        if (clip[1] > cy0) cy0 = clip[1];
        if (clip[0] + clip[2] < cx1) cx1 = clip[0] + clip[2];
        if (clip[1] + clip[3] < cy1) cy1 = clip[1] + clip[3];
    }

    void noteSecond(float uPerPixel, float vPerPixel)
    {
        if (second && (uPerPixel != ku || vPerPixel != kv))
            blocked = true;
        second = true;
        ku = uPerPixel;
        kv = vPerPixel;
    }

    bool inside(float dx, float dy) const
    {
        return !clipped || (x0 + dx > cx0 + kMargin && x1 + dx < cx1 - kMargin
                            && y0 + dy > cy0 + kMargin && y1 + dy < cy1 - kMargin);
    }

    // Every quad lies wholly beyond one edge of the clip rect, so none of them would add a vertex.
    bool outside(float dx, float dy) const
    {
        return clipped && !unclipped && !mixedClip
            && (x1 + dx < cx0 - kMargin || x0 + dx > cx1 + kMargin
                || y1 + dy < cy0 - kMargin || y0 + dy > cy1 + kMargin);
    }

    // Both where it was recorded and where it goes, nothing may be cut.
    bool fits(float dx, float dy) const { return !blocked && inside(0.0f, 0.0f) && inside(dx, dy); }
};

} // namespace quadmove
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOMMISC_QUADRECORDMOVE_H
