// [TEMP] [CHOSEN, not recovered] Real grid index conversion against ELF instructions.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/AIInformationGrid.h"
#include <algorithm>
namespace retail_seam { namespace access {
struct GridBounds {
    using Type=void (AIInformationGrid::*)(int&,int&,int&,int&,const Vec2&,const Vec2&) const;
    friend Type member(GridBounds);
};
template struct Expose<GridBounds,&AIInformationGrid::getMinMax>;
}}
namespace grid_fixture {
__attribute__((noinline)) static int instructions(float value,float origin,int size,float divisor)
{
    float converted,cell;int result;
    // ELF 002D5E5C..002D5E7B; the other three axes repeat this sequence.
    __asm__ volatile("cvtsi2ssl %5,%%xmm0; movss %%xmm0,%0; "
        "flds %4; fsubrs %3; flds %0; fmulp; fdivs %6; fstps %1; cvttss2si %1,%2"
        :"=&m"(converted),"=&m"(cell),"=r"(result)
        :"m"(value),"m"(origin),"m"(size),"m"(divisor):"xmm0","st","st(1)");
    // 002D5EFE..002D5F76: lower clamp precedes the upper clamp.
    if(result<0)result=0;
    if(result>=size)result=size-1;
    return result;
}
static void run()
{
    const Vec2 origin={.13f,.37f},extent={.91f,1.37f};
    AIInformationGrid grid(0,17,19,origin,extent);
    unsigned different=0;
    for(unsigned i=0;i<21;++i)for(int offset=-3;offset<=3;++offset) {
        volatile float index=i;
        float x=origin.x+extent.x*index/17.f,y=origin.y+extent.y*index/19.f;
        for(int n=0;n<std::abs(offset);++n) {
            const float end=offset<0 ? -std::numeric_limits<float>::infinity():std::numeric_limits<float>::infinity();
            x=std::nextafter(x,end);y=std::nextafter(y,end);
        }
        const Vec2 point={x,y};int minX=-1,maxX=-1,minY=-1,maxY=-1;
        (grid.*member(retail_seam::access::GridBounds{}))(minX,maxX,minY,maxY,point,point);
        const int ex=instructions(point.x,origin.x,17,extent.x),ey=instructions(point.y,origin.y,19,extent.y);
        equal("002D5E7F production minimum X",minX,ex);
        equal("002D5EA4 production maximum X",maxX,ex);
        equal("002D5ED0 production minimum Y",minY,ey);
        equal("002D5EFC production maximum Y",maxY,ey);
        volatile float dx=point.x-origin.x,dy=point.y-origin.y;
        volatile float px=dx*17.f,py=dy*19.f,qx=px/extent.x,qy=py/extent.y;
        const int oldX=std::max(0,std::min(16,static_cast<int>(qx)));
        const int oldY=std::max(0,std::min(18,static_cast<int>(qy)));
        different+=oldX!=ex || oldY!=ey;
    }
    equal("002D5E73 corpus distinguishes intermediate float stores",different>0,true);
    const Vec2 low={-100,std::numeric_limits<float>::quiet_NaN()};
    const Vec2 high={std::numeric_limits<float>::infinity(),std::numeric_limits<float>::max()};
    int minX=-1,maxX=-1,minY=-1,maxY=-1;
    (grid.*member(retail_seam::access::GridBounds{}))(minX,maxX,minY,maxY,low,high);
    equal("002D5F07 negative index clamps",minX,0);
    equal("002D5F10 indefinite infinity index clamps",maxX,0);
    equal("002D5F1C indefinite unordered index clamps",minY,0);
    equal("002D5F28 indefinite overflowing index clamps",maxY,0);
}
}
