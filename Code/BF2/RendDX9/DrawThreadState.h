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
