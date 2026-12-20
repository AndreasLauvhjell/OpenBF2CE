// [TEMP] [CHOSEN, not recovered] Non-integral power checkpoints and log sensitivity.
#include "reference.h"
#include <fstream>
#include <iostream>

using namespace x87ref;
namespace {
Int significand(Ext x){Int n=Int::u64(x.sig);return x.sign()?-n:n;}
Ext add(Ext a,Ext b) {
    int e=std::min(a.power(),b.power());
    return pack((significand(a)<<(a.power()-e))+(significand(b)<<(b.power()-e)),e);
}
Ext multiply(Ext a,Ext b){return pack(significand(a)*significand(b),a.power()+b.power());}
struct Trace {Ext log,product,integral,fraction,exponential,sum,result;};
Trace trace(Input in,bool software,const Ext* overrideLog=nullptr) {
    auto instruction=[=](Op op,Input i){return software?candidate(op,i).value:host(op,i).value;};
    Ext x=in.x,y=in.y,d=add(x,integer(-1));
    const Ext threshold=fromIEEE(0x3fd28f5c28f5c28fULL,64);
    bool near=rank(d.magnitude())<=rank(threshold);Trace t;
    t.log=overrideLog?*overrideLog:instruction(near?Op::Log2Plus1Product:Op::Log2Product,{near?d:x,integer(1)});
    t.product=multiply(t.log,y);
    if(t.product.nan()||t.product.inf()||t.product.top()>15)throw std::domain_error("power trace needs a finite in-range product");
    t.integral=pack(nearest(significand(t.product),-t.product.power()),0);
    t.fraction=add(t.product,t.integral.negative());
    t.exponential=instruction(Op::Exp2Minus1,{t.fraction,Ext()});
    t.sum=add(t.exponential,integer(1));
    Int scale=nearest(significand(t.integral),-t.integral.power());
    int e=scale.neg?-int(scale.low()):int(scale.low());
    t.result=pack(significand(t.sum),t.sum.power()+e);return t;
}
void print(const char* label,const Trace&t,Ext observed) {
    std::cout<<label<<" log="<<t.log.hex()<<" product="<<t.product.hex()<<" integral="<<t.integral.hex()
        <<" fraction="<<t.fraction.hex()<<" f2xm1="<<t.exponential.hex()<<" plus_one="<<t.sum.hex()
        <<" result="<<t.result.hex()<<" recorded_distance="<<decimal(distance(t.result,observed))<<'\n';
}
Ext adjacent(Ext x,int delta) {
    // All checkpoints here are finite normal values far from zero. Handle
    // binade crossings explicitly, in the numerical direction requested.
    if(x.exp()==0||x.exp()==32767)throw std::domain_error("normal log checkpoint required");
    int magnitudeDelta=x.sign()?-delta:delta;
    if(magnitudeDelta>0) {
        if(x.sig==0xffffffffffffffffULL){x.sig=0x8000000000000000ULL;++x.se;}
        else ++x.sig;
    } else {
        if(x.sig==0x8000000000000000ULL){x.sig=0xffffffffffffffffULL;--x.se;}
        else --x.sig;
    }
    return x;
}
}
int main(int argc,char**argv){try{
    if(argc!=4)throw std::invalid_argument("usage: x87_power_trace INPUTS INDEX RECORDED_RESULTS");
    auto index=std::stoull(argv[2]);unsigned char b[20],r[10];
    std::ifstream input(argv[1],std::ios::binary),recorded(argv[3],std::ios::binary);
    input.seekg(index*20);recorded.seekg(index*10);
    if(!input.read(reinterpret_cast<char*>(b),20)||!recorded.read(reinterpret_cast<char*>(r),10))throw std::runtime_error("missing input/result record");
    Input in{f32(std::uint32_t(toIEEE(Ext::bytes(b),32))),f32(std::uint32_t(toIEEE(Ext::bytes(b+10),32)))};
    if(!hasHost())throw std::runtime_error("host instruction oracle unavailable");
    if(in.x.nan()||in.x.inf()||in.x.zero()||in.x.sign()||in.y.nan()||in.y.inf()||in.y.zero())throw std::domain_error("finite positive base and finite nonzero exponent required");
    Int yi=nearest(significand(in.y),-in.y.power());
    if(pack(yi,0)==in.y)throw std::domain_error("non-integral exponent required");
    HostEnvironment env;Ext observed=Ext::bytes(r);
    Trace c=trace(in,true),h=trace(in,false);
    if(c.result.nan()||c.result.inf()||c.result.zero()||observed.nan()||observed.inf()||observed.zero())
        throw std::domain_error("finite nonzero final checkpoints required");
    if(c.result!=candidate(Op::Powf,in).value||h.result!=host(Op::Powf,in).value)throw std::runtime_error("checkpoint sequence differs from power carrier");
    std::cout<<"x="<<in.x.hex()<<" y="<<in.y.hex()<<" recorded="<<observed.hex()<<'\n';
    print("candidate",c,observed);print("host",h,observed);
    print("host_with_candidate_log",trace(in,false,&c.log),observed);
    print("candidate_with_host_log",trace(in,true,&h.log),observed);
    for(int delta:{-1,1}) {
        Ext n=adjacent(h.log,delta);
        print(delta<0?"host_with_log_predecessor":"host_with_log_successor",trace(in,false,&n),observed);
    }
    return 0;
}catch(const std::exception&e){std::cerr<<"ERROR "<<e.what()<<'\n';return 1;}}
