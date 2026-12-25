option casemap:none
EXTERN nte_native_mobile_dispatch:PROC
PUBLIC native_mobile
.code
; Capture the caller's nonvolatile registers before C++ can reuse them.
; The original no-argument bool ABI and all nonvolatile registers survive.
native_mobile PROC FRAME
    sub rsp, 0A8h
    .allocstack 0A8h
    .endprolog
    mov rax, [rsp+0A8h]
    mov [rsp+20h], rax
    mov [rsp+40h], rbx
    mov [rsp+50h], rbp
    mov [rsp+58h], rsi
    mov [rsp+60h], rdi
    mov [rsp+88h], r12
    mov [rsp+90h], r13
    mov [rsp+98h], r14
    mov [rsp+0A0h], r15
    lea rcx, [rsp+20h]
    call nte_native_mobile_dispatch
    add rsp, 0A8h
    ret
native_mobile ENDP
END
