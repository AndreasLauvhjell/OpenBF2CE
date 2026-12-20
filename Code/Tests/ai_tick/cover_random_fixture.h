// [TEMP] [CHOSEN, not recovered] Production cover draws against literal x87 sequences.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/CoverPosition/CoverPositionManager.h"
namespace cover_random_fixture {
static __attribute__((noinline)) float inside(unsigned draw,float low,float high)
{
    const unsigned long long integer=draw;volatile float one=1,two=2,scale=0x1p-32f;
    float base,result;
    __asm__ volatile("flds %5; fadds %3; fstps %0; fildll %2; fmuls %7; "
        "flds %3; fsubrs %4; fsubs %6; fmulp; fadds %0; fstps %1"
        :"=&m"(base),"=m"(result):"m"(integer),"m"(low),"m"(high),"m"(one),"m"(two),"m"(scale)
        :"st","st(1)");
    return result;
}
static __attribute__((noinline)) long double offset(unsigned draw,float low,float high)
{
    const unsigned long long integer=draw;volatile float scale=0x1p-32f,half=.5f;long double result;
    __asm__ volatile("fildll %1; fmuls %4; fmuls %5; flds %3; fsubs %2; fmulp; fstpt %0"
        :"=m"(result):"m"(integer),"m"(low),"m"(high),"m"(scale),"m"(half):"st","st(1)");
    return result;
}
static __attribute__((noinline)) float advance(float origin,long double distance,float high,bool asymmetric)
{
    long double candidate;float result;volatile float one=1;
    __asm__ volatile("fldt %1; fadds %2; fstpt %0":"=m"(candidate):"m"(distance),"m"(origin):"st");
    if(asymmetric){
        if(candidate>high)__asm__ volatile("fldt %1; fsubs %3; fsubrs %2; fstps %0"
            :"=m"(result):"m"(distance),"m"(origin),"m"(one):"st");
        else __asm__ volatile("fldt %1; fadds %3; fadds %2; fstps %0"
            :"=m"(result):"m"(distance),"m"(origin),"m"(one):"st");
    }else if(candidate>high)__asm__ volatile("fldt %1; fsubrs %2; fstps %0"
        :"=m"(result):"m"(distance),"m"(origin):"st");
    else result=static_cast<float>(candidate);
    return result;
}
static void run(unsigned block)
{
    auto* manager=new CoverPositionManager;unsigned differences=0;
    for(unsigned i=0;i<128;++i){
        formation_fixture::setDraw(i==0?0x7fffffffu:66921831u+i*1234567u);
        AIRandom copied=*AIRandom::m_instance;
        const unsigned first=copied.next(),second=copied.next();
        const Vec2 low={.13f+i*.00137f,.37f},high={3.17f,4.91f};
        Vec2 out={.91f,1.13f},expected;
        if(block==100){
            expected={inside(first,low.x,high.x),inside(second,low.y,high.y)};
            manager->RandomizeCoverPos(low,high,out);
            volatile float r=static_cast<float>(first)*0x1p-32f;
            volatile float range=high.x-low.x-2.f;
            volatile float product=range*r;
            differences+=expected.x!=(product+low.x)+1.f;
        }else{
            const bool alongY=first>=0x80000000u;
            if(alongY){
                expected.y=advance(out.y,offset(second,low.y,high.y),high.y,false);
                expected.x=advance(out.x,1.L,high.x,false);
            }else{
                expected.x=advance(out.x,offset(second,low.x,high.x),high.x,true);
                expected.y=advance(out.y,1.L,high.y,false);
            }
            manager->RandomizeCoverPosAlongEdge(low,high,out);
            volatile float rounded=static_cast<float>(first)*0x1p-32f;
            differences+=alongY!=(rounded>=.5f);
        }
        equal("00357DB9/00357F8B production cover random X",out.x,expected.x);
        equal("00357E37/0035806B production cover random Y",out.y,expected.y);
    }
    equal("00357D10/00357E70 corpus distinguishes narrowing",differences>0,true);
}
}
