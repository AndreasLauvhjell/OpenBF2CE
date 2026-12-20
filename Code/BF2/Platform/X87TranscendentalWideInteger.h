// [CHOSEN, not recovered] Four fixed limbs for the Q240 certification step.
#pragma once
#include "X87TranscendentalInteger.h"
#include <algorithm>
namespace bf2x87 { namespace trans_wide_detail {
using trans_detail::bits64;
struct U {
    std::uint64_t lo,hi,upper,top;
    constexpr U(std::uint64_t h=0,std::uint64_t l=0):lo(l),hi(h),upper(0),top(0) {}
    constexpr U(std::uint64_t t,std::uint64_t u,std::uint64_t h,std::uint64_t l):lo(l),hi(h),upper(u),top(t) {}
    explicit operator bool() const { return lo||hi||upper||top; }
    std::uint64_t limb(int i) const { return i==0?lo:i==1?hi:i==2?upper:top; }
    void limb(int i,std::uint64_t v) { if(i==0)lo=v;else if(i==1)hi=v;else if(i==2)upper=v;else top=v; }
};
inline bool operator==(U a,U b) { return a.lo==b.lo&&a.hi==b.hi&&a.upper==b.upper&&a.top==b.top; }
inline bool operator!=(U a,U b) { return !(a==b); }
inline bool operator<(U a,U b) {
    for(int i=3;i>=0;--i)if(a.limb(i)!=b.limb(i))return a.limb(i)<b.limb(i);
    return false;
}
inline bool operator>(U a,U b) { return b<a; }
inline bool operator<=(U a,U b) { return !(b<a); }
inline bool operator>=(U a,U b) { return !(a<b); }
inline U operator+(U a,U b) {
    U r;std::uint64_t carry=0;
    for(int i=0;i<4;++i){auto x=a.limb(i),y=b.limb(i),s=x+y,t=s+carry;r.limb(i,t);carry=(s<x)||(t<s);}
    return r;
}
inline U operator-(U a,U b) {
    U r;std::uint64_t borrow=0;
    for(int i=0;i<4;++i){auto x=a.limb(i),y=b.limb(i),s=x-y,t=s-borrow;r.limb(i,t);borrow=(x<y)||(s<borrow);}
    return r;
}
inline U operator<<(U a,int s) {
    U r;if(s>=256)return r;
    for(int i=3;i>=s/64;--i){auto v=a.limb(i-s/64)<<(s%64);if(s%64&&i>s/64)v|=a.limb(i-s/64-1)>>(64-s%64);r.limb(i,v);}
    return r;
}
inline U operator>>(U a,int s) {
    U r;if(s>=256)return r;
    for(int i=0;i+s/64<4;++i){auto v=a.limb(i+s/64)>>(s%64);if(s%64&&i+s/64+1<4)v|=a.limb(i+s/64+1)<<(64-s%64);r.limb(i,v);}
    return r;
}
inline int bits(U a) { for(int i=3;i>=0;--i)if(a.limb(i))return 64*i+bits64(a.limb(i));return 0; }
inline U product(std::uint64_t a,std::uint64_t b) { auto p=trans_detail::product(a,b);return {p.hi,p.lo}; }
inline U divide(U a,U b,U* remainder=nullptr) {
    if(!b)throw std::logic_error("fixed integer divide by zero");
    U q,r=a;int s=bits(a)-bits(b);
    if(s>=0){U d=b<<s;for(int i=s;i>=0;--i){if(r>=d){r=r-d;q=q+(U(0,1)<<i);}d=d>>1;}}
    if(remainder)*remainder=r;return q;
}
inline U multiplyQ(U a,U b) {
    // Base-2^32 schoolbook product, then truncate at bit 240. Each inner sum fits uint64.
    std::uint32_t p[16]={};
    for(int i=0;i<8;++i){std::uint64_t carry=0,x=std::uint32_t(a.limb(i/2)>>(32*(i%2)));
        for(int j=0;j<8;++j){std::uint64_t y=std::uint32_t(b.limb(j/2)>>(32*(j%2)));
            std::uint64_t v=x*y+p[i+j]+carry;p[i+j]=std::uint32_t(v);carry=v>>32;}
        p[i+8]=std::uint32_t(carry);
    }
    U r;for(int i=0;i<4;++i){int j=7+2*i;r.limb(i,(std::uint64_t(p[j])>>16)|(std::uint64_t(p[j+1])<<16)|(std::uint64_t(p[j+2])<<48));}
    return r;
}
} }
