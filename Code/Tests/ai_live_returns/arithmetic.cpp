// [TEMP] [CHOSEN, not recovered] Independent instruction oracles; no engine services.
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/UrgeCurve.h"
#include "../../BF2/AI/AIDLL/AI/AIPlanInterpreter/AerialArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/AltitudeSampling.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/TimerArithmetic.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cfenv>
#include <limits>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::ai;
namespace a = dice::hfe::ai::aerial_arithmetic;
static unsigned checks;
static void require(bool value) { ++checks; if (!value) { std::fprintf(stderr,"AI live return assertion %u\n",checks); std::abort(); } }
static void equal(long double value, long double expected)
{
    require((std::isnan(value) && std::isnan(expected)) ||
            (value == expected && (value != 0 || std::signbit(value) == std::signbit(expected))));
}
#if defined(__x86_64__)
// ELF 00226331..00226349 and 00226511..0022652F, including unordered selection.
static long double curveOracle(const float* v, bool inverse)
{
    long double result;
    if (inverse)
        __asm__ volatile("fldz; flds 0(%1); fmuls 4(%1); fadds 8(%1); fdivrs 12(%1); fadds 16(%1); "
            "fxch %%st(1); fucomi %%st(1); fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
            :"=m"(result):"r"(v):"cc","memory","st","st(1)");
    else
        __asm__ volatile("fldz; flds 0(%1); fmuls 4(%1); fadds 8(%1); "
            "fxch %%st(1); fucomi %%st(1); fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
            :"=m"(result):"r"(v):"cc","memory","st","st(1)");
    return result;
}
// ELF 002CA65B..002CA6A6: intermediate FST instructions do not pop or round the register.
static float sampleOracle(float direction, float index, float step, float origin)
{
    float result;
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstps %0"
        :"=m"(result):"m"(direction),"m"(index),"m"(step),"m"(origin):"st");
    return result;
}
// ELF 002CA2D7..002CA326: initial products are copied with FST before live normalization.
static float directionOracle(float facing, float speed)
{
    const float one=1; float result;
    __asm__ volatile("flds %1; fmuls %2; flds %3; fdivs %2; fmulp; fstps %0"
        :"=m"(result):"m"(facing),"m"(speed),"m"(one):"st","st(1)");
    return result;
}
// ELF 002CA329..002CA363: the quotient is stored before truncation.
static int countOracle(float speed, float safety)
{
    const float step=15; float quotient; int value;
    __asm__ volatile("flds %1; fmuls %2; fmuls %1; fdivs %3; fstps %0"
        :"=m"(quotient):"m"(speed),"m"(safety),"m"(step):"st");
    __asm__ volatile("cvttss2si %1,%0":"=r"(value):"m"(quotient));
    value+=2; return value<5 ? 5:value;
}
// ELF 002CA578..002CA5A4 / 002CA5F1..002CA633.
static float sideOracle(float facing,float axis,bool right)
{
    const float scale=.1f; float result;
    if(right)
        __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
            :"=m"(result):"m"(scale),"m"(axis),"m"(facing):"st");
    else
        __asm__ volatile("flds %1; fmuls %2; fsubrs %3; fstps %0"
            :"=m"(result):"m"(scale),"m"(axis),"m"(facing):"st");
    return result;
}
// ELF 00327F62..00327F7A: both subtraction and scaled budget are compared live.
static bool timerOracle(long double now,double start,double budget)
{
    const double scale=.95;unsigned char result;
    __asm__ volatile("fldl %3; fmull %4; fldt %1; fsubl %2; fucomip %%st(1); "
        "fstp %%st(0); seta %0"
        :"=qm"(result):"m"(now),"m"(start),"m"(budget),"m"(scale):"cc","st","st(1)");
    return result;
}
// ELF 002CA024..002CA04F and 002CA150..002CA16C keep their different first pair order.
static long double dotOracle(const Vec3& a,const Vec3& b,bool xFirst)
{
    const float values[6]={xFirst?a.x:a.y,xFirst?b.x:b.y,
        xFirst?a.y:a.x,xFirst?b.y:b.x,a.z,b.z};
    long double result;
    __asm__ volatile("flds 0(%1); fmuls 4(%1); flds 8(%1); fmuls 12(%1); faddp; "
        "flds 16(%1); fmuls 20(%1); faddp; fstpt %0"
        :"=m"(result):"r"(values):"memory","st","st(1)");
    return result;
}
// ELF 002CA176..002CA1CF: ordered threshold, live division/clamp and gain argument store.
static float gainOracle(long double forward,float range,float addition,float minimum)
{
    const float threshold=.1f,one=1;float result;
    __asm__ volatile("flds %5; fldt %1; fucomi %%st(1); fstp %%st(1); jbe 1f; "
        "fabs; fdivs %2; flds %6; fxch %%st(1); fucomi %%st(1); "
        "fcmovnbe %%st(1),%%st; fstp %%st(1); jmp 2f; "
        "1: fstp %%st(0); fldz; 2: fmuls %3; fadds %4; fstps %0"
        :"=m"(result):"m"(forward),"m"(range),"m"(addition),"m"(minimum),
        "m"(threshold),"m"(one):"cc","st","st(1)");
    return result;
}
#endif
static void run(unsigned block)
{
#if defined(__x86_64__)
    unsigned state=0x486270u;
    for(int mode:{FE_TONEAREST}) {
        std::fesetround(mode);
        for(unsigned i=0;i<12000;++i) {
            float v[5];
            for(float& x:v) {state=state*1664525u+1013904223u; x=static_cast<int>(state)/67108864.0f;}
            if(i%97==0) v[0]=std::numeric_limits<float>::quiet_NaN();
            if(i%193==0) v[1]=std::numeric_limits<float>::infinity();
            if(block==0) { UCLinear curve(v[0],v[2]); equal(curve.calculate(v[1]),curveOracle(v,false)); }
            if(block==1) { UCXInverse curve(v[3],v[2],v[0],v[4]); equal(curve.calculate(v[1]),curveOracle(v,true)); }
            if(block==2) {equal(a::sample(v[0],v[1],22,v[2]),sampleOracle(v[0],v[1],22,v[2]));
                equal(a::side(v[0],v[1],true),sideOracle(v[0],v[1],true));
                equal(a::side(v[0],v[1],false),sideOracle(v[0],v[1],false));
                const Vec3 first={v[0],v[1],v[2]},second={v[2],v[3],v[4]};
                equal(a::dot(first,second),dotOracle(first,second,false));
                equal(a::dotXFirst(first,second),dotOracle(first,second,true));
                const long double forward=static_cast<long double>(v[0])+std::ldexp(1.0L,-40);
                equal(a::gain(forward,v[1],v[2],v[3]),gainOracle(forward,v[1],v[2],v[3]));}
            if(block==3) {require(a::count(v[0],.08f)==countOracle(v[0],.08f));
                if(v[1]>.00001f) {const Vec3 facing={v[0],v[2],v[3]}; const Vec3 result=a::direction(facing,v[1]);
                    equal(result.x,directionOracle(v[0],v[1]));equal(result.y,directionOracle(v[2],v[1]));
                    equal(result.z,directionOracle(v[3],v[1]));}}
            if(block==5) {
                const long double now=static_cast<long double>(v[0])+std::ldexp(1.0L,-40);
                require(strategicBudgetExceeded(now,v[1],v[2])==timerOracle(now,v[1],v[2]));
            }
        }
    }
    std::fesetround(FE_TONEAREST);
    if(block==4) {
        // ELF 002DC9C9 / 002DCA6A: the initial and final query results remain live.
        const long double extra=std::ldexp(1.0L,-30);
        unsigned calls=0;
        const auto zero=[&](const Vec3&) {++calls;return 1.0L+extra;};
        equal(sampleInformationAltitude({0,0,0},0,{0,0,0},10,zero),1.0L+extra);
        require(calls==1); calls=0; Vec3 last={};
        const auto query=[&](const Vec3& position) {last=position;return 10.0L-calls++ +extra;};
        equal(sampleInformationAltitude({10,0,0},10,{0,0,0},10,query),1.0L+extra);
        require(calls==10 && last.x==10);
        UCConstant constant(-2);equal(constant.calculate(0),-2);
    }
#endif
    std::printf("AI live return arithmetic block %u: %u checks passed\n",block,checks);std::fflush(stdout);
}
int main()
{
#if !defined(__x86_64__)
    return 77;
#else
    for(unsigned block=0;block<6;++block) {
        const pid_t child=fork();if(child<0)return 1;
        if(child==0) {run(block);std::_Exit(0);}
        int status=0;if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))return 1;
    }
    std::puts("AI live return arithmetic: all independent blocks passed");
#endif
}
