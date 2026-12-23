#pragma once
#include "na_profile.hpp"
#include <MinHook.h>
#include <atomic>

namespace touchui::na {
class Hooks {
    inline static std::atomic<Hooks*> owner_{};
    inline static thread_local bool entering_{};
    Contract contract_{};
    Contract::Getter original_getter_{};
    Contract::Recompute original_recompute_{};
    Contract::Setter original_setter_{};
    std::vector<void*> entries_;
    DWORD ui_thread_{};
    bool initialized_{};
    std::atomic_bool active_{};
    std::atomic<uint64_t> completed_{},changes_{};
    std::atomic<DWORD> fault_{};
    void(*on_fault_)(DWORD)noexcept{};
    struct Guard {Guard(){entering_=true;}~Guard(){entering_=false;}};
    void fail(DWORD code)noexcept {
        active_.store(false,std::memory_order_release);
        DWORD empty{};
        if(fault_.compare_exchange_strong(empty,code)&&on_fault_)on_fault_(code);
    }
    bool eligible(void* self) {
        if(!active_.load(std::memory_order_acquire)||entering_||GetCurrentThreadId()!=ui_thread_||!self)return false;
        uintptr_t list{};int32_t value{};
        const auto object=reinterpret_cast<uintptr_t>(self);
        if(!read(object+contract_.adapters_offset,list)||!read(object+contract_.platform_offset,value)) {
            fail(ERROR_NOACCESS);return false;
        }
        // The getter can run before the adapter collection exists. Let the
        // game's own initialization proceed; do not retain the object or call
        // managed code from our worker/timer while waiting.
        if(!list)return false;
        if(value<0||value>2){fail(ERROR_INVALID_DATA);return false;}
        return true;
    }
    void verify(void* self,int32_t before) {
        int32_t after{};
        if(!read(reinterpret_cast<uintptr_t>(self)+contract_.platform_offset,after)||after!=contract_.candidate_mobile) {
            fail(ERROR_INVALID_DATA);return;
        }
        if(before!=after)changes_.fetch_add(1,std::memory_order_relaxed);
        completed_.fetch_add(1,std::memory_order_release);
    }
    void apply(void* self) {
        Guard guard;
        int32_t before{};
        if(!read(reinterpret_cast<uintptr_t>(self)+contract_.platform_offset,before)){fail(ERROR_NOACCESS);return;}
        original_setter_(self,contract_.candidate_mobile);
        verify(self,before);
    }
    // An exception in a repair requested by our getter/recompute substitution
    // disables the experiment. A setter called by the game keeps its normal
    // exception propagation; its failure is recorded before continuing search.
    static int record_fault(Hooks* h,DWORD code,bool contain)noexcept {
        h->fail(code);return contain?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
    }
    void repair_cpp(void* self) {
        try{apply(self);}catch(...){fail(ERROR_UNHANDLED_EXCEPTION);}
    }
    void repair(void* self) {
        __try {repair_cpp(self);}
        __except(record_fault(this,GetExceptionCode(),true)){}
        // Native SEH does not unwind C++ guards under /EHsc. This repair can
        // only start outside reentry; failure has already deactivated hooks.
        entering_=false;
    }
    static void* get_manager() {
        auto& h=*owner_.load(std::memory_order_acquire);
        auto self=h.original_getter_();
        if(h.eligible(self)) {
            int32_t value{};
            if(read(reinterpret_cast<uintptr_t>(self)+h.contract_.platform_offset,value)&&
                (value!=h.contract_.candidate_mobile||!h.completed_.load(std::memory_order_acquire)))h.repair(self);
        }
        return self;
    }
    static void recompute(void* self) {
        auto& h=*owner_.load(std::memory_order_acquire);
        if(h.eligible(self))h.repair(self);
        else h.original_recompute_(self);
    }
    void forward_setter(void* self,int32_t requested) {
        __try {original_setter_(self,requested);}
        __except(record_fault(this,GetExceptionCode(),false)){}
    }
    static void set_platform(void* self,int32_t requested) {
        auto& h=*owner_.load(std::memory_order_acquire);
        if(!h.eligible(self)){h.original_setter_(self,requested);return;}
        Guard guard;
        int32_t before{};
        if(!read(reinterpret_cast<uintptr_t>(self)+h.contract_.platform_offset,before)) {
            h.fail(ERROR_NOACCESS);h.original_setter_(self,requested);return;
        }
        h.forward_setter(self,h.contract_.candidate_mobile);
        h.verify(self,before);
    }
    void rollback() {
        deactivate();
        for(auto entry:entries_) {
            const auto status=MH_DisableHook(entry);
            require(status==MH_OK||status==MH_ERROR_DISABLED,"NA: cannot disable owned hook");
            require(MH_RemoveHook(entry)==MH_OK,"NA: cannot remove owned hook");
        }
        entries_.clear();owner_.store(nullptr,std::memory_order_release);
        if(initialized_){require(MH_Uninitialize()==MH_OK,"NA: cannot release owned MinHook state");initialized_=false;}
    }
public:
    uint64_t completed()const{return completed_.load(std::memory_order_acquire);}
    uint64_t changes()const{return changes_.load(std::memory_order_relaxed);}
    DWORD fault()const{return fault_.load(std::memory_order_acquire);}
    bool active()const{return active_.load(std::memory_order_acquire);}
    void deactivate()noexcept{active_.store(false,std::memory_order_release);}
    void install(const Contract& contract,DWORD ui_thread,void(*on_fault)(DWORD)noexcept=nullptr) {
        require(contract.getter&&contract.recompute&&contract.setter&&ui_thread&&
            reinterpret_cast<void*>(contract.getter)!=reinterpret_cast<void*>(contract.recompute)&&
            reinterpret_cast<void*>(contract.getter)!=reinterpret_cast<void*>(contract.setter)&&
            reinterpret_cast<void*>(contract.recompute)!=reinterpret_cast<void*>(contract.setter),"NA: invalid hook contract");
        Hooks* expected{};
        require(owner_.compare_exchange_strong(expected,this,std::memory_order_acq_rel),"NA: duplicate hook ownership");
        contract_=contract;ui_thread_=ui_thread;on_fault_=on_fault;
        const auto status=MH_Initialize();
        if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED) {
            owner_.store(nullptr,std::memory_order_release);throw std::runtime_error("NA: MinHook initialization failed");
        }
        initialized_=status==MH_OK;
        bool apply_attempted{};
        try {
            entries_.reserve(3);
            const auto add=[&](void* entry,void* detour,void** original) {
                require(MH_CreateHook(entry,detour,original)==MH_OK,"NA: cannot create UI detour");entries_.push_back(entry);
            };
            add(reinterpret_cast<void*>(contract.getter),reinterpret_cast<void*>(&get_manager),reinterpret_cast<void**>(&original_getter_));
            add(reinterpret_cast<void*>(contract.recompute),reinterpret_cast<void*>(&recompute),reinterpret_cast<void**>(&original_recompute_));
            add(reinterpret_cast<void*>(contract.setter),reinterpret_cast<void*>(&set_platform),reinterpret_cast<void**>(&original_setter_));
            for(auto entry:entries_)require(MH_QueueEnableHook(entry)==MH_OK,"NA: cannot queue UI detour");
            apply_attempted=true;
            require(MH_ApplyQueued()==MH_OK,"NA: cannot enable UI detours");
            active_.store(true,std::memory_order_release);
        }catch(...) {
            deactivate();
            // ApplyQueued can partially enable callbacks. Keep their owner,
            // module and trampolines resident if callers could have entered.
            // The launch failure still cleans up only the owned new child.
            if(!apply_attempted)rollback();
            throw;
        }
    }
    // Only controlled fixtures with quiescent callers may remove callbacks.
    // Production pins this object, its trampolines and the DLL until exit.
    void remove_fixture(){rollback();entering_=false;}
};
}
