// [TEMP] [CHOSEN, not recovered] Original instruction sequences with relocated operands.
#pragma once

struct PlaneInputInstructions
{
    long double pitch, yaw;
};

// ELF 002CEF74..002CF012, with the live levelRight.x already loaded at 002CEF60.
// Frame offsets and stack-register operands are retained verbatim. The GOT's 4.0
// constant is supplied in a private frame word. Integer scheduling is omitted.
static PlaneInputInstructions planeInputInstructions(const Vec3& up, const Vec3& right,
    const Vec3& levelRight, const Vec3& levelUp, float upright, float pitch, float yaw)
{
    float frame[224] = {};
    float* base = frame+224;
    auto vector = [&](int offset, const Vec3& value) {
        base[-offset/4]=value.x; base[-offset/4+1]=value.y; base[-offset/4+2]=value.z;
    };
    vector(0x88,levelRight); vector(0x38,up); vector(0x58,right); vector(0x78,levelUp);
    base[-0x244/4]=upright; base[-0x25c/4]=pitch; base[-0x2c8/4]=yaw; base[-0x330/4]=4;
    PlaneInputInstructions output;
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "fld dword ptr [rdi - 0x88]\n"
        "fld dword ptr [rdi - 0x84]\n"
        "fld dword ptr [rdi - 0x38]\n"
        "fld dword ptr [rdi - 0x34]\n"
        "fld dword ptr [rdi - 0x80]\n"
        "fxch st(2)\n"
        "fmul st, st(4)\n"
        "fxch st(1)\n"
        "fmul st, st(3)\n"
        "fld dword ptr [rdi - 0x2c8]\n"
        "fld dword ptr [rdi - 0x244]\n"
        "fmul dword ptr [rdi - 0x25c]\n"
        "fxch st(3)\n"
        "faddp st(2), st\n"
        "fld dword ptr [rdi - 0x30]\n"
        "fmul st, st(4)\n"
        "faddp st(2), st\n"
        "fld dword ptr [rdi - 0x58]\n"
        "fxch st(2)\n"
        "fmul st, st(1)\n"
        "fld st(2)\n"
        "fmul dword ptr [rdi - 0x78]\n"
        "fxch st(3)\n"
        "fmulp st(7), st\n"
        "faddp st(3), st\n"
        "fld dword ptr [rdi - 0x54]\n"
        "fld dword ptr [rdi - 0x50]\n"
        "fxch st(4)\n"
        "fchs\n"
        "fxch st(6)\n"
        "fmul st, st(1)\n"
        "fxch st(5)\n"
        "fmul st, st(4)\n"
        "fxch st(1)\n"
        "fmul dword ptr [rdi - 0x74]\n"
        "fxch st(7)\n"
        "faddp st(5), st\n"
        "fxch st(3)\n"
        "fmul dword ptr [rdi - 0x70]\n"
        "fxch st(4)\n"
        "faddp st(3), st\n"
        "fxch st(1)\n"
        "faddp st(5), st\n"
        "fxch st(3)\n"
        "fmul dword ptr [rdi - 0x330]\n"
        "fxch st(4)\n"
        "faddp st(2), st\n"
        "fmul st, st(2)\n"
        "fxch st(1)\n"
        "fmul dword ptr [rdi - 0x25c]\n"
        "fld dword ptr [rdi - 0x244]\n"
        "fxch st(1)\n"
        "fadd st, st(0)\n"
        "faddp st(2), st\n"
        "fstp st(0)\n"
        "fstp tbyte ptr [rsi + 16]\n"
        "fstp st(0)\n"
        "fstp tbyte ptr [rsi]\n"
        ".att_syntax prefix\n"
        : : "D"(base), "S"(&output)
        : "memory", "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)", "st(6)", "st(7)");
    return output;
}

// ELF 002C1A3C..002C1A87; identical clamp/store in the other three plane dot arguments.
static float planeCosineInstructions(const Vec3& a, const Vec3& b)
{
    const float one=1, negativeOne=-1;
    float output;
    __asm__ volatile(
        "flds %3; flds 0(%1); flds 4(%1); fmuls 4(%2); fxch; fmuls 0(%2); "
        "flds %4; fxch; faddp %%st, %%st(2); flds 8(%1); fmuls 8(%2); "
        "faddp %%st, %%st(2); fxch; fucomi %%st(2); fcmovnbe %%st(2), %%st; "
        "fucomi %%st(1); fcmovbe %%st(1), %%st; fxch; fucomi %%st(1); "
        "ja 1f; fstp %%st(0); fucomi %%st(1); fcmovnbe %%st(1), %%st; "
        "fstp %%st(1); jmp 2f; 1: fstp %%st(1); fstp %%st(1); 2: fstps %0"
        : "=m"(output) : "r"(&a), "r"(&b), "m"(one), "m"(negativeOne),
          "m"(*(const float(*)[3])&a), "m"(*(const float(*)[3])&b)
        : "cc", "st", "st(1)", "st(2)", "st(3)");
    return output;
}

