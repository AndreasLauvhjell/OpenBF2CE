// [TEMP] [CHOSEN, not recovered] Finite-input cost of the two public test carriers.
#include "reference.h"
#include "report.h"
#include <chrono>
#include <fstream>
#include <iomanip>

using namespace x87ref;
namespace {
volatile std::uint64_t sink=0;
double measure(Op op,const std::vector<Input>& inputs,bool software,unsigned repeats) {
    std::uint64_t checksum=0;
    auto start=std::chrono::steady_clock::now();
    for(unsigned r=0;r<repeats;++r)for(Input i:inputs) {
        Result out=software?candidate(op,i):host(op,i);
        checksum^=out.value.sig+out.value.se;
    }
    auto stop=std::chrono::steady_clock::now();sink=checksum;
    return std::chrono::duration<double,std::nano>(stop-start).count()/(inputs.size()*repeats);
}
}
int main(int argc,char**argv){try{
    if(argc!=3)throw std::invalid_argument("usage: x87_candidate_cost OP INPUTS");
    if(!hasHost())throw std::runtime_error("host instruction oracle unavailable");
    Op op=operation(argv[1]);std::ifstream f(argv[2],std::ios::binary);
    if(!f)throw std::runtime_error("cannot open input corpus");
    std::vector<Input> tail;unsigned char b[20];std::size_t records=0;
    while(f.read(reinterpret_cast<char*>(b),20)) {
        Input i{Ext::bytes(b),Ext::bytes(b+10)};
        if(tail.size()<256)tail.push_back(i);else tail[records%256]=i;
        ++records;
    }
    if(f.gcount()||!f.eof())throw std::runtime_error("partial input record or read failure");
    HostEnvironment env;std::vector<Input> inputs;
    // Use only the tail of the supplied corpus; the versioned generators put
    // random inputs there. Warm caches and exclude special/domain/underflow paths.
    for(Input i:tail) {
        if(!specified(op,i)||!i.x.valid()||!i.y.valid()||i.x.nan()||i.x.inf()||i.x.zero()||
           i.x.top() < -100||i.x.top()>=63||i.y.nan()||i.y.inf())continue;
        Ext a=candidate(op,i).value,b=host(op,i).value;
        if(a.nan()||a.inf()||a.zero()||b.nan()||b.inf()||b.zero())continue;
        inputs.push_back(i);
    }
    if(inputs.empty())throw std::runtime_error("no ordinary finite samples");
    std::vector<double> software,hardware;
    for(int sample=0;sample<5;++sample) {
        // Interleave the carriers. Each uses the same inputs, with enough
        // hardware repetitions to avoid a timer-resolution dominated result.
        hardware.push_back(measure(op,inputs,false,100));
        software.push_back(measure(op,inputs,true,1));
    }
    std::sort(software.begin(),software.end());std::sort(hardware.begin(),hardware.end());
    std::cout<<name(op)<<std::fixed<<std::setprecision(1)<<" samples="<<inputs.size()
        <<" candidate_ns="<<software[2]<<" host_carrier_ns="<<hardware[2]
        <<" candidate_min_ns="<<software.front()<<" candidate_max_ns="<<software.back()
        <<" host_min_ns="<<hardware.front()<<" host_max_ns="<<hardware.back()
        <<" (median of five; complete public carriers, including input/output conversion)\n";
    return 0;
}catch(const std::exception&e){std::cerr<<"ERROR "<<e.what()<<'\n';return 1;}}
