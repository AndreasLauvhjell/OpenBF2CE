// [TEMP] [CHOSEN, not recovered] Test-only interface; never included by the engine.
#pragma once
#include "extended.h"
namespace x87ref {
enum class Op { Sin,Cos,Tan,Atan2,Log2Product,Exp2Minus1,Sqrt,Log2Plus1Product,
                Acosf,Asinf,Atanf,Atan2f,Logf,Log10f,Powf,
                ScalarSin,ScalarCos,ScalarTan,Acos,Log,Expf };
struct Input {Ext x,y;}; // fpatan/fyl2x use x in ST0, y in ST1.
struct Result {Ext value; unsigned status=0;}; // host status word (C2 for unreduced trig)
struct Work {unsigned retries=0;int maxPrecision=0;};
const char* name(Op);
Op operation(const std::string&);
const std::vector<Op>& operations();
std::vector<Input> generate(Op,std::size_t randomCount,std::uint64_t seed=0x9e3779b97f4a7c15ULL);
Result candidate(Op,Input,Work* =nullptr);
bool hasHost();
Result host(Op,Input);
std::uint64_t hostRoundedBits(Ext,int width);
struct HostEnvironment {
    unsigned short saved=0;
    HostEnvironment();
    ~HostEnvironment();
};
} // namespace x87ref