// ELF 002B5AF3..002B5B64: the second transform in EntryHeliAimAt::execute.
// Only addresses are relocated: EAX is the matrix, and -E8/-E4/-E0 are the vector.
static Vec3 heliTransformInstructions(const Vec3& input, const float* matrix)
{
    Vec3 output = input;
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "fld dword ptr [rsi]\n"
        "fld dword ptr [rsi + 4]\n"
        "fld dword ptr [rdi]\n"
        "fld dword ptr [rdi + 0x10]\n"
        "fld dword ptr [rsi + 8]\n"
        "fxch st(2)\n"
        "fmul st, st(4)\n"
        "fxch st(1)\n"
        "fmul st, st(3)\n"
        "fld dword ptr [rdi + 4]\n"
        "fxch st(2)\n"
        "faddp st(1), st\n"
        "fxch st(1)\n"
        "fmul st, st(4)\n"
        "fld dword ptr [rdi + 0x20]\n"
        "fxch st(5)\n"
        "fmul dword ptr [rdi + 8]\n"
        "fxch st(5)\n"
        "fmul st, st(3)\n"
        "faddp st(2), st\n"
        "fld dword ptr [rdi + 0x14]\n"
        "fmul st, st(4)\n"
        "fxch st(4)\n"
        "fmul dword ptr [rdi + 0x18]\n"
        "fxch st(1)\n"
        "faddp st(4), st\n"
        "fld dword ptr [rdi + 0x24]\n"
        "fxch st(5)\n"
        "faddp st(1), st\n"
        "fxch st(4)\n"
        "fmul st, st(2)\n"
        "fxch st(2)\n"
        "fmul dword ptr [rdi + 0x28]\n"
        "fxch st(1)\n"
        "fstp dword ptr [rsi]\n"
        "fxch st(2)\n"
        "faddp st(1), st\n"
        "fxch st(2)\n"
        "faddp st(1), st\n"
        "fxch st(1)\n"
        "fstp dword ptr [rsi + 4]\n"
        "fstp dword ptr [rsi + 8]\n"
        ".att_syntax prefix\n"
        : : "D"(matrix), "S"(&output)
        : "memory", "st", "st(1)", "st(2)", "st(3)", "st(4)", "st(5)");
    return output;
}

// ELF 002AC71C..002AC780 and the sibling trace-target expansions: no product reload.
static Vec3 traceTargetInstructions(const Vec3& origin, const Vec3& axis, float length, bool back)
{
    Vec3 output;
    if (back) {
        __asm__ volatile(
            "flds %3; fmuls 0(%2); fsubrs 0(%1); fstps 0(%0); "
            "flds %3; fmuls 4(%2); fsubrs 4(%1); fstps 4(%0); "
            "flds %3; fmuls 8(%2); fsubrs 8(%1); fstps 8(%0)"
            : : "r"(&output), "r"(&origin), "r"(&axis), "m"(length) : "memory", "st");
    } else {
        __asm__ volatile(
            "flds %3; fmuls 0(%2); fadds 0(%1); fstps 0(%0); "
            "flds %3; fmuls 4(%2); fadds 4(%1); fstps 4(%0); "
            "flds %3; fmuls 8(%2); fadds 8(%1); fstps 8(%0)"
            : : "r"(&output), "r"(&origin), "r"(&axis), "m"(length) : "memory", "st");
    }
    return output;
}

// ELF 002CF7F0..002CF80F / 002CED5C..002CEDA8: no intermediate stores.
static long double planeDotInstructions(const Vec3& a,const Vec3& b)
{
    long double result;
    __asm__ volatile("flds 4(%1); fmuls 4(%2); flds 0(%1); fmuls 0(%2); "
        "faddp; flds 8(%1); fmuls 8(%2); faddp; fstpt %0"
        :"=m"(result):"r"(&a),"r"(&b),"m"(*(const float(*)[3])&a),"m"(*(const float(*)[3])&b):"st","st(1)");
    return result;
}

// ELF 002CF014..002CF01E / 002CF630..002CF69B, with the sign constants relocated.
static float planeBankInstructions(float upright,float bank)
{
    float result;const float minusOne=-1;
    __asm__ volatile("fldz; flds %1; fucomip %%st(1); jb 1f; fstp %%st(0); flds %2; jmp 5f; "
        "1: flds %2; fucomip %%st(1); jbe 2f; fstp %%st(0); fld1; jmp 4f; "
        "2: flds %2; fxch; fucomi %%st(1); fstp %%st(1); jbe 4f; fstp %%st(0); flds %3; "
        "4: fld %%st(0); faddp; fsubs %2; 5: fstps %0"
        :"=m"(result):"m"(upright),"m"(bank),"m"(minusOne):"cc","st","st(1)");
    return result;
}

