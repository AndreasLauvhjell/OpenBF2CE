// [TEMP] [CHOSEN, not recovered] Independent ELF instruction cases; no engine services.
#if !defined(_WIN32)
#include "../BF2/Game/Common/PlayerActionArithmetic.h"
#include "../BF2/Game/Objects/ObjectTickArithmetic.h"
#include "../BF2/Math/ProportionalArithmetic.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>
#pragma STDC FENV_ACCESS ON
#if defined(__i386__) || defined(__x86_64__)
#include <xmmintrin.h>
namespace {
namespace object=dice::hfe::world::object_tick_arithmetic;
unsigned checks,failures;
alignas(16) const std::uint32_t absMask[4]={0x7fffffffu,0x7fffffffu,0x7fffffffu,0x7fffffffu};
void check(bool ok,const char* name) {
    ++checks;
    if (!ok && failures++<8) std::fprintf(stderr,"FAIL %s\n",name);
}
bool same(float a,float b) {
    return (std::isnan(a)&&std::isnan(b)) || std::memcmp(&a,&b,sizeof a)==0;
}
std::uint32_t seed=0x53a7219u;
float sample() {
    seed=seed*1664525u+1013904223u;
    // Finite values, with subnormals, large exponents and both signs.
    const std::uint32_t bits=seed&0xfeffffffu;
    float value; std::memcpy(&value,&bits,4); return value;
}
long double quantize(float value) {
    // 08087E86..08087ECE, with the declared SSE conversions between x87 fragments.
    const float hundred=100,maximum=32767,minimum=-32767;
    float narrowed;
    asm volatile("flds %[hundred]; flds %[value]; flds %[maximum]; fxch %%st(1);"
        "fmul %%st(2),%%st; fucomi %%st(1),%%st; jbe 1f; fstp %%st(0); jmp 2f;"
        "1: fstp %%st(1); flds %[minimum]; fucomi %%st(1),%%st;"
        "fcmovbe %%st(1),%%st; fstp %%st(1);"
        "2: fstps %[narrowed]; fstp %%st(0)"
        : [narrowed] "=m"(narrowed)
        : [hundred] "m"(hundred),[value] "m"(value),[maximum] "m"(maximum),[minimum] "m"(minimum)
        : "st","st(1)","st(2)","cc");
    int integerValue;
    asm volatile("cvttss2si %1,%0" : "=r"(integerValue) : "m"(narrowed));
    const int word=static_cast<short>(integerValue);
    float loaded;
    asm volatile("cvtsi2ss %1,%%xmm0; movss %%xmm0,%0" : "=m"(loaded) : "r"(word) : "xmm0");
    long double result;
    asm volatile("flds %1; fdivs %2; fstpt %0" : "=m"(result) : "m"(loaded),"m"(hundred) : "st");
    return result;
}
short encode(float value) {
    const long double quotient=quantize(value);
    const float hundred=100;
    float narrowed; int integerValue;
    // 08087F38..08087F53: the quotient is not narrowed on its return.
    asm volatile("fldt %1; fmuls %2; fstps %0" : "=m"(narrowed) : "m"(quotient),"m"(hundred) : "st");
    asm volatile("cvttss2si %1,%0" : "=r"(integerValue) : "m"(narrowed));
    return static_cast<short>(integerValue);
}
long double capture(float rate,float dt,float previous,float& stored) {
    long double live;
    // 0816EC27..0816EC32: FSTS leaves the tested sum in ST0.
    asm volatile("flds %2; fmuls %3; fadds %4; fsts %0; fstpt %1"
        : "=m"(stored),"=m"(live) : "m"(rate),"m"(dt),"m"(previous) : "st");
    return live;
}
float flag(float counter,float low,float high,float height) {
    float result;
    // 0816F51F..0816F562, including unordered clamp selection.
    asm volatile("flds %[counter]; fldz; fld1; fxch %%st(1); fucomi %%st(2),%%st;"
        "flds %[low]; fsubrs %[high]; ja 1f; fstp %%st(1); fxch %%st(2);"
        "fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; fstp %%st(1); fxch %%st(1); jmp 2f;"
        "1: fstp %%st(2); fstp %%st(2);"
        "2: fmulp %%st,%%st(1); fadds %[low]; fmuls %[height]; fstps %[result]"
        : [result] "=m"(result) : [counter] "m"(counter),[low] "m"(low),[high] "m"(high),[height] "m"(height)
        : "st","st(1)","st(2)","st(3)","cc");
    return result;
}
float deadline(float delay,unsigned int tick) {
    const std::int64_t exact=tick; const float thirty=30;
    float result;
    // 081C0886..081C08A1: FILD qword with a zero high word.
    asm volatile("flds %1; fmuls %2; fildll %3; faddp; fstps %0"
        : "=m"(result) : "m"(delay),"m"(thirty),"m"(exact) : "st","st(1)");
    return result;
}
float phase(int draw) {
    const int remainder=draw%30; const float thirty=30;
    float result;
    asm volatile("fildl %1; fdivs %2; fstps %0" : "=m"(result)
        : "m"(remainder),"m"(thirty) : "st");
    return result;
}
bool expired(unsigned int tick,float bound) {
    const std::int64_t exact=tick; unsigned char result;
    // 081C08A9..081C08BA: current tick stays integer-exact at the comparison.
    asm volatile("flds %1; fildll %2; fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(result) : "m"(bound),"m"(exact) : "st","st(1)","cc");
    return result;
}
float flicker(float random,float amount,float range) {
    float result;
    // 082B0973..082B098A: factor is not a float temporary.
    asm volatile("flds %1; fld1; fsubr %%st,%%st(1); fxch %%st(1); fmuls %2;"
        "faddp; fmuls %3; fstps %0" : "=m"(result) : "m"(random),"m"(amount),"m"(range)
        : "st","st(1)");
    return result;
}
bool look(float x,float y) {
    unsigned char result; const float epsilon=FLT_EPSILON;
    // 0833E945..0833E953: epsilon >= live abs(x)+abs(y); unordered replaces.
    asm volatile("flds %1; fabs; flds %2; fabs; faddp; flds %3;"
        "fucomip %%st(1),%%st; fstp %%st(0); setb %0"
        : "=qm"(result) : "m"(x),"m"(y),"m"(epsilon) : "st","st(1)","cc");
    return result;
}
float scaled(float value,float intensity) {
    float result;
    asm volatile("flds %1; fmuls %2; fstps %0" : "=m"(result)
        : "m"(value),"m"(intensity) : "st");
    return result;
}
void proportional(float target,float rate,int steps,float& value) {
    const float epsilon=0.0000099999997f,snap=0.000099999997f;
    float scratch;
    // 083B7FD2..083B808C, register stack and all non-popping stores retained.
    asm volatile("flds %[value]; flds %[target]; flds %[epsilon]; fxch %%st(1);"
        "fsub %%st(2),%%st; fsts %[scratch]; movss %[scratch],%%xmm1;"
        "andps %[mask],%%xmm1; movss %%xmm1,%[scratch]; flds %[scratch]; fxch %%st(2);"
        "fucomip %%st(2),%%st; fstp %%st(1); jbe 4f; fstp %%st(0); fldz;"
        "4: fldz; fxch %%st(1); fucomi %%st(1),%%st; jbe 2f;"
        "cvtsi2ss %[steps],%%xmm0; movss %%xmm0,%[scratch]; flds %[scratch];"
        "fmul %%st(1),%%st; fmuls %[rate]; fucomi %%st(1),%%st;"
        "fcmovnbe %%st(1),%%st; fstp %%st(1); jmp 3f;"
        "2: fxch %%st(1); fucomi %%st(1),%%st; jbe 5f;"
        "cvtsi2ss %[steps],%%xmm0; movss %%xmm0,%[scratch]; flds %[scratch];"
        "fmul %%st(2),%%st; fmuls %[rate]; fucomi %%st(2),%%st;"
        "fcmovbe %%st(2),%%st; fstp %%st(2); fxch %%st(1);"
        "3: flds %[snap]; fxch %%st(1); faddp %%st,%%st(3); fxch %%st(2);"
        "fsts %[value]; fabs; fxch %%st(2); fucomip %%st(2),%%st;"
        "fstp %%st(1); jbe 6f; fstps %[value]; jmp 7f;"
        "5: fstp %%st(0); fstp %%st(0); 6: fstp %%st(0); 7:"
        : [value] "+m"(value),[scratch] "=&m"(scratch)
        : [target] "m"(target),[rate] "m"(rate),[steps] "r"(steps),
          [epsilon] "m"(epsilon),[snap] "m"(snap),
          [mask] "m"(absMask)
        : "st","st(1)","st(2)","st(3)","xmm0","xmm1","cc");
}
} // namespace
#endif

int main()
{
#if defined(__i386__) || defined(__x86_64__)
    const char* names[]={"axis quantization","capture and flag","target expiry",
        "light flicker","camera spring","proportional control"};
    unsigned failed=0;
    for (unsigned group=0;group<6;++group) {
        std::fflush(nullptr);
        const pid_t child=fork();
        if (child<0) return 2;
        if (!child) {
            for (int rounding : {FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
                const unsigned before=failures;
                // fesetround keeps x87 and SSE matched; nearest gates the check.
                std::fesetround(rounding);
                for (unsigned i=0;i<10000;++i) {
                    float a=sample(),b=sample(),c=sample();
                    if (i<8) {
                        const float edge[]={0.0f,-0.0f,INFINITY,-INFINITY,NAN,FLT_EPSILON,
                            std::nextafter(FLT_EPSILON,0.0f),0x1p-50f};
                        a=edge[i]; b=edge[(i+3)%8]; c=edge[(i+5)%8];
                    }
                    switch (group) {
                    case 0:
                        check(same(bf2x87::store(dice::hfe::action_arithmetic::quantize(a)),
                            static_cast<float>(quantize(a))),"08087E80 complete quantizer");
                        check(dice::hfe::action_arithmetic::encodeQuantized(
                            dice::hfe::action_arithmetic::quantize(a))==encode(a),"08087F38 live caller");
                        break;
                    case 1: {
                        float stored=0,expected=0;
                        const auto live=object::capture(a,b,c,stored);
                        const long double oracle=capture(a,b,c,expected);
                        check(same(stored,expected),"0816EC32 capture store");
                        check(bf2x87::greater(live,bf2x87::wide(1))==(oracle>1)
                            && bf2x87::greater(bf2x87::wide(0),live)==(0>oracle),"0816EC30/42 live branches");
                        check(same(object::flagHeight(a,b,c,.7f),flag(a,b,c,.7f)),"0816F4E0 complete flag expression");
                        break;
                    }
                    case 2: {
                        const unsigned tick=seed;
                        const float bound=deadline(a,tick);
                        check(same(object::targetDeadline(a,tick),bound),"081C089F unsigned deadline");
                        check(object::targetExpired(tick,b)==expired(tick,b),"081C08B6 exact current tick");
                        break;
                    }
                    case 3: {
                        check(same(bf2x87::store(bf2x87::mul(bf2x87::wide(c),object::flickerFactor(a,b))),
                            flicker(a,b,c)),"082B0973 live factor");
                        float first=a,second=b;
                        object::scaleRanges(first,second,c);
                        check(same(first,scaled(a,c))&&same(second,scaled(b,c)),"082B08EF x87 intensity stores");
                        break;
                    }
                    case 4:
                        check(object::hasLook(a,b)==look(a,b),"0833E94F live look compare");
                        break;
                    case 5: {
                        float actual=c,expected=c;
                        const int steps=static_cast<int>(seed);
                        dice::hfe::proportional_arithmetic::step(a,b,steps,actual);
                        proportional(a,b,steps,expected);
                        check(same(actual,expected),"083B7FC0 complete controller");
                        break;
                    }
                    }
                }
                if (group==2) {
                    for (int draw=0;draw<30;++draw)
                        check(same(object::depotPhase(draw),phase(draw)),"081BB4B8 x87 phase division");
                    check(object::targetExpired(16777217u,16777216.0f),"081C08B6 tick above float precision");
                    check(!object::targetExpired(1,NAN),"081C08BA unordered retains target");
                }
                if (group==4)
                    check(object::hasLook(FLT_EPSILON,0x1p-50f),"0833E94F epsilon plus tiny live term");
                if(rounding!=FE_TONEAREST) {
                    std::printf("object tick %s matched mode %d diagnostic: %u failures\n",names[group],rounding,failures-before);
                    failures=before;
                }
            }
            std::printf("object tick %s: %u checks, %u failures\n",names[group],checks,failures);
            std::fflush(nullptr);
            _exit(failures?1:0);
        }
        int status=0;
        if (waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status)) ++failed;
    }
    std::printf("object tick arithmetic: 6 independent groups, %u failures\n",failed);
    return failed?1:0;
#else
    std::puts("object tick arithmetic: x87 instruction host required");
    return 77;
#endif
}
#else
int main() { return 77; }
#endif
