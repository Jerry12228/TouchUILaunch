#pragma once
#include "win_util.hpp"
#include <algorithm>
#include <cstring>
#include <span>
#include <optional>

namespace touchui::pp {
inline void require(bool ok,const char* message) {if(!ok)throw std::runtime_error(message);}
inline bool equal(const char* a,const char* b) {return a&&b&&std::strcmp(a,b)==0;}
inline constexpr size_t api_slots=236;
using Table=std::array<uintptr_t,api_slots>;
inline thread_local const char* current_operation="idle";
inline thread_local const char* current_subject="";
inline void note(const char* operation,const char* subject="")noexcept {current_operation=operation;current_subject=subject;}

struct ThreadStorage {uintptr_t holder_slot{};uintptr_t getter_import{};};
inline ThreadStorage parse_thread_storage(std::span<const uint8_t> code,uintptr_t address) {
    // PUSH RSI; SUB RSP,20h; MOV RAX,[RIP+holder]; MOV ECX,[RAX]; CALL [RIP+TlsGetValue].
    // The original dereferences holder without checking initialization first.
    constexpr uint8_t prefix[]={0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x05};
    require(code.size()>=20&&std::equal(std::begin(prefix),std::end(prefix),code.begin())&&
        code[12]==0x8b&&code[13]==0x08&&code[14]==0xff&&code[15]==0x15,
        "PP: unsupported current-thread TLS accessor ABI");
    int32_t holder{},getter{};std::memcpy(&holder,code.data()+8,4);std::memcpy(&getter,code.data()+16,4);
    return {address+12+static_cast<intptr_t>(holder),address+20+static_cast<intptr_t>(getter)};
}

// The exported ABI materializes a sequential table with LEA RAX,[RIP+disp32]
// and MOV [RCX+slot*8],RAX. Decode it instead of executing an unbounded writer
// against a guessed buffer size. No client address or external dump is used.
inline Table parse_api_table(std::span<const uint8_t> code,uintptr_t address) {
    Table result{};size_t at{};
    const auto fits=[&](size_t n){require(at<=code.size()&&n<=code.size()-at,"PP: truncated API table getter");};
    for(size_t i=0;i<api_slots;++i) {
        fits(7);
        require(code[at]==0x48&&code[at+1]==0x8d&&code[at+2]==0x05,"PP: unsupported API table LEA");
        int32_t relative{};std::memcpy(&relative,code.data()+at+3,4);
        result[i]=address+at+7+static_cast<intptr_t>(relative);at+=7;
        fits(3);require(code[at]==0x48&&code[at+1]==0x89,"PP: unsupported API table store");
        int32_t offset{};size_t length{};
        if(code[at+2]==0x01)length=3;
        else if(code[at+2]==0x41){fits(4);offset=static_cast<int8_t>(code[at+3]);length=4;}
        else if(code[at+2]==0x81){fits(7);std::memcpy(&offset,code.data()+at+3,4);length=7;}
        else throw std::runtime_error("PP: API table store does not target RCX");
        require(offset==static_cast<int32_t>(i*8),"PP: API table slot gap, overlap or ABI change");at+=length;
    }
    fits(1);require(code[at]==0xc3,"PP: API table size/terminator changed");
    return result;
}
inline bool module_code(HMODULE module,const void* address) {
    MEMORY_BASIC_INFORMATION memory{};
    return executable_pointer(address)&&VirtualQuery(address,&memory,sizeof(memory))==sizeof(memory)&&
        memory.Type==MEM_IMAGE&&memory.AllocationBase==module;
}
struct Api {
    HMODULE module{};
    void* (*domain_get)(){};
    const void** (*domain_get_assemblies)(void*,size_t*){};
    void* (*assembly_get_image)(const void*){};
    const char* (*image_get_name)(void*){};
    void* (*class_from_name)(void*,const char*,const char*){};
    void* (*class_from_type)(const void*){};
    const void* (*class_get_methods)(void*,void**){};
    void* (*class_get_fields)(void*,void**){};
    const char* (*method_get_name)(const void*){};
    uint32_t (*method_get_param_count)(const void*){};
    const void* (*method_get_param)(const void*,uint32_t){};
    const void* (*method_get_return_type)(const void*){};
    uint32_t (*method_get_flags)(const void*,uint32_t*){};
    bool (*method_is_generic)(const void*){};
    int (*type_get_type)(const void*){};
    bool (*type_is_byref)(const void*){};
    const char* (*field_get_name)(void*){};
    const void* (*field_get_type)(void*){};
    int (*field_get_flags)(void*){};
    void (*field_get_value)(void*,void*,void*){};
    void (*field_set_value)(void*,void*,void*){};
    void (*field_static_get_value)(void*,void*){};
    void* (*object_get_class)(void*){};
    void* (*runtime_invoke)(const void*,void*,void**,void**){};
    void* (*object_unbox)(void*){};
    void* (*thread_current)(){};
    const void* thread_key_storage{};
    void* current_thread()const {
        note("thread_current/TLS readiness");
        // Synthetic APIs have their own accessor. Production bind always
        // supplies the decoded storage and never calls the unsafe original.
        if(!thread_key_storage)return thread_current();
        void* holder{};SIZE_T read{};
        require(ReadProcessMemory(GetCurrentProcess(),thread_key_storage,&holder,sizeof(holder),&read)&&read==sizeof(holder),
            "PP: cannot read IL2CPP TLS storage");
        if(!holder)return nullptr;
        DWORD key{};
        require(ReadProcessMemory(GetCurrentProcess(),holder,&key,sizeof(key),&read)&&read==sizeof(key),
            "PP: cannot read IL2CPP TLS key");
        return key==TLS_OUT_OF_INDEXES?nullptr:TlsGetValue(key);
    }
    static Api bind(HMODULE module) {
        auto getter=GetProcAddress(module,"il2cpp_get_api_table");
        require(module_code(module,reinterpret_cast<void*>(getter)),"PP: missing executable il2cpp_get_api_table export");
        MEMORY_BASIC_INFORMATION memory{};
        require(VirtualQuery(getter,&memory,sizeof(memory))==sizeof(memory),"PP: cannot inspect API getter");
        const auto length=std::min<size_t>(4096,reinterpret_cast<uintptr_t>(memory.BaseAddress)+memory.RegionSize-reinterpret_cast<uintptr_t>(getter));
        std::vector<uint8_t> code(length);SIZE_T read{};
        require(ReadProcessMemory(GetCurrentProcess(),getter,code.data(),code.size(),&read)&&read==code.size(),"PP: cannot read API getter");
        const auto table=parse_api_table(code,reinterpret_cast<uintptr_t>(getter));
        for(auto entry:table)require(module_code(module,reinterpret_cast<void*>(entry)),"PP: API entry outside GameAssembly executable memory");
        require(table[32]==table[60]&&table[66]==table[157]&&table[210]==table[211],"PP: API alias contracts changed");
        Api a;a.module=module;
#define PP_API(member,slot) a.member=reinterpret_cast<decltype(a.member)>(table[slot])
        PP_API(domain_get,71);PP_API(domain_get_assemblies,73);PP_API(assembly_get_image,24);PP_API(image_get_name,210);
        PP_API(class_from_name,33);PP_API(class_from_type,32);PP_API(class_get_methods,43);PP_API(class_get_fields,37);
        PP_API(method_get_name,139);PP_API(method_get_param_count,145);PP_API(method_get_param,146);
        PP_API(method_get_return_type,137);PP_API(method_get_flags,149);PP_API(method_is_generic,142);
        PP_API(type_get_type,199);PP_API(type_is_byref,202);PP_API(field_get_name,82);PP_API(field_get_type,85);
        // Slots 89/91 are SetValue/StaticSetValue. Read APIs use 86/90;
        // mixing their direction writes into the game instead of our buffer.
        PP_API(field_get_flags,81);PP_API(field_get_value,86);PP_API(field_static_get_value,90);
        PP_API(field_set_value,89);PP_API(object_get_class,157);
        PP_API(runtime_invoke,170);PP_API(object_unbox,161);PP_API(thread_current,184);
#undef PP_API
        std::array<uint8_t,20> thread_code{};
        require(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a.thread_current),thread_code.data(),thread_code.size(),&read)&&read==thread_code.size(),
            "PP: cannot inspect IL2CPP current-thread accessor");
        const auto storage=parse_thread_storage(thread_code,reinterpret_cast<uintptr_t>(a.thread_current));
        MEMORY_BASIC_INFORMATION holder_memory{};
        require(VirtualQuery(reinterpret_cast<void*>(storage.holder_slot),&holder_memory,sizeof(holder_memory))==sizeof(holder_memory)&&
            holder_memory.Type==MEM_IMAGE&&holder_memory.AllocationBase==module,"PP: IL2CPP TLS storage outside GameAssembly");
        void* getter_function{};
        require(ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(storage.getter_import),&getter_function,sizeof(getter_function),&read)&&
            read==sizeof(getter_function)&&getter_function==reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"TlsGetValue")),
            "PP: current-thread accessor does not call TlsGetValue");
        a.thread_key_storage=reinterpret_cast<void*>(storage.holder_slot);
        return a;
    }
};
inline void* method_entry(const Api& a,const void* method) {
    // This table ABI uses {invoker,methodPointer,...}, unlike stock IL2CPP.
    void* entry{};SIZE_T read{};
    require(method&&ReadProcessMemory(GetCurrentProcess(),static_cast<const uint8_t*>(method)+8,&entry,sizeof(entry),&read)&&read==sizeof(entry),
        "PP: unreadable MethodInfo entry prefix");
    require(module_code(a.module,entry),"PP: invalid GameAssembly methodPointer at MethodInfo+8");
    return entry;
}
}
