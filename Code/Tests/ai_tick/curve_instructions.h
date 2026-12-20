// [TEMP] [CHOSEN, not recovered] Original curve interpolation instructions.
#pragma once
// ELF 0036F558..0036F5A5; supplied table is a fixture, not the initialized engine table.
static long double curveInstructions(float x, const float* values)
{
    if (!std::isfinite(x) || x<0) return 0;
    if (x>=1) return 1;
    float slots[5]={x,100,1,0,0};
    long double result;
    __asm__ volatile(
        ".intel_syntax noprefix\n"
        "fld dword ptr [rsi]\n"
        "fmul dword ptr [rsi + 4]\n"
        "fst dword ptr [rsi + 12]\n"
        "movss xmm0, dword ptr [rsi + 12]\n"
        "cvttss2si eax, xmm0\n"
        "cvtsi2ss xmm0, eax\n"
        "movss dword ptr [rsi + 16], xmm0\n"
        "fld dword ptr [rsi + 16]\n"
        "fsubp st(1), st\n"
        "fld dword ptr [rsi + 8]\n"
        "fsub st, st(1)\n"
        "fxch st(1)\n"
        "fmul dword ptr [rdi + 4*rax + 4]\n"
        "fxch st(1)\n"
        "fmul dword ptr [rdi + 4*rax]\n"
        "faddp st(1), st\n"
        "fstp tbyte ptr [rdx]\n"
        ".att_syntax prefix\n"
        : : "D"(values), "S"(slots), "d"(&result)
        : "memory", "eax", "xmm0", "st", "st(1)");
    return result;
}

