// [TEMP] [CHOSEN, not recovered] Instruction oracle for the contact arithmetic.
// ELF 08365D49..08366098 and 08366460..0836653C, from the original ia-32 image.
// Only pointer/register widths and scratch addresses are relocated. Finite inputs with a
// positive maximum cannot take SQRTF fallback; UD2 refuses that unmodelled path visibly.
#pragma once
#if !defined(_MSC_VER) && defined(__x86_64__)
extern "C" void bf2ContactImpulseOracle(const float* contact,const float* tuning,float* out);
#if defined(__APPLE__)
#define BF2_CONTACT_ORACLE_SYMBOL "_bf2ContactImpulseOracle"
#else
#define BF2_CONTACT_ORACLE_SYMBOL "bf2ContactImpulseOracle"
#endif
asm(".text\n.globl " BF2_CONTACT_ORACLE_SYMBOL "\n" BF2_CONTACT_ORACLE_SYMBOL ":\n"
R"ASM(
.intel_syntax noprefix
    push rbp
    push rbx
    push r12
    sub rsp, 0x220
    mov rbx, rdi
    mov r11, rsi
    mov r12, rdx
    lea r8, [rsp + 0x200]
    xor ecx, ecx
    movss xmm0, dword ptr [r11]
    movss dword ptr [r8 - 0x174], xmm0
Lbf2response_8365d49:
    fld	dword ptr [rbx + 0x24]
Lbf2response_8365d4c:
    mov	dword ptr [r8 - 0x1bc], ecx
Lbf2response_8365d52:
    lea rax, [rbx + 0x18]
Lbf2response_8365d55:
    lea rsi, [rbx + 0xc]
Lbf2response_8365d58:
    fld	dword ptr [r8 - 0x1bc]
Lbf2response_8365d5e:
    fld	dword ptr [rbx + 0x18]
Lbf2response_8365d61:
    fld	dword ptr [rax + 0x8]
Lbf2response_8365d64:
    fxch	st(3)
Lbf2response_8365d66:
    fucomi	st, st(2)
Lbf2response_8365d68:
    fcmovbe	st, st(2)
Lbf2response_8365d6a:
    fstp	st(2)
Lbf2response_8365d6c:
    fld	dword ptr [rax + 0x4]
Lbf2response_8365d6f:
    fxch	st(1)
Lbf2response_8365d71:
    fmul	st, st(2)
Lbf2response_8365d73:
    fxch	st(1)
Lbf2response_8365d75:
    fmul	st, st(2)
Lbf2response_8365d77:
    fxch	st(3)
Lbf2response_8365d79:
    fmul	st, st(2)
Lbf2response_8365d7b:
    fxch	st(1)
Lbf2response_8365d7d:
    fst	dword ptr [r8 - 0x148]
Lbf2response_8365d83:
    fmul	dword ptr [r8 - 0x174]
Lbf2response_8365d89:
    fxch	st(3)
Lbf2response_8365d8b:
    fst	dword ptr [r8 - 0x144]
Lbf2response_8365d91:
    fxch	st(1)
Lbf2response_8365d93:
    fst	dword ptr [r8 - 0x140]
Lbf2response_8365d99:
    fxch	st(1)
Lbf2response_8365d9b:
    fmul	dword ptr [r8 - 0x174]
Lbf2response_8365da1:
    fxch	st(1)
Lbf2response_8365da3:
    fmul	dword ptr [r8 - 0x174]
Lbf2response_8365da9:
    fxch	st(3)
Lbf2response_8365dab:
    fst	dword ptr [r8 - 0x158]
Lbf2response_8365db1:
    fst	dword ptr [r8 - 0x168]
Lbf2response_8365db7:
    fxch	st(1)
Lbf2response_8365db9:
    fst	dword ptr [r8 - 0x154]
Lbf2response_8365dbf:
    fst	dword ptr [r8 - 0x164]
Lbf2response_8365dc5:
    fxch	st(3)
Lbf2response_8365dc7:
    fst	dword ptr [r8 - 0x150]
Lbf2response_8365dcd:
    fst	dword ptr [r8 - 0x160]
Lbf2response_8365dd3:
    fld	dword ptr [rbx + 0x24]
Lbf2response_8365dd6:
    fmulp	st(3), st
Lbf2response_8365dd8:
    fld	dword ptr [rbx + 0x28]
Lbf2response_8365ddb:
    fxch	st(3)
Lbf2response_8365ddd:
    fmul	dword ptr [r8 - 0x174]
Lbf2response_8365de3:
    fxch	st(3)
Lbf2response_8365de5:
    fstp	dword ptr [r8 - 0x17c]
Lbf2response_8365deb:
    fld	dword ptr [rbx + 0x2c]
Lbf2response_8365dee:
    fstp	dword ptr [r8 - 0x180]
Lbf2response_8365df4:
    fld	dword ptr [rbx + 0xc]
Lbf2response_8365df7:
    fld	dword ptr [rsi + 0x4]
Lbf2response_8365dfa:
    fld	dword ptr [rsi + 0x8]
Lbf2response_8365dfd:
    fxch	st(2)
Lbf2response_8365dff:
    fmul	st, st(5)
Lbf2response_8365e01:
    fxch	st(1)
Lbf2response_8365e03:
    fmul	st, st(5)
Lbf2response_8365e05:
    fxch	st(2)
Lbf2response_8365e07:
    fmul	st, st(5)
Lbf2response_8365e09:
    fxch	st(4)
Lbf2response_8365e0b:
    fsub	st, st(1)
Lbf2response_8365e0d:
    fxch	st(6)
Lbf2response_8365e0f:
    fsub	st, st(2)
Lbf2response_8365e11:
    fxch	st(1)
Lbf2response_8365e13:
    fstp	dword ptr [r8 - 0x148]
Lbf2response_8365e19:
    fxch	st(2)
Lbf2response_8365e1b:
    fsub	st, st(3)
Lbf2response_8365e1d:
    fxch	st(5)
Lbf2response_8365e1f:
    fst	dword ptr [r8 - 0x158]
Lbf2response_8365e25:
    fmul	st, st(0)
Lbf2response_8365e27:
    fxch	st(2)
Lbf2response_8365e29:
    fst	dword ptr [r8 - 0x154]
Lbf2response_8365e2f:
    fmul	st, st(0)
Lbf2response_8365e31:
    fxch	st(5)
Lbf2response_8365e33:
    fst	dword ptr [r8 - 0x150]
Lbf2response_8365e39:
    fmul	st, st(0)
Lbf2response_8365e3b:
    fxch	st(2)
Lbf2response_8365e3d:
    faddp	st(5), st
Lbf2response_8365e3f:
    fld	dword ptr [r11 + 20]
Lbf2response_8365e45:
    fxch	st(1)
Lbf2response_8365e47:
    fstp	dword ptr [r8 - 0x144]
Lbf2response_8365e4d:
    fxch	st(4)
Lbf2response_8365e4f:
    faddp	st(1), st
Lbf2response_8365e51:
    fxch	st(1)
Lbf2response_8365e53:
    fstp	dword ptr [r8 - 0x140]
Lbf2response_8365e59:
    fucomi	st, st(2)
Lbf2response_8365e5b:
    fstp	st(2)
Lbf2response_8365e5d:
    jbe Lbf2response_8366520
Lbf2response_8365e63:
    fld	st(1)
Lbf2response_8365e65:
    fsqrt
Lbf2response_8365e67:
    fucomi	st, st(0)
Lbf2response_8365e69:
    jp Lbf2response_8366500
Lbf2response_8365e6f:
    jne Lbf2response_8366500
Lbf2response_8365e75:
    fstp	st(2)
Lbf2response_8365e77:
    fld	dword ptr [r8 - 0x160]
Lbf2response_8365e7d:
    fld1
Lbf2response_8365e7f:
    fld	st(0)
Lbf2response_8365e81:
    movss	xmm0, dword ptr [r11 + 28]
Lbf2response_8365e89:
    fdivrp	st(4), st
Lbf2response_8365e8b:
    fld	dword ptr [r8 - 0x158]
Lbf2response_8365e91:
    fxch	st(2)
Lbf2response_8365e93:
    fst	dword ptr [r8 - 0x140]
Lbf2response_8365e99:
    fmul	st, st(0)
Lbf2response_8365e9b:
    fxch	st(2)
Lbf2response_8365e9d:
    fmul	st, st(4)
Lbf2response_8365e9f:
    fstp	dword ptr [r8 - 0x158]
Lbf2response_8365ea5:
    fld	dword ptr [r8 - 0x154]
Lbf2response_8365eab:
    fmul	st, st(4)
Lbf2response_8365ead:
    fxch	st(4)
Lbf2response_8365eaf:
    fmul	dword ptr [r8 - 0x150]
Lbf2response_8365eb5:
    fxch	st(4)
Lbf2response_8365eb7:
    fstp	dword ptr [r8 - 0x154]
Lbf2response_8365ebd:
    fld	dword ptr [r8 - 0x164]
Lbf2response_8365ec3:
    fxch	st(4)
Lbf2response_8365ec5:
    fstp	dword ptr [r8 - 0x150]
Lbf2response_8365ecb:
    fld	dword ptr [r8 - 0x168]
Lbf2response_8365ed1:
    fxch	st(4)
Lbf2response_8365ed3:
    fst	dword ptr [r8 - 0x144]
Lbf2response_8365ed9:
    fmul	st, st(0)
Lbf2response_8365edb:
    fxch	st(4)
Lbf2response_8365edd:
    fst	dword ptr [r8 - 0x148]
Lbf2response_8365ee3:
    fmul	st, st(0)
Lbf2response_8365ee5:
    faddp	st(4), st
Lbf2response_8365ee7:
    fxch	st(3)
Lbf2response_8365ee9:
    faddp	st(1), st
Lbf2response_8365eeb:
    fld	dword ptr [r11 + 32]
Lbf2response_8365ef1:
    fld	st(1)
Lbf2response_8365ef3:
    fsub	st, st(4)
Lbf2response_8365ef5:
    fstp	dword ptr [r8 - 0x1bc]
Lbf2response_8365efb:
    movss	xmm1, dword ptr [r8 - 0x1bc]
Lbf2response_8365f03:
    andnps	xmm0, xmm1
Lbf2response_8365f06:
    movss	dword ptr [r8 - 0x1bc], xmm0
Lbf2response_8365f0e:
    fld	dword ptr [r8 - 0x1bc]
Lbf2response_8365f14:
    fxch	st(1)
Lbf2response_8365f16:
    fucomi	st, st(1)
Lbf2response_8365f18:
    fstp	st(1)
Lbf2response_8365f1a:
    ja Lbf2response_83664f0
Lbf2response_8365f20:
    fld	st(1)
Lbf2response_8365f22:
    fabs
Lbf2response_8365f24:
    fxch	st(1)
Lbf2response_8365f26:
    fucompi	st, st(1)
Lbf2response_8365f28:
    fstp	st(0)
Lbf2response_8365f2a:
    jbe Lbf2response_8366480
Lbf2response_8365f30:
    fstp	st(0)
Lbf2response_8365f32:
    mov	eax, 0x0
Lbf2response_8365f37:
    mov	dword ptr [r8 - 0x148], eax
Lbf2response_8365f3d:
    mov	dword ptr [r8 - 0x144], eax
Lbf2response_8365f43:
    mov	dword ptr [r8 - 0x140], eax
Lbf2response_8365f49:
    nop
Lbf2response_8365f50:
    fld	dword ptr [rsi]
Lbf2response_8365f52:
    lea rax, [r11 + 4]
Lbf2response_8365f57:
    fld	dword ptr [rsi + 0x4]
Lbf2response_8365f5a:
    fmul	dword ptr [r8 - 0x144]
Lbf2response_8365f60:
    fxch	st(1)
Lbf2response_8365f62:
    fmul	dword ptr [r8 - 0x148]
Lbf2response_8365f68:
    faddp	st(1), st
Lbf2response_8365f6a:
    fld	dword ptr [rsi + 0x8]
Lbf2response_8365f6d:
    fmul	dword ptr [r8 - 0x140]
Lbf2response_8365f73:
    faddp	st(1), st
Lbf2response_8365f75:
    fld	st(0)
Lbf2response_8365f77:
    fmul	st, st(1)
Lbf2response_8365f79:
    fmulp	st(1), st
Lbf2response_8365f7b:
    fsubr	st, st(2)
Lbf2response_8365f7d:
    fmul	dword ptr [r8 - 0x180]
Lbf2response_8365f83:
    fst	dword ptr [r8 - 0x180]
Lbf2response_8365f89:
    fmul	dword ptr [rax]
Lbf2response_8365f8b:
    fstp	dword ptr [r8 - 0x180]
Lbf2response_8365f91:
    fld	dword ptr [r8 - 0x17c]
Lbf2response_8365f97:
    lea rax, [r11 + 8]
Lbf2response_8365f9c:
    fld	dword ptr [r8 - 0x180]
Lbf2response_8365fa2:
    fld	dword ptr [r8 - 0x180]
Lbf2response_8365fa8:
    fxch	st(2)
Lbf2response_8365faa:
    fmul	dword ptr [rax]
Lbf2response_8365fac:
    fxch	st(1)
Lbf2response_8365fae:
    lea rax, [r11 + 12]
Lbf2response_8365fb3:
    fmul	dword ptr [r8 - 0x158]
Lbf2response_8365fb9:
    fxch	st(2)
Lbf2response_8365fbb:
    fmul	dword ptr [r8 - 0x150]
Lbf2response_8365fc1:
    fxch	st(4)
Lbf2response_8365fc3:
    faddp	st(1), st
Lbf2response_8365fc5:
    fld	dword ptr [r8 - 0x180]
Lbf2response_8365fcb:
    fmul	dword ptr [r8 - 0x154]
Lbf2response_8365fd1:
    fxch	st(3)
Lbf2response_8365fd3:
    fmul	st, st(1)
Lbf2response_8365fd5:
    fxch	st(1)
Lbf2response_8365fd7:
    fstp	dword ptr [r8 - 0x17c]
Lbf2response_8365fdd:
    fxch	st(1)
Lbf2response_8365fdf:
    fst	dword ptr [r8 - 0x128]
Lbf2response_8365fe5:
    fxch	st(3)
Lbf2response_8365fe7:
    fst	dword ptr [r8 - 0x120]
Lbf2response_8365fed:
    fxch	st(2)
Lbf2response_8365fef:
    fst	dword ptr [r8 - 0x124]
Lbf2response_8365ff5:
    fld	dword ptr [rsi]
Lbf2response_8365ff7:
    faddp	st(4), st
Lbf2response_8365ff9:
    fld	dword ptr [rsi + 0x4]
Lbf2response_8365ffc:
    faddp	st(1), st
Lbf2response_8365ffe:
    fld	dword ptr [rsi + 0x8]
Lbf2response_8366001:
    fxch	st(4)
Lbf2response_8366003:
    fst	dword ptr [r8 - 0x138]
Lbf2response_8366009:
    fmul	st, st(2)
Lbf2response_836600b:
    fxch	st(4)
Lbf2response_836600d:
    faddp	st(3), st
Lbf2response_836600f:
    fst	dword ptr [r8 - 0x134]
Lbf2response_8366015:
    fmul	st, st(1)
Lbf2response_8366017:
    fxch	st(2)
Lbf2response_8366019:
    fst	dword ptr [r8 - 0x130]
Lbf2response_836601f:
    fmulp	st(1), st
Lbf2response_8366021:
    fxch	st(2)
Lbf2response_8366023:
    fst	dword ptr [r8 - 0x148]
Lbf2response_8366029:
    fmul	st, st(0)
Lbf2response_836602b:
    fxch	st(1)
Lbf2response_836602d:
    fst	dword ptr [r8 - 0x144]
Lbf2response_8366033:
    fmul	st, st(0)
Lbf2response_8366035:
    fxch	st(2)
Lbf2response_8366037:
    fst	dword ptr [r8 - 0x140]
Lbf2response_836603d:
    fmul	st, st(0)
Lbf2response_836603f:
    fxch	st(1)
Lbf2response_8366041:
    faddp	st(2), st
Lbf2response_8366043:
    faddp	st(1), st
Lbf2response_8366045:
    fld	dword ptr [rax]
Lbf2response_8366047:
    fld	st(0)
Lbf2response_8366049:
    fmul	st, st(1)
Lbf2response_836604b:
    fxch	st(2)
Lbf2response_836604d:
    fucomi	st, st(2)
Lbf2response_836604f:
    fstp	st(2)
Lbf2response_8366051:
    jbe Lbf2response_8366470
Lbf2response_8366057:
    fdivrp	st(1), st
Lbf2response_8366059:
    fld	st(0)
Lbf2response_836605b:
    fsqrt
Lbf2response_836605d:
    fucomi	st, st(0)
Lbf2response_836605f:
    jp Lbf2response_8366460
Lbf2response_8366065:
    jne Lbf2response_8366460
Lbf2response_836606b:
    fstp	st(1)
Lbf2response_836606d:
    fld	dword ptr [r8 - 0x148]
Lbf2response_8366073:
    fmul	st, st(1)
Lbf2response_8366075:
    fstp	dword ptr [r8 - 0x148]
Lbf2response_836607b:
    fld	dword ptr [r8 - 0x144]
Lbf2response_8366081:
    fmul	st, st(1)
Lbf2response_8366083:
    fxch	st(1)
Lbf2response_8366085:
    fmul	dword ptr [r8 - 0x140]
Lbf2response_836608b:
    fxch	st(1)
Lbf2response_836608d:
    fstp	dword ptr [r8 - 0x144]
Lbf2response_8366093:
    fstp	dword ptr [r8 - 0x140]
    jmp Lbf2response_8366099
Lbf2response_8366460:
    fstp	st(0)
Lbf2response_8366462:
    fstp	dword ptr [rsp]
Lbf2response_8366465:
    ud2
Lbf2response_836646a:
    jmp Lbf2response_836606d
Lbf2response_836646f:
    nop
Lbf2response_8366470:
    fstp	st(0)
Lbf2response_8366472:
    fstp	st(0)
Lbf2response_8366474:
    jmp Lbf2response_8366099
Lbf2response_8366479:
    nop
Lbf2response_8366480:
    fld	st(0)
Lbf2response_8366482:
    fsqrt
Lbf2response_8366484:
    fucomi	st, st(0)
Lbf2response_8366486:
    jp Lbf2response_83664c1
Lbf2response_8366488:
    jne Lbf2response_83664c1
Lbf2response_836648a:
    fstp	st(1)
Lbf2response_836648c:
    fld	st(2)
Lbf2response_836648e:
    fdivrp	st(1), st
Lbf2response_8366490:
    fld	dword ptr [r8 - 0x148]
Lbf2response_8366496:
    fmul	st, st(1)
Lbf2response_8366498:
    fstp	dword ptr [r8 - 0x148]
Lbf2response_836649e:
    fld	dword ptr [r8 - 0x144]
Lbf2response_83664a4:
    fmul	st, st(1)
Lbf2response_83664a6:
    fxch	st(1)
Lbf2response_83664a8:
    fmul	dword ptr [r8 - 0x140]
Lbf2response_83664ae:
    fxch	st(1)
Lbf2response_83664b0:
    fstp	dword ptr [r8 - 0x144]
Lbf2response_83664b6:
    fstp	dword ptr [r8 - 0x140]
Lbf2response_83664bc:
    jmp Lbf2response_8365f50
Lbf2response_83664c1:
    fstp	st(0)
Lbf2response_83664c3:
    fxch	st(1)
Lbf2response_83664c5:
    fstp	dword ptr [r8 - 0x1a8]
Lbf2response_83664cb:
    fxch	st(1)
Lbf2response_83664cd:
    fstp	dword ptr [r8 - 0x1b8]
Lbf2response_83664d3:
    fstp	dword ptr [rsp]
Lbf2response_83664d6:
    ud2
Lbf2response_83664db:
    fld	dword ptr [r8 - 0x1b8]
Lbf2response_83664e1:
    fld	dword ptr [r8 - 0x1a8]
Lbf2response_83664e7:
    fxch	st(1)
Lbf2response_83664e9:
    fxch	st(2)
Lbf2response_83664eb:
    jmp Lbf2response_836648c
Lbf2response_83664ed:
    nop
Lbf2response_83664f0:
    fstp	st(0)
Lbf2response_83664f2:
    fstp	st(0)
Lbf2response_83664f4:
    jmp Lbf2response_8365f50
Lbf2response_83664f9:
    nop
Lbf2response_8366500:
    fstp	st(0)
Lbf2response_8366502:
    fstp	dword ptr [r8 - 0x1a8]
Lbf2response_8366508:
    fstp	dword ptr [rsp]
Lbf2response_836650b:
    ud2
Lbf2response_8366510:
    fld	dword ptr [r8 - 0x1a8]
Lbf2response_8366516:
    jmp Lbf2response_8365e77
Lbf2response_836651b:
    nop
Lbf2response_836651c:
    nop
Lbf2response_8366520:
    fstp	st(1)
Lbf2response_8366522:
    mov	dword ptr [r8 - 0x158], ecx
Lbf2response_8366528:
    fld1
Lbf2response_836652a:
    fxch	st(1)
Lbf2response_836652c:
    mov	dword ptr [r8 - 0x154], ecx
Lbf2response_8366532:
    mov	dword ptr [r8 - 0x150], ecx
Lbf2response_8366538:
    jmp Lbf2response_8365f91
Lbf2response_8366099:
    mov eax, dword ptr [r8 - 0x148]
    mov dword ptr [r12], eax
    mov eax, dword ptr [r8 - 0x144]
    mov dword ptr [r12 + 4], eax
    mov eax, dword ptr [r8 - 0x140]
    mov dword ptr [r12 + 8], eax
    add rsp, 0x220
    pop r12
    pop rbx
    pop rbp
    ret
.att_syntax prefix
)ASM");
#undef BF2_CONTACT_ORACLE_SYMBOL
#endif
