// [TEMP] [CHOSEN, not recovered] Owned terrain data for real ray-query replay.
#pragma once
#include "terrain_contact_state.h"
namespace retail_seam {
struct HeightmapRayState {
    dice::hfe::Vec3 point,normal,waterPoint,waterNormal;
    float distance;
    int kind;
};
struct HeightmapRaySlopes {
    float dzdx,dxdz,dydx,dydz;
    bool zeroX,zeroZ;
};
class HeightmapRayFixture : public TerrainContactFixture {
public:
    // Initializes a fresh tile with a 5x5 byte/word grid and the real max tree.
    void initialize(const unsigned short* samples,int bits,const dice::hfe::Vec3& scale);
    void setWater(float height);
    HeightmapRayState rayState() const;
    HeightmapRaySlopes raySlopes() const;
};
}
