// [TEMP] Client animation cost, to decide whether the soldier skeleton solve goes to the job workers (roadmap X2).
// Nanoseconds since the last mt.log line. Remove with the decision.
#ifndef CORE_MT_ANIMPROBE_H
#define CORE_MT_ANIMPROBE_H

#include <atomic>
#include <chrono>

#include "MtSwitches.h"     // table(): the counters are shared with RendDX9.dll

namespace dice {
namespace hfe {
namespace mt {

enum AnimProbeId { AnimSoldierVisual, AnimSkeletonSolve, AnimSkeletonSample, CullQuery, CullObjects, PassPrepare, AnimProbeCount };

inline std::atomic<long long>& animProbeNs(int id)
{
    static_assert(AnimProbeCount <= 16, "Table::probeNs is too small");
    return table().probeNs[id];
}

class AnimProbe
{
public:
    explicit AnimProbe(AnimProbeId id) : m_id(id), m_start(std::chrono::steady_clock::now()) {}
    ~AnimProbe()
    {
        animProbeNs(m_id).fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now() - m_start).count(), std::memory_order_relaxed);
    }

private:
    AnimProbeId                           m_id;
    std::chrono::steady_clock::time_point m_start;
};

// [TEMP] Where the main thread's render time goes. segBegin() at the start of the engine's render block, then segMark(x)
// at the end of each part: the time since the previous mark belongs to x, so the parts add up to the whole block.
enum RenderSeg
{
    SegInterpolate, SegDemoUpdate, SegBeforeFrame, SegRenderSetup, SegEarlyPhase, SegExtractJoin, SegWaitPrevDraw,
    SegDeferred, SegFrameSetup, SegUpdateStage, SegEarlyFallback, SegPostDraw, SegFrameTail, SegAfterFrame,
    SegWaitPhase1, SegRestore, SegCount
};

inline const char* renderSegName(int seg)
{
    static const char* const names[SegCount] = { "interpolate", "demo update", "before frame", "render setup",
        "early phase", "extract join", "wait previous draw", "deferred events/destroys", "frame setup",
        "update stage", "early fallback", "post draw", "frame tail", "after frame (HUD)", "wait shadow phase",
        "restore transforms" };
    return names[seg];
}

inline std::atomic<long long>& renderSegNs(int seg)
{
    static_assert(SegCount <= 24, "Table::segNs is too small");
    return table().segNs[seg];
}

inline long long& renderSegLast()
{
    return table().segLast;     // the marks are all on the game thread
}

inline long long segClock()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline void segBegin() { renderSegLast() = segClock(); }
inline void segEnd()   { renderSegLast() = 0; }

inline void segMark(RenderSeg seg)
{
    long long& last = renderSegLast();
    if (!last)
        return;
    const long long now = segClock();
    renderSegNs(seg).fetch_add(now - last, std::memory_order_relaxed);
    traceSpan(renderSegName(seg), last, now);
    last = now;
}

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_ANIMPROBE_H
