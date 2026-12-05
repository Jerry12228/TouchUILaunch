#pragma once
#include "pp_runtime.hpp"
#include <MinHook.h>

namespace touchui::pp {
class Hooks {
    using ObjectApply=void(*)(void*,void*,const void*);
    using EnumApply=void(*)(void*,int32_t,const void*);
    using Prefab=void*(*)(uint32_t,int32_t,const void*);
    inline static Hooks* owner_{};
    const Api* api_{};Contract contract_{};
    ObjectApply original_object_{};EnumApply original_enum_{};Prefab original_prefab_{};
    std::vector<void*> entries_;bool initialized_{};
    std::atomic_bool active_{};
    std::atomic<uint64_t> completed_{};
    static void apply_object(void* self,void* mode,const void* method) {
        auto& h=*owner_;void* touch{};
        if(h.active_.load(std::memory_order_acquire)&&self) {
            h.api_->field_get_value(self,h.contract_.touch_field,&touch);
            // During early construction a Touch mode may not exist yet.
            if(touch)mode=touch;
        }
        h.original_object_(self,mode,method);
        if(touch&&h.active_.load(std::memory_order_acquire)) {
            void* current{};int32_t type=-1;
            h.api_->field_get_value(self,h.contract_.current_field,&current);
            h.api_->field_get_value(self,h.contract_.current_type_field,&type);
            // Publish only after the real binding-mask/UI-notification path
            // returned normally, and both object and enum read back as Touch.
            if(current==touch&&type==h.contract_.touch)h.completed_.fetch_add(1,std::memory_order_release);
        }
    }
    static void apply_enum(void* self,int32_t mode,const void* method) {
        auto& h=*owner_;
        h.original_enum_(self,h.active_.load(std::memory_order_acquire)?h.contract_.touch:mode,method);
    }
    static void* prefab(uint32_t item,int32_t mode,const void* method) {
        auto& h=*owner_;
        return h.original_prefab_(item,h.active_.load(std::memory_order_acquire)?h.contract_.touch:mode,method);
    }
    void rollback() {
        active_.store(false,std::memory_order_release);
        for(auto e:entries_) {
            const auto disabled=MH_DisableHook(e);
            require(disabled==MH_OK||disabled==MH_ERROR_DISABLED,"PP: cannot disable owned input hook");
            require(MH_RemoveHook(e)==MH_OK,"PP: cannot remove owned input hook");
        }
        entries_.clear();owner_=nullptr;
        original_object_=nullptr;original_enum_=nullptr;original_prefab_=nullptr;
        if(initialized_){require(MH_Uninitialize()==MH_OK,"PP: cannot release owned MinHook state");initialized_=false;}
    }
public:
    const std::atomic<uint64_t>& completed()const{return completed_;}
    bool active()const{return active_.load(std::memory_order_acquire);}
    void deactivate()noexcept {active_.store(false,std::memory_order_release);}
    void install(const Api& api,const Contract& contract) {
        require(!owner_&&entries_.empty(),"PP: duplicate hook ownership");api_=&api;contract_=contract;
        const auto status=MH_Initialize();
        require(status==MH_OK||status==MH_ERROR_ALREADY_INITIALIZED,"PP: MinHook initialization failed");initialized_=status==MH_OK;
        try {
            const auto add=[&](void* target,void* detour,void** original) {
                require(MH_CreateHook(target,detour,original)==MH_OK,"PP: cannot create input/UI detour");entries_.push_back(target);
            };
            add(contract.object_entry,reinterpret_cast<void*>(&apply_object),reinterpret_cast<void**>(&original_object_));
            add(contract.enum_entry,reinterpret_cast<void*>(&apply_enum),reinterpret_cast<void**>(&original_enum_));
            add(contract.prefab_entry,reinterpret_cast<void*>(&prefab),reinterpret_cast<void**>(&original_prefab_));
            owner_=this;
            for(auto e:entries_)require(MH_QueueEnableHook(e)==MH_OK,"PP: cannot queue input/UI detour");
            require(MH_ApplyQueued()==MH_OK,"PP: cannot enable input/UI detours");
            active_.store(true,std::memory_order_release);
        }catch(...) {rollback();throw;}
    }
    // Production retains callbacks, metadata and trampolines until exit.
    // Fixtures may remove them only after all callers have stopped.
    void remove_fixture(){rollback();}
};
}
