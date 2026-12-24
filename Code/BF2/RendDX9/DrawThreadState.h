// [CHOSEN, not recovered] openbf2.mt.drawContexts: the per-thread engine variables the draw thread's flush path reads (the frame's values, the view and
// drawer copies, the ring side and arena). A list that plays on a worker takes the values of the thread that handed it over, for the time it plays.
#ifndef BF2_RENDDX9_DRAWTHREADSTATE_H
#define BF2_RENDDX9_DRAWTHREADSTATE_H

namespace dice {
namespace hfe {
namespace dx9rend {

struct DrawThreadState
{
    const void*  frame;       // BF2Render.cpp g_drawFrame
    void*        view;        // g_drawViewOverride
    void*        drawer;      // g_drawDrawerOverride
    unsigned int ringSide;    // RenderQueues.cpp t_ringSide
    int          ringArena;   // t_ringArena
    bool         worker;      // true while a worker plays: QueueProfiler begin/end do nothing (its current profiler is one global pointer)
};

/// The values of the calling thread.
DrawThreadState drawThreadStateCapture();
/// The views and frame values of one slot, kept between frames (never freed).
struct DrawThreadViews;
/// The same with copies of the views, for a list that plays on another thread. RenderView works out its matrices when they are asked for, and the sun flare, the grass and the
/// particles change the far plane for a moment: threads that share one view can read a matrix that is half written, or one with the wrong far plane. `own` is made at the first call;
/// the thread that used it last must be done with it.
DrawThreadState drawThreadStateCaptureOwn(DrawThreadViews*& own);
/// Sets the values on the calling thread; returns what the thread had.
DrawThreadState drawThreadStateApply(const DrawThreadState& state);

/// Sets `state` for its lifetime, restores the old values also when an exception passes.
class DrawThreadStateScope
{
public:
    explicit DrawThreadStateScope(const DrawThreadState& state) : m_saved(drawThreadStateApply(state)) {}
    ~DrawThreadStateScope() { drawThreadStateApply(m_saved); }
private:
    DrawThreadStateScope(const DrawThreadStateScope&);
    DrawThreadStateScope& operator=(const DrawThreadStateScope&);
    DrawThreadState m_saved;
};

} // namespace dx9rend
} // namespace hfe
} // namespace dice

#endif
