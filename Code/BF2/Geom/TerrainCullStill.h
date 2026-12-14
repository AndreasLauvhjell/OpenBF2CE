// [CHOSEN, not recovered] 004H "cullstill": the terrain culler walk gives the same answer as last time when
// everything it reads is bit-identical (the view stands completely still). Retail walks the quad tree again every
// frame. The walk's node fields stay in the tree between frames; only filterOccluded() removes entries from the
// visible list and clears their visible flag, so both are put back and filterOccluded() runs again as usual.
// Switch: openbf2.perf.cache.cullstill 0|1 (Core/PerfCache.h); verify mode walks and counts differences.
// Included by QuadPatch.cpp after the TerrainCuller class. Walk mode 3 (the shipped one) only.

#ifndef GEOM_TERRAINCULLSTILL_H
#define GEOM_TERRAINCULLSTILL_H

#include <cstring>
#include <vector>
#include "../Core/PerfCache.h"

namespace dice {
namespace hfe {
namespace geom {
namespace cullstill {

struct Key
{
    const void* culler;
    const void* nodes;
    float       planes[24];
    float       camera[3];
    float       heightAboveTerrain;
    float       lodFactor;
    int         lodDistance;
    int         flags;
};

struct State
{
    bool                            keyValid;       // `key` is the key of the last walk
    bool                            listValid;      // `visible` is its result
    Key                             key;
    std::vector<TerrainCullerNode*> visible;
};

inline State& state()
{
    static State value;
    return value;
}

// Terrain loaded, detail layers rebuilt or culler destroyed.
inline void forget()
{
    state().keyValid = false;
    state().listValid = false;
    state().visible.clear();
}

inline void fillKey(Key& key, const TerrainCuller& culler, float heightAboveTerrain)
{
    std::memset(&key, 0, sizeof(key));
    key.culler = &culler;
    key.nodes = culler.nodes;
    std::memcpy(key.planes, culler.frustum, sizeof(key.planes));      // the six planes come first
    std::memcpy(key.camera, culler.cameraPosition, sizeof(key.camera));
    key.heightAboveTerrain = heightAboveTerrain;
    key.lodFactor = culler.lodFactor30;
    key.lodDistance = culler.lodDistance;
    key.flags = culler.param6C | (culler.flag70 << 8) | (culler.flag71 << 16) | (culler.versionFlag78 << 24);
}

// True: `visible` and the nodes are as the walk would leave them, skip it.
inline bool reuse(TerrainCuller& culler, float heightAboveTerrain)
{
    namespace pc = ::dice::hfe::perfcache;
    static pc::Table& t = pc::table();
    if (!t.on[pc::CullStill] || t.verify || culler.param6C != 3)
        return false;
    State& s = state();
    Key key;
    fillKey(key, culler, heightAboveTerrain);
    if (!s.listValid || std::memcmp(&key, &s.key, sizeof(key)) != 0)
        return false;
    culler.visible = s.visible;
    for (std::vector<TerrainCullerNode*>::iterator it = s.visible.begin(); it != s.visible.end(); ++it)
        (*it)->visible = 1;
    ++t.skipped[pc::CullStill];
    return true;
}

// After a walk. A moving view costs one key; the list is copied the second time the same view is walked.
inline void keep(const TerrainCuller& culler, float heightAboveTerrain)
{
    namespace pc = ::dice::hfe::perfcache;
    static pc::Table& t = pc::table();
    State& s = state();
    if (!t.on[pc::CullStill] || culler.param6C != 3)
    {
        s.keyValid = s.listValid = false;
        return;
    }
    Key key;
    fillKey(key, culler, heightAboveTerrain);
    ++t.done[pc::CullStill];
    if (s.keyValid && std::memcmp(&key, &s.key, sizeof(key)) == 0)
    {
        if (s.listValid && t.verify && s.visible != culler.visible)
            ++t.mismatches[pc::CullStill];
        s.visible = culler.visible;
        s.listValid = true;
        return;
    }
    s.key = key;
    s.keyValid = true;
    s.listValid = false;
}

} // namespace cullstill
} // namespace geom
} // namespace hfe
} // namespace dice

#endif // GEOM_TERRAINCULLSTILL_H
