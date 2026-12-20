// [CHOSEN, not recovered] Fixed storage for deterministic transcendental evaluation.
#pragma once
#include <cstdint>
#include <stdexcept>

namespace bf2x87 { namespace trans_detail {
struct U {
    std::uint64_t hi,lo;
    constexpr U(std::uint64_t h=0,std::uint64_t l=0):hi(h),lo(l){}
    explicit operator bool() const {return hi||lo;}
};
inline bool operator==(U a,U b){return a.hi==b.hi&&a.lo==b.lo;}
inline bool operator!=(U a,U b){return !(a==b);}
inline bool operator<(U a,U b){return a.hi<b.hi||(a.hi==b.hi&&a.lo<b.lo);}
inline bool operator>(U a,U b){return b<a;}
inline bool operator<=(U a,U b){return !(b<a);}
inline bool operator>=(U a,U b){return !(a<b);}
inline U operator+(U a,U b){std::uint64_t l=a.lo+b.lo;return {a.hi+b.hi+(l<a.lo),l};}
inline U operator-(U a,U b){return {a.hi-b.hi-(a.lo<b.lo),a.lo-b.lo};}
inline U operator<<(U a,int s){if(!s)return a;if(s>=128)return {};if(s>=64)return {a.lo<<(s-64),0};return {(a.hi<<s)|(a.lo>>(64-s)),a.lo<<s};}
inline U operator>>(U a,int s){if(!s)return a;if(s>=128)return {};if(s>=64)return {0,a.hi>>(s-64)};return {a.hi>>s,(a.lo>>s)|(a.hi<<(64-s))};}
inline int bits64(std::uint64_t a){
#if defined(__GNUC__) || defined(__clang__)
    return a?64-__builtin_clzll(a):0;
#else
    int n=0;while(a){++n;a>>=1;}return n;
#endif
}
inline int bits(U a){return a.hi?64+bits64(a.hi):bits64(a.lo);}
// The fallback is also built and executed on compilers with unsigned __int128.
inline U productPortable(std::uint64_t a,std::uint64_t b){
    std::uint64_t a0=std::uint32_t(a),a1=a>>32,b0=std::uint32_t(b),b1=b>>32;
    std::uint64_t t=a0*b0,w0=std::uint32_t(t),carry=t>>32;
    t=a1*b0+carry;std::uint64_t w1=std::uint32_t(t),w2=t>>32;
    t=a0*b1+w1;return {a1*b1+w2+(t>>32),(t<<32)+w0};
}
inline U product(std::uint64_t a,std::uint64_t b){
#if defined(__SIZEOF_INT128__) && !defined(BF2_X87_PORTABLE)
    unsigned __int128 p=static_cast<unsigned __int128>(a)*b;return {std::uint64_t(p>>64),std::uint64_t(p)};
#else
    return productPortable(a,b);
#endif
}
inline U divide(U a,U b,U* remainder=nullptr){
    if(!b)throw std::logic_error("fixed integer divide by zero");
#if defined(__SIZEOF_INT128__) && !defined(BF2_X87_PORTABLE)
    unsigned __int128 n=(static_cast<unsigned __int128>(a.hi)<<64)|a.lo;
    unsigned __int128 d=(static_cast<unsigned __int128>(b.hi)<<64)|b.lo;
    auto q=n/d;if(remainder){auto r=n%d;*remainder={std::uint64_t(r>>64),std::uint64_t(r)};}
    return {std::uint64_t(q>>64),std::uint64_t(q)};
#else
    // Shift/subtract division avoids compiler intrinsics, including on MSVC.
    U q,r=a;int s=bits(a)-bits(b);if(s>=0){U d=b<<s;for(int i=s;i>=0;--i){
        if(r>=d){r=r-d;q=q+(U(0,1)<<i);}d=d>>1;
    }}if(remainder)*remainder=r;return q;
#endif
}
inline U multiplyQ(U a,U b){
    U p00=product(a.lo,b.lo),p01=product(a.lo,b.hi),p10=product(a.hi,b.lo),p11=product(a.hi,b.hi);
    U middle=U(0,p00.hi)+U(0,p01.lo)+U(0,p10.lo);
    U upper=p11+U(0,p01.hi)+U(0,p10.hi)+U(0,middle.hi);
    return {(upper.hi<<16)|(upper.lo>>48),(upper.lo<<16)|(middle.lo>>48)};
}
} }