static void instructionCases()
{
    namespace plane=dice::hfe::ai::plane_arithmetic;
    namespace argument=dice::hfe::ai::library_argument_arithmetic;
    unsigned transformDiffers = 0, traceDiffers = 0, inputDiffers = 0, cosineDiffers = 0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i = 12; i < 4000; ++i) {
            const Vec3 v = {sample(i), sample(i+1), sample(i+2)};
            const Vec3 axis = {sample(i+3), sample(i+4), sample(i+5)};
            const Vec3 up={axis.y,v.x,v.z}, levelUp={v.z,axis.z,v.y};
            const auto inputs=plane::controlInputs(up,v,axis,levelUp,.37f,.21f,bf2x87::wide(.19f));
            const auto inputOracle=planeInputInstructions(up,v,axis,levelUp,.37f,.21f,.19f);
            equal("002CEF74..002CF07A pitch composition",inputs.pitch,inputOracle.pitch);
            equal("002CEF74..002CF072 yaw composition",inputs.yaw,inputOracle.yaw);
            inputDiffers += inputOracle.pitch != static_cast<float>(inputOracle.pitch);
            const Vec3 small={v.x/65536.0f,v.y/65536.0f,v.z/65536.0f};
            const Vec3 other={axis.x/65536.0f,axis.y/65536.0f,axis.z/65536.0f};
            const float cosine=planeCosineInstructions(small,other);
            equal("002CF80F yaw remains live",argument::dotYXZ(small,other),planeDotInstructions(small,other));
            equal("002C1A87/002C1B39/002C1FE6/002C20A8",
                plane::cosineArgument(argument::dotYXZ(small,other)),cosine);
            volatile float d0=small.x*other.x,d1=small.y*other.y,d2=small.z*other.z;
            volatile float d01=d1+d0, roundedDot=d01+d2;
            cosineDiffers += roundedDot != cosine;
            equal("002CF064 bank branch",plane::adjustedBank(-.37f,small.x),planeBankInstructions(-.37f,small.x));
            const float matrix[16] = {axis.x,axis.y,axis.z,0, v.z,v.x,v.y,0,
                                     v.y,axis.z,axis.x,0, 0,0,0,1};
            const Vec3 expected = heliTransformInstructions(v, matrix);
            const Vec3 actual = t::transform(v, matrix);
            equal("002B5B4E", actual.x, expected.x);
            equal("002B5B5E", actual.y, expected.y);
            equal("002B5B64", actual.z, expected.z);
            volatile float first = matrix[4]*v.y, second = matrix[0]*v.x;
            volatile float partial = first+second, third = matrix[8]*v.z;
            volatile float rounded = partial+third;
            transformDiffers += rounded != expected.x;
            for (bool back : {false, true}) {
                const Vec3 trace = t::traceTarget(v, axis, .03f, back);
                const Vec3 oracle = traceTargetInstructions(v, axis, .03f, back);
                equal("002AC75E/002AC12A X", trace.x, oracle.x);
                equal("002AC76C/002AC12A Y", trace.y, oracle.y);
                equal("002AC774/002AC12A Z", trace.z, oracle.z);
                volatile float product = .03f*axis.x;
                volatile float early = back ? v.x-product : product+v.x;
                traceDiffers += early != oracle.x;
            }
        }
    }
    equal("002B5AF3 transform binary32 intermediates differ", transformDiffers > 0, true);
    equal("002AC71C trace binary32 product differs", traceDiffers > 0, true);
    equal("002CF07A pitch composition is not binary32 exact", inputDiffers > 0, true);
    equal("002C1A87 argument binary32 intermediates differ", cosineDiffers > 0, true);
    std::fesetround(FE_TONEAREST);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    equal("002C1A73 unordered argument",plane::cosineArgument(bf2x87::wide(nan)),
        planeCosineInstructions({nan,0,0},{1,0,0}));
    equal("002CF01E unordered upright",plane::adjustedBank(nan,.37f),planeBankInstructions(nan,.37f));
    volatile float yaw=.1f,forwardThreshold=.9f;
    const Vec3 yawAxis={-std::ldexp(1.0f,-40),1,0},yawDirection={1,yaw,0};
    equal("002CEE4A yaw test precedes float spill",
        bf2x87::quietGreater(bf2x87::wide(.1f),argument::dotYXZ(yawAxis,yawDirection)),
        static_cast<long double>(.1f)>planeDotInstructions(yawAxis,yawDirection));
    equal("002CEE4A yaw boundary discriminates binary32",
        bf2x87::quietGreater(bf2x87::wide(.1f),argument::dotYXZ(yawAxis,yawDirection)),true);
    equal("002CEE4A early float hides yaw boundary",static_cast<float>(planeDotInstructions(yawAxis,yawDirection)),.1f);
    const Vec3 forward={std::ldexp(1.0f,-40),forwardThreshold,0},direction={1,1,0};
    equal("002CEE48 forward threshold precedes float spill",
        bf2x87::quietGreater(argument::dotYXZ(forward,direction),bf2x87::wide(.9f)),
        planeDotInstructions(forward,direction)>static_cast<long double>(.9f));
    equal("002CEE48 forward threshold discriminates binary32",
        bf2x87::quietGreater(argument::dotYXZ(forward,direction),bf2x87::wide(.9f)),true);
    equal("002CEE48 early float hides alignment boundary",static_cast<float>(planeDotInstructions(forward,direction)),.9f);
}
