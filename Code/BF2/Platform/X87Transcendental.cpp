// [CHOSEN, not recovered] Fixed Q112/Q240 value policy; never links the test oracle.
#include "X87Transcendental.h"
#include "X87TranscendentalInteger.h"
#include "X87TranscendentalWideInteger.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cstdio>
#include <stdexcept>

namespace bf2x87 { namespace trans_detail {
using namespace transcendental;
constexpr int precision=112,storageBits=128,reciprocalSteps=5,seriesTerms=9,expTerms=12,trigTerms=5;
static constexpr U unit(0x1000000000000ULL,0);
#include "X87TranscendentalFixed.inc"
} }
#include "X87TranscendentalTables.h"
namespace bf2x87 { namespace trans_detail {
#include "X87TranscendentalKernel.inc"
} }
namespace bf2x87 { namespace trans_wide_detail {
using namespace transcendental;
constexpr int precision=240,storageBits=256,reciprocalSteps=6,seriesTerms=17,expTerms=24,trigTerms=11;
static constexpr U unit(0x1000000000000ULL,0,0,0);
#include "X87TranscendentalFixed.inc"
} }
#include "X87TranscendentalWideTables.h"
namespace bf2x87 { namespace trans_wide_detail {
#include "X87TranscendentalKernel.inc"
} }
namespace bf2x87 { namespace transcendental {
namespace {
const char* operationName(Op op)
{
    static const char* const names[] = {"sin", "cos", "tan", "atan2", "fyl2x", "f2xm1",
        "sqrt", "fyl2xp1", "acosf", "asinf", "atanf", "atan2f", "logf", "log10f",
        "powf", "scalar-sin", "scalar-cos", "scalar-tan", "acos", "log", "expf"};
    const unsigned index = static_cast<unsigned>(op);
    return index < sizeof(names) / sizeof(*names) ? names[index] : "unknown";
}
// [CHOSEN, not recovered] Process-wide occurrence count of diagnosed fallbacks.
// Lock-free; the evaluation itself keeps no shared state.
std::atomic<std::uint64_t> fallbackOccurrences{0};
Result domainFallback(Op op, Input input, Work* work, const char* reason)
{
    if (work) ++work->uncertified;
    const std::uint64_t occurrence = ++fallbackOccurrences;
    if (domainFallbackReported(occurrence)) {
        std::fprintf(stderr,
            "[FRONTIER] bf2x87::transcendental::evaluate %s x=%04x:%016llx y=%04x:%016llx: %s; domain fallback %llu\n",
            operationName(op), unsigned(input.x.se), static_cast<unsigned long long>(input.x.sig),
            unsigned(input.y.se), static_cast<unsigned long long>(input.y.sig), reason,
            static_cast<unsigned long long>(occurrence));
        std::fflush(stderr);
    }
    // [CHOSEN, not recovered] An unsupported F2XM1 argument selects the value
    // at the nearest supported endpoint. Other domain failures have no computed
    // centre or defined real value: retain a visible invalid result and counter.
    if (op == Op::Exp2Minus1 && !input.x.nan())
        return {input.x.sign() ? Ext(0x8000000000000000ULL, 0xbffe)
                              : Ext(0x8000000000000000ULL, 0x3fff), 0};
    return {Ext::invalid(), 0};
}
}
bool domainFallbackReported(std::uint64_t occurrence)
{
    // The first eight occurrences, then every power of two: a failing argument
    // inside a per-tick path cannot flood a running server's log.
    return occurrence != 0 && (occurrence <= 8 || (occurrence & (occurrence - 1)) == 0);
}
std::uint64_t domainFallbacks() { return fallbackOccurrences.load(); }
Result evaluate(Op op,Input input,Work* work) {
    if(work)++work->calls;
    try {
#if defined(BF2_TEST_X87_FORCE_WIDE)
        throw trans_detail::Slow();
#else
        return trans_detail::evaluate(op,input);
#endif
    }
    catch(const trans_detail::Slow&) {
        if(work)++work->wider;
        try { return trans_wide_detail::evaluate(op,input); }
        catch(const trans_wide_detail::Slow& unresolved) {
            // A remaining rounding ambiguity deterministically rounds the Q240 center.
            if(unresolved.rounding) {
                if(work)++work->uncertified;
                return {unresolved.approximation,0};
            }
            return domainFallback(op,input,work,"Q240 kernel bound");
        }
        catch(const std::domain_error& error) { return domainFallback(op,input,work,error.what()); }
        catch(const std::logic_error& error) { return domainFallback(op,input,work,error.what()); }
    }
    catch(const std::domain_error& error) { return domainFallback(op,input,work,error.what()); }
    catch(const std::logic_error& error) { return domainFallback(op,input,work,error.what()); }
}
namespace {
Ext fromBits(std::uint64_t b,int width) {
    using namespace trans_detail;
    int frac=width==32?23:52,bias=width==32?127:1023,eb=width==32?8:11;
    bool sign=(b>>(width-1))!=0;
    std::uint64_t s=b&((std::uint64_t(1)<<frac)-1),e=(b>>frac)&((1u<<eb)-1);
    if(e==((1u<<eb)-1))return s?Ext((s<<(63-frac))|0x8000000000000000ULL,0x7fff|(sign?0x8000:0)):Ext::infinity(sign);
    return packU(U(0,s|(e?std::uint64_t(1)<<frac:0)),int(e?e:1)-bias-frac,sign);
}
std::uint64_t toBits(Ext a,int width) {
    using namespace trans_detail;
    int frac=width==32?23:52,bias=width==32?127:1023,eb=width==32?8:11;
    std::uint64_t sign=std::uint64_t(a.sign())<<(width-1),maxe=(1u<<eb)-1;
    if(a.nan())return sign|(maxe<<frac)|((a.sig>>(63-frac))&((std::uint64_t(1)<<frac)-1))|(std::uint64_t(1)<<(frac-1));
    if(a.inf())return sign|(maxe<<frac);if(a.zero())return sign;
    int p=a.power(),s=std::max(bits64(a.sig)-frac-1,1-bias-frac-p);
    U n(0,a.sig),q;
    if(s<=0)q=n<<(-s);
    else {q=n>>s;if(s<=128){U rem=n-(q<<s),half=U(0,1)<<(s-1);if(rem>half||(rem==half&&(q.lo&1)))q=q+U(0,1);}}
    p+=s;if(bits(q)>frac+1){q=q>>1;++p;}
    if(!q)return sign;int e=p+frac+bias;
    if(e>=int(maxe))return sign|(maxe<<frac);if(bits(q)<frac+1)e=0;
    return sign|(std::uint64_t(e)<<frac)|(q.lo&((std::uint64_t(1)<<frac)-1));
}
}
Ext fromFloat(float a) { std::uint32_t b;std::memcpy(&b,&a,4);return fromBits(b,32); }
Ext fromDouble(double a) { std::uint64_t b;std::memcpy(&b,&a,8);return fromBits(b,64); }
float toFloat(Ext a) { auto b=std::uint32_t(toBits(a,32));float v;std::memcpy(&v,&b,4);return v; }
double toDouble(Ext a) { auto b=toBits(a,64);double v;std::memcpy(&v,&b,8);return v; }
} }
