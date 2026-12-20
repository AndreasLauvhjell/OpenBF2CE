// [CHOSEN, not recovered] Deterministic nearest/even x87 function value policy.
#pragma once
#include <cstdint>

namespace bf2x87 { namespace transcendental {
// Explicit binary80 interchange; no dependence on the host long-double format.
struct Ext {
    std::uint64_t sig;
    std::uint16_t se;
    constexpr Ext(std::uint64_t s=0,std::uint16_t e=0):sig(s),se(e) {}
    bool sign() const { return (se&0x8000)!=0; }
    int exp() const { return se&0x7fff; }
    bool zero() const { return !sig&&!exp(); }
    bool inf() const { return exp()==32767&&sig==0x8000000000000000ULL; }
    bool nan() const { return exp()==32767&&!inf(); }
    bool valid() const { return !exp()||(sig>>63); }
    int power() const { return (exp()?exp():1)-16383-63; }
    Ext magnitude() const { return Ext(sig,se&0x7fff); }
    Ext negative() const { return Ext(sig,se^0x8000); }
    Ext quiet() const { return nan()?Ext(sig|0xc000000000000000ULL,se):*this; }
    static Ext infinity(bool sign=false) { return Ext(0x8000000000000000ULL,0x7fff|(sign?0x8000:0)); }
    static Ext invalid() { return Ext(0xc000000000000000ULL,0xffff); }
};
inline bool operator==(Ext a,Ext b) { return a.sig==b.sig&&a.se==b.se; }
inline bool operator!=(Ext a,Ext b) { return !(a==b); }
enum class Op { Sin,Cos,Tan,Atan2,Log2Product,Exp2Minus1,Sqrt,Log2Plus1Product,
                Acosf,Asinf,Atanf,Atan2f,Logf,Log10f,Powf,
                ScalarSin,ScalarCos,ScalarTan,Acos,Log,Expf };
struct Input { Ext x,y; };
struct Result { Ext value; unsigned status=0; };
// Optional caller-owned statistics; evaluation has no shared mutable state.
struct Work { std::uint64_t calls=0,wider=0,uncertified=0; };
// Trig uses the instruction's 66-bit reduction pi. Atan uses mathematical pi.
// C2 is reported for raw trig inputs with magnitude >= 2^63.
Result evaluate(Op,Input,Work* =nullptr);
// Diagnosed domain fallbacks since process start; only the first eight and then
// every power-of-two occurrence print their diagnostic line.
std::uint64_t domainFallbacks();
bool domainFallbackReported(std::uint64_t occurrence);
Ext fromFloat(float);
Ext fromDouble(double);
float toFloat(Ext);
double toDouble(Ext);
} }
