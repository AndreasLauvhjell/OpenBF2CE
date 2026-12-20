// [TEMP] [CHOSEN, not recovered] Host instruction oracle, separate from the integer candidate.
#include "reference.h"
#include <stdexcept>

namespace x87ref {
#if (defined(__i386__) || defined(__x86_64__)) && !defined(_MSC_VER)
bool hasHost(){return true;}
std::uint64_t hostRoundedBits(Ext a,int width) {
    auto b=a.bytes();
    if(width==32){std::uint32_t n;__asm__ volatile("fldt %1; fstps %0":"=m"(n):"m"(b):"st");return n;}
    if(width==64){std::uint64_t n;__asm__ volatile("fldt %1; fstpl %0":"=m"(n):"m"(b):"st");return n;}
    throw std::invalid_argument("expected 32 or 64");
}
HostEnvironment::HostEnvironment(){
    __asm__ volatile("fnstcw %0":"=m"(saved));
    unsigned short cw=0x037f; // masked exceptions, PC=64, nearest/even
    __asm__ volatile("fnclex; fldcw %0"::"m"(cw));
}
HostEnvironment::~HostEnvironment(){__asm__ volatile("fnclex; fldcw %0"::"m"(saved));}
namespace {
Result finished(Ext value) {
    unsigned short sw;__asm__ volatile("fnstsw %0":"=a"(sw));return {value,sw};
}
Result instruction(Op op,Ext x,Ext y=Ext()) {
    auto a=x.bytes(),b=y.bytes();std::array<unsigned char,10> out{};unsigned short sw;
#define UNARY(code) __asm__ volatile("fldt %[a]; " code "; fnstsw %[s]; fstpt %[r]" : [r]"=m"(out),[s]"=a"(sw) : [a]"m"(a) : "st");break
#define BINARY(code) __asm__ volatile("fldt %[b]; fldt %[a]; " code "; fnstsw %[s]; fstpt %[r]" : [r]"=m"(out),[s]"=a"(sw) : [a]"m"(a),[b]"m"(b) : "st","st(1)");break
    switch(op) {
    case Op::Sin:UNARY("fsin");
    case Op::Cos:UNARY("fcos");
    case Op::Sqrt:UNARY("fsqrt");
    case Op::Exp2Minus1:UNARY("f2xm1");
    case Op::Atan2:BINARY("fpatan");
    case Op::Log2Product:BINARY("fyl2x");
    case Op::Log2Plus1Product:BINARY("fyl2xp1");
    case Op::Tan:
        // FPTAN pushes 1 only when reduction succeeds. C2 leaves a single input.
        __asm__ volatile("fldt %[a]; fptan; fnstsw %%ax; testw $0x400,%%ax; jnz 1f; fstp %%st(0); 1: fstpt %[r]"
            :[r]"=m"(out),"=a"(sw):[a]"m"(a):"cc","st","st(1)");break;
    default:throw std::logic_error("not a raw x87 operation");
    }
#undef UNARY
#undef BINARY
    return {Ext::bytes(out.data()),sw};
}
Ext binary(Ext a,Ext b,char op) {
    auto x=a.bytes(),y=b.bytes();std::array<unsigned char,10> r{};
#define ARITH(code) __asm__ volatile("fldt %[a]; fldt %[b]; " code "; fstpt %[r]" :[r]"=m"(r):[a]"m"(x),[b]"m"(y):"st","st(1)");break
    switch(op){case '+':ARITH("faddp");case '-':ARITH("fsubrp");case '*':ARITH("fmulp");case '/':ARITH("fdivrp");default:throw std::logic_error("unknown arithmetic");}
#undef ARITH
    return Ext::bytes(r.data());
}
Ext loadFloat(Ext a) {
    auto b=a.bytes();std::uint32_t f;std::array<unsigned char,10> r{};
    __asm__ volatile("fldt %2; fstps %1; flds %1; fstpt %0":"=m"(r),"=m"(f):"m"(b):"st");return Ext::bytes(r.data());
}
Ext constant(bool decimal) {
    std::array<unsigned char,10> r{};
    if(decimal)__asm__ volatile("fldlg2; fstpt %0":"=m"(r)::"st");
    else __asm__ volatile("fldln2; fstpt %0":"=m"(r)::"st");
    return Ext::bytes(r.data());
}
Ext reducedScalar(Ext x) {
    if(x.zero()||x.nan()||x.inf()||x.top()<63)return x;
    auto a=x.bytes();std::array<unsigned char,10> r{};
    // The scalar continuation uses the rounded FLDPI constant, unlike the raw
    // instruction's internal 66-bit pi. Repeat until FPREM1 clears C2.
    __asm__ volatile("fldpi; fadd %%st(0),%%st(0); fldt %[a]; "
        "1: fprem1; fnstsw %%ax; testw $0x400,%%ax; jnz 1b; fstp %%st(1); fstpt %[r]"
        :[r]"=m"(r):[a]"m"(a):"ax","cc","st","st(1)");
    return Ext::bytes(r.data());
}
Ext exponential(Ext x) {
    if(x.nan())return x.quiet();
    if(x.inf())return x.sign()?Ext():x;
    auto a=x.bytes();std::array<unsigned char,10> r{};
    __asm__ volatile("fldt %[a]; fldl2e; fmulp; fld %%st(0); frndint; fxch; "
        "fsub %%st(1),%%st(0); f2xm1; fld1; faddp; fscale; fstp %%st(1); fstpt %[r]"
        :[r]"=m"(r):[a]"m"(a):"st","st(1)","st(2)");
    return Ext::bytes(r.data());
}
Ext log(Ext x,Ext factor) {
    Ext d=binary(x,integer(1),'-');
    Ext threshold=fromIEEE(0x3fd28f5c28f5c28fULL,64); // .29 binary64
    bool near=!d.nan()&&rank(d.magnitude())<=rank(threshold);
    return instruction(near?Op::Log2Plus1Product:Op::Log2Product,near?d:x,factor).value;
}
bool integral32(Ext a,std::int32_t& n) {
    auto b=a.bytes();std::int32_t v;
    __asm__ volatile("fldt %1; fistpl %0":"=m"(v):"m"(b):"st");
    n=v;return integer(v)==a || (a.zero()&&v==0);
}
Ext power(Ext x,Ext y) {
    // Period glibc's value paths, not its errno wrapper or exception-flag protocol.
    if(y.zero())return integer(1);
    if(y.nan())return x==integer(1)||x.nan()?x.quiet():y.quiet();
    if(x.nan())return x.quiet();
    if(y.inf()) {
        Ext a=x.magnitude();if(a==integer(1))return integer(1);
        return (rank(a)>rank(integer(1)))!=y.sign()?Ext::infinity():Ext();
    }
    std::int32_t n;bool integral=integral32(y,n),odd=integral&&(n&1);
    if(x.zero()||x.inf()) {
        bool inf=x.inf()!=y.sign(),sign=x.sign()&&odd;
        return inf?Ext::infinity(sign):Ext(0,sign?0x8000:0);
    }
    if(integral) {
        std::uint32_t k=n<0?0u-std::uint32_t(n):std::uint32_t(n);
        Ext a=n<0?binary(integer(1),x,'/'):x,r=integer(1);
        do {if(k&1)r=binary(r,a,'*');a=binary(a,a,'*');k>>=1;}while(k);
        return r;
    }
    Ext t=binary(log(x,integer(1)),y,'*');auto a=t.bytes();std::array<unsigned char,10> r{};
    __asm__ volatile("fldt %1; fld %%st(0); frndint; fxch; fsub %%st(1),%%st(0); f2xm1; fld1; faddp; fscale; fstp %%st(1); fstpt %0"
        :"=m"(r):"m"(a):"st","st(1)","st(2)");
    return Ext::bytes(r.data());
}
} // namespace
Result host(Op op,Input in) {
    Ext x=in.x,y=in.y;
    if(op<Op::Acosf)return instruction(op,x,y);
    if(op<=Op::Powf||op==Op::Expf){x=loadFloat(x);y=loadFloat(y);}
    switch(op){
    case Op::Acosf:case Op::Asinf:{
        Ext q=instruction(Op::Sqrt,binary(integer(1),binary(x,x,'*'),'-')).value;
        return op==Op::Acosf?instruction(Op::Atan2,x,q):instruction(Op::Atan2,q,x);
    }
    case Op::Atanf:return instruction(Op::Atan2,integer(1),x);
    case Op::Atan2f:return instruction(Op::Atan2,x,y);
    case Op::Logf:case Op::Log10f:return finished(log(x,constant(op==Op::Log10f)));
    case Op::Powf:return finished(power(x,y));
    case Op::ScalarSin:return instruction(Op::Sin,reducedScalar(x));
    case Op::ScalarCos:return instruction(Op::Cos,reducedScalar(x));
    case Op::ScalarTan:return instruction(Op::Tan,reducedScalar(x));
    case Op::Acos:{
        Ext q=instruction(Op::Sqrt,binary(binary(integer(1),x,'-'),binary(integer(1),x,'+'),'*')).value;
        return instruction(Op::Atan2,x,q);
    }
    case Op::Log:return finished(log(x,constant(false)));
    case Op::Expf:return finished(exponential(x));
    default:throw std::logic_error("unknown composition");
    }
}
#else
bool hasHost(){return false;}
HostEnvironment::HostEnvironment()=default;
HostEnvironment::~HostEnvironment()=default;
Result host(Op,Input){throw std::runtime_error("x87 oracle requires GNU-style x86 inline assembly");}
std::uint64_t hostRoundedBits(Ext,int){throw std::runtime_error("x87 oracle unavailable");}
#endif
} // namespace x87ref
