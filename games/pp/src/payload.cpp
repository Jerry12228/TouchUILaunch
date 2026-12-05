#include "payload_entry.hpp"
#include "pp_launch.hpp"
#include "pp_hooks.hpp"
#include "pp_diagnostics.hpp"
#include "pp_pointer.hpp"
#include "pp_input_trace.hpp"
#include <fstream>
#include <memory>
#include <mutex>

namespace touchui::pp {
namespace {
enum class Phase {Waiting,Ready,Failed};
std::atomic<Phase> phase{Phase::Waiting};
std::atomic_bool prepared{};
std::atomic<HWND> window{};
std::atomic<UINT_PTR> timer{};
std::atomic<DWORD> window_thread{};
Handle ready,failed,logging;
std::unique_ptr<Api> api;
std::optional<Contract> contract;
std::unique_ptr<Layout> layout;
Hooks hooks;
PointerHooks pointer_hooks;bool pointer_attempted{};
InputTrace input_trace;bool trace_attempted{};
std::ofstream logfile;std::mutex log_mutex;
uint64_t started{};bool pumping{};
Fault fault;
Fault pointer_fault;
Fault trace_fault;
void log(std::string_view text) {
    std::lock_guard lock(log_mutex);
    if(logfile.is_open())logfile<<"[+"<<(GetTickCount64()-started)<<" ms] "<<text<<"\n"<<std::flush;
}
void fail(std::string_view reason)noexcept {
    hooks.deactivate();pointer_hooks.deactivate();input_trace.deactivate();phase.store(Phase::Failed,std::memory_order_release);
    if(failed.value)SetEvent(failed);
    try {log(std::string("ERROR: ")+std::string(reason));}catch(...){}
}
void setup_pointers() {
    try {
        auto pointers=resolve_pointers(*api);
        if(pointers){pointer_attempted=true;pointer_hooks.install(*api,*pointers,[](const char* text){log(text);});}
    }catch(const std::exception& e) {
        pointer_attempted=true;pointer_hooks.deactivate();log(std::string("UI pointer capability unavailable: ")+e.what());
    }
}
void pointer_setup_fault() {
    pointer_attempted=true;pointer_hooks.deactivate();log(std::string("UI pointer capability unavailable: ")+pointer_fault.message());
}
void guarded_setup_pointers() {
    __try {setup_pointers();}
    __except(pointer_fault.capture(GetExceptionInformation(),api->module)){pointer_setup_fault();}
}
void setup_input_trace() {
    try {
        auto c=resolve_input_trace(*api);if(!c)return;
        trace_attempted=true;input_trace.install(*api,*c,[](const char* text){log(text);});
    }catch(const std::exception& e) {
        trace_attempted=true;input_trace.deactivate();log(std::string("INPUT_SOURCE unavailable: ")+e.what());
    }
}
void input_trace_fault() {
    trace_attempted=true;input_trace.deactivate();log(std::string("INPUT_SOURCE unavailable: ")+trace_fault.message());
}
void guarded_setup_input_trace() {
    __try {setup_input_trace();}
    __except(trace_fault.capture(GetExceptionInformation(),api->module)){input_trace_fault();}
}
void tick() {
    if(pumping||phase.load(std::memory_order_acquire)==Phase::Failed)return;
    if(!api->current_thread()) {
        static uint64_t next{};const auto now=GetTickCount64();
        if(now>=next){next=now+5000;log("Waiting for initialized IL2CPP TLS and attached Unity window thread");}
        return;
    }
    struct Guard {bool& flag;~Guard(){flag=false;}} guard{pumping};pumping=true;
    if(!contract) {
        contract=resolve(*api);if(!contract)return;
        note("install input/UI hooks");
        hooks.install(*api,*contract);
        if(phase.load(std::memory_order_acquire)==Phase::Failed){hooks.deactivate();return;}
        layout=std::make_unique<Layout>(*api,*contract,hooks.completed());
        log("Resolved PP API table, input mode and UI prefab contracts; forcing TouchScreen="+std::to_string(contract->touch));
    }
    if(!pointer_attempted) {
        static uint64_t next{};const auto now=GetTickCount64();
        if(now>=next){next=now+500;guarded_setup_pointers();}
    }
    if(logfile.is_open()&&!trace_attempted)guarded_setup_input_trace();
    if(phase.load(std::memory_order_acquire)==Phase::Failed){hooks.deactivate();pointer_hooks.deactivate();return;}
    const auto result=layout->pump(GetTickCount64());
    if(result==Tick::Applied) {
        auto expected=Phase::Waiting;
        if(phase.compare_exchange_strong(expected,Phase::Ready,std::memory_order_acq_rel)) {
            log("READY: original ApplyControlMode returned normally; current control object and UI mode verified as TouchScreen");
            require(SetEvent(ready)!=FALSE,"PP: cannot publish verified input mode readiness");
        }
    } else if(result!=Tick::Deferred) {
        static uint64_t next_log{};const auto now=GetTickCount64();
        if(now>=next_log) {
            next_log=now+5000;
            const auto& o=layout->observation();
            log("Waiting for initialized input manager: current="+std::to_string(o.current)+
                ", completed="+std::to_string(o.completed)+", switch_attempts="+std::to_string(o.attempts));
        }
    }
}
void report_fault(){fail(fault.message());}
void guarded_tick() {
    __try {tick();}
    __except(fault.capture(GetExceptionInformation(),api?api->module:nullptr)) {
        report_fault();
    }
}
void CALLBACK on_timer(HWND hwnd,UINT,UINT_PTR id,DWORD) {
    if(!prepared.load(std::memory_order_acquire)||hwnd!=window.load()||id!=timer.load()||
        GetCurrentThreadId()!=window_thread.load()||phase.load()==Phase::Failed)return;
    if(!IsWindow(hwnd)){fail("PP game window was destroyed");return;}
    try {guarded_tick();}catch(const std::exception& e) {
        fail(std::string(e.what())+"; operation="+current_operation+" subject="+current_subject);
    }catch(...){fail("unexpected PP UI callback failure");}
}
BOOL CALLBACK find_window(HWND hwnd,LPARAM value) {
    DWORD pid{};GetWindowThreadProcessId(hwnd,&pid);
    if(pid!=GetCurrentProcessId()||GetWindow(hwnd,GW_OWNER))return TRUE;
    wchar_t name[128]{};GetClassNameW(hwnd,name,128);
    RECT rect{};
    if(std::wcscmp(name,L"UnityWndClass")||!GetClientRect(hwnd,&rect)||rect.right<320||rect.bottom<200)return TRUE;
    *reinterpret_cast<HWND*>(value)=hwnd;return FALSE;
}
}
DWORD run_payload(HMODULE module) {
    try {
        started=GetTickCount64();const auto pid=GetCurrentProcessId();
        ready.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Ready").c_str());
        failed.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Failed").c_str());
        logging.value=OpenEventW(SYNCHRONIZE,FALSE,event_name(pid,L"Log").c_str());
        require(ready.value&&failed.value&&logging.value,"PP: incomplete owned launch session");
        require(_wcsicmp(std::filesystem::path(module_path()).filename().c_str(),L"PetitPlanet.exe")==0,
            "PP: payload activation requires the owned PetitPlanet.exe process");
        if(WaitForSingleObject(logging,0)==WAIT_OBJECT_0) {
            auto root=std::filesystem::path(module_path(module)).parent_path()/L"logs";
            std::filesystem::create_directories(root);logfile.open(root/(L"pp-"+std::to_wstring(pid)+L".log"));
        }
        HMODULE pinned{};
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&run_payload),&pinned)!=FALSE,"PP: cannot retain payload callbacks");
        log("Waiting for PP GameAssembly and an attached Unity window thread");
        const auto deadline=GetTickCount64()+120000;HMODULE assembly{};HWND hwnd{};
        while(GetTickCount64()<deadline&&(!assembly||!hwnd)) {
            assembly=GetModuleHandleW(L"GameAssembly.dll");EnumWindows(find_window,reinterpret_cast<LPARAM>(&hwnd));
            if(!assembly||!hwnd)Sleep(20);
        }
        require(assembly&&hwnd,"PP: GameAssembly/Unity window did not appear");
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(assembly),&pinned)!=FALSE,"PP: cannot retain GameAssembly");
        api=std::make_unique<Api>(Api::bind(assembly));
        log("Bound PP API table and validated current-thread TLS accessor; scheduling Unity window callback");
        window.store(hwnd);window_thread.store(GetWindowThreadProcessId(hwnd,nullptr));
        timer.store(SetTimer(hwnd,reinterpret_cast<UINT_PTR>(&on_timer),20,on_timer));
        require(timer.load()!=0,"PP: cannot schedule window-thread initialization");
        prepared.store(true,std::memory_order_release);
        while(phase.load()==Phase::Waiting&&GetTickCount64()<deadline)Sleep(20);
        if(phase.load()==Phase::Waiting)fail("PP: attached-thread input initialization timed out");
        return phase.load()==Phase::Ready?ERROR_SUCCESS:ERROR_DLL_INIT_FAILED;
    }catch(const std::exception& e){fail(e.what());return ERROR_DLL_INIT_FAILED;}
}
}
