; [TEMP] [CHOSEN, not recovered] Independent test oracles, never linked into the client.
OPTION CASEMAP:NONE
.const
referenceHalf REAL4 0.5
referenceDegrees REAL4 57.2957764
.code
PUBLIC render_reference_enter_pc24, render_reference_restore_control
render_reference_enter_pc24 PROC
    fnstcw WORD PTR [rcx]
    mov ax, WORD PTR [rcx]
    and ax, 0f0ffh
    or ax, 003fh
    mov WORD PTR [rsp+8], ax
    fldcw WORD PTR [rsp+8]
    ret
render_reference_enter_pc24 ENDP
render_reference_restore_control PROC
    mov WORD PTR [rsp+8], cx
    fldcw WORD PTR [rsp+8]
    ret
render_reference_restore_control ENDP
PUBLIC render_reference_tangent_reciprocal, render_reference_sincos_reciprocal
render_reference_tangent_reciprocal PROC
    movss DWORD PTR [rsp+8], xmm0
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0fcffh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fptan
    fstp st(0)
    fld1
    fdivrp st(1), st(0)
    fstp DWORD PTR [rsp+8]
    fldcw WORD PTR [rsp+16]
    movss xmm0, DWORD PTR [rsp+8]
    ret
render_reference_tangent_reciprocal ENDP
render_reference_sincos_reciprocal PROC
    movss DWORD PTR [rsp+8], xmm0
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0fcffh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fsincos
    fdiv st(0), st(1)
    fstp DWORD PTR [rsp+8]
    fstp st(0)
    fldcw WORD PTR [rsp+16]
    movss xmm0, DWORD PTR [rsp+8]
    ret
render_reference_sincos_reciprocal ENDP
PUBLIC render_reference_inverse_trig
render_reference_inverse_trig PROC
    movss DWORD PTR [rsp+8], xmm0
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0f0ffh
    or ax, 003fh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fld1
    fadd st(0), st(1)
    fld1
    fsub st(0), st(2)
    fmulp st(1), st(0)
    fsqrt
    test edx, edx
    jnz inverseSine
    fxch st(1)
inverseSine:
    fpatan
    cmp edx, 2
    jne inverseStore
    fmul referenceDegrees
inverseStore:
    fstp QWORD PTR [rsp+8]
    fldcw WORD PTR [rsp+16]
    movsd xmm0, QWORD PTR [rsp+8]
    ret
render_reference_inverse_trig ENDP
; XMM0 angle, RDX -> {sine, cosine}, both stores are binary32, at PC24.
PUBLIC render_reference_stored_sincos
render_reference_stored_sincos PROC
    movss DWORD PTR [rsp+8], xmm0
    fnstcw WORD PTR [rsp+16]
    mov ax, WORD PTR [rsp+16]
    and ax, 0f0ffh
    or ax, 003fh
    mov WORD PTR [rsp+18], ax
    fldcw WORD PTR [rsp+18]
    fld DWORD PTR [rsp+8]
    fsincos
    fstp DWORD PTR [rdx+4]
    fstp DWORD PTR [rdx]
    fldcw WORD PTR [rsp+16]
    ret
render_reference_stored_sincos ENDP
; inputs = {fov, aspect, near, far}. Independent replay of D3DX9_25 x86 0x00440609.
PUBLIC render_reference_perspective
render_reference_perspective PROC
    fnstcw WORD PTR [rsp+8]
    mov ax, WORD PTR [rsp+8]
    and ax, 0f0ffh
    or ax, 003fh
    mov WORD PTR [rsp+10], ax
    fldcw WORD PTR [rsp+10]
    pxor xmm0, xmm0
    movups XMMWORD PTR [rdx], xmm0
    movups XMMWORD PTR [rdx+16], xmm0
    movups XMMWORD PTR [rdx+32], xmm0
    movups XMMWORD PTR [rdx+48], xmm0
    fld DWORD PTR [rcx]
    fmul referenceHalf
    fstp DWORD PTR [rsp+12]
    fld DWORD PTR [rsp+12]
    fsincos
    fstp DWORD PTR [rsp+12]
    fstp DWORD PTR [rsp+16]
    fld DWORD PTR [rsp+12]
    fdiv DWORD PTR [rsp+16]
    fld DWORD PTR [rcx+4]
    fdivr st(0), st(1)
    fstp DWORD PTR [rdx]
    fstp DWORD PTR [rdx+20]
    fld DWORD PTR [rcx+12]
    fsub DWORD PTR [rcx+8]
    fdivr DWORD PTR [rcx+12]
    fst DWORD PTR [rdx+40]
    fmul DWORD PTR [rcx+8]
    fchs
    fstp DWORD PTR [rdx+56]
    mov DWORD PTR [rdx+44], 03f800000h
    fldcw WORD PTR [rsp+8]
    ret
render_reference_perspective ENDP
END
