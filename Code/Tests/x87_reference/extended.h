// [TEMP] [CHOSEN, not recovered] Explicit binary80 interchange, independent of host ABI.
#pragma once
#include "integer.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace x87ref {
struct Ext {
    std::uint64_t sig=0;
    std::uint16_t se=0;
    Ext(std::uint64_t s=0,std::uint16_t e=0):sig(s),se(e) {}
    bool sign() const {return (se&0x8000)!=0;}
    int exp() const {return se&0x7fff;}
    bool zero() const {return !sig && !exp();}
    bool inf() const {return exp()==32767 && sig==0x8000000000000000ULL;}
    bool nan() const {return exp()==32767 && !inf();}
    bool valid() const {return !exp() || (sig>>63);}
    int power() const {return (exp()?exp():1)-16383-63;}
    int top() const {return power()+Int::u64(sig).bits()-1;}
    Ext magnitude() const {return Ext(sig,se&0x7fff);}
    Ext negative() const {return Ext(sig,se^0x8000);}
    Ext quiet() const {return nan()?Ext(sig|0xc000000000000000ULL,se):*this;}
    static Ext infinity(bool sign=false) {return Ext(0x8000000000000000ULL,0x7fff|(sign?0x8000:0));}
    static Ext invalid() {return Ext(0xc000000000000000ULL,0xffff);}
    std::array<unsigned char,10> bytes() const {
        std::array<unsigned char,10>b{}; for(int i=0;i<8;++i)b[i]=static_cast<unsigned char>(sig>>(8*i));
        b[8]=static_cast<unsigned char>(se); b[9]=static_cast<unsigned char>(se>>8); return b;
    }
    static Ext bytes(const unsigned char*b) {
        std::uint64_t s=0; for(int i=0;i<8;++i)s|=std::uint64_t(b[i])<<(8*i);
        return Ext(s,std::uint16_t(b[8]|(unsigned(b[9])<<8)));
    }
    std::string hex() const {char b[24]; std::snprintf(b,sizeof b,"%04x%016llx",unsigned(se),(unsigned long long)sig);return b;}
};
inline bool operator==(Ext a,Ext b) {return a.sig==b.sig&&a.se==b.se;}
inline bool operator!=(Ext a,Ext b) {return !(a==b);}
// Round the exact dyadic n*2^power to binary80, nearest/even, gradual underflow.
inline Ext pack(Int n,int power) {
    bool neg=n.neg; n=abs(n); if(n.zero())return Ext();
    int shift=std::max(n.bits()-64,-16445-power);
    Int q=nearest(n,shift); int p=power+shift;
    if(q.bits()>64){q=q>>1;++p;}
    if(q.zero())return Ext(0,neg?0x8000:0);
    int e=p+63+16383;
    if(e>=32767)return Ext::infinity(neg);
    // Subnormals always use the minimum exponent and may have a short significand.
    if(q.bits()<64 && p==-16445)e=0;
    if(e<=0)e=0;
    return Ext(q.low(),std::uint16_t(e|(neg?0x8000:0)));
}
inline Ext integer(std::int64_t n) {return pack(Int(n),0);}
inline Ext fromIEEE(std::uint64_t b,int width) {
    int frac=width==32?23:52, bias=width==32?127:1023, eb=width==32?8:11;
    bool sign=(b>>(width-1))!=0;
    std::uint64_t s=b&((std::uint64_t(1)<<frac)-1), e=(b>>frac)&((1u<<eb)-1);
    if(e==((1u<<eb)-1))return s?Ext((s<<(63-frac))|0x8000000000000000ULL,0x7fff|(sign?0x8000:0)):Ext::infinity(sign);
    if(!e&&!s)return Ext(0,sign?0x8000:0);
    Int n=Int::u64(s|(e?std::uint64_t(1)<<frac:0)); n.neg=sign;
    return pack(n,int(e?e:1)-bias-frac);
}
inline Ext f32(std::uint32_t n){return fromIEEE(n,32);}
// Integer-only direct conversion, with no binary64 intermediate/double rounding.
inline std::uint64_t toIEEE(Ext a,int width) {
    int frac=width==32?23:52, bias=width==32?127:1023, eb=width==32?8:11;
    std::uint64_t sign=std::uint64_t(a.sign())<<(width-1), maxe=(1u<<eb)-1;
    if(a.nan())return sign|(maxe<<frac)|((a.sig>>(63-frac))&((std::uint64_t(1)<<frac)-1))|(std::uint64_t(1)<<(frac-1));
    if(a.inf())return sign|(maxe<<frac);
    if(a.zero())return sign;
    Int n=Int::u64(a.sig); int p=a.power();
    int shift=std::max(n.bits()-frac-1,1-bias-frac-p);
    Int q=nearest(n,shift); p+=shift;
    if(q.bits()>frac+1){q=q>>1;++p;}
    if(q.zero())return sign;
    int e=p+frac+bias;
    if(e>=int(maxe))return sign|(maxe<<frac);
    if(q.bits()<frac+1)e=0;
    return sign|(std::uint64_t(e)<<frac)|(q.low()&((std::uint64_t(1)<<frac)-1));
}
inline Int rank(Ext a) {
    // Adjacent encodings across a binade are one unit apart, including subnormals.
    Int n=(Int(a.exp()?a.exp()-1:0)<<63)+Int::u64(a.sig);
    return a.sign()?-n:n;
}
inline Int distance(Ext a,Ext b) {return abs(rank(a)-rank(b));}
} // namespace x87ref
