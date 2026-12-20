// [TEMP] [CHOSEN, not recovered] ELF instruction oracles; no engine services or content.
#include "../../BF2/AI/AIDLL/AI/AIUtils/DecisionArithmetic.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <cfenv>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>
namespace d = dice::hfe::ai::decision_arithmetic;
static unsigned cases;
static void require(bool value) { ++cases; if (!value) std::abort(); }
static unsigned bits(float x) { unsigned u; std::memcpy(&u,&x,4); return u; }
static void equal(float a,float b) { require(bits(a)==bits(b) || (std::isnan(a)&&std::isnan(b))); }
#if defined(__x86_64__)
// ELF 002CBD01..002CBD3B, including the two compare-and-pop branches.
static bool updateOracle(const float* a)
{
    const float extra=1.5f; unsigned char result;
    __asm__ volatile("flds 0(%1); fsubs 8(%1); fmul %%st(0); flds 4(%1); fsubs 12(%1); "
        "fmul %%st(0); faddp; flds 16(%1); fld %%st(0); fmul %%st(1); "
        "fucomip %%st(2); ja 1f; fadds %2; fmul %%st(0); fxch %%st(1); "
        "fucomip %%st(1); fstp %%st(0); seta %0; jmp 2f; "
        "1: fstp %%st(0); fstp %%st(0); movb $1,%0; 2:"
        : "=qm"(result):"r"(a),"m"(extra):"cc","memory","st","st(1)","st(2)");
    return result;
}
// ELF 002C6FBE..002C6FCC / 002C7678..002C7688.
static float skillOracle(float value,float scale)
{
    const float one=1; float result;
    __asm__ volatile("flds %1; fsubs %2; fmuls %3; fsubrs %1; fstps %0"
        :"=m"(result):"m"(one),"m"(value),"m"(scale):"st");
    return result;
}
// ELF 0018C861..0018C89D: decay is popped to memory before the delta product.
static float inclinationOracle(float value,float delta)
{
    const float low=.01f,decay=.8f,gain=.2f,zero=0; float stored,result;
    __asm__ volatile("flds %2; flds %1; fucomi %%st(1); fstp %%st(1); jbe 1f; "
        "fmuls %3; fstps %0; jmp 2f; 1: fstp %%st(0); flds %4; fstps %0; 2:"
        :"=m"(stored):"m"(value),"m"(low),"m"(decay),"m"(zero):"cc","st","st(1)");
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(result):"m"(gain),"m"(delta),"m"(stored):"st");
    return result;
}
// ELF 002C7196..002C71D2: live differences and Y-square plus X-square, then JA.
static bool closeOracle(const float* a)
{
    unsigned char result;
    __asm__ volatile("flds 0(%1); fsubs 8(%1); fmul %%st(0); flds 4(%1); fsubs 12(%1); "
        "fmul %%st(0); faddp; flds 16(%1); fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(result):"r"(a):"cc","memory","st","st(1)");
    return result;
}
// ELF 0018CEC5 / 00192188 / 001C4DAE: no binary64 store before the threshold compare.
static bool elapsedOracle(double now,double last,double limit)
{
    unsigned char result;
    __asm__ volatile("fldl %1; fsubl %2; fldl %3; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(result):"m"(now),"m"(last),"m"(limit):"cc","st","st(1)");
    return result;
}
// ELF 002CADCE..002CADFC and 002CAE26..002CAE3A: ordered lower/upper clamps.
// The oracle's 80-bit scratch stores preserve the original register values exactly.
static long double clampOracle(long double value)
{
    const float low=-1,high=1; long double result;
    __asm__ volatile("fldt %1; flds %2; fucomip %%st(1); ja 1f; "
        "flds %3; fxch %%st(1); fucomi %%st(1); fcmovnbe %%st(1),%%st; fstp %%st(1); jmp 2f; "
        "1: fstp %%st(0); flds %2; 2: fstpt %0"
        :"=m"(result):"m"(value),"m"(low),"m"(high):"cc","st","st(1)");
    return result;
}
// ELF 002CAD9F..002CAE48: yaw wrap, control chain and two separate binary32 stores.
static float yawOracle(float target,float yaw,float speed,float maximum,float range,float& angle)
{
    const float half=180,minusHalf=-180,full=360,divisor=30;
    long double difference,ratio,response; float result;
    __asm__ volatile("flds %1; fldz; fucomip %%st(1); jbe 1f; fadds %2; 1: fsubs %3; "
        "flds %4; fucomip %%st(1); ja 2f; "
        "flds %5; fxch %%st(1); fucomi %%st(1); fstp %%st(1); jbe 3f; fsubs %2; jmp 3f; "
        "2: fadds %2; 3: fstpt %0"
        :"=m"(difference):"m"(target),"m"(full),"m"(yaw),"m"(minusHalf),"m"(half)
        :"cc","st","st(1)");
    __asm__ volatile("fldt %1; fdivs %2; fstpt %0"
        :"=m"(ratio):"m"(difference),"m"(divisor):"st");
    ratio=clampOracle(ratio);
    __asm__ volatile("fldt %1; fchs; fmuls %2; fsubs %3; fdivs %4; fstpt %0"
        :"=m"(response):"m"(ratio),"m"(maximum),"m"(speed),"m"(range):"st");
    response=clampOracle(response);
    __asm__ volatile("fldt %2; fstps %0; fldt %3; fstps %1"
        :"=m"(angle),"=m"(result):"m"(difference),"m"(response):"st");
    return result;
}
#endif
static void run(unsigned block)
{
#if defined(__x86_64__)
    unsigned state=0x8a7541u;
    for(int rounding : {FE_TONEAREST}) {
        std::fesetround(rounding);
        for(unsigned seed=0;seed<20000;++seed) {
            float a[5];
            for(float& v:a) { state=state*1664525u+1013904223u; v=static_cast<int>(state)/67108864.0f; }
            if(seed%17==0) a[0]=std::numeric_limits<float>::quiet_NaN();
            if(seed%31==0) a[4]=std::numeric_limits<float>::infinity();
            if(block==0) require(d::needsUpdate(a[0],a[1],a[2],a[3],a[4])==updateOracle(a));
            if(block==1) for(float scale : {.5f,.8f,.4f}) equal(d::skill(a[0],scale),skillOracle(a[0],scale));
            if(block==2) { float value=a[0],delta=a[1]; d::inclination(value,delta);
                equal(value,inclinationOracle(a[0],a[1])); require(delta==0); }
            if(block==4) {
                require(d::closeTarget(a[0],a[1],a[2],a[3],a[4])==closeOracle(a));
                require(d::elapsedLess(a[0],a[1],a[2])==elapsedOracle(a[0],a[1],a[2]));
            }
            if(block==5) {
                float angle,expectedAngle;
                equal(d::yawControl(a[0],a[1],a[2],a[3],a[4],angle),
                      yawOracle(a[0],a[1],a[2],a[3],a[4],expectedAngle));
                equal(angle,expectedAngle);
            }
        }
    }
#endif
    if(block==3) {
        // ELF 0018CE1C: unordered now refuses an unforced pose change.
        require(!d::elapsedLess(std::numeric_limits<double>::quiet_NaN(),0,1.5));
        // ELF 002C8D70..002C8F98: clamped height, throttle and signed squared attitude.
        volatile float ten=10,five=5,attitude=.3f,one=1;
        equal(d::elevation(ten,0,5,5),5); equal(d::heightThrottle(five,-1,2,0,1),1);
        equal(d::heightAttitude(attitude,0,.3f,.5f,.4f,false),1);
        equal(d::heightAttitude(attitude,0,.3f,.5f,.4f,true),1);
        float angle; equal(d::yawControl(one,0,0,1,.1f,angle),-1.0f/3.0f); equal(angle,1);
    }
    std::printf("AI decision arithmetic block %u: %u checks passed\n",block,cases); std::fflush(stdout);
}
int main()
{
    for(unsigned block=0;block<6;++block) {
        const pid_t child=fork(); if(child<0) return 1;
        if(child==0) { run(block); std::_Exit(0); }
        int status=0; if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)) return 1;
    }
    std::puts("AI decision arithmetic: all independent blocks passed");
}
