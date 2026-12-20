// [TEMP] [CHOSEN, not recovered] Numeric checks without engine services or sound.
#include "../BF2/Platform/FloatPrecision.h"
#include <cstdio>
#include <limits>
#include <initializer_list>

namespace {
std::uint32_t bits(float value) {
    std::uint32_t result;
    std::memcpy(&result,&value,sizeof(result));
    return result;
}
#if defined(__i386__) || defined(__x86_64__)
float x87Add(double a, double b) {
    // BF2.exe 0x0061A57A/0x00619FAC store after a PC24 difference;
    // 0x00611F55 returns ST0. This oracle adds the native float API's store.
    // FADD of the negated second input is equivalent for finite inputs.
    unsigned short saved, pc24;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    pc24=static_cast<unsigned short>(saved & ~0x300u);
    float result;
    __asm__ volatile("fldcw %1; fldl %2; faddl %3; fstps %0; fldcw %4"
        : "=m"(result) : "m"(pc24),"m"(a),"m"(b),"m"(saved) : "st");
    return result;
}
float x87Sub(double a, double b) {
    // BF2.exe 0x00611F55 uses FSUBR and returns ST0. Check a-b with the
    // native float API's explicit store, including a NaN subtrahend's sign.
    unsigned short saved, pc24;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    pc24=static_cast<unsigned short>(saved & ~0x300u);
    float result;
    __asm__ volatile("fldcw %1; fldl %2; fsubl %3; fstps %0; fldcw %4"
        : "=m"(result) : "m"(pc24),"m"(a),"m"(b),"m"(saved) : "st");
    return result;
}
float x87Surface(float terrain, float water) {
    float result;
    // ELF 0x0826DF81 leaves water in ST0. Then 0x0826DF87..0x0826DF90:
    // FLD terrain, FXCH, FUCOMI ST0,ST1, FCMOVBE ST0,ST1, FSTP ST1.
    // Literal comparison/selection bytes avoid assembler operand-order ambiguity.
    __asm__ volatile("flds %1; flds %2; .byte 0xd9,0xc9,0xdb,0xe9,0xda,0xd1,0xdd,0xd9; fstps %0"
        : "=m"(result) : "m"(water),"m"(terrain) : "st","cc","st(1)");
    return result;
}
double x87Register(double a, double b) {
    // canTK at BF2.exe 0x00611ED6 compares the PC24 register without FSTPS.
    unsigned short saved, pc24;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    pc24=static_cast<unsigned short>(saved & ~0x300u);
    double result;
    __asm__ volatile("fldcw %1; fldl %2; faddl %3; fstpl %0; fldcw %4"
        : "=m"(result) : "m"(pc24),"m"(a),"m"(b),"m"(saved) : "st");
    return result;
}
bool x87Window(float threshold, double world, float launch) {
    // BF2.exe 0x00611ED6..0x00611EE1 compares before any result store.
    unsigned short saved,pc24,status;
    __asm__ volatile("fnstcw %0" : "=m"(saved));
    pc24=static_cast<unsigned short>(saved & ~0x300u);
    __asm__ volatile("fldcw %1; fldl %2; fsubs %3; fcomps %4; fnstsw %0; fldcw %5"
        : "=m"(status) : "m"(pc24),"m"(world),"m"(launch),"m"(threshold),"m"(saved) : "st","cc");
    return (status & 0x4500u)==0x0100u;
}
#endif
}
int main() {
    unsigned failures=0;
    auto check=[&](bool pass,const char* name) {
        if (!pass) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); }
    };
    // Exact sums lie just above/below the binary32 midpoint at 1+2^-24.
    check(bits(bf2fp24::sub(1.0,-std::ldexp(1.0,-24)-std::ldexp(1.0,-54)))==0x3f800001u,"sub above midpoint");
    check(bits(bf2fp24::add(1.0,std::ldexp(1.0,-24)-std::ldexp(1.0,-54)))==0x3f800000u,"add below midpoint");
    check(bits(bf2fp24::add(std::ldexp(1.0,-150),std::ldexp(1.0,-200)))==0,
          "PC24 operation before subnormal store");
    check(bf2fp24::subRegister(0.0,std::ldexp(1.0,-180))==-std::ldexp(1.0,-180),
          "PC24 comparison retains register exponent range");
    check(bf2fp24::subRegister(DBL_MAX,-FLT_MAX)<INFINITY,
          "finite PC24 register remains below infinite float threshold");
    check(bits(bf2fp24::add(-0.0,-0.0))==0x80000000u,"negative zero");
    check(bits(bf2fp24::sub(1.0,1.0))==0,"cancellation");
    check(std::isnan(bf2fp24::add(INFINITY,-INFINITY)),"invalid infinity");
