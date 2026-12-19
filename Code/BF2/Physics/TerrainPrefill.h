// [CHOSEN, not recovered] openbf2.mt.terrainPrefill (BF2_MT, default 1): the server's player collision pass reads the
// terrain height under every vertex of every vehicle mesh. Before the pass, the job pool computes those lookups; the
// check then uses a stored result only when the vertex has bit-identical x and z, else it looks the height up as before.
// The terrain does not change, so the results are the same by construction. Implemented in ResponsePhysics.cpp.
// Jobs only read the heightmap. The heightAndNormalQueries statistic is counted from several threads and may lose counts.
// [TEMP] hit counts go to the [TEMP collsplit] line.
// Notes: META\notes\performance\server-collision-mt-analysis.md.
#ifndef PHYSICS_TERRAINPREFILL_H
#define PHYSICS_TERRAINPREFILL_H

#include "../Math/Vec3.h"

#include <cstddef>

namespace dice {
namespace hfe {
namespace world {

class IObject;

struct TerrainSample
{
    float         x, z;         // the key
    float         surface;
    Vec3          normal;
    unsigned char material;
};

/// What terrainAside knows about a whole part: no vertex touches the ground or the water.
struct TerrainPartResult
{
    bool  clear;
    float lowestY;
};

/// Game thread, before the player collision pass: note the mesh objects of one player vehicle (same walk as
/// performMobileCollisionUpdate with includeControlObjects false).
void terrainPrefillAdd(IObject* vehicle);
/// Computes the noted lookups. With openbf2.mt.terrainAside (default 1) it only starts them on the send thread, which is free
/// during the pass: the check uses the parts that are ready and computes the others itself. Else the job pool computes them
/// and this returns when all are done.
void terrainPrefillRun();
/// After the pass: stops what still runs and drops everything, so no other pass can see it.
void terrainPrefillClear();
/// [TEMP] lookups served from the prefill and lookups computed in place, since the last call.
void terrainPrefillTakeCounts(unsigned long long& used, unsigned long long& missed);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // PHYSICS_TERRAINPREFILL_H
