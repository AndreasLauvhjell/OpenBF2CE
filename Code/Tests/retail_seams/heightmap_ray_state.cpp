// [TEMP] [CHOSEN, not recovered] Shares the existing terrain fixture's real TU.
#include "heightmap_ray_state.h"
#include <cstring>
namespace retail_seam {
void HeightmapRayFixture::initialize(const unsigned short* samples,int bits,const dice::hfe::Vec3& scale)
{
    setSize(5,5); setBitResolution(bits); setScale(scale);
    auto* data=new unsigned char[25*(bits/8)];
    m_heightData=data;
    for (int i=0;i<25;++i) {
        if (bits==8) data[i]=static_cast<unsigned char>(samples[i]);
        else std::memcpy(data+2*i,samples+i,sizeof(*samples));
    }
    material=[](void*,int,int) -> unsigned char { return 19; };
    createQuadTree(5);
}
void HeightmapRayFixture::setWater(float height)
{
    m_waterData=new float[4]{height,height,height,height};
    createWaterQuadTree();
}
HeightmapRayState HeightmapRayFixture::rayState() const
{ return {m_rayHitPoint,m_rayHitNormal,m_rayWaterHitPoint,m_rayWaterHitNormal,m_rayHitFraction,m_rayHitKind}; }
HeightmapRaySlopes HeightmapRayFixture::raySlopes() const
{ return {m_rayDzOverDx,m_rayDxOverDz,m_rayDyOverDx,m_rayDyOverDz,m_rayZeroDeltaX,m_rayZeroDeltaZ}; }
}
