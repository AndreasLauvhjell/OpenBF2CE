// [TEMP] [CHOSEN, not recovered] Fast/oracle equality, corpus replay and timing.
#include "fast.h"
#include "fast_fixed.h"
#include "report.h"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#if defined(BF2_TEST_ENGINE_TRANSCENDENTAL)
#include "../../BF2/Platform/X87TranscendentalWideInteger.h"
#endif
using namespace x87ref;
namespace {
using Clock=std::chrono::steady_clock;
double ns(Clock::time_point a,Clock::time_point b){return std::chrono::duration<double,std::nano>(b-a).count();}
volatile std::uint64_t sink;
struct Random {
    std::uint64_t state;
    std::uint64_t next(){state^=state<<13;state^=state>>7;state^=state<<17;return state;}
    Ext normal(int low,int span,bool positive=false){auto s=next()|0x8000000000000000ULL;int e=low+int(next()%unsigned(span));return {s,std::uint16_t((e+16383)|(!positive&&(next()&1)?0x8000:0))};}
    Input input(Op op,std::uint64_t i){
        Ext x,y=Ext(0x8000000000000000ULL,0x3fff);
        // Each category has independent full 64-bit significands. The mix
        // covers engine-sized arguments, a wide exponent range, tiny values,
        // exact near-one cancellation and large reducible trigonometric inputs.
        switch(op){
        case Op::Sin:case Op::Cos:case Op::Tan:
            x=i%4==0?normal(-16382,32765):i%4==1?normal(-100,163):normal(-8,12);break;
        case Op::Atan2:case Op::Atan2f:
            x=normal(i%4?-20:-16382,i%4?41:32765);y=normal(i%4?-20:-16382,i%4?41:32765);break;
        case Op::Log2Product:case Op::Logf:case Op::Log10f:
            x=i%4==0?Ext(0x8000000000000000ULL+(next()&0xffff),0x3fff):normal(i%4==1?-16382:-149,i%4==1?32765:277,true);
            y=normal(i%4==1?-16382:-12,i%4==1?32765:25);break;
        case Op::Exp2Minus1:
            x=i%4==0?normal(-16382,16382):normal(-16,16);break;
        case Op::Log2Plus1Product:
            x=i%4==0?normal(-16382,16380):normal(-16,14);y=normal(i%4==1?-16382:-12,i%4==1?32765:25);break;
        case Op::Sqrt:x=normal(i%4?-149:-16382,i%4?277:32765);break;
        case Op::Acosf:case Op::Asinf:x=normal(-16,16);break;
        case Op::Atanf:x=normal(-149,277);break;
        case Op::Powf:x=normal(-2,5,true);y=normal(-6,10);break;
        case Op::ScalarSin:case Op::ScalarCos:case Op::ScalarTan:
            x=fromIEEE(toIEEE(normal(i%3? -8:63,i%3?12:961),64),64);break;
        case Op::Acos:x=fromIEEE(toIEEE(normal(-16,16),64),64);break;
        case Op::Log:x=fromIEEE(toIEEE(normal(-1074,2098,true),64),64);break;
        case Op::Expf:x=f32(std::uint32_t(toIEEE(normal(-8,16),32)));break;
        }return {x,y};
    }
};
void equal(Op op,Input i,Result a,Result b,std::uint64_t index){
    if(a.value!=b.value||((a.status^b.status)&0x400)){
        std::ostringstream s;s<<"operation="<<name(op)<<" index="<<index<<" x="<<i.x.hex()<<" y="<<i.y.hex()
            <<" fast="<<a.value.hex()<<" oracle="<<b.value.hex()<<" status="<<a.status<<"/"<<b.status;
        throw std::runtime_error(s.str());
    }
}
void self(){
    using namespace fast_detail;Random r{0xb36ae71298ca315dULL};
    for(int i=0;i<20000;++i){auto wordA=r.next(),wordB=r.next();U p=productPortable(wordA,wordB);Int q=Int::u64(wordA)*Int::u64(wordB);
        if(p.lo!=q.low()||p.hi!=(q>>64).low())throw std::runtime_error("portable product");
        U u(r.next()&0x3ffffffffffffULL,r.next()),v(r.next()&0x3ffffffffffffULL,r.next());
        Int z=((Int::u64(u.hi)<<64)+Int::u64(u.lo))*((Int::u64(v.hi)<<64)+Int::u64(v.lo));
        U m=multiplyQ(u,v);z=z>>112;
        if(m.lo!=z.low()||m.hi!=(z>>64).low())throw std::runtime_error("Q112 product");
        U rem;U d=divide(u,v+U(0,1),&rem);
        Int un=(Int::u64(u.hi)<<64)+Int::u64(u.lo),vn=(Int::u64(v.hi)<<64)+Int::u64(v.lo)+Int(1);
        if(d.lo!=(un/vn).low()||rem.lo!=(un%vn).low()||rem.hi!=((un%vn)>>64).low())throw std::runtime_error("fixed division");
        Ext x(r.next(),std::uint16_t(r.next()%32767));if(!x.valid())x.se=0;
        if(packU(U(0,x.sig),x.power(),x.sign())!=pack(Int::u64(x.sig),x.power()))throw std::runtime_error("fixed pack");
        if(roundedFloat(x)!=f32(std::uint32_t(toIEEE(x,32))).quiet())throw std::runtime_error("direct binary32 argument conversion");
        int gap=i%130;Ext a(r.next()|0x8000000000000000ULL,std::uint16_t(0x4100|((i&1)?0x8000:0)));
        Ext b(r.next()|0x8000000000000000ULL,std::uint16_t((0x4100-gap)|((i&2)?0x8000:0)));
        if(i%5==0)a.sig=0x8000000000000000ULL;
        Int ai=Int::u64(a.sig),bi=Int::u64(b.sig);ai.neg=a.sign();bi.neg=b.sign();
        if(binary(a,b,'+')!=pack((ai<<gap)+bi,b.power()))throw std::runtime_error("composition addition and binade midpoint");
        if(binary(a,b,'*')!=pack(ai*bi,a.power()+b.power()))throw std::runtime_error("composition multiplication");
        B num{U(r.next()&0x1ffffffffffffULL,r.next()),r.next()&0xffffff};
        B den{U(0x800000000000ULL+(r.next()&0x1ffffffffffffULL),r.next()),r.next()&0xffffff};
        B quotient=div(num,den);
        auto integerOf=[](U a){return (Int::u64(a.hi)<<64)+Int::u64(a.lo);};
        Int nl=integerOf(num.n)-Int::u64(num.error),nh=integerOf(num.n)+Int::u64(num.error);
        Int dl=integerOf(den.n)-Int::u64(den.error),dh=integerOf(den.n)+Int::u64(den.error);
        Int ql=integerOf(quotient.n)-Int::u64(quotient.error),qh=integerOf(quotient.n)+Int::u64(quotient.error);
        if(ql*dh>(nl<<112)||qh*dl<(nh<<112))throw std::runtime_error("reciprocal enclosure");
    }
    bool refused=false;try{rounded(B(unit+U(0,1ULL<<48),1));}catch(const Slow&){refused=true;}
    if(!refused)throw std::runtime_error("ambiguous rounding accepted");
#if defined(BF2_TEST_ENGINE_TRANSCENDENTAL)
    {
        namespace w=bf2x87::trans_wide_detail;
        auto integer=[](w::U n){Int v;for(int j=3;j>=0;--j)v=(v<<64)+Int::u64(n.limb(j));return v;};
        for(unsigned k=0;k<5000;++k){
            w::U a(r.next()&0x1ffffffffffffULL,r.next(),r.next(),r.next());
            w::U b(r.next()&0x1ffffffffffffULL,r.next(),r.next(),r.next());
            Int ai=integer(a),bi=integer(b),expected=(ai*bi)>>240;
            if(integer(w::multiplyQ(a,b))!=expected)throw std::runtime_error("Q240 full product");
            w::U rem,q=w::divide(a,b,&rem);
            if(integer(q)!=ai/bi||integer(rem)!=ai%bi)throw std::runtime_error("Q240 full division");
        }
    }
#endif
    FastWork forced;Input midpoint{Ext(0x8000000000000000ULL,0x4000),Ext(3,0)};
    equal(Op::Atan2,midpoint,fast(Op::Atan2,midpoint,&forced),candidate(Op::Atan2,midpoint),0);
#if defined(BF2_TEST_ENGINE_TRANSCENDENTAL) && !defined(BF2_TEST_X87_FORCE_WIDE)
    if(forced.calls!=1||forced.fallbacks)throw std::runtime_error("exact subnormal atan midpoint");
#else
    if(forced.calls!=1||forced.fallbacks!=1)throw std::runtime_error("oracle fallback counter");
#endif
    // Every class/boundary case in the existing corpus, including both NaN
    // operands, unnormal and pseudo-denormal encodings and subnormal midpoints.
    for(Op op:operations()){auto cases=generate(op,0);FastWork w;
        for(std::size_t i=0;i<cases.size();++i)if(specified(op,cases[i]))equal(op,cases[i],fast(op,cases[i],&w),candidate(op,cases[i]),i);
        std::cout<<name(op)<<" special_cases="<<cases.size()<<" fallbacks="<<w.fallbacks<<'\n'<<std::flush;
    }
    std::cout<<"PASS fixed integers, certified rounding and specified special cases\n";
}
void corpus(Op op,const char*input,const char*oracle,const char*output){
    std::ifstream f(input,std::ios::binary),ref(oracle,std::ios::binary),status(std::string(oracle)+".status",std::ios::binary);
    if(!f||!ref||!status)throw std::runtime_error("cannot open corpus, oracle or status");
    std::ofstream out,sw;if(output){out.open(output,std::ios::binary);sw.open(std::string(output)+".status",std::ios::binary);if(!out||!sw)throw std::runtime_error("cannot create result");}
    unsigned char b[20],v[10],s[2];FastWork w;std::uint64_t n=0;auto start=Clock::now();
    while(f.read(reinterpret_cast<char*>(b),20)){
        if(!ref.read(reinterpret_cast<char*>(v),10)||!status.read(reinterpret_cast<char*>(s),2))throw std::runtime_error("short oracle");
        Input i{Ext::bytes(b),Ext::bytes(b+10)};if(!specified(op,i))throw std::runtime_error("corpus contains unspecified input");
        Result a=fast(op,i,&w);equal(op,i,a,{Ext::bytes(v),unsigned(s[0])|(unsigned(s[1])<<8)},n++);
        if(output){auto bytes=a.value.bytes();out.write(reinterpret_cast<const char*>(bytes.data()),10);char bits[2]={char(a.status),char(a.status>>8)};sw.write(bits,2);}
    }
    if(f.gcount()||!f.eof()||ref.peek()!=EOF||status.peek()!=EOF)throw std::runtime_error("record count/partial input mismatch");
    if(output){std::ifstream meta(std::string(oracle)+".meta",std::ios::binary);std::ofstream target(std::string(output)+".meta",std::ios::binary);if(!meta||!target)throw std::runtime_error("metadata unavailable");target<<meta.rdbuf();if(!out||!sw||!target)throw std::runtime_error("result write failed");}
    std::cout<<name(op)<<" corpus="<<n<<" equality=exact fallbacks="<<w.fallbacks<<" elapsed_s="<<ns(start,Clock::now())/1e9<<"\nPASS corpus\n";
}
void random(Op op,std::uint64_t count,std::uint64_t sample,std::uint64_t seed,const char* prefix){
    if(!count||sample>count||!seed)throw std::invalid_argument("need count>0, sample<=count, seed!=0");
    Random r{seed};FastWork w;std::uint64_t checksum=0;double oracleTime=0,maximum=0;std::vector<double> batches;
    std::ofstream sampled,answers,status;std::uint64_t hash=0xcbf29ce484222325ULL;
    if(prefix){sampled.open(std::string(prefix)+".inputs",std::ios::binary);answers.open(std::string(prefix)+".oracle",std::ios::binary);status.open(std::string(prefix)+".oracle.status",std::ios::binary);if(!sampled||!answers||!status)throw std::runtime_error("sample output unavailable");}
    std::vector<Input> block;block.reserve(4096);std::uint64_t checked=0;
    auto start=Clock::now();
    for(std::uint64_t first=0;first<count;first+=4096){
        std::uint64_t size=std::min<std::uint64_t>(4096,count-first);block.clear();
        for(std::uint64_t j=0;j<size;++j)block.push_back(r.input(op,first+j));
        auto t=Clock::now();
        for(auto i:block){auto a=Clock::now();Result v=fast(op,i,&w);auto b=Clock::now();maximum=std::max(maximum,ns(a,b));checksum^=v.value.sig+v.value.se;}
        batches.push_back(ns(t,Clock::now())/size);
        // Stratified indices spread the slow sample across the whole stream.
        for(std::uint64_t j=0;j<size;++j){auto k=first+j;
            if((k+1)*sample/count==k*sample/count)continue;
            Input i=block[j];Result a=fast(op,i);auto t0=Clock::now();Result b=candidate(op,i);oracleTime+=ns(t0,Clock::now());
            equal(op,i,a,b,k);++checked;
            if(prefix){for(Ext v:{i.x,i.y}){auto bytes=v.bytes();sampled.write(reinterpret_cast<const char*>(bytes.data()),10);for(auto c:bytes)hash=(hash^c)*0x100000001b3ULL;}
                auto bytes=b.value.bytes();answers.write(reinterpret_cast<const char*>(bytes.data()),10);char bits[2]={char(b.status),char(b.status>>8)};status.write(bits,2);}
        }
        if(first/4096%128==0)std::cerr<<name(op)<<" evaluated="<<first+size<<" oracle_checked="<<checked<<"\n"<<std::flush;
    }
    sink=checksum;std::sort(batches.begin(),batches.end());
    if(prefix){std::ofstream meta(std::string(prefix)+".oracle.meta");meta<<"x87-reference-v1 op="<<name(op)<<" records="<<checked<<" input_fnv1a64="<<std::hex<<hash<<" cw=037f\n";
        if(!sampled||!answers||!status||!meta)throw std::runtime_error("sample write failed");}
    std::cout<<std::fixed<<std::setprecision(2)<<name(op)<<" random="<<count<<" seed="<<seed<<" oracle_checked="<<checked
        <<" sample_equality="<<(checked?"exact":"not_compared")<<" fallbacks="<<w.fallbacks<<" fallback_rate="<<std::scientific<<double(w.fallbacks)/count<<std::fixed
        <<" batch_median_ns="<<batches[batches.size()/2]<<" worst_call_ns="<<maximum<<" oracle_s="<<oracleTime/1e9
        <<" elapsed_s="<<ns(start,Clock::now())/1e9<<" checksum="<<checksum<<"\nPASS random\n";
}
void cost(Op op,const char* path){
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("cannot open inputs");
    std::vector<Input> tail;unsigned char b[20];std::uint64_t n=0;double maximum=0;FastWork w;
    while(f.read(reinterpret_cast<char*>(b),20)){
        Input i{Ext::bytes(b),Ext::bytes(b+10)};if(!specified(op,i))throw std::runtime_error("unspecified cost input");
        auto t=Clock::now();Result a=fast(op,i,&w);maximum=std::max(maximum,ns(t,Clock::now()));sink=a.value.sig;
        if(tail.size()<256)tail.push_back(i);else tail[n%256]=i;++n;
    }
    if(f.gcount()||!f.eof())throw std::runtime_error("partial input");
    std::vector<Input> ordinary;
    for(Input i:tail){
        if(!i.x.valid()||!i.y.valid()||i.x.zero()||i.x.nan()||i.x.inf()||i.y.nan()||i.y.inf()||fast_detail::top(i.x)<-100||fast_detail::top(i.x)>=63)continue;
        Ext a=fast(op,i).value;if(!a.zero()&&!a.nan()&&!a.inf())ordinary.push_back(i);
    }
    if(ordinary.empty())throw std::runtime_error("no ordinary finite samples");
    std::vector<double> batches;
    for(int batch=0;batch<7;++batch){std::uint64_t checksum=0;auto t=Clock::now();
        for(int repeat=0;repeat<100;++repeat)for(Input i:ordinary){auto a=fast(op,i);checksum^=a.value.sig+a.value.se;}
        batches.push_back(ns(t,Clock::now())/(100*ordinary.size()));sink=checksum;
    }
    std::sort(batches.begin(),batches.end());
    std::cout<<std::fixed<<std::setprecision(1)<<name(op)<<" ordinary_samples="<<ordinary.size()<<" median_ns="<<batches[3]
        <<" minimum_batch_ns="<<batches.front()<<" maximum_batch_ns="<<batches.back()<<" all_records="<<n
        <<" all_record_fallbacks="<<w.fallbacks<<" worst_call_ns="<<maximum<<"\nPASS cost\n";
}
}
int main(int argc,char**argv){try{
    if(argc==2&&std::string(argv[1])=="self")self();
    else if((argc==5||argc==6)&&std::string(argv[1])=="corpus")corpus(operation(argv[2]),argv[3],argv[4],argc==6?argv[5]:nullptr);
    else if((argc==6||argc==7)&&std::string(argv[1])=="random")random(operation(argv[2]),std::stoull(argv[3]),std::stoull(argv[4]),std::stoull(argv[5],nullptr,0),argc==7?argv[6]:nullptr);
    else if(argc==4&&std::string(argv[1])=="cost")cost(operation(argv[2]),argv[3]);
    else throw std::invalid_argument("usage: x87_fast_check self | corpus OP INPUTS ORACLE [OUTPUT] | random OP COUNT ORACLE_SAMPLE SEED [SAMPLE_PREFIX] | cost OP INPUTS");
    return 0;
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
