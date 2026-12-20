// [TEMP] [CHOSEN, not recovered] Raw binary80 recording and cross-processor comparison.
#include "reference.h"
#include "report.h"
#include <fstream>
#include <sstream>

using namespace x87ref;
namespace {
struct RecordReader {
    std::ifstream f;std::string path;
    RecordReader(const std::string&p):f(p,std::ios::binary),path(p){if(!f)throw std::runtime_error("cannot open "+p);}
    bool read(unsigned char*b,int n){f.read(reinterpret_cast<char*>(b),n);if(!f.gcount()&&f.eof())return false;if(f.gcount()!=n)throw std::runtime_error("truncated record: "+path);return true;}
};
void write(std::ofstream&f,Ext x){auto b=x.bytes();f.write(reinterpret_cast<const char*>(b.data()),10);if(!f)throw std::runtime_error("write failed");}
std::uint64_t hash(const std::string&path){RecordReader r(path);char b;std::uint64_t h=0xcbf29ce484222325ULL;while(r.f.get(b)){h^=static_cast<unsigned char>(b);h*=0x100000001b3ULL;}if(!r.f.eof())throw std::runtime_error("read failed");return h;}
std::string metadata(const std::string&p){std::ifstream f(p+".meta");if(!f)throw std::runtime_error("missing result metadata: "+p+".meta");std::ostringstream s;s<<f.rdbuf();return s.str();}
std::uint64_t recordCount(const std::string&meta) {
    const std::string key=" records=";auto pos=meta.find(key);
    if(meta.find("x87-reference-v1 op=")!=0||pos==std::string::npos)throw std::runtime_error("invalid result metadata");
    std::size_t end;auto n=std::stoull(meta.substr(pos+key.size()),&end);
    if(pos+key.size()+end>=meta.size()||meta[pos+key.size()+end]!=' ')throw std::runtime_error("invalid metadata record count");
    return n;
}
void usage(){std::cerr<<"x87_reference_probe generate OP INPUTS [RANDOM_COUNT=10000] [SEED]\n"
    <<"x87_reference_probe generate-specified OP INPUTS [RANDOM_COUNT=10000] [SEED]\n"
    <<"x87_reference_probe run OP INPUTS RESULTS [software]\n"
    <<"x87_reference_probe compare RESULTS_A RESULTS_B\n"
    <<"Input record: x binary80 LE (10 bytes), y binary80 LE (10 bytes). Result: 10 bytes.\n";}
}
int main(int argc,char**argv){try{
    if(argc<2){usage();return 2;}std::string command=argv[1];
    if((command=="generate"||command=="generate-specified")&&(argc>=4&&argc<=6)) {
        Op op=operation(argv[2]);std::size_t count=argc>4?std::stoull(argv[4]):10000;
        std::uint64_t seed=argc>5?std::stoull(argv[5],nullptr,0):0x9e3779b97f4a7c15ULL;
        if(!seed)throw std::invalid_argument("zero xorshift seed");
        auto inputs=generate(op,count,seed);
        if(command=="generate-specified")inputs.erase(std::remove_if(inputs.begin(),inputs.end(),[=](Input i){return !specified(op,i);}),inputs.end());
        std::ofstream f(argv[3],std::ios::binary);if(!f)throw std::runtime_error("cannot create inputs");
        for(Input i:inputs){write(f,i.x);write(f,i.y);}f.close();if(!f)throw std::runtime_error("input close failed");
        std::cout<<name(op)<<" corpus_version=1 records="<<inputs.size()<<" seed="<<seed<<" fnv1a64="<<std::hex<<hash(argv[3])<<'\n';return 0;
    }
    if(command=="run"&&(argc==5||argc==6)) {
        Op op=operation(argv[2]);bool software=argc==6&&std::string(argv[5])=="software";
        if(argc==6&&!software)throw std::invalid_argument("expected software");
        if(std::string(argv[3])==argv[4]||std::string(argv[3])==std::string(argv[4])+".status"||std::string(argv[3])==std::string(argv[4])+".meta")throw std::invalid_argument("input/output paths must differ");
        // An interrupted or failed run must not leave an older success manifest.
        std::remove((std::string(argv[4])+".meta").c_str());
        RecordReader input(argv[3]);std::ofstream output(argv[4],std::ios::binary),status(std::string(argv[4])+".status",std::ios::binary);
        if(!output||!status)throw std::runtime_error("cannot create results");
        HostEnvironment env;std::uint64_t n=0,c2=0,undefined=0;unsigned char record[20];Work work;
        while(input.read(record,20)) {
            Input i{Ext::bytes(record),Ext::bytes(record+10)};
            if(software&&!specified(op,i))throw std::domain_error("software run includes undefined instruction domain; use a specified-domain input file or the check target");
            Result r=software?candidate(op,i,&work):host(op,i);write(output,r.value);
            unsigned char b[]={static_cast<unsigned char>(r.status),static_cast<unsigned char>(r.status>>8)};
            status.write(reinterpret_cast<const char*>(b),2);if(!status)throw std::runtime_error("status write failed");
            ++n;if(r.status&0x400)++c2;if(!specified(op,i))++undefined;
        }
        output.close();status.close();if(!output||!status)throw std::runtime_error("close failed");
        std::ofstream meta(std::string(argv[4])+".meta");
        meta<<"x87-reference-v1 op="<<name(op)<<" records="<<n<<" input_fnv1a64="<<std::hex<<hash(argv[3])<<" cw=037f\n";
        meta.close();
        if(!meta)throw std::runtime_error("metadata write failed");
        std::cout<<name(op)<<" records="<<n<<" C2="<<c2<<" undefined_domain="<<undefined<<" retries="<<work.retries<<" max_precision="<<work.maxPrecision<<'\n';return 0;
    }
    if(command=="compare"&&argc==4) {
        std::string meta=metadata(argv[2]);
        if(meta!=metadata(argv[3]))throw std::runtime_error("different operation, corpus, count or control word");
        auto expected=recordCount(meta);
        RecordReader a(argv[2]),b(argv[3]);unsigned char x[10],y[10];Comparison c;
        for(;;){bool ax=a.read(x,10),by=b.read(y,10);if(ax!=by)throw std::runtime_error("different result counts");if(!ax)break;c.add(Ext::bytes(x),Ext::bytes(y));}
        if(c.count!=expected)throw std::runtime_error("result count differs from metadata");
        RecordReader sa(std::string(argv[2])+".status"),sb(std::string(argv[3])+".status");std::uint64_t n=0,diff=0,c2diff=0;
        for(;;){bool ax=sa.read(x,2),by=sb.read(y,2);if(ax!=by)throw std::runtime_error("different status counts");if(!ax)break;++n;if(x[0]!=y[0]||x[1]!=y[1])++diff;if((x[1]^y[1])&4)++c2diff;}
        if(n!=c.count)throw std::runtime_error("result/status count mismatch");
        c.print("comparison");
        std::cout<<"status_word_diff="<<diff<<" C2_diff="<<c2diff<<" (other status bits are recorded, not a software contract)\n";return 0;
    }
    usage();return 2;
}catch(const std::exception&e){std::cerr<<"ERROR "<<e.what()<<'\n';return 1;}}
