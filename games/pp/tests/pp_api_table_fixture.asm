option casemap:none
extern __imp_TlsGetValue:qword
extern PPFixtureTLSHolder:qword
extern PPFixtureFieldGetValue:proc
extern PPFixtureStaticGetValue:proc
extern PPFixtureFieldSetValue:proc
extern PPFixtureFieldWriteTrap:proc
extern PPFixtureObjectGetClass:proc
public il2cpp_get_api_table

.code
PPFixtureNoop proc
    ret
PPFixtureNoop endp

; Match the observed accessor's first twenty bytes and unsafe dereference.
PPFixtureThreadCurrent proc
    push rsi
    sub rsp,20h
    mov rax,qword ptr [PPFixtureTLSHolder]
    mov ecx,dword ptr [rax]
    call qword ptr [__imp_TlsGetValue]
    add rsp,20h
    pop rsi
    ret
PPFixtureThreadCurrent endp

; The production binder decodes this export, without executing its writer.
il2cpp_get_api_table proc
slot = 0
rept 236
    if slot eq 184
        lea rax,PPFixtureThreadCurrent
    else
        if slot eq 66
            lea rax,PPFixtureObjectGetClass
        elseif slot eq 157
            lea rax,PPFixtureObjectGetClass
        elseif slot eq 86
            lea rax,PPFixtureFieldGetValue
        elseif slot eq 90
            lea rax,PPFixtureStaticGetValue
        elseif slot eq 89
            lea rax,PPFixtureFieldSetValue
        elseif slot eq 91
            lea rax,PPFixtureFieldWriteTrap
        else
            lea rax,PPFixtureNoop
        endif
    endif
    mov qword ptr [rcx+slot*8],rax
slot = slot+1
endm
    ret
il2cpp_get_api_table endp
end
