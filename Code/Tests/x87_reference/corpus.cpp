// [TEMP] [CHOSEN, not recovered] Versioned, integer-only, reproducible input corpus.
#include "reference.h"
#include "interval.h"

namespace x87ref {
const std::vector<Op>& operations(){static const std::vector<Op> v={Op::Sin,Op::Cos,Op::Tan,Op::Atan2,Op::Log2Product,Op::Exp2Minus1,Op::Sqrt,Op::Log2Plus1Product,Op::Acosf,Op::Asinf,Op::Atanf,Op::Atan2f,Op::Logf,Op::Log10f,Op::Powf,Op::ScalarSin,Op::ScalarCos,Op::ScalarTan,Op::Acos,Op::Log,Op::Expf};return v;}
const char* name(Op op){static const char* n[]={"fsin","fcos","fptan","fpatan","fyl2x","f2xm1","fsqrt","fyl2xp1","acosf","asinf","atanf","atan2f","logf","log10f","powf","sin","cos","tan","acos","log","expf"};return n[int(op)];}
Op operation(const std::string&s){for(Op o:operations())if(s==name(o))return o;throw std::invalid_argument("unknown operation: "+s);}
namespace {
struct Random {
    std::uint64_t state;
    std::uint64_t next(){state^=state<<13;state^=state>>7;state^=state<<17;return state;}
    Ext scaled(int power) {std::uint32_t n=std::uint32_t(next());std::int64_t v=(n&0x80000000u)?std::int64_t(n)-0x100000000LL:n;return f32(std::uint32_t(toIEEE(pack(Int(v),power),32)));}
    Ext normal(int low,int span) {std::uint64_t s=next()|0x8000000000000000ULL;int e=low+int(next()%unsigned(span));return Ext(s,std::uint16_t(e+16383)|((next()&1)?0x8000:0));}
};
std::vector<Ext> specials() {
    std::vector<Ext> s;
    for(Ext a:{Ext(),Ext(1,0),Ext(0x7fffffffffffffffULL,0),Ext(0x8000000000000000ULL,1),
        f32(1),f32(0x007fffff),f32(0x00800000),f32(0x7f7fffff),
        integer(1),pack(Int(1),-1),Ext(0x8000000000000001ULL,0x3fff),Ext(0xffffffffffffffffULL,0x3ffe),
        Ext(0xc90fdaa22168c235ULL,0x3fff),Ext(0xc90fdaa22168c235ULL,0x4000),
        pack(Int(1),62),Ext(0xffffffffffffffffULL,0x403d),pack(Int(1),63),
        Ext(0xffffffffffffffffULL,0x7ffe),Ext::infinity(),Ext(0xc000000000001234ULL,0x7fff),
        Ext(0x8000000000001234ULL,0x7fff)}) {s.push_back(a);s.push_back(a.negative());}
    // Unsupported unnormal and pseudo-denormal encodings are measured as encodings too.
    s.push_back(Ext(1,1));s.push_back(Ext(0x8000000000000000ULL,0));
    return s;
}
bool binaryOp(Op op){return op==Op::Atan2||op==Op::Atan2f||op==Op::Log2Product||op==Op::Log2Plus1Product||op==Op::Powf;}
}
std::vector<Input> generate(Op op,std::size_t count,std::uint64_t seed) {
    Random rng{seed+unsigned(op)};std::vector<Input> out;auto special=specials();
    if(binaryOp(op))for(Ext x:special)for(Ext y:special)out.push_back({x,y});
    else for(Ext x:special)out.push_back({x,integer(1)});
    if(op==Op::Atan2)for(std::uint64_t s:{1ULL,3ULL,5ULL,0x7fffffffffffffffULL})
        for(unsigned sign:{0u,0x8000u})out.push_back({integer(2),Ext(s,std::uint16_t(sign))});
    // Every binary32 boundary adjacent to 0, 1 and pi/2 in the compositions.
    for(std::uint32_t b:{0u,1u,0x007fffffu,0x00800000u,0x3f000000u,0x3f800000u,0x3fc90fdbu,0x40490fdbu,0x40c90fdbu,0x7f7fffffu})
        for(int d=-2;d<=2;++d)for(unsigned sign:{0u,0x80000000u}) {
            std::uint32_t v=b+std::uint32_t(d);out.push_back({f32(v|sign),pack(Int(d?d:1),-1)});
        }
    if(op>=Op::ScalarSin&&op<=Op::Log) {
        // Binary64 neighbours: log's near-one branch, acos endpoints, the C2
        // threshold and the largest scalar argument's repeated FPREM1 reduction.
        for(std::uint64_t b:{0x3fe6b851eb851eb8ULL,0x3ff4a3d70a3d70a4ULL,
                0x3ff0000000000000ULL,0x43e0000000000000ULL,0x4630000000000000ULL,
                0x7fefffffffffffffULL})
            for(int d=-2;d<=2;++d)for(unsigned sign:{0u,1u})
                out.push_back({fromIEEE((b+std::uint64_t(d))|(std::uint64_t(sign)<<63),64),integer(1)});
    }
    if(op==Op::Expf) {
        // Overflow, normal/subnormal and underflow transitions of the stored float.
        for(std::uint32_t b:{0x42b17218u,0xc2aeac50u,0xc2cff1b4u})
            for(int d=-2;d<=2;++d)out.push_back({f32(b+std::uint32_t(d)),integer(1)});
    }
    for(std::size_t i=0;i<count;++i) {
        Ext x,y=integer(1);
        switch(op){
        case Op::Sin:case Op::Cos:case Op::Tan:
            // Engine angles plus large reducible angles and deliberately unreducible C2 inputs.
            x=i%4==0?rng.normal(0,64):rng.scaled(-28);break;
        case Op::Atan2:
            if(i%3==0) {
                x=rng.scaled(-31); // acos-form, including rounded sqrt intermediate
                Fixed f(256);Interval a=f.value(x);
                Ext square=f.rounded(f.mul(a,a));
                Ext t=f.rounded(f.number(1)-f.value(square));
                y=candidate(Op::Sqrt,{t,Ext()}).value;
            }else {x=rng.scaled(-16);y=rng.scaled(-16);}
            break;
        case Op::Atan2f:x=rng.scaled(-16);y=rng.scaled(-16);break;
        case Op::Log2Product:
            x=i%3==0?rng.normal(-149,277).magnitude():pack(Int::u64(std::uint32_t(rng.next())|1u),-16);
            y=rng.scaled(-28);break;
        case Op::Log2Plus1Product:x=rng.scaled(-33);y=rng.scaled(-28);break;
        case Op::Exp2Minus1:case Op::Acosf:case Op::Asinf:x=rng.scaled(-31);break;
        case Op::Sqrt:x=rng.normal(-149,277);break;
        case Op::Atanf:x=rng.scaled(-16);break;
        case Op::Logf:case Op::Log10f:x=rng.normal(-149,277).magnitude();break;
        case Op::Powf:x=rng.normal(-2,5).magnitude();y=rng.scaled(-28);break;
        case Op::ScalarSin:case Op::ScalarCos:case Op::ScalarTan:
            x=i%3==0?rng.normal(63,961):rng.scaled(-28);break;
        case Op::Acos:x=rng.scaled(-31);break;
        case Op::Log:x=i%3==0?rng.normal(-1074,2098).magnitude():rng.scaled(-30).magnitude();break;
        case Op::Expf:x=rng.scaled(-24);break;
        }
        out.push_back({x,y});
    }
    // These compositions take scalar C arguments, not arbitrary binary80 inputs.
    // Preserve the existing raw-instruction and float-composition corpora byte for byte.
    if(op>=Op::ScalarSin)for(auto& in:out)
        in.x=fromIEEE(toIEEE(in.x,op==Op::Expf?32:64),op==Op::Expf?32:64);
    return out;
}
} // namespace x87ref
