// [TEMP] [CHOSEN, not recovered] Self checks plus descriptive hardware comparisons.
#include "reference.h"
#include "interval.h"
#include "report.h"
#include <iostream>

using namespace x87ref;
namespace {
unsigned tests=0;
void require(bool ok,const char*why){++tests;if(!ok)throw std::runtime_error(std::string("self check failed: ")+why);}
void selfCheck() {
    std::uint64_t state=0x9e3779b97f4a7c15ULL;
    for(int i=0;i<2000;++i){
        state^=state<<13;state^=state>>7;state^=state<<17;
        std::uint64_t a=state>>1,b=(state>>32)+1;
        Int x=Int::u64(a),y=Int::u64(b);
        require((x/y).low()==a/b&&(x%y).low()==a%b,"integer division");
        require((x+y)-y==x,"integer addition");
        require((x*y)/y==x,"wide product and division");
        require(floorDiv(-x,y)*y<=-x&&ceilDiv(-x,y)*y>=-x,"directed division");
        Int square=x*x;require(isqrt(square)==x&&isqrt(square+x)==x,"integer square root");
        require(((x<<97)>>97)==x,"limb shifts");
        std::uint32_t v=std::uint32_t(state);
        Ext f=f32(v);require(toIEEE(f,32)==(f.nan()?(v|0x00400000u):v),"binary32 round trip");
        Ext d=fromIEEE(state,64);require(toIEEE(d,64)==(d.nan()?(state|0x0008000000000000ULL):state),"binary64 round trip");
        if(hasHost()) {
            Ext wide(state|0x8000000000000000ULL,std::uint16_t((state>>32)%32767)|std::uint16_t(state&0x8000));
            require(toIEEE(wide,32)==hostRoundedBits(wide,32),"binary32 hardware store");
            require(toIEEE(wide,64)==hostRoundedBits(wide,64),"binary64 hardware store");
        }
    }
    require(nearest(Int(5),1)==Int(2)&&nearest(Int(7),1)==Int(4)&&nearest(Int(-7),1)==Int(-4),"ties even");
    require(pack(Int(1),-16446)==Ext()&&pack(Int(3),-16446)==Ext(2,0),"subnormal tie");
    require(toIEEE(Ext(0x8000008000000000ULL,0x3fff),32)==0x3f800000,"binary32 halfway");
    require(toIEEE(Ext(0x8000018000000000ULL,0x3fff),32)==0x3f800002,"binary32 odd halfway");
    require(distance(Ext(0xffffffffffffffffULL,0x3fff),Ext(0x8000000000000000ULL,0x4000))==Int(1),"binade ULP distance");
    require(distance(Ext(0x7fffffffffffffffULL,0),Ext(0x8000000000000000ULL,1))==Int(1),"subnormal ULP distance");
    Work w;
    require(candidate(Op::Sin,{Ext(0,0x8000),Ext()},&w).value==Ext(0,0x8000),"sin -0");
    require(candidate(Op::Cos,{Ext(),Ext()},&w).value==integer(1),"cos zero");
    Ext qnan(0xc000000000001234ULL,0x7fff),snan(0x8000000000001234ULL,0x7fff);
    require(candidate(Op::Atan2,{qnan.negative(),qnan}).value==qnan,"equal NaN payload positive tie");
    require(candidate(Op::Log2Product,{qnan.negative(),snan}).value==qnan.negative(),"quiet NaN before signaling");
    require(candidate(Op::Log2Plus1Product,{snan.negative(),qnan}).value==qnan,"second quiet NaN selected");
    require(candidate(Op::Atan2,{snan.negative(),snan}).value==qnan,"signaling NaN tie quieted");
    require(candidate(Op::Sqrt,{integer(4),Ext()},&w).value==integer(2),"exact root");
    require(candidate(Op::Atan2,{integer(-1),Ext()},&w).value==Ext(0xc90fdaa22168c235ULL,0x4000),"pi rounding");
    require(candidate(Op::Atan2,{integer(1),integer(1)},&w).value==Ext(0xc90fdaa22168c235ULL,0x3ffe),"pi/4 rounding");
    require(candidate(Op::Atan2,{integer(2),Ext(1,0)},&w).value==Ext(),"tiny atan lower-even underflow midpoint");
    require(candidate(Op::Atan2,{integer(2),Ext(3,0)},&w).value==Ext(1,0),"tiny atan upper-even underflow midpoint");
    require(candidate(Op::Atan2,{integer(2),Ext(1,0x8000)},&w).value==Ext(0,0x8000),"tiny atan negative zero midpoint");
    require(candidate(Op::Atan2,{integer(2),Ext(3,0x8000)},&w).value==Ext(1,0x8000),"tiny atan negative midpoint");
    require(candidate(Op::Log2Product,{integer(2),integer(3)},&w).value==integer(3),"log2 power of two");
    Ext midpoint(0xaaaaaaaaaaaaaaabULL,0x3fff);
    require(candidate(Op::Log2Product,{integer(8),midpoint},&w).value==pack(Int::u64(midpoint.sig)*Int(3),midpoint.power()),"exact log2 product midpoint");
    require(candidate(Op::Exp2Minus1,{integer(-1),Ext()},&w).value==pack(Int(-1),-1),"exp2m1 endpoint");
    require(candidate(Op::Powf,{integer(2),integer(3)},&w).value==integer(8),"pow integral branch");
    // Force a midpoint-straddling enclosure through the Ziv retry path. This
    // checks that increasing precision, rather than a midpoint guess, is used.
    bool retry=false;try{Fixed f(192);f.rounded({(Int(1)<<192)+(Int(1)<<128)-Int(1),(Int(1)<<192)+(Int(1)<<128)+Int(1)});}catch(const Retry&){retry=true;}
    require(retry,"ambiguous interval refuses rounding");
    Fixed f(192);Interval pi=f.pi();require(f.rounded(pi)==Ext(0xc90fdaa22168c235ULL,0x4000),"Machin pi enclosure");
    require(f.rounded(f.value(Ext(0xc90fdaa22168c235ULL,0x4000))-f.reductionPi())==pack(Int(1),-64),
        "66-bit pi residual at rounded pi");
    // These residuals identify the two bits below the FLDPI significand.
    // The cubic correction is too small to change any binary80 result here.
    for(int d=-1;d<=1;++d) {
        Ext p(0xc90fdaa22168c235ULL+d,0x4000),h(p.sig,0x3fff);
        require(candidate(Op::Sin,{p,Ext()}).value==pack(Int(-1-4*d),-64),"sine pi neighbours");
        require(candidate(Op::Cos,{h,Ext()}).value==pack(Int(-1-4*d),-65),"cosine half-pi neighbours");
        require(candidate(Op::Tan,{p,Ext()}).value==pack(Int(1+4*d),-64),"tangent pi neighbours");
    }
    for(Op op:{Op::Sin,Op::Cos,Op::Tan})for(bool sign:{false,true}) {
        Ext x(0x8000000000000000ULL,std::uint16_t(0x403e|(sign?0x8000:0)));
        Result r=candidate(op,{x,Ext()});
        require(r.value==x&&r.status==0x400,"unreduced input and C2 at 2^63");
    }
    require(f.rounded(f.ln2())==Ext(0xb17217f7d1cf79acULL,0x3ffe),"ln2 enclosure");
    // Independent direct-instruction checks protect the hardware carrier's
    // operand ordering and FPTAN's extra stack result.
    if(hasHost()) {
        require(host(Op::Acosf,{integer(1),Ext()}).value.zero(),"host acos operand order");
        require(host(Op::Sqrt,{integer(4),Ext()}).value==integer(2),"host root");
        require(host(Op::Log2Product,{integer(2),integer(3)}).value==integer(3),"host fyl2x operand order");
        for(int i=0;i<32;++i)require(host(Op::Tan,{Ext(),Ext()}).value.zero(),"FPTAN stack balance");
    }
    std::cout<<"self_checks="<<tests<<" failures=0\n";
}
}
int main(int argc,char**argv){try{
    if(argc>3)throw std::invalid_argument("usage: x87_candidate_check [RANDOM_COUNT=1000] [SEED]");
    std::size_t count=argc>1?std::stoull(argv[1]):1000;
    std::uint64_t seed=argc>2?std::stoull(argv[2],nullptr,0):0x9e3779b97f4a7c15ULL;
    if(!seed)throw std::invalid_argument("seed must be nonzero");
    HostEnvironment env;selfCheck();
    for(Op op:operations()) {
        Comparison all,ordinary,large,random,engine;Work work;std::uint64_t excluded=0,c2=0;unsigned samples=0;
        auto corpus=generate(op,count,seed);
        for(std::size_t j=0;j<corpus.size();++j) {
            Input in=corpus[j];if(!specified(op,in)){++excluded;continue;}
            Result a;
            try{a=candidate(op,in,&work);}catch(const std::exception&e){std::cerr<<"operation="<<name(op)<<" index="<<j<<" x="<<in.x.hex()<<" y="<<in.y.hex()<<'\n';throw;}
            if(!hasHost())continue;
            Result b=host(op,in);all.add(a.value,b.value);
            bool largeAngle=(op==Op::Sin||op==Op::Cos||op==Op::Tan)&&!in.x.nan()&&!in.x.inf()&&!in.x.zero()&&in.x.top()>=3;
            if(largeAngle)large.add(a.value,b.value);else ordinary.add(a.value,b.value);
            if(j>=corpus.size()-count){random.add(a.value,b.value);if(!largeAngle)engine.add(a.value,b.value);}
            if((a.status^b.status)&0x400)++c2;
            if(toIEEE(a.value,32)!=toIEEE(b.value,32)&&!a.value.nan()&&!b.value.nan()&&samples++<2)
                std::cout<<name(op)<<" binary32_example index="<<j<<" x="<<in.x.hex()<<" y="<<in.y.hex()<<" software="<<a.value.hex()<<" host="<<b.value.hex()<<'\n';
        }
        all.print(name(op));if(large.count){ordinary.print(std::string(name(op))+" small_or_special");large.print(std::string(name(op))+" large_angle");}
        if(random.count)random.print(std::string(name(op))+" generated_random");
        if(large.count&&engine.count)engine.print(std::string(name(op))+" random_small_angle");
        std::cout<<"  generated="<<corpus.size()<<" undefined_domain_excluded="<<excluded<<" C2_diff="<<c2<<" retries="<<work.retries<<" max_precision="<<work.maxPrecision;
        if(!hasHost())std::cout<<" host_comparison=unavailable (software evaluation only)";
        std::cout<<'\n';
    }
    std::cout<<"PASS: integer self checks and specified-domain candidate evaluation; hardware differences are measurements\n";return 0;
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
