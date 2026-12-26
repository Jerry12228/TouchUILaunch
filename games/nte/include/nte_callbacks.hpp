#pragma once
#include "nte_hooks.hpp"
#include "nte_city_diagnostics.hpp"
#include "nte_navigation_policy.hpp"
#include <atomic>

namespace touchui::nte {
inline std::array<std::atomic<Exec>,3> original_exec{};
inline std::atomic<Navigation> original_navigation{};
inline std::atomic<NavigationPolicy> navigation_policy{build_navigation_policy};
template<size_t Index> void mobile_exec(void* context,void* frame,void* result) {
    // Preserve FFrame consumption and any original wrapper bookkeeping.
    original_exec[Index].load(std::memory_order_acquire)(context,frame,result);
    if(result) {
        city_diagnostics::observe_mobile(Index,*static_cast<uint8_t*>(result));
        *static_cast<uint8_t*>(result)=1;
    }
}
inline void navigation(void* context,uint8_t type) {
    const bool observing=city_diagnostics::active.load(std::memory_order_acquire)!=nullptr;uint8_t before{},after{};
    const auto prior_error=GetLastError();
    const bool before_ok=observing&&read_value(reinterpret_cast<uintptr_t>(context)+0x14b,before);
    SetLastError(prior_error);
    const auto forwarded=forwarded_navigation_type(navigation_policy.load(std::memory_order_acquire),type);
    original_navigation.load(std::memory_order_acquire)(context,forwarded);
    const auto result_error=GetLastError();
    if(observing) {
        const bool after_ok=read_value(reinterpret_cast<uintptr_t>(context)+0x14b,after);
        city_diagnostics::observe_navigation(type,before_ok?before:256,after_ok?after:256,forwarded);
    }
    SetLastError(result_error);
}
inline Callbacks prepare_callbacks(uintptr_t base,const Plan& plan,NavigationPolicy policy=build_navigation_policy) {
    const std::array<const Function*,3> functions={&plan.cloud,&plan.util_mobile,&plan.navigation_mobile};
    for(size_t i=0;i<functions.size();++i)original_exec[i].store(reinterpret_cast<Exec>(base+functions[i]->exec),std::memory_order_release);
    navigation_policy.store(policy,std::memory_order_release);
    original_navigation.store(reinterpret_cast<Navigation>(base+plan.navigation_original),std::memory_order_release);
    return {{reinterpret_cast<uintptr_t>(&mobile_exec<0>),reinterpret_cast<uintptr_t>(&mobile_exec<1>),
        reinterpret_cast<uintptr_t>(&mobile_exec<2>)},reinterpret_cast<uintptr_t>(&navigation)};
}
}
