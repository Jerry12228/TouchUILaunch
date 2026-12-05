#pragma once
#include "pp_api.hpp"
#include <cstdio>

namespace touchui::pp {
struct Fault {
    DWORD code{};uintptr_t pc{},rva{},access{},target{};
    uintptr_t rax{},rcx{},rdx{};
    const char* operation{};const char* subject{};
    int capture(EXCEPTION_POINTERS* info,HMODULE module)noexcept {
        if(info->ExceptionRecord->ExceptionCode==0xe06d7363)return EXCEPTION_CONTINUE_SEARCH;
        const auto& e=*info->ExceptionRecord;code=e.ExceptionCode;pc=reinterpret_cast<uintptr_t>(e.ExceptionAddress);
        rva=module_code(module,e.ExceptionAddress)?pc-reinterpret_cast<uintptr_t>(module):0;
        access=target=0;
        if((code==EXCEPTION_ACCESS_VIOLATION||code==EXCEPTION_IN_PAGE_ERROR)&&e.NumberParameters>=2) {
            access=e.ExceptionInformation[0];target=e.ExceptionInformation[1];
        }
        rax=info->ContextRecord->Rax;rcx=info->ContextRecord->Rcx;rdx=info->ContextRecord->Rdx;
        operation=current_operation;subject=current_subject;
        return EXCEPTION_EXECUTE_HANDLER;
    }
    std::string message()const {
        char text[640]{};
        std::snprintf(text,sizeof(text),
            "PP native fault: operation=%s subject=%s code=0x%08lX pc=0x%llX GameAssembly_RVA=0x%llX access=%llu target=0x%llX RAX=0x%llX RCX=0x%llX RDX=0x%llX",
            operation?operation:"unknown",subject?subject:"",static_cast<unsigned long>(code),
            static_cast<unsigned long long>(pc),static_cast<unsigned long long>(rva),
            static_cast<unsigned long long>(access),static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(rax),static_cast<unsigned long long>(rcx),static_cast<unsigned long long>(rdx));
        return text;
    }
};
}
