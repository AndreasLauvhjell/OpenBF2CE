// [TEMP] [CHOSEN, not recovered] Scalar instruction oracle for AI arithmetic fixtures.
#pragma once
#include <cfloat>
#include <cmath>
#include <cstring>
#include <limits>
#include <type_traits>

namespace ai_fixture {
// Each operator executes one x87 operation. In particular, multiply by -1
// must remain FMUL: FCHS would flip the sign of an incoming NaN instead.
// Binary80 scratch stores preserve the registers without narrowing them.
class InstructionNumber
{
public:
    InstructionNumber(long double value=0) : m_value(value) {}
    operator long double() const { return m_value; }
private:
    long double m_value;
};
static_assert(std::is_standard_layout<InstructionNumber>::value &&
              sizeof(InstructionNumber)==sizeof(long double),
              "Instruction scratch operands must start with the long double value");

// The fallback spells out x87's quiet-NaN selection for the fixture corpus:
// one NaN propagates; two select the larger significand (positive on a tie).
// Invalid finite/infinite arithmetic produces the negative default quiet NaN.
// Finite fallback precision is the host's long double; full instruction suites
// still require x87. BF2_TEST_PORTABLE_AI_ORACLE exercises this NaN arm on x86.
inline long double instructionNaN(long double a,long double b)
{
    if (!std::isnan(a)) return b;
    if (!std::isnan(b)) return a;
    unsigned char x[sizeof(a)],y[sizeof(b)];
    std::memcpy(x,&a,sizeof(a));std::memcpy(y,&b,sizeof(b));
    const unsigned size=LDBL_MANT_DIG==64 ? 10 : sizeof(a);
    const unsigned short one=1;
    const bool little=*reinterpret_cast<const unsigned char*>(&one)!=0;
    for (unsigned i=0;i<size;++i) {
        const unsigned index=little ? size-1-i : i;
        const unsigned mask=i==0 ? 0x7f : 0xff;
        const unsigned lhs=x[index]&mask,rhs=y[index]&mask;
        if (lhs!=rhs) return lhs>rhs ? a : b;
    }
    return std::signbit(a) ? b : a;
}

#if (defined(__i386__) || defined(__x86_64__)) && !defined(BF2_TEST_PORTABLE_AI_ORACLE)
// Bytes avoid the GNU/LLVM mnemonic disagreement for reversed pop forms:
// DE E9 is ST1-ST0 and DE F9 is ST1/ST0, followed by a pop.
#define BF2_AI_INSTRUCTION_OPERATOR(Op, Bytes) \
inline InstructionNumber operator Op(InstructionNumber a,InstructionNumber b) \
{ \
    const long double x=a,y=b;long double result; \
    __asm__ volatile("fldt %1; fldt %2; .byte " Bytes "; fstpt %0" \
        :"=m"(result):"m"(x),"m"(y):"st","st(1)"); \
    return result; \
}
BF2_AI_INSTRUCTION_OPERATOR(+, "0xde,0xc1")
BF2_AI_INSTRUCTION_OPERATOR(-, "0xde,0xe9")
BF2_AI_INSTRUCTION_OPERATOR(*, "0xde,0xc9")
BF2_AI_INSTRUCTION_OPERATOR(/, "0xde,0xf9")
#else
#define BF2_AI_INSTRUCTION_OPERATOR(Op, Unused) \
inline InstructionNumber operator Op(InstructionNumber a,InstructionNumber b) \
{ \
    const long double x=a,y=b; \
    if (std::isnan(x)||std::isnan(y)) return instructionNaN(x,y); \
    const long double result=x Op y; \
    return std::isnan(result) \
        ? std::copysign(std::numeric_limits<long double>::quiet_NaN(),-1.0L) : result; \
}
BF2_AI_INSTRUCTION_OPERATOR(+, "")
BF2_AI_INSTRUCTION_OPERATOR(-, "")
BF2_AI_INSTRUCTION_OPERATOR(*, "")
BF2_AI_INSTRUCTION_OPERATOR(/, "")
#endif
#undef BF2_AI_INSTRUCTION_OPERATOR

// Mixed operands must enter the instruction oracle before C++ can fold them.
#define BF2_AI_MIXED_OPERATOR(Op) \
template<class T,typename std::enable_if<std::is_arithmetic<T>::value,int>::type=0> \
inline InstructionNumber operator Op(InstructionNumber a,T b) { return a Op InstructionNumber(b); } \
template<class T,typename std::enable_if<std::is_arithmetic<T>::value,int>::type=0> \
inline InstructionNumber operator Op(T a,InstructionNumber b) { return InstructionNumber(a) Op b; }
BF2_AI_MIXED_OPERATOR(+)
BF2_AI_MIXED_OPERATOR(-)
BF2_AI_MIXED_OPERATOR(*)
BF2_AI_MIXED_OPERATOR(/)
#undef BF2_AI_MIXED_OPERATOR
inline InstructionNumber operator-(InstructionNumber value)
{ return -static_cast<long double>(value); }
}
