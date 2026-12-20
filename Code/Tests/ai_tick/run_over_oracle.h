// [TEMP] [CHOSEN, not recovered] Run-over interception expectations from the ELF instructions.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIUtils/RunOverArithmetic.h"
static long double runOverLane(float time,float velocity,float target,float own)
{
    long double value;
    // ELF 001DF7B4..001DF81C / 001DF89B..001DF903: no intervening float pop.
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fsubs %4; fstpt %0"
        :"=m"(value):"m"(time),"m"(velocity),"m"(target),"m"(own):"st");
    return value;
}
static float runOverDistanceInstructions(const Vec3& target,const Vec3& own)
{
    long double difference[3],sum,root;
    const float targetLanes[]={target.x,target.y,target.z},ownLanes[]={own.x,own.y,own.z};
    for (unsigned i=0;i<3;++i) {
        const float a=targetLanes[i],b=ownLanes[i];
        __asm__ volatile("flds %1; fsubs %2; fstpt %0"
            :"=m"(difference[i]):"m"(a),"m"(b):"st");
    }
    // ELF 001DF73E..001DF773: Z^2 + (Y^2 + X^2), successful root stores float.
    __asm__ volatile("fldt %3; fmul %%st(0); fldt %2; fmul %%st(0); "
        "fldt %1; fmul %%st(0); faddp; faddp; fstpt %0"
        :"=m"(sum):"m"(difference[0]),"m"(difference[1]),"m"(difference[2]):"st","st(1)","st(2)");
    __asm__ volatile("fldt %1; fsqrt; fstpt %0":"=m"(root):"m"(sum):"st");
    return std::isnan(root) ? ::sqrtf(static_cast<float>(sum)) : static_cast<float>(root);
}
static float runOverRefineInstructions(const Vec3& target,const Vec3& own,const Vec3& velocity,
                                      float time,float speed)
{
    const long double x=runOverLane(time,velocity.x,target.x,own.x),
                      y=runOverLane(time,velocity.y,target.y,own.y),
                      z=runOverLane(time,velocity.z,target.z,own.z);
    long double sum,root;
    // ELF 001DF823..001DF864: (Y^2 + X^2) + Z^2, live root / stored speed, one store.
    __asm__ volatile("fldt %2; fmul %%st(0); fldt %1; fmul %%st(0); faddp; "
        "fldt %3; fmul %%st(0); faddp; fstpt %0"
        :"=m"(sum):"m"(x),"m"(y),"m"(z):"st","st(1)");
    __asm__ volatile("fldt %1; fsqrt; fstpt %0":"=m"(root):"m"(sum):"st");
    if (std::isnan(root)) root=::sqrtf(static_cast<float>(sum));
    float result;
    __asm__ volatile("fldt %1; fdivs %2; fstps %0":"=m"(result):"m"(root),"m"(speed):"st");
    return result;
}
static void runOverCases()
{
    namespace action=dice::hfe::ai::run_over_arithmetic;
    unsigned distanceDiffers=0,refineDiffers=0,directionDiffers=0;
    for (int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<4096;++i) {
            const Vec3 target={sample(i),sample(i+1),sample(i+2)},
                       own={sample(i+3),sample(i+4),sample(i+5)},
                       velocity={sample(i+6),sample(i+7),sample(i+8)};
            const float time=.03f,speed=13.7f;
            const float distance=runOverDistanceInstructions(target,own);
            equal("001DF773 distance store",action::distance(target,own),distance);
            const float refined=runOverRefineInstructions(target,own,velocity,time,speed);
            equal("001DF864 refined time store",action::refine(target,own,velocity,time,speed),refined);
            const Vec3 direction=action::direction(target,own,velocity,time);
            const float targetLanes[]={target.x,target.y,target.z},ownLanes[]={own.x,own.y,own.z},
                        velocityLanes[]={velocity.x,velocity.y,velocity.z},
                        directionLanes[]={direction.x,direction.y,direction.z};
            for (unsigned lane=0;lane<3;++lane) {
                const float t=targetLanes[lane],p=ownLanes[lane],v=velocityLanes[lane];
                const float expected=static_cast<float>(runOverLane(time,v,t,p));
                equal("001DF907..001DF914 intercept difference",directionLanes[lane],expected);
                volatile float product=time*v,predicted=product+t,narrow=predicted-p;
                if (std::isfinite(expected)&&std::isfinite(narrow)) directionDiffers+=expected!=narrow;
            }
            volatile float dx=target.x-own.x,dy=target.y-own.y,dz=target.z-own.z;
            volatile float xx=dx*dx,yy=dy*dy,zz=dz*dz,xy=xx+yy,total=xy+zz;
            const float narrowDistance=::sqrtf(total);
            if (std::isfinite(distance)&&std::isfinite(narrowDistance)) distanceDiffers+=distance!=narrowDistance;
            volatile float px=time*velocity.x,py=time*velocity.y,pz=time*velocity.z;
            px=px+target.x;py=py+target.y;pz=pz+target.z;
            px=px-own.x;py=py-own.y;pz=pz-own.z;
            xx=px*px;yy=py*py;zz=pz*pz;total=zz+xx;total=total+yy;
            volatile float narrowRefined=::sqrtf(total)/speed;
            if (std::isfinite(refined)&&std::isfinite(narrowRefined)) refineDiffers+=refined!=narrowRefined;
        }
    }
    std::fesetround(FE_TONEAREST);
    equal("001DF73B live differences discriminate",distanceDiffers>0,true);
    equal("001DF7C8..001DF831 live prediction discriminates",refineDiffers>0,true);
    equal("001DF8AC..001DF914 live intercept discriminates",directionDiffers>0,true);
}
