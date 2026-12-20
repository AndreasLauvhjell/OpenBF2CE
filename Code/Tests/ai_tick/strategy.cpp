// [TEMP] [CHOSEN, not recovered] Production crisp comparisons against x87 flags.
#include "../../BF2/AI/AIDLL/AI/AIStrategic/StrategyCondition.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
using dice::hfe::ai::StrategyCondition;
struct Condition : StrategyCondition {
    Condition():StrategyCondition("fixture",0,Equal,Friendly,Crisp,Carrier) {}
    float compare(float*,float*,int) const override { std::abort(); }
};
__attribute__((noinline)) static float instructions(int operation,float a,float b,float target)
{
    if(operation<0 || operation>8)return 0;
    const bool quotient=operation>=3 && operation<=5;
    if(quotient && b==0)return operation==4 ? 1 : -1;
    unsigned char less,equal,greater,unordered;
    // ELF 0033436E / 00334410: DE F9 and DE E9 consume a,b live.
    // The direct memory forms below produce the identical register operands.
    // 00334379 / 003343D0: FUCOMIP flags feed CMOVE/CMOVP or CMOVB.
#define COMPARE_FLAGS "flds %6; fxch; fucomip %%st(1); fstp %%st; " \
    "setb %0; sete %1; seta %2; setp %3"
    if(quotient) {
        __asm__ volatile("flds %4; fdivs %5; " COMPARE_FLAGS
            :"=qm"(less),"=qm"(equal),"=qm"(greater),"=qm"(unordered)
            :"m"(a),"m"(b),"m"(target):"cc","st","st(1)");
    } else {
        __asm__ volatile("flds %4; fsubs %5; " COMPARE_FLAGS
            :"=qm"(less),"=qm"(equal),"=qm"(greater),"=qm"(unordered)
            :"m"(a),"m"(b),"m"(target):"cc","st","st(1)");
    }
#undef COMPARE_FLAGS
    switch(operation%3) {
    case 0:return equal && !unordered ? 1 : -1;
    case 1:return !less && !unordered ? 1 : -1;
    default:return !greater && !unordered ? 1 : -1;
    }
}
int main()
{
    const int saved=std::fegetround();unsigned checked=0,differences=0;
    const float values[]={.13f,.37f,.91f,1.f,-1.f,0.f,-0.f,0x1p-30f,
        std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()};
    for(int mode:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);unsigned mismatches=0;
        Condition condition;
        for(int operation=0;operation<=9;++operation)
            for(volatile float a:values)for(volatile float b:values) {
                volatile float targets[]={.13f,.37f,.91f,a-b,a/b};
                for(volatile float target:targets) {
                    condition.m_compare=static_cast<StrategyCondition::Compare>(operation);
                    condition.m_targetValue=target;
                    const float expected=instructions(operation,a,b,target);
                    const float actual=condition.internalCompareCrisp(a,b);
                    ++checked;mismatches+=actual!=expected;
                    if(actual!=expected && mode==FE_TONEAREST) {
                        std::fprintf(stderr,"strategy instruction mismatch at ELF 00334379/003343D0: op %d, a %.9g, b %.9g, target %.9g: %.9g != %.9g\n",
                            operation,float(a),float(b),float(target),actual,expected);
                        std::abort();
                    }
                    if(mode==FE_TONEAREST && operation<9) {
                        volatile float rounded=operation>=3 && operation<=5 ? a/b : a-b;
                        if(std::isfinite(rounded) && std::isfinite(target)) {
                            const float old=operation%3==0 ? (rounded==target ? 1:-1) :
                                operation%3==1 ? (rounded<target ? -1:1) : (target<rounded ? -1:1);
                            differences+=old!=expected;
                        }
                    }
                }
            }
        if(mode!=FE_TONEAREST)std::printf("strategy matched rounding mode %d: %u diagnostic mismatches\n",mode,mismatches);
    }
    std::fesetround(saved);
    if(!differences)std::abort();
    std::printf("AI strategy comparisons: %u production checks passed\n",checked);
}
