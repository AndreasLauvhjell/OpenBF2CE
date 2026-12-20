// [TEMP] [CHOSEN, not recovered] Replay recorded instruction/composition values through production helpers.
#include "reference.h"
#include "../../BF2/Platform/X87Compat.h"
#if DEDICATED && !defined(_MSC_VER)
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace x87ref;
namespace {
float scalar(Ext x) { auto bits=std::uint32_t(toIEEE(x,32));float f;std::memcpy(&f,&bits,4);return f; }
std::uint32_t bits(float f) { std::uint32_t b;std::memcpy(&b,&f,4);return b; }
float helper(Op op,Input in,bool stored) {
    const float x=scalar(in.x),y=scalar(in.y);
    using namespace bf2x87;
#define CHECK_HELPER(OP,NAME) case Op::OP:return stored?lib##NAME##Stored(x):store(lib##NAME(x));
    switch(op){
    CHECK_HELPER(Sin,Sinf) CHECK_HELPER(Cos,Cosf) CHECK_HELPER(Tan,Tanf)
    CHECK_HELPER(Acosf,Acosf) CHECK_HELPER(Asinf,Asinf) CHECK_HELPER(Atanf,Atanf)
    CHECK_HELPER(Logf,Logf) CHECK_HELPER(Log10f,Log10f)
    case Op::Atan2f:return stored?libAtan2fStored(y,x):store(libAtan2f(y,x));
    case Op::Powf:return stored?libPowfStored(x,y):store(libPowf(x,y));
    default:throw std::logic_error("unsupported helper");
    }
#undef CHECK_HELPER
}
}
int main(int argc,char**argv){try{
    if(argc!=2)throw std::runtime_error("usage: library_helpers_check CORPUS_DIRECTORY");
    std::uint64_t total=0,excluded=0;
    for(Op op:{Op::Sin,Op::Cos,Op::Tan,Op::Acosf,Op::Asinf,Op::Atanf,Op::Atan2f,Op::Logf,Op::Log10f,Op::Powf}){
        std::string p=std::string(argv[1])+"/"+name(op);
        std::ifstream input(p+".inputs",std::ios::binary),a(p+".intel",std::ios::binary),b(p+".amd",std::ios::binary);
        if(!input||!a||!b)throw std::runtime_error("missing recorded corpus: "+p);
        unsigned char raw[20],aa[10],bb[10];std::uint64_t count=0,skipped=0,index=0;
        while(input.read(reinterpret_cast<char*>(raw),20)){
            if(!a.read(reinterpret_cast<char*>(aa),10)||!b.read(reinterpret_cast<char*>(bb),10))throw std::runtime_error("short processor recording");
            Input in{Ext::bytes(raw),Ext::bytes(raw+10)};Ext av=Ext::bytes(aa),bv=Ext::bytes(bb);++index;
            if(!in.x.valid()||((op==Op::Atan2f||op==Op::Powf)&&!in.y.valid())){++skipped;continue;}
            // The raw instruction recordings also contain binary80 arguments and C2 cases.
            // They are not scalar float-library measurements; those require their own continuation check.
            if(op<Op::Acosf&&(in.x.quiet()!=f32(std::uint32_t(toIEEE(in.x,32))).quiet()||
                (!in.x.zero()&&!in.x.nan()&&!in.x.inf()&&in.x.top()>=63))){++skipped;continue;}
            auto expectedA=std::uint32_t(toIEEE(av,32)),expectedB=std::uint32_t(toIEEE(bv,32));
            if(bits(helper(op,in,false))!=expectedA||bits(helper(op,in,true))!=expectedA||expectedA!=expectedB)
                throw std::runtime_error(std::string(name(op))+" binary32 mismatch at record "+std::to_string(index-1));
            ++count;
        }
        if(input.gcount()||!input.eof()||a.peek()!=EOF||b.peek()!=EOF)throw std::runtime_error("partial/trailing corpus");
        total+=count;excluded+=skipped;
        std::cout<<name(op)<<" helper_records="<<count<<" outside_scalar_domain="<<skipped<<" binary32=equal\n";
    }
    // Independent value identities include the added scalar continuation and exponential entry.
    for(float x:{0.0f,-0.0f})if(bf2x87::libExpfStored(x)!=1)throw std::runtime_error("exp zero identity");
    if(bf2x87::libLogStored(1.0)!=0||bf2x87::libAcosStored(1.0)!=0||bf2x87::libSinStored(0.0)!=0||bf2x87::libCosStored(0.0)!=1)
        throw std::runtime_error("double value identities");
    namespace t=bf2x87::transcendental;
    std::uint64_t state=0x91f338a329881733ULL;
    for(unsigned i=0;i<2000;++i){
        state^=state<<13;state^=state>>7;state^=state<<17;
        const double angle=double(std::int32_t(std::uint32_t(state)))/2147483648.0;
        const double positive=double((state>>32)|1)/65536.0;
        const float exponential=float(angle*128);
        for(Op op:{Op::Acos,Op::Log,Op::Expf}){
            const double input=op==Op::Acos?angle:op==Op::Log?positive:double(exponential);
            Ext x=fromIEEE([&](){std::uint64_t b;std::memcpy(&b,&input,8);return b;}(),64);
            const auto expected=candidate(op,{x,Ext()});t::Work work;
            const auto actual=t::evaluate(static_cast<t::Op>(op),{{x.sig,x.se},{}},&work);
            if(work.uncertified||actual.value.sig!=expected.value.sig||actual.value.se!=expected.value.se)
                throw std::runtime_error("added composition/oracle mismatch");
            if(op==Op::Expf){
                if(bits(bf2x87::libExpfStored(exponential))!=toIEEE(expected.value,32)||
                   bits(bf2x87::store(bf2x87::libExpf(exponential)))!=toIEEE(expected.value,32))throw std::runtime_error("expf wrapper mismatch");
            }else{
                const double stored=op==Op::Acos?bf2x87::libAcosStored(input):bf2x87::libLogStored(input);
                std::uint64_t b;std::memcpy(&b,&stored,8);
                if(b!=toIEEE(expected.value,64))throw std::runtime_error("double wrapper mismatch");
            }
        }
    }
    for(double input:{0x1p63,0x1p100,0x1.fffffffffffffp1023})for(Op op:{Op::ScalarSin,Op::ScalarCos,Op::ScalarTan}){
        auto x=t::fromDouble(input);t::Work work;const auto actual=t::evaluate(static_cast<t::Op>(op),{x,{}},&work);
        const auto expected=candidate(op,{{x.sig,x.se},Ext()});
        if(work.uncertified||actual.value.sig!=expected.value.sig||actual.value.se!=expected.value.se)throw std::runtime_error("FPREM1 continuation/oracle mismatch");
    }
    std::cout<<"PASS 6000 added composition cases and 9 scalar continuation cases against the oracle\n";
    std::cout<<"PASS library helpers: "<<total<<" recorded scalar cases; "<<excluded<<" raw instruction cases outside scalar domain\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
#else
int main(){return 77;}
#endif
