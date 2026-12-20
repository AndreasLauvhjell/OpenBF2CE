// [TEMP] [CHOSEN, not recovered] Correct rounding after instruction argument reduction.
#include "reference.h"
#include "interval.h"
#include <cstdlib>
#include <functional>

namespace x87ref {
namespace {
Ext solve(const std::function<Ext(const Fixed&)>& f,Work* work,int start=192) {
    for(int p=start;p<=65536;p*=2) {
        if(work)work->maxPrecision=std::max(work->maxPrecision,p);
        try{return f(Fixed(p));}catch(const Retry&){if(work)++work->retries;}
    }
    throw std::runtime_error("[FRONTIER] x87ref::candidate could not certify rounding within the 65536-bit precision ceiling");
}
Ext zero(bool sign){return Ext(0,sign?0x8000:0);}
Int signedSig(Ext a){Int n=Int::u64(a.sig);n.neg=a.sign()&&!n.zero();return n;}
// Masked x87 binary NaNs: quiet beats signaling, then the larger significand;
// equal significands with opposite signs select the positive NaN. FLDT retains
// a signaling binary80 input, so select before quieting either operand.
Ext binaryNaN(Ext a,Ext b) {
    if(!a.nan())return b.quiet();if(!b.nan())return a.quiet();
    if(a.sig!=b.sig)return (a.sig>b.sig?a:b).quiet();
    return (a.sign()?b:a).quiet();
}
Ext binary(Ext a,Ext b,char op,Work*w) {
    if(a.nan()||b.nan())return binaryNaN(a,b);
    if(op=='-')return binary(a,b.negative(),'+',w);
    if(op=='+') {
        if(a.inf()||b.inf())return a.inf()&&b.inf()&&a.sign()!=b.sign()?Ext::invalid():(a.inf()?a:b);
        int e=std::min(a.power(),b.power());
        Int n=(signedSig(a)<<(a.power()-e))+(signedSig(b)<<(b.power()-e));
        if(n.zero())return zero(a.sign()&&b.sign());return pack(n,e);
    }
    bool sign=a.sign()!=b.sign();
    if(op=='*') {
        if((a.inf()&&b.zero())||(b.inf()&&a.zero()))return Ext::invalid();
        if(a.inf()||b.inf())return Ext::infinity(sign);
        if(a.zero()||b.zero())return zero(sign);
        return pack(signedSig(a)*signedSig(b),a.power()+b.power());
    }
    if((a.zero()&&b.zero())||(a.inf()&&b.inf()))return Ext::invalid();
    if(a.inf()||b.zero())return Ext::infinity(sign);
    if(a.zero()||b.inf())return zero(sign);
    return solve([=](const Fixed&f){return f.rounded(f.div(f.dyadic(signedSig(a),-63),f.dyadic(signedSig(b),-63)),a.power()-b.power());},w);
}
Ext root(Ext a,Work*w) {
    if(a.nan())return a.quiet();if(a.zero())return a;
    if(a.sign())return Ext::invalid();if(a.inf())return a;
    int e=a.top();if(e%2)e-=1;
    return solve([=](const Fixed&f){return f.rounded(f.root(f.dyadic(Int::u64(a.sig),a.power()-e)),e/2);},w);
}
Ext atan2(Ext y,Ext x,Work*w) {
    if(x.nan()||y.nan())return binaryNaN(x,y);
    bool sign=y.sign();
    if(y.zero()&&!x.sign())return y;
    if(x.inf()&&!x.sign()&&!y.inf())return zero(sign);
    return solve([=](const Fixed&f){
        Interval angle;
        if(y.zero())angle=f.pi();
        else if(x.zero()||(y.inf()&&!x.inf()))angle=f.smallDiv(f.pi(),2);
        else if(x.inf()&&!y.inf())angle=f.pi();
        else if(x.inf()&&y.inf())angle=f.smallDiv(f.scale(f.pi(),x.sign()?3:1),4);
        else {
            Ext ax=x.magnitude(),ay=y.magnitude();bool inverse=rank(ax)<rank(ay);
            Ext a=inverse?ax:ay,b=inverse?ay:ax;
            int d=a.top()-b.top();
            if(d < -100 && !inverse && !x.sign()) {
                // At a subnormal midpoint atan(r)<r decides toward the lower
                // magnitude, including a midpoint whose even neighbour is above.
                // A symmetric cubic enclosure cannot resolve that exact tie.
                if(d < -16380) {
                    Int n=Int::u64(a.sig),den=Int::u64(b.sig),rem;
                    int shift=a.power()-b.power()+16445;
                    if(shift>=0)n=n<<shift;else den=den<<(-shift);
                    Int q=quotient(n,den,rem);
                    if(rem*Int(2)==den&&q.bits()<=64) {
                        Ext rounded=pack(q,-16445);
                        return sign?rounded.negative():rounded;
                    }
                }
                // atan(z)=z+O(z^3), bounded relative error <2^(2d+2).
                Interval z=f.div(f.dyadic(Int::u64(a.sig),a.power()-a.top()),f.dyadic(Int::u64(b.sig),b.power()-b.top()));
                Interval eps=f.dyadic(Int(8),2*d);z={z.lo-eps.hi,z.hi+eps.hi};
                return f.rounded(sign?-z:z,d);
            }
            int e=std::max(ax.top(),ay.top());
            Interval z=f.div(f.dyadic(Int::u64(a.sig),a.power()-e),f.dyadic(Int::u64(b.sig),b.power()-e));
            angle=f.atanUnit(z);
            if(inverse)angle=f.smallDiv(f.pi(),2)-angle;
            if(x.sign())angle=f.pi()-angle;
        }
        return f.rounded(sign?-angle:angle);
    },w);
}
Ext logProduct(Ext x,Ext y,Work*w) {
    if(x.nan()||y.nan())return binaryNaN(x,y);
    if(x.zero())return y.zero()?Ext::invalid():Ext::infinity(!y.sign());
    if(x.sign())return Ext::invalid();
    bool below=rank(x)<rank(integer(1));
    if(x.inf())return y.zero()?Ext::invalid():Ext::infinity(y.sign());
    if(y.inf())return x==integer(1)?Ext::invalid():Ext::infinity(y.sign()!=below);
    if(y.zero()||x==integer(1))return zero(y.sign()!=below);
    // Exact powers of two can produce an exact rounding midpoint after the
    // multiplication. Preserve that identity instead of enclosing ln(2)/ln(2).
    if((x.sig&(x.sig-1))==0)return binary(integer(x.top()),y,'*',w);
    int e=y.top();
    return solve([=](const Fixed&f){return f.rounded(f.mul(f.log2(x),f.dyadic(signedSig(y),y.power()-e)),e);},w);
}
Ext exp2m1(Ext x,Work*w) {
    if(x.nan())return x.quiet();if(x.zero())return x;
    if(x.inf())return x.sign()?integer(-1):x;
    if(rank(x.magnitude())>rank(integer(1)))throw std::domain_error("f2xm1 input outside [-1,1]: instruction result undefined");
    if(x==integer(1))return integer(1);if(x==integer(-1))return pack(Int(-1),-1);
    if(x.top() < -100) {
        int e=x.top();
        return solve([=](const Fixed&f){
            Interval z=f.mul(f.dyadic(signedSig(x),x.power()-e),f.ln2());
            // |(exp(t)-1)-t| <= t^2 for |t|<1/2; after scaling by 2^-e,
            // t^2/2^e < 4*2^e. Enclose both signs without cancellation.
            Int err=f.dyadic(Int(4),e).hi;return f.rounded({z.lo-err,z.hi+err},e);
        },w);
    }
    return solve([=](const Fixed&f){return f.rounded(f.expm1(f.mul(f.value(x),f.ln2())));},w,192+std::max(0,-x.top()));
}
Ext logPlusOne(Ext x,Ext y,Work*w) {
    if(x.nan()||y.nan())return binaryNaN(x,y);
    if(x.zero())return y.inf()?Ext::invalid():zero(x.sign()!=y.sign());
    if(rank(x)<rank(integer(-1)))return Ext::invalid();
    if(x==integer(-1))return y.zero()?Ext::invalid():Ext::infinity(!y.sign());
    if(x.inf())return y.zero()?Ext::invalid():Ext::infinity(y.sign());
    if(y.inf())return Ext::infinity(x.sign()!=y.sign());
    if(y.zero())return zero(x.sign()!=y.sign());
    int xe=x.top(),ye=y.top();
    return solve([=](const Fixed&f){
        Interval ny=f.dyadic(signedSig(y),y.power()-ye);
        if(xe < -100) {
            Interval nx=f.dyadic(signedSig(x),x.power()-xe);
            Interval a=f.div(f.mul(nx,ny),f.ln2());
            Int error=f.dyadic(Int(16),xe).hi;
            return f.rounded({a.lo-error,a.hi+error},xe+ye);
        }
        Interval a=f.value(x)+f.number(1);
        // The instruction's specified input range keeps 1+x between 1/sqrt(2)
        // and sqrt(2), so this atanh series has |z|<1/3.
        return f.rounded(f.mul(f.div(f.logMantissa(a),f.ln2()),ny),ye);
    },w,xe < -100?192:192+std::max(0,-xe));
}
Ext trig(Ext x,Op op,Work*w) {
    if(x.nan())return x.quiet();if(x.inf())return Ext::invalid();
    if(x.zero())return op==Op::Cos?integer(1):x;
    if(x.top()>=63)return x; // x87 C2: no reduction, ST0 unchanged.
    if(x.top() < -100)return op==Op::Cos?integer(1):x;
    return solve([=](const Fixed&f){
        Interval halfpi=f.smallDiv(f.reductionPi(),2),a=f.value(x),q=f.div(a,halfpi);
        Int qlo=nearest(q.lo,f.p),qhi=nearest(q.hi,f.p);if(qlo!=qhi)throw Retry();
        Interval r=a-f.mul(Interval(qlo<<f.p),halfpi);
        // The nearest quadrant must also be certified; interval width can only
        // increase the following analytic remainder bounds.
        if(radius(r)>f.unit)throw Retry();
        unsigned quadrant=unsigned((qlo%Int(4)).low());if(qlo.neg)quadrant=(4-quadrant)&3;
        Interval s=f.trig(r,false),c=f.trig(r,true),sn,cs;
        switch(quadrant&3){case 0:sn=s;cs=c;break;case 1:sn=c;cs=-s;break;case 2:sn=-s;cs=-c;break;default:sn=-c;cs=s;}
        return f.rounded(op==Op::Sin?sn:op==Op::Cos?cs:f.div(sn,cs));
    },w,192+std::max(0,-x.top()));
}
Ext roundedFloat(Ext x){return f32(std::uint32_t(toIEEE(x,32))).quiet();}
bool int32(Ext x,std::int32_t&n) {
    if(x.nan()||x.inf())return false;
    Int v=signedSig(x);int e=x.power();
    Int q=e<0?v>>(-e):v<<e;
    if(e<0 && (q<<(-e))!=v)return false;
    if(q<Int(-2147483647LL-1)||q>Int(2147483647))return false;
    n=q.neg?-std::int64_t(q.low()):std::int64_t(q.low());return true;
}
Ext periodLog(Ext x,Ext factor,Work*w) {
    Ext d=binary(x,integer(1),'-',w);
    Ext threshold=fromIEEE(0x3fd28f5c28f5c28fULL,64); // .29 binary64
    return !d.nan()&&rank(d.magnitude())<=rank(threshold)?logPlusOne(d,factor,w):logProduct(x,factor,w);
}
Ext powf(Ext x,Ext y,Work*w) {
    if(y.zero())return integer(1);
    if(y.nan())return x==integer(1)||x.nan()?x.quiet():y.quiet();
    if(x.nan())return x.quiet();
    Ext ax=x.magnitude();std::int32_t n=0;bool integral=int32(y,n),odd=integral&&(n&1);
    if(y.inf()) {
        if(ax==integer(1))return integer(1);
        bool large=rank(ax)>rank(integer(1));return large!=y.sign()?Ext::infinity():Ext();
    }
    if(x.zero()||x.inf()) {
        bool infinite=x.inf()!=y.sign(),sign=x.sign()&&odd;
        return infinite?Ext::infinity(sign):zero(sign);
    }
    if(integral) {
        std::uint32_t k=n<0?0u-std::uint32_t(n):std::uint32_t(n);
        Ext a=n<0?binary(integer(1),x,'/',w):x,r=integer(1);
        do {if(k&1)r=binary(r,a,'*',w);a=binary(a,a,'*',w);k>>=1;}while(k);
        return r;
    }
    if(x.sign())return Ext::invalid();
    // Period glibc computes log2 first with y=1, then FMUL y: distinct roundings.
    Ext log=periodLog(x,integer(1),w),t=binary(log,y,'*',w);
    if(t.nan())return t;if(t.inf())return t.sign()?Ext():Ext::infinity();
    if(t.top()>15)return t.sign()?Ext():Ext::infinity();
    Int k=nearest(signedSig(t),-t.power());
    Ext fraction=binary(t,pack(k,0),'-',w);
    Ext a=binary(exp2m1(fraction,w),integer(1),'+',w);
    int scale=k.neg?-int(k.low()):int(k.low());
    return pack(signedSig(a),a.power()+scale);
}
} // namespace
Result candidate(Op op,Input input,Work*w) {
    Ext x=input.x,y=input.y;
    const bool usesY=op==Op::Atan2||op==Op::Atan2f||op==Op::Log2Product||op==Op::Log2Plus1Product||op==Op::Powf;
    if(op<Op::Acosf&&(!x.valid()||(usesY&&!y.valid())))return {Ext::invalid(),0};
    if(!x.valid())x=Ext::invalid();if(!y.valid())y=Ext::invalid();
    if(!x.exp()&&(x.sig>>63))x.se|=1; // FLD normalizes pseudo-denormals.
    if(!y.exp()&&(y.sig>>63))y.se|=1;
    if(op>=Op::Acosf&&op<=Op::Powf){x=roundedFloat(x);y=roundedFloat(y);}
    switch(op){
    case Op::Sin:case Op::Cos:case Op::Tan:return {trig(x,op,w),unsigned(!x.nan()&&!x.inf()&&!x.zero()&&x.top()>=63?0x400:0)};
    case Op::Sqrt:return {root(x,w),0};
    case Op::Atan2:case Op::Atan2f:return {atan2(y,x,w),0};
    case Op::Log2Product:return {logProduct(x,y,w),0};
    case Op::Log2Plus1Product:return {logPlusOne(x,y,w),0};
    case Op::Exp2Minus1:return {exp2m1(x,w),0};
    case Op::Acosf:case Op::Asinf:{
        Ext q=root(binary(integer(1),binary(x,x,'*',w),'-',w),w);
        return {op==Op::Acosf?atan2(q,x,w):atan2(x,q,w),0};
    }
    case Op::Atanf:return {atan2(x,integer(1),w),0};
    case Op::Logf:case Op::Log10f:{
        // FLDLN2 / FLDLG2 constants at round-to-nearest, not exact real constants.
        Ext c=op==Op::Logf?Ext(0xb17217f7d1cf79acULL,0x3ffe):Ext(0x9a209a84fbcff799ULL,0x3ffd);
        return {periodLog(x,c,w),0};
    }
    case Op::Powf:return {powf(x,y,w),0};
    case Op::Acos:{
        Ext q=root(binary(binary(integer(1),x,'-',w),binary(integer(1),x,'+',w),'*',w),w);
        return {atan2(q,x,w),0};
    }
    case Op::Log:return {periodLog(x,Ext(0xb17217f7d1cf79acULL,0x3ffe),w),0};
    case Op::Expf:{
        Ext t=binary(roundedFloat(x),Ext(0xb8aa3b295c17f0bcULL,0x3fff),'*',w);
        if(t.nan())return {t,0};if(t.inf())return {t.sign()?Ext():Ext::infinity(),0};
        if(t.top()>15)return {t.sign()?Ext():Ext::infinity(),0};
        Int k=nearest(signedSig(t),-t.power());
        Ext fraction=binary(t,pack(k,0),'-',w);
        Ext a=binary(exp2m1(fraction,w),integer(1),'+',w);
        return {pack(signedSig(a),a.power()+(k.neg?-int(k.low()):int(k.low()))),0};
    }
    case Op::ScalarSin:case Op::ScalarCos:case Op::ScalarTan:{
        if(!x.zero()&&!x.nan()&&!x.inf()&&x.top()>=63){
            Int divisor=Int::u64(0xc90fdaa22168c235ULL),n=Int::u64(x.sig)<<(x.power()+61),rem;
            Int q=quotient(n,divisor,rem);if(rem*Int(2)>divisor||(rem*Int(2)==divisor&&(q.low()&1)))rem=rem-divisor;
            if(x.sign())rem=-rem;x=pack(rem,-61);
        }
        return {trig(x,op==Op::ScalarSin?Op::Sin:op==Op::ScalarCos?Op::Cos:Op::Tan,w),0};
    }
    }
    throw std::logic_error("unknown instruction");
}
} // namespace x87ref
