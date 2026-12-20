// [TEMP] [CHOSEN, not recovered] Shared file comparison and measurement summary.
#pragma once
#include "reference.h"
#include <iostream>

namespace x87ref {
struct Comparison {
    std::uint64_t count=0,identical=0,one=0,more=0,special=0,zeroSign=0,f32diff=0,f64diff=0,nan32=0,nan64=0;
    Int maximum;
    std::uint64_t one32=0,more32=0,special32=0,zero32=0;
    Int max32;
    void add(Ext a,Ext b) {
        ++count;
        if(a==b)++identical;
        else if(a.nan()||b.nan()||a.inf()||b.inf()||!a.valid()||!b.valid())++special;
        else if(a.zero()&&b.zero())++zeroSign;
        else {Int d=distance(a,b);if(d==Int(1))++one;else ++more;maximum=std::max(maximum,d);}
        for(int width:{32,64}) {
            auto x=toIEEE(a,width),y=toIEEE(b,width);
            if(x!=y) {
                if(width==32)++f32diff;else ++f64diff;
                if(a.nan()&&b.nan()){if(width==32)++nan32;else ++nan64;}
                if(width==32) {
                    if((x&0x7f800000u)==0x7f800000u||(y&0x7f800000u)==0x7f800000u)++special32;
                    else if(!(x&0x7fffffffu)&&!(y&0x7fffffffu))++zero32;
                    else {
                        Int ax=Int::u64(x&0x7fffffffu),by=Int::u64(y&0x7fffffffu);
                        if(x&0x80000000u)ax=-ax;if(y&0x80000000u)by=-by;
                        Int d=abs(ax-by);if(d==Int(1))++one32;else ++more32;max32=std::max(max32,d);
                    }
                }
            }
        }
    }
    void print(const std::string&label) const {
        std::cout<<label<<" count="<<count<<" identical="<<identical<<" one_ulp="<<one<<" more_ulp="<<more
            <<" special_diff="<<special<<" zero_sign_diff="<<zeroSign<<" max_ulp="<<decimal(maximum)
            <<" binary32_diff="<<f32diff<<" (both_nan="<<nan32<<") binary64_diff="<<f64diff<<" (both_nan="<<nan64<<")";
        std::cout<<" binary32_identical="<<count-f32diff<<" binary32_one_ulp="<<one32<<" binary32_more_ulp="<<more32<<" binary32_special_diff="<<special32<<" binary32_zero_sign_diff="<<zero32<<" binary32_max_ulp="<<decimal(max32);
        if(count)std::cout<<" identical_percent="<<(100.0*double(identical)/double(count));
        std::cout<<'\n';
    }
};
inline bool specified(Op op,Input i) {
    Ext x=i.x;
    if(!x.valid())return true; // unsupported format has the x87 invalid result
    if(op==Op::Exp2Minus1)return x.nan()||(!x.inf()&&rank(x.magnitude())<=rank(integer(1)));
    // F2XM1 infinities and all non-domain finite inputs have unspecified results.
    if(op==Op::Log2Plus1Product)return x.nan()||(!x.inf()&&rank(x.magnitude())<=rank(pack(Int(1),-2)));
    return true;
}
} // namespace x87ref
