// [TEMP] [CHOSEN, not recovered] Outward-rounded fixed-point intervals.
#pragma once
#include "extended.h"
#include <map>

namespace x87ref {
struct Retry : std::exception {};
struct Interval {Int lo,hi; Interval(Int a=0):lo(a),hi(a){} Interval(Int a,Int b):lo(a),hi(b){} };
inline Interval operator+(const Interval&a,const Interval&b){return {a.lo+b.lo,a.hi+b.hi};}
inline Interval operator-(const Interval&a){return {-a.hi,-a.lo};}
inline Interval operator-(const Interval&a,const Interval&b){return a+(-b);}
inline Int radius(const Interval&a){return std::max(abs(a.lo),abs(a.hi));}
struct Fixed {
    int p;
    Int unit;
    explicit Fixed(int bits):p(bits),unit(Int(1)<<bits){}
    Interval number(std::int64_t n) const {return Interval(Int(n)<<p);}
    Interval dyadic(Int n,int e) const {
        e+=p; if(e>=0)return Interval(n<<e);
        Int d=Int(1)<<(-e); return {floorDiv(n,d),ceilDiv(n,d)};
    }
    Interval value(Ext a) const {Int n=Int::u64(a.sig);n.neg=a.sign()&&!n.zero();return dyadic(n,a.power());}
    Interval mul(const Interval&a,const Interval&b) const {
        Int v[]={a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi};
        return {floorDiv(*std::min_element(v,v+4),unit),ceilDiv(*std::max_element(v,v+4),unit)};
    }
    Interval div(const Interval&a,const Interval&b) const {
        if(b.lo<=Int(0)&&b.hi>=Int(0))throw Retry();
        Int l[]={floorDiv(a.lo<<p,b.lo),floorDiv(a.lo<<p,b.hi),floorDiv(a.hi<<p,b.lo),floorDiv(a.hi<<p,b.hi)};
        Int h[]={ceilDiv(a.lo<<p,b.lo),ceilDiv(a.lo<<p,b.hi),ceilDiv(a.hi<<p,b.lo),ceilDiv(a.hi<<p,b.hi)};
        return {*std::min_element(l,l+4),*std::max_element(h,h+4)};
    }
    Interval smallDiv(const Interval&a,int n) const {return {floorDiv(a.lo,Int(n)),ceilDiv(a.hi,Int(n))};}
    Interval scale(const Interval&a,int n) const {return n>=0?Interval(a.lo*Int(n),a.hi*Int(n)):-scale(a,-n);}
    Interval root(const Interval&a) const {
        if(a.lo.neg)throw Retry();
        Int l=isqrt(a.lo<<p),h=isqrt(a.hi<<p); if(h*h!=(a.hi<<p))h=h+Int(1); return {l,h};
    }
    Ext rounded(const Interval&a,int scale=0) const {
        Ext l=pack(a.lo,scale-p),h=pack(a.hi,scale-p);
        if(l!=h)throw Retry(); return l;
    }
    // atan z for |z| <= 1/2, alternating series. The omitted tail has magnitude
    // <= |z|^(2N+1)/(2N+1); using the interval term also bounds arithmetic error.
    Interval atanSmall(const Interval&z) const {
        Interval zz=mul(z,z),term=z,sum=z;
        for(int k=1;k<4*p+64;++k) {
            term=-mul(term,zz); Interval t=smallDiv(term,2*k+1);sum=sum+t;
            if(radius(t)<=Int(2)) {Int tail=radius(t);return {sum.lo-tail,sum.hi+tail};}
        }
        throw Retry();
    }
    Interval pi() const {
        static std::map<int,Interval> cache;
        auto it=cache.find(p); if(it!=cache.end())return it->second;
        Interval v=scale(atanSmall(div(number(1),number(5))),16)-scale(atanSmall(div(number(1),number(239))),4);
        cache[p]=v;return v;
    }
    // Exact dyadic reduction constant, with 66 significant bits. Keep the
    // mathematical pi enclosure above for FPATAN and its quadrant constants.
    Interval reductionPi() const {
        return dyadic((Int::u64(0xc90fdaa22168c234ULL)<<2)+Int(3),-64);
    }
    Interval atanUnit(Interval z) const {
        if(radius(z)>unit/Int(2))return smallDiv(pi(),4)+atanSmall(div(z-number(1),z+number(1)));
        return atanSmall(z);
    }
    // sin/cos on [-pi/4,pi/4]; after each included term the next exact term
    // bounds the alternating tail. A symmetric bound avoids sign assumptions.
    Interval trig(const Interval&z,bool cosine) const {
        Interval zz=mul(z,z),term=cosine?number(1):z,sum=term;
        for(int k=1;k<4*p+64;++k) {
            int a=cosine?2*k-1:2*k;
            term=-smallDiv(smallDiv(mul(term,zz),a),a+1);sum=sum+term;
            if(radius(term)<=Int(2)){Int tail=radius(term);return {sum.lo-tail,sum.hi+tail};}
        }
        throw Retry();
    }
    // ln(m), 1<=m<=2: 2*atanh((m-1)/(m+1)), |z|<=1/3.
    // Tail after term k <= 3*|z|^(2k+3)/(2k+3) (2/(1-z^2) <= 9/4).
    Interval logMantissa(const Interval&m) const {
        Interval z=div(m-number(1),m+number(1)),zz=mul(z,z),term=z,sum=z;
        for(int k=1;k<4*p+64;++k) {
            term=mul(term,zz);Interval t=smallDiv(term,2*k+1);sum=sum+t;
            if(radius(t)<=Int(2)){Int tail=radius(t)*Int(3);Interval s=scale(sum,2);return {s.lo-tail,s.hi+tail};}
        }
        throw Retry();
    }
    Interval ln2() const {
        static std::map<int,Interval> cache;
        auto i=cache.find(p);if(i!=cache.end())return i->second;
        Interval r=logMantissa(number(2));cache[p]=r;return r;
    }
    Interval log2(Ext x) const {
        int e=x.top();Interval m=dyadic(Int::u64(x.sig),x.power()-e);
        return div(logMantissa(m),ln2())+number(e);
    }
    // exp(z)-1 on |z|<=ln(2). Once the included term is small, the omitted
    // tail is <2*its magnitude (subsequent ratios <= ln(2)/(k+1)).
    Interval expm1(const Interval&z) const {
        Interval term=z,sum=z;
        for(int k=2;k<4*p+64;++k) {
            term=smallDiv(mul(term,z),k);sum=sum+term;
            if(radius(term)<=Int(2)){Int tail=radius(term)*Int(2);return {sum.lo-tail,sum.hi+tail};}
        }
        throw Retry();
    }
};
} // namespace x87ref
