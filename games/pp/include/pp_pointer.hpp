#pragma once
#include "pp_runtime.hpp"
#include <MinHook.h>
#include <cstdio>

namespace touchui::pp {
struct PointerContract {
    void* behavior{};void* device{};void* device_id{};void* virtual_touch{};void* physical_touch{};
    int32_t independent{};void* process{};void* route{};
};
inline void* image_named(const Api& a,const char* name) {
    auto domain=a.domain_get();if(!domain)return nullptr;
    size_t count{};auto assemblies=a.domain_get_assemblies(domain,&count);
    require(count<=4096,"PP: invalid pointer assembly count");if(!assemblies||!count)return nullptr;
    void* image{};
    for(size_t i=0;i<count;++i) {
        auto candidate=a.assembly_get_image(assemblies[i]);
        if(candidate&&equal(a.image_get_name(candidate),name)) {
            require(!image||image==candidate,"PP: ambiguous pointer assembly");image=candidate;
        }
    }
    return image;
}
inline std::optional<PointerContract> resolve_pointers(const Api& a) {
    require(a.field_set_value&&a.object_get_class,"PP: pointer field/class API missing");
    auto image=image_named(a,"Unity.InputSystem.dll");auto game=image_named(a,"Assembly-CSharp.dll");
    if(!image||!game)return {};
    auto module=a.class_from_name(image,"UnityEngine.InputSystem.UI","InputSystemUIInputModule");
    auto behavior=a.class_from_name(image,"UnityEngine.InputSystem.UI","UIPointerBehavior");
    auto control=a.class_from_name(image,"UnityEngine.InputSystem","InputControl");
    auto device=a.class_from_name(image,"UnityEngine.InputSystem","InputDevice");
    PointerContract c;
    c.virtual_touch=a.class_from_name(game,"miHoYo.HYG.Input","TouchScreenVirtualTouch");
    c.physical_touch=a.class_from_name(image,"UnityEngine.InputSystem","Touchscreen");
    require(module&&behavior&&control&&device&&c.virtual_touch&&c.physical_touch,"PP: pointer classes missing");
    c.behavior=field(a,module,"m_PointerBehavior");c.device=field(a,control,"m_Device");c.device_id=field(a,device,"m_DeviceId");
    require(!(a.field_get_flags(c.behavior)&0x10)&&a.type_get_type(a.field_get_type(c.behavior))==0x11&&
        a.class_from_type(a.field_get_type(c.behavior))==behavior,"PP: pointer behavior must be an instance enum");
    require(!(a.field_get_flags(c.device)&0x10)&&a.type_get_type(a.field_get_type(c.device))==0x12&&
        a.class_from_type(a.field_get_type(c.device))==device,"PP: InputControl device field ABI changed");
    require(!(a.field_get_flags(c.device_id)&0x10)&&a.type_get_type(a.field_get_type(c.device_id))==8,"PP: InputDevice ID field ABI changed");
    auto literal=field(a,behavior,"AllPointersAsIs");auto underlying=field(a,behavior,"value__");
    require((a.field_get_flags(literal)&0x50)==0x50&&a.class_from_type(a.field_get_type(literal))==behavior&&
        a.type_get_type(a.field_get_type(underlying))==8,"PP: independent pointer enum ABI changed");
    a.field_static_get_value(literal,&c.independent);require(c.independent>=0,"PP: invalid independent pointer value");
    void* classes[]={control,nullptr};int kinds[]={0x12,2};
    const auto process=method(a,module,"Process",false,1,{},{});
    const auto route=method(a,module,"GetPointerStateIndexFor",false,8,classes,kinds);
    c.process=method_entry(a,process);c.route=method_entry(a,route);
    require(c.process!=c.route,"PP: pointer entries alias");return c;
}

// UI sees each physical pointer independently. The game's virtual touchscreen
// remains available to gameplay actions, but must not generate UI events that
// feed the same drag proxies which created it. No managed instance is cached.
class PointerHooks {
    using Process=void(*)(void*,const void*);
    using Route=int32_t(*)(void*,void*,bool,const void*);
    using Logger=void(*)(const char*);
    inline static PointerHooks* owner_{};
    const Api* api_{};PointerContract contract_{};Process original_process_{};Route original_route_{};Logger logger_{};
    std::vector<void*> entries_;bool owns_init_{};std::atomic_bool active_{};
    std::atomic_uint policy_reports_{},virtual_reports_{},physical_reports_{};
    void report(const char* text)noexcept {try {if(logger_)logger_(text);}catch(...){}}
    struct Result {bool valid=true,block=false,physical=false;int32_t device=-1;};
    Result prepare(void* self,void* control) {
        Result result;
        if(!active_.load(std::memory_order_acquire)||!self||!api_->current_thread())return result;
        note("UI pointer behavior");
        int32_t before{};api_->field_get_value(self,contract_.behavior,&before);
        if(before!=contract_.independent) {
            auto target=contract_.independent;api_->field_set_value(self,contract_.behavior,&target);
            int32_t after{};api_->field_get_value(self,contract_.behavior,&after);
            if(after!=target){result.valid=false;return result;}
            if(policy_reports_.fetch_add(1)<4) {
                char text[160]{};std::snprintf(text,sizeof(text),"UI pointers: independent policy applied before routing (was %d, now %d)",before,after);report(text);
            }
        }
        if(control) {
            note("UI pointer source classification");
            void* device{};api_->field_get_value(control,contract_.device,&device);
            if(device) {
                const auto klass=api_->object_get_class(device);
                result.block=klass==contract_.virtual_touch;result.physical=klass==contract_.physical_touch;
                if(result.block||result.physical)api_->field_get_value(device,contract_.device_id,&result.device);
            }
        }
        return result;
    }
    Result guarded(void* self,void* control) {
        Result result;
        __try {result=prepare(self,control);}
        __except(EXCEPTION_EXECUTE_HANDLER){result.valid=false;}
        if(!result.valid) {
            active_.store(false,std::memory_order_release);result.block=false;result.physical=false;
            report("UI pointers: field access/readback failed; forwarding original callbacks");
        }
        return result;
    }
    static void process(void* self,const void* method) {
        auto& h=*owner_;h.guarded(self,nullptr);h.original_process_(self,method);
    }
    static int32_t route(void* self,void* control,bool create,const void* method) {
        auto& h=*owner_;const auto info=h.guarded(self,control);
        if(info.block) {
            if(h.virtual_reports_.fetch_add(1)<8)h.report("UI pointers: suppressed virtual touchscreen feedback; gameplay virtual input preserved");
            return -1;
        }
        const auto result=h.original_route_(self,control,create,method);
        if(info.physical&&h.physical_reports_.fetch_add(1)<32) {
            char text[192]{};std::snprintf(text,sizeof(text),"UI native touch: device=%d control=%p create=%d state_index=%d",info.device,control,create,result);h.report(text);
        }
        return result;
    }
    void rollback() {
        deactivate();
        for(auto entry:entries_) {
            auto disabled=MH_DisableHook(entry);require(disabled==MH_OK||disabled==MH_ERROR_DISABLED,"PP: pointer disable failed");
            require(MH_RemoveHook(entry)==MH_OK,"PP: pointer removal failed");
        }
        entries_.clear();owner_=nullptr;original_process_=nullptr;original_route_=nullptr;
        if(owns_init_){require(MH_Uninitialize()==MH_OK,"PP: pointer MinHook cleanup failed");owns_init_=false;}
    }
public:
    bool active()const{return active_.load(std::memory_order_acquire);}
    void deactivate()noexcept {active_.store(false,std::memory_order_release);}
    void install(const Api& api,const PointerContract& contract,Logger logger=nullptr) {
        require(!owner_&&entries_.empty(),"PP: duplicate pointer ownership");api_=&api;contract_=contract;logger_=logger;
        auto status=MH_Initialize();require(status==MH_OK||status==MH_ERROR_ALREADY_INITIALIZED,"PP: pointer MinHook initialization failed");owns_init_=status==MH_OK;
        try {
            const auto add=[&](void* entry,void* detour,void** original) {
                require(MH_CreateHook(entry,detour,original)==MH_OK,"PP: pointer hook creation failed");entries_.push_back(entry);
            };
            add(contract.process,reinterpret_cast<void*>(&process),reinterpret_cast<void**>(&original_process_));
            add(contract.route,reinterpret_cast<void*>(&route),reinterpret_cast<void**>(&original_route_));owner_=this;
            for(auto entry:entries_)require(MH_QueueEnableHook(entry)==MH_OK,"PP: pointer hook queue failed");
            require(MH_ApplyQueued()==MH_OK,"PP: pointer hook enable failed");active_.store(true,std::memory_order_release);
            report("UI pointers: independent physical contacts and virtual-feedback filtering enabled");
        }catch(...){rollback();throw;}
    }
    void remove_fixture(){rollback();}
};
}
