// [TEMP] [CHOSEN, not recovered] Navigation-node comparisons against x87 instruction sequences.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/NavMeshArithmetic.h"
static long double navDifference(float a,float b)
{
    long double result;
    __asm__ volatile("flds %1; fsubs %2; fstpt %0":"=m"(result):"m"(a),"m"(b):"st");
    return result;
}
static long double navCross(long double a,long double b,long double c,long double d)
{
    long double result;
    __asm__ volatile("fldt %1; fldt %2; fmulp; fldt %3; fldt %4; fmulp; fsubrp; fstpt %0"
        :"=m"(result):"m"(a),"m"(b),"m"(c),"m"(d):"st","st(1)","st(2)");
    return result;
}
static bool navCornerInstructions(const Vec3& a,const Vec3& b,const Vec3& point,const Vec3& normal)
{
    // ELF 0031259A..0031264C: scratch stores do not pop or replace the live lanes.
    const long double dx=navDifference(b.x,a.x),dz=navDifference(b.z,a.z),
                      ox=navDifference(point.x,a.x),oz=navDifference(point.z,a.z);
    const long double x=navCross(0,dz,0,oz),y=navCross(oz,dx,dz,ox),z=navCross(ox,0,dx,0);
    unsigned char result;
    __asm__ volatile("fldt %3; fmuls %6; fldt %2; fmuls %5; fldt %1; fmuls %4; "
        "faddp; faddp; fldz; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(result):"m"(x),"m"(y),"m"(z),"m"(normal.x),"m"(normal.y),"m"(normal.z)
        :"cc","st","st(1)","st(2)");
    return result!=0;
}
static bool navLowerInstructions(float value,float minimum)
{
    unsigned char result;
    __asm__ volatile("flds %2; flds %1; fucomip %%st(1); fstp %%st(0); setae %0"
        :"=qm"(result):"m"(value),"m"(minimum):"cc","st","st(1)");
    return result!=0;
}
static bool navUpperInstructions(float value,float minimum,float size)
{
    // ELF 00312803..00312809 / 00312819..00312824: compare the unspilled sum.
    unsigned char result;
    __asm__ volatile("flds %1; flds %2; fadds %3; fucomip %%st(1); fstp %%st(0); setae %0"
        :"=qm"(result):"m"(value),"m"(minimum),"m"(size):"cc","st","st(1)");
    return result!=0;
}
static void navMeshCases()
{
    namespace node=dice::hfe::ai::nav_mesh_arithmetic;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            const Vec3 a={sample(i),sample(i+1),sample(i+2)},b={sample(i+3),sample(i+4),sample(i+5)},
                       point={sample(i+6),sample(i+7),sample(i+8)},normal={sample(i+9),sample(i+10),sample(i+11)};
            const Vec2 minimum={a.x,a.z};const float size=.13f;
            const bool vertex=navLowerInstructions(point.x,minimum.x)&&navUpperInstructions(point.x,minimum.x,size)
                &&navLowerInstructions(point.z,minimum.y)&&navUpperInstructions(point.z,minimum.y,size);
            equal("003127F1..00312824 vertex bounds",node::vertexInside(minimum,size,point),vertex);
            equal("0031259A..00312650 half-plane",node::cornerInside(a,b,point,normal),
                  navCornerInstructions(a,b,point,normal));
            const int count=static_cast<int>(i)+1,children=static_cast<int>(i)+3;
            float numerator,denominator;
            __asm__ volatile("cvtsi2ss %1,%%xmm0; movss %%xmm0,%0"
                :"=m"(numerator):"r"(count):"xmm0");
            __asm__ volatile("cvtsi2ss %1,%%xmm0; movss %%xmm0,%0"
                :"=m"(denominator):"r"(children):"xmm0");
            long double ratio;
            __asm__ volatile("flds %1; fdivs %2; fstpt %0"
                :"=m"(ratio):"m"(numerator),"m"(denominator):"st");
            equal("00312BF6 split ratio",node::splitRatio(count,children,0,0,0),ratio);
        }
    }
    std::fesetround(FE_TONEAREST);
    volatile float pointX=.091f,extent=0x1.8p-24f;
    const Vec3 a={0,0,0},b={.13f,0,.37f},point={pointX,0,.259f},normal={0,1,0};
    equal("00312650 live cross discriminator",node::cornerInside(a,b,point,normal),true);
    volatile float left=point.z*b.x,right=b.z*point.x,narrow=left-right;
    equal("00312650 float cross cancels",narrow,0);
    equal("00312805 live upper-bound discriminator",
          node::vertexInside({1,0},extent,{1.00000011920928955078125f,0,0}),false);
    volatile int count=1;
    equal("00312BF6 split ratio stays wider than float",
          node::splitRatio(count,3,0,0,0)!=static_cast<long double>(1.0f/3.0f),true);
}
