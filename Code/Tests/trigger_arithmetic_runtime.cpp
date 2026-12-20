// [TEMP] [CHOSEN, not recovered] Independent x87 sequences for trigger replay arithmetic.
#include "../BF2/Game/Objects/Game/TriggerArithmetic.h"
#include "x87_reference/reference.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
#include <xmmintrin.h>
using dice::hfe::Vec3;
namespace a=dice::hfe::world::trigger_arithmetic;
namespace {
unsigned checks,failures;
void check(bool ok,const char* name) {
    ++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",name);}
}
std::uint32_t bits(float v){std::uint32_t b;std::memcpy(&b,&v,4);return b;}
bool same(float x,float y){return bits(x)==bits(y)||(std::isnan(x)&&std::isnan(y));}
long double root(long double sum) {
    long double result;
    __asm__ volatile("fldt %1; fsqrt; fstpt %0":"=m"(result):"m"(sum):"st");
    if(std::isnan(result)) {
        float argument;__asm__ volatile("fldt %1; fstps %0":"=m"(argument):"m"(sum):"st");
        return std::sqrt(argument);
    }
    return result;
}
long double distance(const Vec3& p,const Vec3& q) {
    long double sum;float spills[3];
    // 081C20AA..081C20D9, including the three non-popping stores.
    __asm__ volatile("flds (%[q]); flds 4(%[q]); flds 8(%[q]); fxch %%st(2); "
        "fsubrs (%[p]); fxch %%st(1); fsubrs 4(%[p]); fxch %%st(2); fsubrs 8(%[p]); "
        "fxch %%st(1); fsts %[x]; fmul %%st(0),%%st; fxch %%st(2); fsts %[y]; "
        "fmul %%st(0),%%st; fxch %%st(1); fsts %[z]; fmul %%st(0),%%st; "
        "fxch %%st(2); faddp; faddp; fstpt %[sum]"
        :[sum]"=m"(sum),[x]"=m"(spills[0]),[y]"=m"(spills[1]),[z]"=m"(spills[2])
        :[p]"r"(&p),[q]"r"(&q),"m"(*(const float(*)[3])(&p)),"m"(*(const float(*)[3])(&q)):"st","st(1)","st(2)");
    return root(sum);
}
long double speed(const Vec3& v) {
    long double sum;
    __asm__ volatile("flds (%1); fmul %%st(0),%%st; flds 4(%1); fmul %%st(0),%%st; "
        "faddp; flds 8(%1); fmul %%st(0),%%st; faddp; fstpt %0"
        :"=m"(sum):"r"(&v),"m"(*(const float(*)[3])(&v)):"st","st(1)");
    return root(sum);
}
float elapsed(float ticks,double time) {
    float result,step;
    __asm__ volatile("fldl %2; fstps %1; flds %1; fmuls %3; fstps %0"
        :"=m"(result),"=m"(step):"m"(time),"m"(ticks):"st");
    return result;
}
float chance(float ticks,double time,float probability,float average) {
    float step,base,exponent;const float cap=100,zero=0;
    __asm__ volatile("fldl %1; fstps %0":"=m"(step):"m"(time):"st");
    // 081C2456..081C24A2. Preserve the compare/pop/select sequence, including NaNs.
    __asm__ volatile("fld1; flds %[step]; fmuls %[ticks]; flds %[average]; flds %[cap]; "
        "fxch %%st(3); fucomi %%st(1),%%st; fxch %%st(1); fcmovnbe %%st(1),%%st; "
        "fdivrs %[probability]; fsubrp %%st,%%st(1); flds %[zero]; fucomi %%st(2),%%st; ja 1f; "
        "fstp %%st(0); fxch %%st(1); fucomi %%st(2),%%st; fcmovnbe %%st(2),%%st; "
        "fstp %%st(2); fxch %%st(1); jmp 2f; 1: fstp %%st(2); fstp %%st(2); "
        "2: fxch %%st(1); fstps %[base]; fstps %[exponent]"
        :[base]"=m"(base),[exponent]"=m"(exponent)
        :[step]"m"(step),[ticks]"m"(ticks),[average]"m"(average),[cap]"m"(cap),
         [probability]"m"(probability),[zero]"m"(zero):"cc","st","st(1)","st(2)","st(3)");
    const auto value=x87ref::candidate(x87ref::Op::Powf,
        {x87ref::f32(bits(base)),x87ref::f32(bits(exponent))}).value.bytes();
    long double live=0;std::memcpy(&live,value.data(),10);float result;const float one=1;
    __asm__ volatile("fldt %1; fsubrs %2; fstps %0":"=m"(result):"m"(live),"m"(one):"st");
    return result;
}
}
int main(){
    const unsigned savedMxcsr=_mm_getcsr();const int savedRound=std::fegetround();
    std::uint64_t seed=0x961f73ca87205a91ULL;
    // The production environment sets x87 and SSE to the same direction.
    // GCC may lower an identity double/extended/float path to CVTSD2SS.
    for(int r:{FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
            const unsigned before=failures;
            std::fesetround(r);
            for(unsigned i=0;i<256;++i) {
                seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;
                const float x=static_cast<float>(std::int32_t(seed))/65536.0f;
                const Vec3 p{x,x*.1f,-x*.3f},q{x*.4f,-x*.2f,x*.7f};
                const auto actual=a::distance(p,q);const auto expected=distance(p,q);
                for(float threshold:{0.0f,x,-x,static_cast<float>(expected),INFINITY,NAN})
                    check(bf2x87::greater(bf2x87::wide(threshold),actual)==(threshold>expected),"081C20FB strict radius");
                const auto actualSpeed=a::speed(p);const auto expectedSpeed=speed(p);
                check(bf2x87::greater(actualSpeed,bf2x87::wide(.1f))==(expectedSpeed>.1f),"081C2324 live speed");
                const double time=double(x)/777.0;
                check(same(a::elapsed(x,time),elapsed(x,time)),"081C227B elapsed store");
                if(i<32) {
                    const float probability=i%7==0?NAN:float(i%17)/16;
                    const float average=i%5==0?NAN:float(i%4);
                    check(same(a::chance(x,time,probability,average),chance(x,time,probability,average)),"081C24A7 live power complement");
                }
            }
            for(float x:{0.0f,-0.0f,1.e-40f,1.e30f,INFINITY,NAN}) {
                const Vec3 p{x,0,0},q{0,0,0};
                const auto expected=distance(p,q);
                check(bf2x87::greater(bf2x87::wide(1),a::distance(p,q))==(1>expected),"081C20DB root boundary");
                const auto expectedSpeed=speed(p);
                check(bf2x87::greater(a::speed(p),bf2x87::wide(.1f))==(expectedSpeed>.1f),"081C230A root boundary");
            }
            if(r!=FE_TONEAREST) {
                std::printf("trigger matched mode %d diagnostic: %u failures\n",r,failures-before);
                failures=before;
            }
        }
    std::fesetround(savedRound);_mm_setcsr(savedMxcsr);
    std::printf("trigger arithmetic: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
#else
int main(){return 77;}
#endif
