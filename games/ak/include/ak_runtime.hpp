#pragma once
#include "win_util.hpp"
#include "ak_scan.hpp"
#include <cstring>
#include <optional>
#include <algorithm>

namespace touchui::ak {
inline void require(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
inline bool readable_cstring(const char* text,size_t limit=256) {
    if(!text)return false;
    auto cursor=reinterpret_cast<const uint8_t*>(text);
    while(limit) {
        MEMORY_BASIC_INFORMATION memory{};
        if(!VirtualQuery(cursor,&memory,sizeof(memory))||memory.State!=MEM_COMMIT||
            (memory.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto end=static_cast<const uint8_t*>(memory.BaseAddress)+memory.RegionSize;
        while(limit&&cursor<end) {
            if(!*cursor)return true;
            ++cursor;--limit;
        }
    }
    return false;
}
inline bool equal(const char* a,const char* b) {return readable_cstring(a)&&readable_cstring(b)&&std::strcmp(a,b)==0;}
struct Api {
    HMODULE module{};
    void* (*domain_get)(){};
    const void** (*domain_get_assemblies)(void*,size_t*){};
    void* (*assembly_get_image)(const void*){};
    const char* (*image_get_name)(void*){};
    void* (*class_from_name)(void*,const char*,const char*){};
    const char* (*class_get_name)(void*){};
    void* (*class_get_nested_types)(void*,void**){};
    const void* (*class_get_methods)(void*,void**){};
    const char* (*method_get_name)(const void*){};
    uint32_t (*method_get_param_count)(const void*){};
    const void* (*method_get_return_type)(const void*){};
    bool (*method_is_instance)(const void*){};
    bool (*method_is_generic)(const void*){};
    int (*type_get_type)(const void*){};
    int32_t (*class_value_size)(void*,uint32_t*){};
    void* (*class_get_field_from_name)(void*,const char*){};
    size_t (*field_get_offset)(void*){};
    void* (*runtime_invoke)(const void*,void*,void**,void**){};
    void* (*object_unbox)(void*){};
    void* (*thread_current)(){};
    void* (*resolve_icall)(const char*){};
    static Api bind(HMODULE module) {
        Api a;a.module=module;require(module!=nullptr,"AK: GameAssembly unavailable");
#define AK_API(member) a.member=reinterpret_cast<decltype(a.member)>(GetProcAddress(module,"il2cpp_" #member)); \
        require(a.member!=nullptr,"AK: missing il2cpp_" #member)
        AK_API(domain_get);AK_API(domain_get_assemblies);AK_API(assembly_get_image);AK_API(image_get_name);
        AK_API(class_from_name);AK_API(class_get_name);AK_API(class_get_nested_types);AK_API(class_get_methods);
        AK_API(method_get_name);AK_API(method_get_param_count);AK_API(method_get_return_type);
        AK_API(method_is_instance);AK_API(method_is_generic);AK_API(type_get_type);
        AK_API(class_value_size);AK_API(class_get_field_from_name);AK_API(field_get_offset);
        AK_API(runtime_invoke);AK_API(object_unbox);AK_API(thread_current);AK_API(resolve_icall);
#undef AK_API
        return a;
    }
};
struct Range {uintptr_t start{},end{};};
inline Range function_range(void* entry) {
    DWORD64 base{};
    const auto address=reinterpret_cast<uintptr_t>(entry);
    auto function=RtlLookupFunctionEntry(address,&base,nullptr);
    // These preserved methods are non-leaf IL2CPP functions with unwind data.
    require(function!=nullptr,"AK: preserved PC caller lacks unwind bounds");
    return {base+function->BeginAddress,base+function->EndAddress};
}
inline void* method_entry(const Api& a,const void* method) {
    void* entry{};if(method)std::memcpy(&entry,method,sizeof(entry));
    MEMORY_BASIC_INFORMATION memory{};
    require(executable_pointer(entry)&&VirtualQuery(entry,&memory,sizeof(memory))==sizeof(memory)&&
        memory.Type==MEM_IMAGE&&memory.AllocationBase==a.module,"AK: invalid GameAssembly MethodInfo entry");
    return entry;
}
struct Contract {
    const void* mode_method{};
    void* mode_entry{};
    std::vector<Range> preserved;
    int (*frame)(){};
    int (*width)(){};
    int (*height)(){};
    void* count{};
    void* touch{};
    void* supported{};
};

// Keep confirmed non-UI uses on their original PC path. Match method identity
// through live metadata and native unwind ranges, not build-specific RVAs.
inline void (*trace_hook)(const char*){};
inline void trace(const char* message) {if(trace_hook)trace_hook(message);}
inline std::optional<Contract> resolve(const Api& a) {
    trace("AK resolve: domain_get");
    auto domain=a.domain_get();if(!domain)return {};
    trace("AK resolve: domain_get_assemblies");
    size_t count{};auto assemblies=a.domain_get_assemblies(domain,&count);
    require(count<=4096,"AK: invalid assembly count");
    if(!assemblies||!count)return {};
    void* common{};void* engine{};
    trace("AK resolve: enumerate assembly images");
    for(size_t i=0;i<count;++i) {
        auto image=a.assembly_get_image(assemblies[i]);if(!image)continue;
        const auto name=a.image_get_name(image);
        if(name&&!readable_cstring(name))return {};
        if(equal(name,"Torappu.Common.dll")||equal(name,"Torappu.Common")) {
            require(!common||common==image,"AK: ambiguous Torappu.Common image");common=image;
        }
        if(equal(name,"UnityEngine.InputLegacyModule.dll")||equal(name,"UnityEngine.InputLegacyModule"))engine=image;
    }
    if(!common||!engine)return {};
    trace("AK resolve: DeviceInfoUtil");
    auto device=a.class_from_name(common,"Torappu","DeviceInfoUtil");
    require(device!=nullptr,"AK: missing Torappu.DeviceInfoUtil");
    Contract c;void* iterator{};
    trace("AK resolve: IsPCMode methods");
    while(auto m=a.class_get_methods(device,&iterator)) {
        const auto method_name=a.method_get_name(m);
        if(method_name&&!readable_cstring(method_name))return {};
        if(!equal(method_name,"IsPCMode")||a.method_is_instance(m)||a.method_is_generic(m)||
            a.method_get_param_count(m)!=0||a.type_get_type(a.method_get_return_type(m))!=0x02)continue;
        require(!c.mode_method,"AK: ambiguous static bool IsPCMode()");c.mode_method=m;
    }
    require(c.mode_method!=nullptr,"AK: missing static bool IsPCMode()");
    trace("AK resolve: IsPCMode method entry");
    c.mode_entry=method_entry(a,c.mode_method);
    if(game_assembly_module(a.module)) {
        trace("AK resolve: IsPCMode signature");
        auto scanned=scan_is_pc_mode(a.module);
        require(scanned!=nullptr,"AK: IsPCMode signature not found");
        require(scanned==c.mode_entry,"AK: IsPCMode signature disagrees with metadata");
        c.mode_entry=scanned;
    }
    const auto add_method=[&](void* klass,const char* name,bool optional=false) {
        bool found{};void* it{};
        while(auto m=a.class_get_methods(klass,&it)) {
            const auto method_name=a.method_get_name(m);
            if(method_name&&!readable_cstring(method_name))return false;
            if(!equal(method_name,name))continue;
            require(!found,"AK: ambiguous preserved PC caller");found=true;
            c.preserved.push_back(function_range(method_entry(a,m)));
        }
        require(found||optional,"AK: missing preserved PC caller");
        return true;
    };
    // The first nine are direct calls established by the recovered metadata/IDA.
    // CameraGyroController kept IsPCMode checks on 37.7.41; the 2026-11-22 CN
    // client removed those methods, so they are preserved only when present.
    struct Preserved {const char* ns;const char* klass;const char* method;bool optional;};
    constexpr Preserved keep[]={
        {"Torappu.Network","Networker","CheckIfUseBestHttp",false},
        {"Torappu.Resource","HotUpdater","_UsePCFullResourceMode",false},
        {"Torappu.Grading","GradingController","GetCurrentPlatform",false},
        {"Torappu","FpsCacheSingleton","_ApplyEntity",false},
        {"Torappu","AudioManager","OnApplicationFocus",false},
        {"Torappu.LocalTrack","LocalTrackGenerator","_PCKeySettingTracks",false},
        {"Torappu.Gyro","CameraGyroController","IsGyroSupported",true},
        {"Torappu.Gyro","CameraGyroController","_EnableAutoUpdate",true},
        {"Torappu.Gyro","StandaloneGyroSimulator","IsSupported",false},
    };
    void* game{};
    for(size_t i=0;i<count;++i) {
        auto image=a.assembly_get_image(assemblies[i]);
        if(image&&equal(a.image_get_name(image),"Assembly-CSharp.dll"))game=image;
    }
    if(!game)return {};
    trace("AK resolve: preserved PC callers");
    for(const auto& k:keep) {
        auto klass=a.class_from_name(common,k.ns,k.klass);
        if(!klass)klass=a.class_from_name(game,k.ns,k.klass);
        require(klass!=nullptr,"AK: missing preserved PC type");
        if(!add_method(klass,k.method,k.optional))return {};
    }
    trace("AK resolve: Networker nested callers");
    auto network=a.class_from_name(common,"Torappu.Network","Networker");
    require(network!=nullptr,"AK: missing Networker");iterator=nullptr;
    // Nested coroutine/PostRetryContext calls also retain their native PC path.
    unsigned nested_count{};
    while(auto nested=a.class_get_nested_types(network,&iterator)) {
        const auto name=a.class_get_name(nested);
        if(name&&!readable_cstring(name))return {};
        if(equal(name,"PostRetryContext")){if(!add_method(nested,"Init"))return {};++nested_count;}
        if(name&&(std::strncmp(name,"<_PostImpl>d__",sizeof("<_PostImpl>d__")-1)==0||
            std::strncmp(name,"<_PostWithProperNetworkUtil>d__",sizeof("<_PostWithProperNetworkUtil>d__")-1)==0)) {
            if(!add_method(nested,"MoveNext"))return {};++nested_count;
        }
    }
    require(nested_count==3,"AK: Networker preserved coroutine contracts changed");
    trace("AK resolve: UnityEngine.Touch layout");
    auto touch=a.class_from_name(engine,"UnityEngine","Touch");
    require(touch!=nullptr,"AK: missing UnityEngine.Touch");uint32_t alignment{};
    require(a.class_value_size(touch,&alignment)==68,"AK: unsupported UnityEngine.Touch size");
    auto finger=a.class_get_field_from_name(touch,"m_FingerId");
    require(finger!=nullptr,"AK: missing Touch.m_FingerId");
    const auto first=a.field_get_offset(finger);
    constexpr struct {const char* name;size_t offset;} fields[]={
        {"m_Position",4},{"m_RawPosition",12},{"m_PositionDelta",20},
        {"m_TimeDelta",28},{"m_TapCount",32},{"m_Phase",36},{"m_Type",40},
    };
    for(const auto& f:fields) {
        auto field=a.class_get_field_from_name(touch,f.name);
        require(field&&a.field_get_offset(field)==first+f.offset,"AK: unsupported UnityEngine.Touch field layout");
    }
    trace("AK resolve: Unity input/time/screen icalls");
    const auto icall=[&](const char* name) {
        auto value=a.resolve_icall(name);require(executable_pointer(value),"AK: unresolved Unity input/time/screen icall");return value;
    };
    c.count=icall("UnityEngine.Input::get_touchCount()");
    c.touch=icall("UnityEngine.Input::GetTouch_Injected(System.Int32,UnityEngine.Touch&)");
    c.supported=icall("UnityEngine.Input::get_touchSupported()");
    c.frame=reinterpret_cast<decltype(c.frame)>(icall("UnityEngine.Time::get_frameCount()"));
    c.width=reinterpret_cast<decltype(c.width)>(icall("UnityEngine.Screen::get_width()"));
    c.height=reinterpret_cast<decltype(c.height)>(icall("UnityEngine.Screen::get_height()"));
    return c;
}
}
