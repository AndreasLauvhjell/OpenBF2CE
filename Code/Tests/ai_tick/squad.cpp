// [TEMP] [CHOSEN, not recovered] Dedicated squad arithmetic against ELF instructions.
#include "../../BF2/AI/AIDLL/AI/AIUtils/SquadTickArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/CoverTickArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/PathCostArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/CustomCurve.h"
#include "cover_quadrant_reference.h"
#include "../ai_numeric_equal.h"
#include <cfenv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>
#if defined(__x86_64__) || defined(__i386__)
using namespace dice::hfe;
namespace s=dice::hfe::ai::squad_tick_arithmetic;
namespace c=dice::hfe::ai::cover_tick_arithmetic;
namespace p=dice::hfe::ai::path_cost_arithmetic;
static unsigned checks;
static unsigned diagnosticMismatches;
static bool gateChecks=true;
template<class A,class B> static void equal(const char* site,A actual,B expected)
{
    ++checks;
    if (ai_fixture::sameNumber(actual,expected)) return;
    if(!gateChecks) {
        ++diagnosticMismatches;
        std::printf("squad diagnostic at %s: %.21Lg != %.21Lg\n",site,
            static_cast<long double>(actual),static_cast<long double>(expected));
        return;
    }
    std::fprintf(stderr,"squad instruction mismatch at %s: %.21Lg != %.21Lg\n",
        site,static_cast<long double>(actual),static_cast<long double>(expected));std::abort();
}
// ELF 001AFB5B..001AFB85: differences and squares do not reload scratch stores.
static long double squareInstructions(const Vec3& a,const Vec3& b)
{
    long double result;
    __asm__ volatile("flds 0(%1); fsubs 0(%2); fmul %%st(0); "
        "flds 4(%1); fsubs 4(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fstpt %0"
        :"=m"(result):"r"(&a),"r"(&b):"memory","st","st(1)");
    return result;
}
static bool expiryInstructions(double now,double previous,double duration)
{
    unsigned char result;
    __asm__ volatile("fldl %2; faddl %3; fldl %1; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(result):"m"(now),"m"(previous),"m"(duration):"cc","st","st(1)");
    return result!=0;
}
// ELF 002D86E3..002D86FB.
static long double strengthInstructions(double now,double time,float decay,float strength)
{
    float age;long double result;
    __asm__ volatile("fldl %2; fsubl %3; fstps %0; flds %0; fmuls %4; "
        "fld1; faddp; fdivrs %5; fstpt %1"
        :"=&m"(age),"=m"(result):"m"(now),"m"(time),"m"(decay),"m"(strength):"st","st(1)");
    return result;
}
static double windowInstructions(unsigned int count,bool attackers)
{
    const std::int64_t integer=count;
    volatile float one=1,numerator=attackers?30:60,limit=attackers?15:5;
    double result;
    if (attackers) {
        // ELF 0019C6F1..0019C742: the earlier loads leave [limit,one].
        __asm__ volatile("flds %2; flds %4; fildq %1; fxch %%st(2); "
            "fucomi %%st(2); fcmovbe %%st(2),%%st; fstp %%st(2); "
            "fxch; fdivrs %3; fucomi %%st(1); "
            "fcmovbe %%st(1),%%st; fstp %%st(1); fstpl %0"
            :"=m"(result):"m"(integer),"m"(one),"m"(numerator),"m"(limit):"cc","st","st(1)","st(2)");
    } else {
        // ELF 0019C52D..0019C55B, including both compare directions.
        __asm__ volatile("flds %2; fildq %1; flds %4; fxch %%st(2); "
            "fucomi %%st(1); fxch; fcmovnbe %%st(1),%%st; fdivrs %3; "
            "fucomi %%st(2); fcmovnbe %%st(2),%%st; fstp %%st(2); "
            "fxch; fstpl %0; fstp %%st(0)"
            :"=m"(result):"m"(integer),"m"(one),"m"(numerator),"m"(limit):"cc","st","st(1)","st(2)");
    }
    return result;
}
static float accumulationInstructions(long double strength,float weight,float previous)
{
    float result;
    __asm__ volatile("fldt %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(result):"m"(strength),"m"(weight),"m"(previous):"st");
    return result;
}
static float attenuatedInstructions(long double strength,float attenuation)
{
    volatile float fifteen=15;float result;
    __asm__ volatile("fldt %1; fmuls %2; fmuls %3; fstps %0"
        :"=m"(result):"m"(strength),"m"(attenuation),"m"(fifteen):"st");
    return result;
}
static float attackBaseInstructions(float input,float factor)
{
    float scratch,result;
    __asm__ volatile("fld1; fadds %2; fsts %0; fmuls %3; fstps %1"
        :"=&m"(scratch),"=m"(result):"m"(input),"m"(factor):"st");
    return result;
}
static float attackDistanceInstructions(float value,long double distance)
{
    volatile float one=1,limit=100000,hundred=100;unsigned char inRange;
    __asm__ volatile("fldt %1; flds %2; fxch; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(inRange):"m"(distance),"m"(one):"cc","st","st(1)");
    if(!inRange)return 0;
    __asm__ volatile("fldt %1; flds %2; fucomip %%st(1); fstp %%st(0); seta %0"
        :"=qm"(inRange):"m"(distance),"m"(limit):"cc","st","st(1)");
    if(!inRange)return 0;
    float result;
    __asm__ volatile("fldt %1; fld1; fdivp; fmuls %2; fmuls %3; fstps %0"
        :"=m"(result):"m"(distance),"m"(hundred),"m"(value):"st","st(1)");
    return result;
}
static float factorInstructions(float coverWidth,float width,float coverHeight,float height)
{
    volatile float widthScale=.2f,heightScale=.5f,widthWeight=.25f,heightWeight=.75f;
    float result;
    // ELF 0021F3A3..0021F402: retain the zero/one operands and FCMOV order.
    __asm__ volatile("flds %1; fdivs %2; flds %4; fdivrs %3; fxch; "
        "fmuls %5; fxch; fmuls %6; fldz; fucomi %%st(2); fxch %%st(2); "
        "fcmovnbe %%st(2),%%st; fxch %%st(2); fucomi %%st(1); "
        "fcmovbe %%st(1),%%st; fstp %%st(1); fld1; fxch %%st(2); "
        "fucomi %%st(2); fcmovnbe %%st(2),%%st; fxch; "
        "fucomi %%st(2); fcmovnbe %%st(2),%%st; fstp %%st(2); "
        "fxch; fmuls %8; fxch; fmuls %7; faddp; fstps %0"
        :"=m"(result):"m"(coverWidth),"m"(width),"m"(coverHeight),"m"(height),
        "m"(widthScale),"m"(heightScale),"m"(widthWeight),"m"(heightWeight)
        :"cc","st","st(1)","st(2)");
    return result;
}
static float multiplierInstructions(float previous,float rating,float best)
{
    volatile float scale=.3f,one=1;float result;
    __asm__ volatile("flds %1; fdivs %2; fmuls %3; fadds %4; fmuls %5; fstps %0"
        :"=m"(result):"m"(rating),"m"(best),"m"(scale),"m"(one),"m"(previous):"st");
    return result;
}
static float midpointInstructions(float a,float b)
{
    volatile float half=.5f;float result;
    __asm__ volatile("flds %1; fadds %2; fmuls %3; fstps %0"
        :"=m"(result):"m"(a),"m"(b),"m"(half):"st");
    return result;
}
static float endpointInstructions(float origin,float direction,long double distance)
{
    float result;
    __asm__ volatile("fldt %1; fmuls %2; fadds %3; fstps %0"
        :"=m"(result):"m"(distance),"m"(direction),"m"(origin):"st");
    return result;
}
static float denominatorInstructions(long double sum,float factor)
{
    float result;
    __asm__ volatile("fldt %1; fsqrt; fmuls %2; fstps %0"
        :"=m"(result):"m"(sum),"m"(factor):"st");
    return result;
}
static Vec3 directionInstructions(const Vec3& a,const Vec3& b,long double sum)
{
    Vec3 delta,result;
    __asm__ volatile("flds 0(%0); fsubs 0(%1); fstps 0(%2); "
        "flds 4(%0); fsubs 4(%1); fstps 4(%2); "
        "flds 8(%0); fsubs 8(%1); fstps 8(%2)"
        ::"r"(&a),"r"(&b),"r"(&delta):"memory","st");
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; "
        "flds 0(%2); fmul %%st(1); fstps 0(%0); "
        "flds 4(%2); fmul %%st(1); fstps 4(%0); "
        "fmuls 8(%2); fstps 8(%0)"
        ::"r"(&result),"m"(sum),"r"(&delta):"memory","st","st(1)");
    return result;
}
static long double clampedNormalInstructions(float component)
{
    volatile float five=5,four=4;long double result;
    __asm__ volatile("flds %1; fmuls %2; fsubs %3; fldz; fxch; "
        "fucomi %%st(1); fcmovbe %%st(1),%%st; fstp %%st(1); fstpt %0"
        :"=m"(result):"m"(component),"m"(five),"m"(four):"cc","st","st(1)");
    return result;
}
static void penaltyInstructions(float upright,float turn,float& cost,float& extra)
{
    const long double slope=clampedNormalInstructions(upright),bend=clampedNormalInstructions(turn);
    volatile float four=4,three=3,two=2;const float oldCost=cost;
    __asm__ volatile("fldt %1; fmul %%st(0); fmuls %2; fsubrs %3; "
        "fmul %%st(0); fmuls %4; fstps %0"
        :"=m"(cost):"m"(slope),"m"(three),"m"(four),"m"(oldCost):"st");
    __asm__ volatile("fldt %1; fmul %%st(0); fsubrs %2; fmul %%st(0); fstps %0"
        :"=m"(extra):"m"(bend),"m"(two):"st");
}
static long double rootInstructions(long double square,float cost)
{
    long double result;
    __asm__ volatile("fldt %1; fsqrt; fadds %2; fstpt %0"
        :"=m"(result):"m"(square),"m"(cost):"st");
    return result;
}
static float weightedSampleInstructions(float n,float weight,float old,float sample)
{
    float first,result;
    __asm__ volatile("flds %2; fadds %3; flds %2; fdiv %%st(1); fmuls %4; fstps %0; "
        "flds %3; fdivp; fmuls %5; fadds %0; fstps %1"
        :"=&m"(first),"=m"(result):"m"(n),"m"(weight),"m"(old),"m"(sample):"st","st(1)");
    return result;
}
static double searchSliceInstructions(double deadline,double botDeadline)
{
    volatile double scale=.9;double result;
    __asm__ volatile("fldl %1; fsubl %2; fmull %3; fstpl %0"
        :"=m"(result):"m"(deadline),"m"(botDeadline),"m"(scale):"st");
    return result;
}
static float curveSample(float x) { return x*x+.13f; }
static float declineInstructions(float x,const float* table)
{
    volatile float hundred=100,one=1;float scaled,result;long index;
    __asm__ volatile("flds %3; fmuls %4; flds %5; fld %%st(1); fsub %%st(2); "
        "fxch %%st(2); fstps %0; cvttss2si %0,%1; fsub %%st(1); "
        "fmuls (%6,%1,4); fxch; fmuls 4(%6,%1,4); faddp; fstps %2"
        :"=&m"(scaled),"=&r"(index),"=m"(result):"m"(x),"m"(hundred),"m"(one),"r"(table)
        :"memory","st","st(1)","st(2)");
    return result;
}
static long double curveInstructions(float x,const float* table)
{
    // ELF 0036D862..0036D8B3, entered with [x,min,max] after the bounds tests.
    volatile float minimum=0,maximum=1;volatile int size=4;
    float converted,scaled;long index;long double result;
    __asm__ volatile("flds %6; flds %5; flds %4; fxch %%st(2); "
        "fsub %%st(1); fxch; .byte 0xde,0xea; "
        "cvtsi2ssl %7,%%xmm0; movss %%xmm0,%0; flds %0; .byte 0xde,0xf9; "
        "fld %%st(1); fdiv %%st(1); fstps %1; cvttss2si %1,%2; "
        "cvtsi2ss %2,%%xmm0; movss %%xmm0,%0; flds %0; "
        "fmul %%st(1); .byte 0xde,0xea; .byte 0xde,0xf9; "
        "flds (%8,%2,4); flds 4(%8,%2,4); fsub %%st(1); "
        "fmulp %%st,%%st(2); faddp; fstpt %3"
        :"=&m"(converted),"=&m"(scaled),"=&r"(index),"=m"(result)
        :"m"(x),"m"(minimum),"m"(maximum),"m"(size),"r"(table)
        :"memory","xmm0","st","st(1)","st(2)");
    return result;
}
static void runCorpus()
{
    volatile float values[]={.13f,.37f,.91f,-.29f,1.00000011920928955078125f,0,
        std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()};
    unsigned differentSquare=0,differentStrength=0,differentFactor=0,differentMultiplier=0;
    unsigned differentRoot=0,differentSample=0,differentGeometry=0,differentAttack=0,differentAttenuation=0;
    for (unsigned i=0;i<512;++i) {
        const Vec3 a={values[i%8],values[(i/8)%8],values[(i/64)%8]},b={values[0],values[1],values[2]};
        const long double square=squareInstructions(a,b);
        equal("001AFB85/001AFEB1/001B0980/001B0C0D/001B1BC0/001B3FD7/001B52A7/001B5515",s::square(a,b),square);
        volatile float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
        volatile float xx=x*x,yy=y*y,zz=z*z,xy=xx+yy,early=xy+zz;
        if (std::isfinite(square)&&square!=early) ++differentSquare;
        volatile double now=.13,time=.1;
        const float decay=values[i%8],strength=values[(i/8)%8];
        const long double expected=strengthInstructions(now,time,decay,strength);
        const auto actual=s::fireStrength(now,time,decay,strength);
        equal("002D86FB",actual,expected);
        const float weight=values[2],previous=values[0];
        equal("0019C5EF/0019C625",s::accumulateFire(actual,weight,previous),accumulationInstructions(expected,weight,previous));
        const float attenuated=attenuatedInstructions(expected,weight);
        equal("002226E9",s::attenuatedFire(actual,weight),attenuated);
        volatile float oldStrength=static_cast<float>(expected),oldProduct=oldStrength*weight,oldAttenuation=oldProduct*15;
        if(std::isfinite(attenuated)&&attenuated!=oldAttenuation)++differentAttenuation;
        const float attackBase=attackBaseInstructions(a.x,weight);
        equal("00338D6F",s::attackBase(a.x,weight),attackBase);
        volatile float oldSum=1+a.x,oldBase=oldSum*weight;
        if(std::isfinite(attackBase)&&attackBase!=oldBase)++differentAttack;
        volatile float age=static_cast<float>(now-time),product=age*decay,denominator=product+1,earlyStrength=strength/denominator;
        if (std::isfinite(expected)&&expected!=earlyStrength) ++differentStrength;
        const float cw=values[i%8],w=values[1],ch=values[(i/8)%8],h=values[2];
        const float factor=factorInstructions(cw,w,ch,h);
        equal("0021F402",c::dimensionFactor(cw,w,ch,h),factor);
        volatile float wr=cw/w,hr=ch/h,wf=wr*.2f,hf=hr*.5f;
        if(wf<0)wf=0;if(hf<0)hf=0;if(wf>1)wf=1;if(hf>1)hf=1;
        volatile float wt=wf*.25f,ht=hf*.75f,earlyFactor=wt+ht;
        if (std::isfinite(factor)&&factor!=earlyFactor) ++differentFactor;
        const float rating=values[i%8],best=values[1],old=values[(i/8)%8];
        const float multiplier=multiplierInstructions(old,rating,best);
        equal("0021F56A",c::multiplier(old,rating,best),multiplier);
        volatile float quotient=rating/best,scaled=quotient*.3f,sum=scaled+1,earlyMultiplier=old*sum;
        if (std::isfinite(multiplier)&&multiplier!=earlyMultiplier) ++differentMultiplier;
        if (std::isfinite(square)) {
            const long double root=rootInstructions(square,previous);
            equal("003000E6/003210F7/00320F96",p::heuristic(previous,a,b),root);
            equal("00338E0B",s::attackDistance(previous,root),attackDistanceInstructions(previous,root));
            volatile float earlyRoot=std::sqrt(early),earlyCost=earlyRoot+previous;
            if (root!=earlyCost) ++differentRoot;
            if(square>1e-3L && std::fabs(square-1)>1e-3L) {
                const Vec3 direction=directionInstructions(a,b,square),actual=c::direction(a,b);
                equal("0021F766 normalized X",actual.x,direction.x);
                equal("0021F774 normalized Y",actual.y,direction.y);
                equal("0021F777 normalized Z",actual.z,direction.z);
                volatile float factor=.37f;
                equal("0021F4BD live root times factor",c::denominator(a,b,factor),denominatorInstructions(square,factor));
                volatile float radius=1.00000011920928955078125f,scale=.75f;long double distance;
                __asm__ volatile("flds %1; fmuls %2; fstpt %0":"=m"(distance):"m"(radius),"m"(scale):"st");
                const Vec3 endpoint=c::along(a,actual,distance);
                equal("0021F25C live endpoint X",endpoint.x,endpointInstructions(a.x,direction.x,distance));
                equal("0021F262 live endpoint Y",endpoint.y,endpointInstructions(a.y,direction.y,distance));
                equal("0021F264 live endpoint Z",endpoint.z,endpointInstructions(a.z,direction.z,distance));
                volatile float rounded=std::sqrt(early),oldDenominator=rounded*factor;
                if(c::denominator(a,b,factor)!=oldDenominator) ++differentGeometry;
                const long double norm=rootInstructions(square,0);
                equal("0021FA3E threat distance floor",c::threatDistance(a,b),static_cast<float>(norm>5?norm:5));
            }
        }
        equal("0030053F..00300546",p::midpoint(a.x,b.x),midpointInstructions(a.x,b.x));
        {
        volatile float n=17,weight=.37f,old=.91f,sample=.13f;
        const auto total=bf2x87::wide(n)+bf2x87::wide(weight);
        const float sampled=s::sampleObservation(weight,total,sample,s::sampleOld(n,total,old));
        equal("003237B4..003237C8",sampled,weightedSampleInstructions(n,weight,old,sample));
        volatile float earlyTotal=n+weight,oldRatio=n/earlyTotal,weightRatio=weight/earlyTotal;
        volatile float first=oldRatio*old,second=weightRatio*sample,earlySample=first+second;
        if (sampled!=earlySample) ++differentSample;
        }
        float pathCost=.37f,extra=0,expectedCost=pathCost,expectedExtra=0;
        penaltyInstructions(values[i%8],values[(i/8)%8],expectedCost,expectedExtra);
        p::penalties(values[i%8],values[(i/8)%8],pathCost,extra);
        equal("00300034 live slope penalty",pathCost,expectedCost);
        equal("00300031 live bend penalty",extra,expectedExtra);
    }
    for (unsigned count=0;count<128;++count) {
        volatile unsigned observed=count;
        equal("0019C55B",s::fireWindow(observed,false),windowInstructions(observed,false));
        equal("0019C742",s::fireWindow(observed,true),windowInstructions(observed,true));
    }
    for(volatile unsigned count:{0x1000001u,0x80000001u,0xfffffffeu}) {
        equal("0019C539 unsigned count width",s::fireWindow(count,false),windowInstructions(count,false));
        equal("0019C724 unsigned attacker count width",s::fireWindow(count,true),windowInstructions(count,true));
    }
    volatile double previous=0x1p58,now=previous+64,duration=60;
    equal("001AED83/001B073E live deadline",s::expired(now,previous,duration),expiryInstructions(now,previous,duration));
    volatile double roundedDeadline=previous+duration;
    equal("live deadline distinguishes binary64 sum",now>roundedDeadline,false);
    equal("live deadline expires",s::expired(now,previous,duration),true);
    volatile double orderPrevious=0x1p57,orderNow=orderPrevious+32,orderInterval=20;
    equal("001A3C4B live order deadline",s::expired(orderNow,orderPrevious,orderInterval),
        expiryInstructions(orderNow,orderPrevious,orderInterval));
    volatile double oldOrderDeadline=orderPrevious+orderInterval;
    equal("001A3C4B binary64 deadline ties",orderNow>oldOrderDeadline,false);
    equal("001A3C4B live deadline expires",s::expired(orderNow,orderPrevious,orderInterval),true);
    volatile double nan=std::numeric_limits<double>::quiet_NaN();
    equal("001AED83 unordered deadline",s::expired(nan,previous,duration),false);
    equal("0019C647 unordered age is recent",s::recentFire(nan,previous,duration),true);
    equal("0019C79A unordered age erases attacker",s::forgetAttacker(nan,previous,duration),true);
    equal("square corpus distinguishes binary32 stages",differentSquare>0,true);
    equal("strength corpus distinguishes binary32 stages",differentStrength>0,true);
    equal("factor corpus distinguishes binary32 stages",differentFactor>0,true);
    equal("multiplier corpus distinguishes binary32 stages",differentMultiplier>0,true);
    equal("path costs distinguish binary32 stages",differentRoot>0,true);
    equal("samples distinguish binary32 stages",differentSample>0,true);
    equal("cover geometry distinguishes binary32 stages",differentGeometry>0,true);
    equal("attack base distinguishes binary32 stages",differentAttack>0,true);
    equal("attenuated fire distinguishes binary32 stages",differentAttenuation>0,true);
    volatile float large=std::numeric_limits<float>::max();
    equal("00300537 midpoint avoids early overflow",p::midpoint(large,large),large);
    volatile unsigned draw=2791728639u; // one integer below binary32 .65 * 2^32
    equal("001A4165 live draw",s::flankDraw(draw),true);
    volatile float oldDraw=static_cast<float>(static_cast<double>(draw)*0x1p-32);
    equal("001A4165 float draw takes the other arm",oldDraw<.65f,false);
    volatile double deadlines[]={.13,.37,-.91,1.0000000000000002,0x1p-54,0x1.aaaaaaaaaaaabp-10};unsigned differentSlice=0;
    for(unsigned i=0;i<6;++i)for(unsigned j=0;j<6;++j) {
        const double searchEnd=deadlines[i],botEnd=deadlines[j];
        const double expected=searchSliceInstructions(searchEnd,botEnd);
        equal("003DF87B search allocation",s::searchSlice(searchEnd,botEnd),expected);
        volatile double oldDifference=searchEnd-botEnd,oldSearch=oldDifference*.9;
        if(expected!=oldSearch)++differentSlice;
    }
    equal("search allocation distinguishes intermediate binary64 store",differentSlice>0,true);
    dice::hfe::ai::DecleiningSlopeCurve decline;
    for (volatile float x:{.137f,.371f,.919f}) {
        const float expected=declineInstructions(x,decline.curveValues);
        equal("0036E7F2..0036E80F",decline.calculate(x),expected);
        volatile float scaled=x*100;const int index=static_cast<int>(scaled);
        volatile float fraction=scaled-index,first=(1-fraction)*decline.curveValues[index];
        volatile float second=fraction*decline.curveValues[index+1],oldValue=first+second;
        equal("declining curve distinguishes index interpolation",expected!=oldValue,true);
    }
    dice::hfe::ai::CustomCurve curve(curveSample,0,1,.25f);
    float table[5];for(unsigned i=0;i<5;++i)table[i]=curveSample(i*.25f);
    unsigned differentCurve=0;
    for (volatile float curveX:{.137f,.371f,.919f}) {
        const long double curveExpected=curveInstructions(curveX,table);
        equal("0036D8B3 live interpolation",curve.calculateExtended(curveX,true),curveExpected);
        equal("0036D8B3 public float wrapper",curve.calculate(curveX,true),static_cast<float>(curveExpected));
        if(curveExpected!=static_cast<float>(curveExpected))++differentCurve;
    }
    equal("custom curve distinguishes float return",differentCurve>0,true);
    int firstQuadrant=-1,secondQuadrant=-1;
    volatile float axisValues[]={1,0};
    const Vec3 self={axisValues[0],axisValues[1],axisValues[1]},threat={axisValues[1],axisValues[1],axisValues[1]};
    c::quadrants(self,threat,true,firstQuadrant,secondQuadrant);
    equal("0021E4EF threat-minus-self axis",firstQuadrant,0);
    equal("0021E56B diagonal sign",secondQuadrant,7);
    c::quadrants(self,threat,false,firstQuadrant,secondQuadrant);
    equal("0021F8D0 sensed axis",firstQuadrant,0);
    equal("0021F96C sensed diagonal",secondQuadrant,7);
    const float quadrantValues[]={.13f,-.37f,.91f,0.f,
        std::numeric_limits<float>::quiet_NaN()};
    for(volatile float x:quadrantValues)for(volatile float z:quadrantValues) {
        const Vec3 origin={x,.37f,z};
        for(bool fire:{false,true}) {
            int expectedFirst,expectedSecond;
            cover_reference::quadrants(self,origin,fire,expectedFirst,expectedSecond);
            c::quadrants(self,origin,fire,firstQuadrant,secondQuadrant);
            equal("0021E4CB/0021F891 opcode axis",firstQuadrant,expectedFirst);
            equal("0021E56B/0021F96C opcode diagonal",secondQuadrant,expectedSecond);
        }
    }
}
int main()
{
    const int saved=std::fegetround();
    for(int mode:{FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);gateChecks=mode==FE_TONEAREST;
        checks=0;diagnosticMismatches=0;runCorpus();
        if(gateChecks)std::printf("AI squad tick arithmetic: %u instruction checks passed\n",checks);
        else std::printf("squad matched rounding mode %d: %u diagnostic mismatches\n",mode,diagnosticMismatches);
    }
    std::fesetround(saved);
}
#else
int main() { return 77; }
#endif
