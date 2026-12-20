// [TEMP] [CHOSEN, not recovered] Typed sample observers for real terrain queries.
#pragma once
#include "../../BF2/Physics/Heightmap.h"
namespace retail_seam {
class TerrainContactFixture : public dice::hfe::world::Heightmap {
public:
    void* context=nullptr;
    int (*sample)(void*,int,int)=nullptr;
    unsigned char (*material)(void*,int,int)=nullptr;
    // ELF +10/+14, +2C/+38, +44. Grid buffers remain owned by the real object.
    void setQueryState(int,int,const dice::hfe::Vec3&,const dice::hfe::Vec3&,bool);
    // Selects the four stored ray slopes and the two zero-delta flags (ELF +A4..+B5).
    void setRaySlopes(float dzdx,float dxdz,float dydx,float dydz,bool zeroX,bool zeroZ);
    // Owns a 4x4 water grid and exposes the generated two-level byte pyramid.
    void setWaterGrid(const float* samples);
    unsigned char waterTreeCell(int level,int index) const;
    int getHeightFromGrid(int,int) const override;
    unsigned char getMaterialFromGrid(int,int) const override;
};
}
