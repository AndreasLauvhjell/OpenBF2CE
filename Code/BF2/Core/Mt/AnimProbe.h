// [TEMP] Client animation cost, to decide whether the soldier skeleton solve goes to the job workers (roadmap X2).
// Nanoseconds since the last mt.log line. Remove with the decision.
#ifndef CORE_MT_ANIMPROBE_H
#define CORE_MT_ANIMPROBE_H

#include <atomic>
#include <chrono>

namespace dice {
namespace hfe {
namespace mt {

enum AnimProbeId { AnimSoldierVisual, AnimSkeletonSolve, AnimSkeletonSample, CullQuery, CullObjects, AnimProbeCount };

inline std::atomic<long long>& animProbeNs(int id)
{
    static std::atomic<long long> ns[AnimProbeCount];
    return ns[id];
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

} // namespace mt
} // namespace hfe
} // namespace dice

#endif // CORE_MT_ANIMPROBE_H
