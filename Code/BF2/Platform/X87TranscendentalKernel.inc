// [CHOSEN, not recovered] Binary80 value functions instantiated at each certification precision.
inline int compare(Ext a,Ext b){
    if(a.sign()!=b.sign())return a.sign()?-1:1;
    int c=a.exp()!=b.exp()?(a.exp()<b.exp()?-1:1):(a.sig<b.sig?-1:a.sig>b.sig?1:0);
    return a.sign()?-c:c;
}
inline Ext one(){return Ext(0x8000000000000000ULL,0x3fff);}
inline Ext zero(bool sign=false){return Ext(0,sign?0x8000:0);}
inline Ext nan(Ext a,Ext b){
    if(!a.nan())return b.quiet();if(!b.nan())return a.quiet();
    return (a.sig!=b.sig?(a.sig>b.sig?a:b):(a.sign()?b:a)).quiet();
}
// Exact dyadic arithmetic between the separately rounded composition steps.
Ext binary(Ext a,Ext b,char op){
    if(a.nan()||b.nan())return nan(a,b);
    if(op=='-')return binary(a,b.negative(),'+');
    if(op=='+'){
        if(a.inf()||b.inf())return a.inf()&&b.inf()&&a.sign()!=b.sign()?Ext::invalid():(a.inf()?a:b);
        if(a.zero()&&b.zero())return zero(a.sign()&&b.sign());
        if(a.zero())return b;if(b.zero())return a;
        if(top(a)<top(b))std::swap(a,b);
        int d=a.power()-b.power();
        // Both significands are normalized, except for subnormals with the same power.
        if(d>65)return a;
        if(d==65){
            // A binade's lower spacing is half its upper spacing. Only an
            // opposite-sign operand strictly above that lower midpoint can
            // change a; all other sums round back to a (including the tie).
            if(a.sign()!=b.sign()&&a.sig==0x8000000000000000ULL&&b.sig>0x8000000000000000ULL)
                return Ext(0xffffffffffffffffULL,std::uint16_t(a.se-1));
            return a;
        }
        if(d<0)throw Slow();
        U x=U(0,a.sig)<<d,y(0,b.sig);bool sign=a.sign();
        if(a.sign()==b.sign())x=x+y;
        else if(x<y){x=y-x;sign=b.sign();}else x=x-y;
        return packU(x,b.power(),sign&&bool(x));
    }
    bool sign=a.sign()!=b.sign();
    if(op=='*'){
        if((a.inf()&&b.zero())||(b.inf()&&a.zero()))return Ext::invalid();
        if(a.inf()||b.inf())return Ext::infinity(sign);
        return packU(product(a.sig,b.sig),a.power()+b.power(),sign);
    }
    if((a.zero()&&b.zero())||(a.inf()&&b.inf()))return Ext::invalid();
    if(a.inf()||b.zero())return Ext::infinity(sign);if(a.zero()||b.inf())return zero(sign);
    B n=normalized(a);if(b.sign())n=-n;
    return rounded(div(n,normalized(b.magnitude())),top(a)-top(b));
}
Ext root(Ext a){
    if(a.nan())return a.quiet();if(a.zero())return a;if(a.sign())return Ext::invalid();if(a.inf())return a;
    int e=top(a);std::uint64_t s=a.sig<<(64-bits64(a.sig));
    bool odd=(e%2)!=0;U n=U(0,s)<<(odd?64:63);
    // Newton iteration starts strictly above the root, without a floating seed.
    U q(1,0);
    for(;;){U t=(q+divide(n,q))>>1;if(t>=q)break;q=t;}
    U rem=n-product(q.lo,q.lo);if(rem>U(0,q.lo))q=q+U(0,1);
    return packU(q,(e-(odd?1:0))/2-63);
}
B polynomial(B t,const B* c,int size,bool alternating){
    B r=c[size-1];if(alternating&&((size-1)&1))r=-r;
    for(int k=size-2;k>=0;--k)r=mul(r,t)+(alternating&&(k&1)?-c[k]:c[k]);
    return r;
}
B atanCorrection(B z){
    B r=mul(z,polynomial(mul(z,z),oddReciprocal,seriesTerms,true));r.error+=2;return r;
}
B atanhFactor(B z){B r=polynomial(mul(z,z),oddReciprocal,seriesTerms,false);r.error+=2;return r;}
V atanRatio(Ext a,Ext b){
    int d=top(a)-top(b);
    B norm=div(normalized(a.magnitude()),normalized(b.magnitude()));
    B r=shift(norm,d);
    unsigned j=unsigned(((r.n+(unit>>8))>>(precision-7)).lo);
    if(j==0){
        B f=polynomial(mul(r,r),oddReciprocal,seriesTerms,true);f.error+=2;
        return {mul(norm,f),d};
    }
    if(j>128)throw Slow();B t=dyadic(j,-7);
    B z=div(r-t,number(1)+mul(r,t));
    return {atanTable[j]+atanCorrection(z),0};
}
Ext atan2(Ext y,Ext x){
    if(x.nan()||y.nan())return nan(x,y);bool sign=y.sign();B a;
    if(y.zero()&&!x.sign())return y;
    if(x.inf()&&!x.sign()&&!y.inf())return zero(sign);
    if(y.zero())a=pi;
    else if(x.zero()||(y.inf()&&!x.inf()))a=shift(pi,-1);
    else if(x.inf()&&!y.inf())a=pi;
    else if(x.inf()&&y.inf())a=shift(mul(pi,number(x.sign()?3:1)),-2);
    else {
        bool inverse=compare(x.magnitude(),y.magnitude())<0;
        if(!inverse&&!x.sign()&&top(y)-top(x)<-16380){
            int shift=y.power()-x.power()+16445;
            U n(0,y.sig),den(0,x.sig),rem;
            if(shift>=0&&bits(n)+shift<=storageBits)n=n<<shift;
            else if(shift<0&&bits(den)-shift<=storageBits)den=den<<(-shift);
            else return zero(sign); // The ratio is strictly below half the least subnormal.
            U q=divide(n,den,&rem);
            if((rem<<1)==den)return packU(q,-16445,sign); // atan(r) is strictly below r.
        }
        V v=atanRatio(inverse?x:y,inverse?y:x);
        if(!inverse&&!x.sign())return rounded(sign?-v.b:v.b,v.scale);
        a=value(v);if(inverse)a=shift(pi,-1)-a;if(x.sign())a=pi-a;
    }
    return rounded(sign?-a:a);
}
V logOnePlus(V x){
    // This path is only used near 1: |x| <= 1/128. Factoring x preserves
    // relative precision for tiny inputs and cancellation next to 1.
    B r=value(x),den=number(2)+r,z=div(r,den);
    B factor=mul(mul(div(number(2),den),atanhFactor(z)),invLn2);
    return {mul(x.b,factor),x.scale};
}
V log2(Ext x){
    int e=top(x);B m=normalized(x);
    if(m.n>=(unit+(unit>>1))){m=shift(m,-1);++e;}
    unsigned j=unsigned(((m.n+(unit>>8))>>(precision-7)).lo);
    if(j==128&&e==0){
        B delta=m-number(1);int s=bits(delta.n)-(precision+1);
        return logOnePlus({shift(delta,-s),s});
    }
    if(j<96||j>192)throw Slow();B t=dyadic(j,-7),z=div(m-t,m+t);
    B a=logTable[j-90]+shift(mul(z,atanhFactor(z)),1);
    return {mul(a,invLn2)+number(e),0};
}
Ext logProduct(Ext x,Ext y){
    if(x.nan()||y.nan())return nan(x,y);
    if(x.zero())return y.zero()?Ext::invalid():Ext::infinity(!y.sign());
    if(x.sign())return Ext::invalid();bool below=compare(x,one())<0;
    if(x.inf())return y.zero()?Ext::invalid():Ext::infinity(y.sign());
    if(y.inf())return x==one()?Ext::invalid():Ext::infinity(y.sign()!=below);
    if(y.zero()||x==one())return zero(y.sign()!=below);
    if(!(x.sig&(x.sig-1)))return binary(packU(U(0,top(x)<0?-top(x):top(x)),0,top(x)<0),y,'*');
    V a=log2(x);return rounded(mul(a.b,normalized(y)),a.scale+top(y));
}
Ext logPlusOne(Ext x,Ext y){
    if(x.nan()||y.nan())return nan(x,y);
    if(x.zero())return y.inf()?Ext::invalid():zero(x.sign()!=y.sign());
    if(compare(x,one().negative())<0)return Ext::invalid();
    if(x==one().negative())return y.zero()?Ext::invalid():Ext::infinity(!y.sign());
    if(x.inf())return y.zero()?Ext::invalid():Ext::infinity(y.sign());
    if(y.inf())return Ext::infinity(x.sign()!=y.sign());if(y.zero())return zero(x.sign()!=y.sign());
    V a;
    if(top(x)<-8)a=logOnePlus({normalized(x),top(x)});
    else {
        B r=dyadic(x.sig,x.power(),x.sign()),m=number(1)+r;
        unsigned j=unsigned(((m.n+(unit>>8))>>(precision-7)).lo);
        if(j<90||j>192)throw Slow();B t=dyadic(j,-7),z=div(m-t,m+t);
        a={mul(logTable[j-90]+shift(mul(z,atanhFactor(z)),1),invLn2),0};
    }
    return rounded(mul(a.b,normalized(y)),a.scale+top(y));
}
B expFactor(B z){
    B r=inverseFactorial[expTerms];for(int k=expTerms-1;k>=1;--k)r=mul(r,z)+inverseFactorial[k];r.error+=2;return r;
}
Ext exp2m1(Ext x){
    if(x.nan())return x.quiet();if(x.zero())return x;
    if(x.inf())return x.sign()?one().negative():x;
    if(compare(x.magnitude(),one())>0)throw std::domain_error("f2xm1 input outside [-1,1]");
    if(x==one())return x;if(x==one().negative())return Ext(0x8000000000000000ULL,0xbffe);
    B a=dyadic(x.sig,x.power(),x.sign());unsigned j=unsigned(((a.n+(unit>>8))>>(precision-7)).lo);
    if(!j){
        B z=mul(a,ln2),f=mul(ln2,expFactor(z));
        return rounded(mul(normalized(x),f),top(x));
    }
    if(j>128)throw Slow();int k=x.sign()?-int(j):int(j);B t=dyadic(j,-7,x.sign());
    B z=mul(a-t,ln2),r=mul(z,expFactor(z));B v=expTable[k+128];
    return rounded(v+mul(v+number(1),r));
}
struct Reduced {V r;unsigned quadrant;};
Reduced reduce(Ext x){
    if(top(x)<-1)return {{normalized(x),top(x)},0};
    // Exact nearest quotient and signed remainder of sig*2^(power+65)/D.
    // D has 66 bits, and the largest numerator here has 127 bits.
    U d(3,0x243f6a8885a308d3ULL),rem;
    U q=divide(U(0,x.sig)<<(x.power()+65),d,&rem);bool negative=false;
    if((rem<<1)>d||((rem<<1)==d&&(q.lo&1))){q=q+U(0,1);rem=d-rem;negative=true;}
    int e=bits(rem)-1-65;B r{rem,0,negative!=x.sign()};r=shift(r,precision-65-e);
    unsigned quadrant=unsigned(q.lo&3);if(x.sign())quadrant=(4-quadrant)&3;
    return {{r,e},quadrant};
}
Ext trig(Ext x,Op op){
    if(x.nan())return x.quiet();if(x.inf())return Ext::invalid();
    if(x.zero())return op==Op::Cos?one():x;
    if(top(x)>=63)return x;if(top(x)<-100)return op==Op::Cos?one():x;
    Reduced r=reduce(x);B a=value(r.r);bool negative=a.neg;a.neg=false;
    unsigned j=unsigned(((a.n+(unit>>8))>>(precision-7)).lo);if(j>101)throw Slow();
    B u=a-dyadic(j,-7),t=mul(u,u);
    bool needSin=op==Op::Tan||((op==Op::Sin)!=(bool(r.quadrant&1)));
    bool needCos=op==Op::Tan||!needSin;
    B s=(trigTerms&1?-inverseFactorial[2*trigTerms+1]:inverseFactorial[2*trigTerms+1]);
    B c=(trigTerms&1?-inverseFactorial[2*trigTerms]:inverseFactorial[2*trigTerms]);
    for(int k=trigTerms-1;k>=0;--k){
        if(needSin||j)s=mul(s,t)+(k&1?-inverseFactorial[2*k+1]:inverseFactorial[2*k+1]);
        if(needCos||j)c=mul(c,t)+(k&1?-inverseFactorial[2*k]:inverseFactorial[2*k]);
    }
    s.error+=2;c.error+=2;V sn,cs;
    if(j){
        B su=mul(u,s);
        sn={needSin?mul(sinTable[j],c)+mul(cosTable[j],su):B(),0};
        cs={needCos?mul(cosTable[j],c)-mul(sinTable[j],su):B(),0};
        if(negative)sn.b=-sn.b;
    }else{sn={needSin?mul(r.r.b,s):B(),r.r.scale};cs={c,0};}
    if(r.quadrant&1)std::swap(sn,cs);
    if(r.quadrant==2||r.quadrant==3)sn.b=-sn.b;
    if(r.quadrant==1||r.quadrant==2)cs.b=-cs.b;
    if(op==Op::Sin)return rounded(sn);if(op==Op::Cos)return rounded(cs);
    // Normalize the denominator to meet the reciprocal's [1/2,4] contract.
    int e=bits(cs.b.n)-(precision+1);B den=shift(cs.b,-e);bool sign=den.neg;den.neg=false;
    B num=sn.b;if(sign)num=-num;
    return rounded(div(num,den),sn.scale-cs.scale-e);
}
Ext roundedFloat(Ext x){
    if(x.nan())return Ext((x.sig&0xffffff0000000000ULL)|0xc000000000000000ULL,x.se);
    if(x.inf()||x.zero())return x;
    int s=std::max(bits64(x.sig)-24,-149-x.power());U n(0,x.sig),q;
    if(s<=0)q=n<<(-s);
    else {q=n>>s;if(s<=128){U rem=n-(q<<s),half=U(0,1)<<(s-1);if(rem>half||(rem==half&&(q.lo&1)))q=q+U(0,1);}}
    int power=x.power()+s;
    if(bits(q)+power-1>=128)return Ext::infinity(x.sign());
    return packU(q,power,x.sign());
}
bool int32(Ext x,std::int32_t&n){
    if(x.nan()||x.inf()||(!x.zero()&&top(x)>31))return false;
    int p=x.power();U a(0,x.sig),q=p>=0?a<<p:a>>(-p);
    if(p<0&&(q<<(-p))!=a)return false;
    if(q.hi||q.lo>(x.sign()?0x80000000ULL:0x7fffffffULL))return false;
    n=std::int32_t(x.sign()?-std::int64_t(q.lo):std::int64_t(q.lo));return true;
}
Ext periodLog(Ext x,Ext factor){
    Ext d=binary(x,one(),'-');
    return !d.nan()&&compare(d.magnitude(),Ext(0x947ae147ae147800ULL,0x3ffd))<=0?logPlusOne(d,factor):logProduct(x,factor);
}
Ext expScaled(Ext t){
    if(t.nan())return t;if(t.inf())return t.sign()?Ext():Ext::infinity();
    if(!t.zero()&&top(t)>15)return t.sign()?Ext():Ext::infinity();
    U mag(0,t.sig);int p=t.power();U q=p>=0?mag<<p:mag>>(-p);
    if(p<0&&p>=-128){U rem=mag-(q<<(-p)),half=U(0,1)<<(-p-1);if(rem>half||(rem==half&&(q.lo&1)))q=q+U(0,1);}
    Ext k=packU(q,0,t.sign()),fraction=binary(t,k,'-');Ext a=binary(exp2m1(fraction),one(),'+');
    return packU(U(0,a.sig),a.power()+(t.sign()?-int(q.lo):int(q.lo)),a.sign());
}
Ext pow(Ext x,Ext y){
    if(y.zero())return one();if(y.nan())return x==one()||x.nan()?x.quiet():y.quiet();if(x.nan())return x.quiet();
    Ext ax=x.magnitude();std::int32_t n;bool integral=int32(y,n),odd=integral&&(n&1);
    if(y.inf()){if(ax==one())return one();return (compare(ax,one())>0)!=y.sign()?Ext::infinity():Ext();}
    if(x.zero()||x.inf())return x.inf()!=y.sign()?Ext::infinity(x.sign()&&odd):zero(x.sign()&&odd);
    if(integral){std::uint32_t k=n<0?0u-std::uint32_t(n):std::uint32_t(n);Ext a=n<0?binary(one(),x,'/'):x,r=one();
        do{if(k&1)r=binary(r,a,'*');a=binary(a,a,'*');k>>=1;}while(k);return r;}
    if(x.sign())return Ext::invalid();return expScaled(binary(periodLog(x,one()),y,'*'));
}
Ext scalarTrig(Ext x,Op op){
    if(!x.nan()&&!x.inf()&&!x.zero()&&top(x)>=63){
        // FPREM1 continuation against FLDPI doubled (not the 66-bit reduction pi).
        U divisor(0,0xc90fdaa22168c235ULL),r;
        divide(U(0,x.sig),divisor,&r);
        for(int i=0;i<x.power()+61;++i){r=r<<1;if(r>=divisor)r=r-divisor;}
        bool negative=false;
        if((r<<1)>divisor){r=divisor-r;negative=true;}
        x=packU(r,-61,x.sign()!=negative);
    }
    return trig(x,op);
}
Result evaluate(Op op,Input in){
    Ext x=in.x,y=in.y;
    bool usesY=op==Op::Atan2||op==Op::Atan2f||op==Op::Log2Product||op==Op::Log2Plus1Product||op==Op::Powf;
    if(op<Op::Acosf&&(!x.valid()||(usesY&&!y.valid())))return {Ext::invalid(),0};
    if(!x.valid())x=Ext::invalid();if(!y.valid())y=Ext::invalid();
    if(!x.exp()&&(x.sig>>63))x.se|=1;if(!y.exp()&&(y.sig>>63))y.se|=1;
    if(op>=Op::Acosf&&op<=Op::Powf){x=roundedFloat(x);y=roundedFloat(y);}
    switch(op){
    case Op::Sin:case Op::Cos:case Op::Tan:return {trig(x,op),unsigned(!x.nan()&&!x.inf()&&!x.zero()&&top(x)>=63?0x400:0)};
    case Op::Sqrt:return {root(x),0};
    case Op::Atan2:case Op::Atan2f:return {atan2(y,x),0};
    case Op::Log2Product:return {logProduct(x,y),0};
    case Op::Log2Plus1Product:return {logPlusOne(x,y),0};
    case Op::Exp2Minus1:return {exp2m1(x),0};
    case Op::Acosf:case Op::Asinf:{Ext q=root(binary(one(),binary(x,x,'*'),'-'));return {op==Op::Acosf?atan2(q,x):atan2(x,q),0};}
    case Op::Atanf:return {atan2(x,one()),0};
    case Op::Logf:case Op::Log10f:return {periodLog(x,op==Op::Logf?Ext(0xb17217f7d1cf79acULL,0x3ffe):Ext(0x9a209a84fbcff799ULL,0x3ffd)),0};
    case Op::Powf:return {pow(x,y),0};
    case Op::ScalarSin:return {scalarTrig(x,Op::Sin),0};
    case Op::ScalarCos:return {scalarTrig(x,Op::Cos),0};
    case Op::ScalarTan:return {scalarTrig(x,Op::Tan),0};
    case Op::Acos:{Ext q=root(binary(binary(one(),x,'-'),binary(one(),x,'+'),'*'));return {atan2(q,x),0};}
    case Op::Log:return {periodLog(x,Ext(0xb17217f7d1cf79acULL,0x3ffe)),0};
    case Op::Expf:return {expScaled(binary(roundedFloat(x),Ext(0xb8aa3b295c17f0bcULL,0x3fff),'*')),0};
    }throw std::logic_error("unknown operation");
}
