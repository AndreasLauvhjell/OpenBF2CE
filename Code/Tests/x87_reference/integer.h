// [TEMP] [CHOSEN, not recovered] Small, unbounded integer for the numeric experiment.
#pragma once
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace x87ref {
// Sign/magnitude, base 2^32. All products fit in standard uint64_t, including carry.
// No compiler-specific wide integers or floating-point operations are used.
struct Int {
    std::vector<std::uint32_t> w;
    bool neg = false;
    Int(std::int64_t v = 0) {
        neg = v < 0;
        std::uint64_t u = neg ? std::uint64_t(0)-std::uint64_t(v) : std::uint64_t(v);
        if (u) w.push_back(std::uint32_t(u));
        if (u >> 32) w.push_back(std::uint32_t(u >> 32));
    }
    static Int u64(std::uint64_t v) {
        Int n; if (v) n.w.push_back(std::uint32_t(v));
        if (v>>32) n.w.push_back(std::uint32_t(v>>32)); return n;
    }
    void trim() { while (!w.empty() && !w.back()) w.pop_back(); if (w.empty()) neg=false; }
    bool zero() const { return w.empty(); }
    int bits() const {
        if (zero()) return 0;
        std::uint32_t t=w.back(); int n=0; while (t) {++n; t>>=1;}
        return int(w.size()-1)*32+n;
    }
    std::uint64_t low() const {
        return (w.empty()?0:w[0]) | (w.size()<2?0:std::uint64_t(w[1])<<32);
    }
    bool bit(int i) const { return i>=0 && std::size_t(i/32)<w.size() && ((w[i/32]>>(i%32))&1); }
    void set(int i) { if (w.size()<=std::size_t(i/32)) w.resize(i/32+1); w[i/32]|=std::uint32_t(1)<<(i%32); }
};
inline Int abs(Int n) { n.neg=false; return n; }
inline Int operator-(Int n) { if (!n.zero()) n.neg=!n.neg; return n; }
inline int magcmp(const Int& a,const Int& b) {
    if (a.w.size()!=b.w.size()) return a.w.size()<b.w.size()?-1:1;
    for (std::size_t i=a.w.size();i--;) if (a.w[i]!=b.w[i]) return a.w[i]<b.w[i]?-1:1;
    return 0;
}
inline int cmp(const Int& a,const Int& b) {
    if (a.neg!=b.neg) return a.neg?-1:1;
    return a.neg?-magcmp(a,b):magcmp(a,b);
}
inline bool operator<(const Int&a,const Int&b) {return cmp(a,b)<0;}
inline bool operator>(const Int&a,const Int&b) {return cmp(a,b)>0;}
inline bool operator<=(const Int&a,const Int&b) {return cmp(a,b)<=0;}
inline bool operator>=(const Int&a,const Int&b) {return cmp(a,b)>=0;}
inline bool operator==(const Int&a,const Int&b) {return cmp(a,b)==0;}
inline bool operator!=(const Int&a,const Int&b) {return !(a==b);}
inline Int magadd(const Int&a,const Int&b) {
    Int r; r.w.resize(std::max(a.w.size(),b.w.size())); std::uint64_t c=0;
    for (std::size_t i=0;i<r.w.size();++i) {
        c+=(i<a.w.size()?a.w[i]:0); c+=(i<b.w.size()?b.w[i]:0);
        r.w[i]=std::uint32_t(c); c>>=32;
    }
    if(c) r.w.push_back(std::uint32_t(c)); return r;
}
inline Int magsub(const Int&a,const Int&b) {
    Int r; r.w.resize(a.w.size()); std::uint64_t borrow=0;
    for(std::size_t i=0;i<a.w.size();++i) {
        std::uint64_t sub=(i<b.w.size()?b.w[i]:0)+borrow;
        r.w[i]=std::uint32_t(std::uint64_t(a.w[i])-sub); borrow=std::uint64_t(a.w[i])<sub;
    }
    r.trim(); return r;
}
inline Int operator+(const Int&a,const Int&b) {
    if(a.neg==b.neg) {Int r=magadd(a,b); r.neg=a.neg&&!r.zero(); return r;}
    int c=magcmp(a,b); Int r=c<0?magsub(b,a):magsub(a,b);
    r.neg=(c<0?b.neg:a.neg)&&!r.zero(); return r;
}
inline Int operator-(const Int&a,const Int&b) {return a+(-b);}
inline Int operator<<(const Int&a,int n) {
    if(n<0) throw std::logic_error("negative left shift");
    if(a.zero()) return a;
    Int r; r.neg=a.neg; r.w.resize(a.w.size()+n/32+1); std::uint64_t c=0;
    for(std::size_t i=0;i<a.w.size();++i) {
        c|=std::uint64_t(a.w[i])<<(n%32); r.w[i+n/32]=std::uint32_t(c); c>>=32;
    }
    r.w[a.w.size()+n/32]=std::uint32_t(c); r.trim(); return r;
}
inline Int operator>>(const Int&a,int n) {
    if(n<0) throw std::logic_error("negative right shift");
    if(std::size_t(n/32)>=a.w.size()) return Int();
    Int r; r.neg=a.neg; r.w.resize(a.w.size()-n/32);
    for(std::size_t i=0;i<r.w.size();++i) {
        std::uint64_t v=a.w[i+n/32];
        if(n%32 && i+n/32+1<a.w.size()) v|=std::uint64_t(a.w[i+n/32+1])<<32;
        r.w[i]=std::uint32_t(v>>(n%32));
    }
    r.trim(); return r;
}
inline Int operator*(const Int&a,const Int&b) {
    if(a.zero()||b.zero()) return Int();
    Int r; r.w.resize(a.w.size()+b.w.size()); r.neg=a.neg!=b.neg;
    for(std::size_t i=0;i<a.w.size();++i) {
        std::uint64_t c=0;
        for(std::size_t j=0;j<b.w.size();++j) {
            c+=std::uint64_t(a.w[i])*b.w[j]+r.w[i+j];
            r.w[i+j]=std::uint32_t(c); c>>=32;
        }
        r.w[i+b.w.size()]=std::uint32_t(c);
    }
    r.trim(); return r;
}
inline Int quotient(const Int&a,const Int&b,Int&rem) {
    if(b.zero()) throw std::domain_error("integer divide by zero");
    rem=abs(a); Int q, d=abs(b);
    if(d.w.size()==1) {
        q.w.resize(a.w.size()); std::uint64_t r=0;
        for(std::size_t i=a.w.size();i--;) {
            r=(r<<32)|a.w[i]; q.w[i]=std::uint32_t(r/d.w[0]); r%=d.w[0];
        }
        rem=Int::u64(r);
    } else {
        int k=rem.bits()-d.bits();
        if(k>=0) {d=d<<k; for(int i=k;i>=0;--i) {
            if(magcmp(rem,d)>=0) {rem=magsub(rem,d); q.set(i);} d=d>>1;
        }}
    }
    q.neg=a.neg!=b.neg; q.trim(); rem.neg=a.neg&&!rem.zero(); return q;
}
inline Int operator/(const Int&a,const Int&b) {Int r; return quotient(a,b,r);}
inline Int operator%(const Int&a,const Int&b) {Int r; quotient(a,b,r); return r;}
inline Int floorDiv(const Int&a,const Int&b) {
    Int r; Int q=quotient(a,b,r); if(!r.zero() && a.neg!=b.neg) q=q-Int(1); return q;
}
inline Int ceilDiv(const Int&a,const Int&b) {return -floorDiv(-a,b);}
inline Int nearest(const Int&a,int shift) {
    if(shift<=0) return a<<(-shift);
    Int m=abs(a), q=m>>shift, r=m-(q<<shift), half=Int(1)<<(shift-1);
    if(r>half || (r==half && q.bit(0))) q=q+Int(1);
    q.neg=a.neg&&!q.zero(); return q;
}
inline Int isqrt(const Int& a) {
    if(a.neg) throw std::domain_error("negative integer root");
    if(a.zero()) return a;
    Int x=Int(1)<<((a.bits()+1)/2);
    for(;;) {Int y=(x+a/x)>>1; if(y>=x) return x; x=y;}
}
inline std::string decimal(Int a) {
    bool sign=a.neg; a=abs(a); std::string s;
    do {Int r; a=quotient(a,Int(10),r); s.push_back(char('0'+r.low()));}while(!a.zero());
    if(sign)s.push_back('-'); std::reverse(s.begin(),s.end()); return s;
}
} // namespace x87ref
