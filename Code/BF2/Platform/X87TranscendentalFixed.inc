// [CHOSEN, not recovered] Fixed-point enclosures, shared by the Q112 and Q240 kernels.
struct Slow { Ext approximation;bool rounding=false; };
struct B {
    U n;std::uint64_t error;bool neg;
    constexpr B(U a={},std::uint64_t e=0,bool s=false):n(a),error(e),neg(s){}
};
inline B operator-(B a){if(a.n)a.neg=!a.neg;return a;}
inline std::uint64_t safeError(std::uint64_t a){if(a>=(1ULL<<54))throw Slow();return a;}
inline B operator+(B a,B b){
    std::uint64_t e=safeError(a.error+b.error);
    if(a.neg==b.neg)return {a.n+b.n,e,a.neg};
    return a.n<b.n?B(b.n-a.n,e,b.neg):B(a.n-b.n,e,a.neg);
}
inline B operator-(B a,B b){return a+(-b);}
inline B number(int a){return {U(0,a<0?-std::int64_t(a):a)<<precision,0,a<0};}
inline std::uint64_t ceiling(U a){U q=a>>precision;return q.lo+bool(a!=(q<<precision));}
inline B mul(B a,B b){
    // Errors are <2^54, so their product is <2^108 (< one Qprecision unit).
    auto ca=ceiling(a.n),cb=ceiling(b.n);
    if((b.error&&ca>((1ULL<<54)-1)/b.error)||(a.error&&cb>((1ULL<<54)-1)/a.error))throw Slow();
    auto e=safeError(ca*b.error+cb*a.error+2);
    return {multiplyQ(a.n,b.n),e,a.neg!=b.neg};
}
inline B shift(B a,int e){
    if(e>=0){if((a.error&&(e>=54||a.error>((1ULL<<54)>>e)))||bits(a.n)+e>storageBits)throw Slow();a.n=a.n<<e;if(a.error)a.error<<=e;}
    else {int s=-e;U q=a.n>>s;bool lost=(q<<s)!=a.n;a.n=q;
        a.error=s>=64?bool(a.error):((a.error>>s)+bool(a.error!=((a.error>>s)<<s)));a.error+=lost;}
    safeError(a.error);return a;
}
inline B dyadic(std::uint64_t n,int e,bool neg=false){B a{U(0,n),0,neg};return shift(a,e+precision);}
inline int top(Ext a){return a.power()+bits64(a.sig)-1;}
inline B normalized(Ext a){return dyadic(a.sig,1-bits64(a.sig),a.sign());}
// Preconditions: |a|<=4, 1/2<=b<=4, positive b. Five reciprocal Newton steps
// from an 8-bit lower approximation leave <16 units of reciprocal error.
// See fast.md for the recurrence, truncation bound and propagated input error.
inline B div(B a,B b){
    if(b.neg||b.n<(unit>>1)||b.n>(unit<<2)||a.n>(unit<<2)||b.error>=(1ULL<<53))throw Slow();
    std::uint64_t lead=(b.n>>(precision-8)).lo;
    B r{U(0,(1ULL<<24)/lead)<<(precision-16)};
    for(int i=0;i<reciprocalSteps;++i){U br=multiplyQ(b.n,r.n);U correction=(unit<<1)-br;r.n=multiplyQ(r.n,correction);}
    B q{multiplyQ(a.n,r.n),safeError(storageBits+2*a.error+16*b.error),a.neg};return q;
}
inline Ext packU(U n,int power,bool neg=false){
    if(!n)return Ext(0,neg?0x8000:0);
    int s=std::max(bits(n)-64,-16445-power);U q;
    if(s<=0)q=n<<(-s);
    else {
        q=n>>s;U rem=n-(q<<s),half=s<=storageBits?(U(0,1)<<(s-1)):U();
        if(s<=storageBits&&(rem>half||(rem==half&&(q.lo&1))))q=q+U(0,1);
    }
    power+=s;
    if(bits(q)>64){q=q>>1;++power;}
    if(!q)return Ext(0,neg?0x8000:0);
    int e=power+63+16383;if(e>=32767)return Ext::infinity(neg);
    if(e<=0||(bits(q)<64&&power==-16445))e=0;
    return Ext(q.lo,std::uint16_t(e|(neg?0x8000:0)));
}
inline Ext rounded(B a,int scale=0){
    U err(0,a.error);if(a.n<err)throw Slow();
    Ext l=packU(a.n-err,scale-precision,a.neg),h=packU(a.n+err,scale-precision,a.neg);
    if(l!=h)throw Slow{packU(a.n,scale-precision,a.neg),true};return l;
}
struct V {B b;int scale=0;};
inline B value(V a){return shift(a.b,a.scale);}
inline Ext rounded(V a){return rounded(a.b,a.scale);}
// Arithmetic seams used only by the independent exact-integer self checks.
Ext binary(Ext,Ext,char);
Ext roundedFloat(Ext);
