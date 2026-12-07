// Quad drawing interface with scalar arguments. No virtual destructor or STL values cross this boundary.
// Method names are [INFERRED].
#ifndef GEOM_MENUREND_IQUADDRAWER_H
#define GEOM_MENUREND_IQUADDRAWER_H
#include "../../Core/BuildConfig.h"
#if !DEDICATED
#include "../../Core/IBase.h"
namespace dice { namespace hfe { namespace geom {
class IQuadDrawer : public IBase
{
public:
    virtual void flush() = 0;
    virtual void beginFrame() = 0;
    virtual void resetState() = 0;
    virtual void endFrame() = 0;    // +1C 1008AF10

    // [CHOSEN, not recovered] Geometry recording for unchanged HUD elements (mod/hud-perf). Retail
    // has no such slots; they are appended after the retail table so its positions stay. A
    // recording holds every quad submitted between beginRecording and endRecording (they are still
    // drawn) together with the batch state, and replayRecording appends the same vertices again in
    // the same order, without the per-quad work of building them.
    virtual int  createRecording() = 0;                 // a new empty recording id
    virtual void releaseRecording(int id) = 0;
    virtual void beginRecording(int id) = 0;           // clears the recording, starts capturing
    virtual void endRecording() = 0;
    virtual bool replayRecording(int id) = 0;          // false when the id holds nothing usable
    // the same, moved by (dx, dy). False when the moved quads would not be what a new paint gives.
    virtual bool replayRecordingMoved(int id, float dx, float dy) = 0;
    virtual bool isRecording() const = 0;              // between beginRecording and endRecording
};

// [CHOSEN, not recovered] openbf2.hud.halfPixel (0 retail, 1 half a pixel, 2 none): the shift the HUD
// quad drawer applies to quad corners, see QuadDrawer.cpp.
// openbf2.hud.atlasInset (0 off, 1 on): texture coordinates pulled in from atlas cell edges.
int quadDrawerAtlasInset();
void setQuadDrawerAtlasInset(int mode);
int quadDrawerHalfPixelMode();
void setQuadDrawerHalfPixelMode(int mode);
} } }
#endif
#endif
