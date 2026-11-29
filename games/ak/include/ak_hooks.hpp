#pragma once
#include "ak_runtime.hpp"
#include "ak_input.hpp"
#include <MinHook.h>
#include <atomic>
#include <intrin.h>

namespace touchui::ak {
class Hooks {
    using Mode=bool(*)(const void*);
    using Count=int(*)();
    using Touch=void(*)(int,touch::UnityTouch*);
    using Supported=bool(*)();
    inline static Hooks* instance_{};
    Mode mode_{};
    Count count_{};
    Touch touch_{};
    Supported supported_{};
    std::atomic_bool active_{};
    std::atomic<uint64_t> mode_calls_{},preserved_calls_{},count_calls_{},touch_calls_{},bridge_reads_{};
    Contract contract_;
    Input input_;
    std::vector<void*> entries_;
    bool published_{};
    static __declspec(noinline) bool mode_detour(const void* method) {
        auto& self=*instance_;
        ++self.mode_calls_;
        const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
        if(self.active_.load(std::memory_order_acquire)) {
            bool preserve{};
            for(const auto& range:self.contract_.preserved)if(caller>=range.start&&caller<range.end){preserve=true;break;}
            if(!preserve)return false;
            ++self.preserved_calls_;
        }
        return self.mode_(method);
    }
    touch::Snapshot snapshot(bool& bridged) {
        return input_.snapshot(contract_.frame(),contract_.width(),contract_.height(),GetTickCount64(),bridged);
    }
    static int count_detour() {
        auto& self=*instance_;
        ++self.count_calls_;
        if(self.active_.load(std::memory_order_acquire)) {
            bool bridged{};auto frame=self.snapshot(bridged);
            if(bridged){++self.bridge_reads_;return frame.count;}
        }
        return self.count_();
    }
    static void touch_detour(int index,touch::UnityTouch* output) {
        auto& self=*instance_;
        ++self.touch_calls_;
        if(self.active_.load(std::memory_order_acquire)) {
            bool bridged{};auto frame=self.snapshot(bridged);
            if(bridged) {
                if(output) {
                    *output={};output->finger_id=-1;output->phase=touch::Canceled;
                    if(index>=0&&index<frame.count)*output=frame.touches[index];
                }
                return;
            }
        }
        self.touch_(index,output);
    }
    static bool supported_detour() {
        auto& self=*instance_;
        return self.active_.load(std::memory_order_acquire)||self.supported_();
    }
    void add(void* entry,void* detour,void** original) {
        require(std::find(entries_.begin(),entries_.end(),entry)==entries_.end(),"AK: input icalls alias another hook target");
        require(MH_CreateHook(entry,detour,original)==MH_OK,"AK: cannot create owned hook");
        entries_.push_back(entry);
    }
public:
    struct Stats {uint64_t mode,preserved,count,touch,bridge_reads;};
    Stats statistics()const {
        return {mode_calls_.load(),preserved_calls_.load(),count_calls_.load(),touch_calls_.load(),bridge_reads_.load()};
    }
    void install(const Contract& c) {
        require(instance_==nullptr&&entries_.empty(),"AK: duplicate hook installation");
        contract_=c;
        const auto initialized=MH_Initialize();
        require(initialized==MH_OK||initialized==MH_ERROR_ALREADY_INITIALIZED,"AK: MinHook initialization failed");
        try {
            add(c.mode_entry,reinterpret_cast<void*>(&mode_detour),reinterpret_cast<void**>(&mode_));
            add(c.count,reinterpret_cast<void*>(&count_detour),reinterpret_cast<void**>(&count_));
            add(c.touch,reinterpret_cast<void*>(&touch_detour),reinterpret_cast<void**>(&touch_));
            add(c.supported,reinterpret_cast<void*>(&supported_detour),reinterpret_cast<void**>(&supported_));
        }catch(...) {
            // No hook has been enabled or exposed to callers yet.
            for(auto entry:entries_)MH_RemoveHook(entry);
            entries_.clear();throw;
        }
        instance_=this;published_=true;
        // Every enabled detour has a valid trampoline and immutable contract.
        // Retain all published trampolines even if a later enable fails.
        for(auto entry:entries_)require(MH_EnableHook(entry)==MH_OK,"AK: cannot enable owned hook");
        active_.store(true,std::memory_order_release);
    }
    bool active()const {return active_.load(std::memory_order_acquire);}
    Input& input(){return input_;}
    void deactivate(){active_.store(false,std::memory_order_release);input_.cancel();}
    // Only quiescent synthetic fixtures may remove published trampolines.
    void remove_fixture() {
        deactivate();
        for(auto entry:entries_) {MH_DisableHook(entry);require(MH_RemoveHook(entry)==MH_OK,"AK fixture: remove hook failed");}
        entries_.clear();if(published_)instance_=nullptr;published_=false;
    }
};
}