#if defined(__i386__) || defined(__x86_64__)
    const float surfaceNaN=std::numeric_limits<float>::quiet_NaN();
    check(x87Surface(1,2)==2 && x87Surface(2,1)==2,"ELF surface selects higher finite value");
    check(std::isnan(x87Surface(surfaceNaN,2)) && x87Surface(2,surfaceNaN)==2,
          "ELF surface keeps terrain on unordered input");
    // BF2.exe 0x006BAE04..0x006BAE0C / 0x006BAE64..0x006BAE6C.
    // Hand-derived: 2^54 + (2^30+1) lies just above the PC24 midpoint;
    // binary64 addition first loses the +1 and would round the float down.
    const double counter=1073741825.0;
    const float stored=std::ldexp(1.0f,54);
    check(bits(bf2fp24::add(counter,stored))==bits(x87Add(counter,stored)) &&
          bits(bf2fp24::add(counter,stored))==bits(std::nextafter(stored,INFINITY)),
          "network counter exact integer at PC24 midpoint");
    for (double nan : {std::numeric_limits<double>::quiet_NaN(),
                       -std::numeric_limits<double>::quiet_NaN()}) {
        check(bits(bf2fp24::sub(1.0,nan))==bits(x87Sub(1.0,nan)),"FSUB NaN subtrahend sign");
        check(bits(bf2fp24::sub(nan,1.0))==bits(x87Sub(nan,1.0)),"FSUB NaN minuend sign");
        check(bits(static_cast<float>(bf2fp24::subRegister(1.0,nan)))==bits(x87Sub(1.0,nan)),
              "FSUB comparison carrier NaN sign");
    }
    check((INFINITY>bf2fp24::subRegister(DBL_MAX,-FLT_MAX))==x87Window(INFINITY,DBL_MAX,-FLT_MAX),
          "canTK finite register beyond double range");
    const float launch=std::ldexp(1.0f,-149);
    const double justBefore=static_cast<double>(launch)-std::ldexp(1.0,-202);
    check(0.0>bf2fp24::subRegister(justBefore,launch) && x87Window(0.0f,justBefore,launch),
          "canTK comparison before subnormal float store");
    std::uint64_t state=0x83125972u;
    auto random=[&] { state^=state<<13; state^=state>>7; state^=state<<17; return state; };
    unsigned mismatches=0;
    for (unsigned i=0;i<1000000;++i) {
        std::uint64_t ab=random(),bb=random();
        // Include float subnormals and underflow, with finite double loads.
        ab=(ab & 0x800fffffffffffffULL) | ((854u+(random()%294u))<<52);
        bb=(bb & 0x800fffffffffffffULL) | ((854u+(random()%294u))<<52);
        double a,b;
        std::memcpy(&a,&ab,8); std::memcpy(&b,&bb,8);
        mismatches+=bits(bf2fp24::add(a,b))!=bits(x87Add(a,b));
        mismatches+=bits(bf2fp24::sub(a,b))!=bits(x87Sub(a,b));
        mismatches+=bf2fp24::subRegister(a,b)!=x87Register(a,-b);
        const float total=static_cast<float>(i/30.0+0.7);
        const double world=i/30.0;
        mismatches+=bits(bf2fp24::sub(total,world))!=bits(x87Add(total,-world));
        const float launched=static_cast<float>(world-0.1);
        mismatches+=(0.1f>bf2fp24::subRegister(world,launched))!=x87Window(0.1f,world,launched);
    }
    check(mismatches==0,"five million PC24 image-instruction comparisons");
    std::printf("PC24 numeric oracle: 5000000 comparisons, %u mismatches\n",mismatches);
#endif
    return failures ? 1 : 0;
}
