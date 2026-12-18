; [CHOSEN, not recovered] Windows x64 ABI for the retail x87 projection sequence.
; RendDX9 0x101C291B..0x101C2937. Restore the caller's control word after the stores.
OPTION CASEMAP:NONE
.const
halfAngle REAL4 0.5
one REAL4 1.0
.code
PUBLIC bf2_x87_perspective_scales, bf2_x87_cotangent
bf2_x87_perspective_scales PROC
    movss DWORD PTR [rsp+8], xmm0
    movss DWORD PTR [rsp+12], xmm1
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0fcffh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fmul halfAngle
    fptan
    fstp st(0)
    fdivr one
    fld st(0)
    fmul DWORD PTR [rsp+12]
    fstp DWORD PTR [r8]
    fstp DWORD PTR [r9]
    fldcw WORD PTR [rsp+16]
    ret
bf2_x87_perspective_scales ENDP
bf2_x87_cotangent PROC
    movss DWORD PTR [rsp+8], xmm0
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0fcffh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fcos
    fld DWORD PTR [rsp+8]
    fsin
    fdivp st(1), st(0)
    fstp DWORD PTR [rsp+8]
    fldcw WORD PTR [rsp+16]
    movss xmm0, DWORD PTR [rsp+8]
    ret
bf2_x87_cotangent ENDP
END
