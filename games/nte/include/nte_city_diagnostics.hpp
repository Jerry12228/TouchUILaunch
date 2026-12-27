#pragma once
#include "nte_city_skill.hpp"
#include "build_identity.hpp"
#include "nte_navigation_policy.hpp"
#include "nte_nitsa_hud.hpp"
#include "MinHook.h"
#include <fstream>
#include <intrin.h>

namespace touchui::nte::city_diagnostics {
using Input=void(*)(uintptr_t,bool);
class PublicationError:public std::runtime_error {public:using std::runtime_error::runtime_error;};
struct EntryObservation {uintptr_t address{};std::array<uint8_t,16> bytes{};};
inline unsigned entry_integrity(const EntryObservation& entry)noexcept {
    if(!entry.address)return 256;
    std::array<uint8_t,16> bytes{};if(!read_memory(entry.address,bytes))return 257;
    return bytes==entry.bytes?1:0;
}
struct State {
    uintptr_t base{},image_size{},input{};ULONGLONG started{};
    std::atomic<void*> original{};
    EntryObservation input_entry;
    std::array<std::atomic<uint64_t>,2> entered{},returned{};
    std::array<std::atomic<uint64_t>,3> mobile_calls{};
    std::array<std::atomic<unsigned>,3> mobile_original{};
    std::atomic<uint64_t> navigation_calls{};std::atomic<unsigned> requested{256},forwarded{256},before{256},after{256};
    std::array<std::atomic<uint64_t>,4> navigation_requested_counts{},navigation_forwarded_counts{};
    std::atomic<uintptr_t> context{},caller{};
    std::atomic<bool> stop{};HANDLE writer{};std::ofstream file;std::string observer;
};
inline std::atomic<State*> active{};
inline void observe_mobile(size_t index,uint8_t original)noexcept {
    if(auto* state=active.load(std::memory_order_acquire)) {
        state->mobile_calls[index].fetch_add(1,std::memory_order_relaxed);
        state->mobile_original[index].store(original,std::memory_order_relaxed);
    }
}
inline void observe_navigation(uint8_t requested,unsigned before,unsigned after,uint8_t forwarded)noexcept {
    if(auto* state=active.load(std::memory_order_acquire)) {
        state->navigation_calls.fetch_add(1,std::memory_order_relaxed);
        state->requested=requested;state->forwarded=forwarded;state->before=before;state->after=after;
        ++state->navigation_requested_counts[requested<3?requested:3];
        ++state->navigation_forwarded_counts[forwarded<3?forwarded:3];
    }
}
__declspec(noinline) inline void input_observer(uintptr_t context,bool pressed) {
    auto& state=*active.load(std::memory_order_acquire);
    const auto original=reinterpret_cast<Input>(state.original.load(std::memory_order_acquire));
    const auto prior_error=GetLastError();const auto index=pressed?0:1;
    state.entered[index].fetch_add(1,std::memory_order_relaxed);state.context=context;
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    state.caller=caller>=state.base&&caller-state.base<state.image_size?caller-state.base:0;
    SetLastError(prior_error);original(context,pressed);const auto result_error=GetLastError();
    state.returned[index].fetch_add(1,std::memory_order_relaxed);SetLastError(result_error);
}
inline std::string install_observer(const ModuleImage& module,uintptr_t rva,void* callback,std::atomic<void*>& original,EntryObservation& entry) {
    const auto unchanged=[&] {
        std::array<uint8_t,16> bytes{};return read_memory(module.base+rva,bytes)&&
            std::equal(bytes.begin(),bytes.end(),module.image().view(rva,bytes.size()).begin());
    };
    const auto target=reinterpret_cast<void*>(module.base+rva);void* trampoline{};MEMORY_BASIC_INFORMATION prior{};
    if(VirtualQuery(target,&prior,sizeof(prior))!=sizeof(prior))return "unavailable: cannot query page";
    if(!unchanged())return "unavailable: live entry changed";
    const auto initialized=MH_Initialize();
    if(initialized!=MH_OK&&initialized!=MH_ERROR_ALREADY_INITIALIZED)return "unavailable: cannot initialize input observer";
    const auto status=MH_CreateHook(target,callback,&trampoline);
    if(status!=MH_OK)return "unavailable: prepare "+std::string(MH_StatusToString(status));
    original.store(trampoline,std::memory_order_release);
    if(!unchanged()){MH_RemoveHook(target);return "unavailable: entry changed before publication";}
    const auto enabled=MH_EnableHook(target);
    if(enabled==MH_OK) {
        MEMORY_BASIC_INFORMATION after{};
        const bool restored=VirtualQuery(target,&after,sizeof(after))==sizeof(after)&&after.Protect==prior.Protect;
        const bool flushed=FlushInstructionCache(GetCurrentProcess(),target,16)!=FALSE;
        if(!restored||!flushed)throw PublicationError("City observer published but cache/protection verification failed; owned child must exit");
        if(read_memory(module.base+rva,entry.bytes))entry.address=module.base+rva;
    }
    // An enable attempt can relocate callers; retain its trampoline even on failure.
    return enabled==MH_OK?"installed":"enable failed: "+std::string(MH_StatusToString(enabled));
}
inline void snapshot(State& state) {
    state.file<<"ms="<<std::dec<<GetTickCount64()-state.started
        <<" input_press="<<state.entered[0].load()<<" input_release="<<state.entered[1].load()
        <<" returned_press="<<state.returned[0].load()<<" returned_release="<<state.returned[1].load()
        <<" input_hook_integrity="<<entry_integrity(state.input_entry)
        <<" nav_calls="<<state.navigation_calls.load()<<" nav_requested="<<state.requested.load()
        <<" nav_before="<<state.before.load()<<" nav_after="<<state.after.load();
    state.file<<" nav_forwarded="<<state.forwarded.load();
    const auto* hud=nitsa_hud::active.load(std::memory_order_acquire);
    state.file<<" nitsa_panel_calls="<<(hud?hud->calls.load():0)<<" nitsa_panel_original_false="<<(hud?hud->original_false.load():0)
        <<" nitsa_prompt_enabled="<<(hud&&hud->prompt_caller!=0)
        <<" nitsa_prompt_calls="<<(hud?hud->prompt_calls.load():0)
        <<" nitsa_prompt_original_false="<<(hud?hud->prompt_false.load():0)
        <<" cloud_other_calls="<<(hud?hud->other_calls.load():0);
    for(size_t i=0;i<4;++i)state.file<<" nav_requested"<<i<<"_count="<<state.navigation_requested_counts[i].load()
        <<" nav_forwarded"<<i<<"_count="<<state.navigation_forwarded_counts[i].load();
    for(size_t i=0;i<3;++i)state.file<<" mobile"<<i<<"_calls="<<state.mobile_calls[i].load()
        <<" mobile"<<i<<"_original="<<state.mobile_original[i].load();
    state.file<<" context=0x"<<std::hex<<state.context.load()<<" caller_rva=0x"<<state.caller.load()<<"\n"<<std::flush;
}
inline DWORD WINAPI writer(void* parameter) {
    auto& state=*static_cast<State*>(parameter);
    try {
        uint64_t previous=UINT64_MAX;ULONGLONG written_at{};size_t records{};
        while(!state.stop.load()&&state.file.good()&&GetTickCount64()-state.started<60*60*1000&&records<8192) {
            const auto* hud=nitsa_hud::active.load(std::memory_order_acquire);
            const auto changed=state.navigation_calls.load()+state.entered[0].load()+state.entered[1].load()+
                state.returned[0].load()+state.returned[1].load()+(hud?hud->calls.load()+hud->prompt_calls.load():0);
            if(changed!=previous||GetTickCount64()-written_at>=2000) {
                snapshot(state);previous=changed;written_at=GetTickCount64();++records;
            }
            Sleep(250);
        }
        snapshot(state);state.file<<"stopped="<<(state.stop.load()?"requested":!state.file.good()?"file_error":
            records>=8192?"record_limit":"time_limit")<<"; snapshots="<<records<<"\n"<<std::flush;
    }catch(...) {}return 0;
}
inline State* start(const ModuleImage& module,const city_skill::Plan* city,const std::filesystem::path& path) {
    auto state=std::make_unique<State>();state->base=module.base;state->image_size=module.image().image_size;state->started=GetTickCount64();
    state->file.open(path,std::ios::binary|std::ios::app);require(state->file.good(),"cannot open city-skill diagnostic log");
    for(auto& value:state->mobile_original)value=256;
    SYSTEMTIME time{};GetSystemTime(&time);
    state->file<<"Build: "<<touchui::diagnostic_build_id<<"; game PID="<<GetCurrentProcessId()
        <<"; UTC="<<time.wYear<<'-'<<time.wMonth<<'-'<<time.wDay<<'T'<<time.wHour<<':'<<time.wMinute<<':'<<time.wSecond<<"Z\n"
        <<"module_size="<<state->image_size<<"; tick_start="<<state->started<<"\n"
        <<"Counts prove observed callers and forwarding, not successful gameplay. nav=256/original=256 means unobserved or unreadable.\n"
        <<"mobile0=SDK mobile operation; mobile1=HTUtil mobile platform; mobile2=navigation mobile platform.\n";
    state->file<<"hook_integrity: 1=entry bytes unchanged since post-enable sample, 0=changed, 256=no reference, 257=unreadable; not proof of gameplay or hook ownership.\n";
    state->file<<"navigation_policy="<<navigation_policy_name(build_navigation_policy)
        <<"; nav_forwarded is the actual argument passed to the original setter; histogram 0=keyboard/mouse, 1=gamepad, 2=Touch, 3=other requested byte.\n";
    State* expected{};require(active.compare_exchange_strong(expected,state.get(),std::memory_order_release,std::memory_order_relaxed),
        "city-skill diagnostics already active");
    auto* result=state.release(); // Hooks and writer retain the pinned context until process exit.
    if(city) {
        result->input=city->input;
        result->file<<"swing_input_rva=0x"<<std::hex<<city->input<<std::dec<<"\n";
        result->observer=install_observer(module,city->input,reinterpret_cast<void*>(&input_observer),result->original,result->input_entry);
    } else result->observer="unavailable: city discovery did not supply a native input target";
    result->file<<"native_input_observer="<<result->observer<<"\n"<<std::flush;
    result->writer=CreateThread(nullptr,0,&writer,result,0,nullptr);
    require(result->writer!=nullptr,"cannot start city-skill diagnostic writer");return result;
}
}
