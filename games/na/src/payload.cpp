#include "payload_entry.hpp"
#include "na_launch.hpp"
#include "na_hooks.hpp"
#include <fstream>
#include <mutex>

namespace touchui::na {
namespace {
enum class Phase {Waiting,Ready,Failed};
std::atomic<Phase> phase{Phase::Waiting};
Handle ready,failed,logging;
Hooks hooks;
std::ofstream logfile;
std::mutex log_mutex;
uint64_t started{};

void log(std::string_view message) {
    std::lock_guard lock(log_mutex);
    if(logfile.is_open())logfile<<"[+"<<(GetTickCount64()-started)<<" ms] "<<message<<'\n'<<std::flush;
}
void fail(std::string_view why)noexcept {
    hooks.deactivate();phase.store(Phase::Failed,std::memory_order_release);
    if(failed.value)SetEvent(failed);
    try{log(std::string("ERROR: ")+std::string(why));}catch(...){}
}
void native_fault(DWORD code)noexcept {
    try{fail("UI setter/readback fault code="+std::to_string(code));}catch(...){fail("UI setter/readback fault");}
}
BOOL CALLBACK find_window(HWND hwnd,LPARAM result) {
    DWORD pid{};GetWindowThreadProcessId(hwnd,&pid);
    if(pid!=GetCurrentProcessId()||GetWindow(hwnd,GW_OWNER)||!IsWindowVisible(hwnd))return TRUE;
    wchar_t name[128]{};RECT rect{};GetClassNameW(hwnd,name,128);
    if(std::wcscmp(name,L"UnityWndClass")||!GetClientRect(hwnd,&rect)||rect.right<320||rect.bottom<200)return TRUE;
    *reinterpret_cast<HWND*>(result)=hwnd;return FALSE;
}
}
DWORD run_payload(HMODULE module) {
    try {
        started=GetTickCount64();const auto pid=GetCurrentProcessId();
        ready.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Ready").c_str());
        failed.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Failed").c_str());
        logging.value=OpenEventW(SYNCHRONIZE,FALSE,event_name(pid,L"Log").c_str());
        require(ready.value&&failed.value&&logging.value,"NA: incomplete owned launch session");
        require(_wcsicmp(std::filesystem::path(module_path()).filename().c_str(),L"NexusAnima.exe")==0,
            "NA: activation requires the newly created NexusAnima.exe process");
        if(WaitForSingleObject(logging,0)==WAIT_OBJECT_0) {
            auto path=std::filesystem::path(module_path(module)).parent_path()/L"logs";
            std::filesystem::create_directories(path);
            logfile.open(path/(L"na-"+std::to_wstring(pid)+L".log"));
        }
        HMODULE pinned{};
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&run_payload),&pinned)!=FALSE,"NA: cannot retain payload");
        log("EXPERIMENT: candidate UI platform key=1; input control mode and native touch routing preserved");
        log("Waiting for GameAssembly and the Unity window; no IL2CPP calls run on this worker");
        const auto deadline=GetTickCount64()+120000;
        HMODULE assembly{};HWND hwnd{};
        while(GetTickCount64()<deadline&&(!assembly||!hwnd)) {
            assembly=GetModuleHandleW(L"GameAssembly.dll");
            EnumWindows(find_window,reinterpret_cast<LPARAM>(&hwnd));
            if(!assembly||!hwnd)Sleep(20);
        }
        require(assembly&&hwnd,"NA: GameAssembly/Unity game window did not appear");
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(assembly),&pinned)!=FALSE,"NA: cannot retain GameAssembly");
        const auto contract=bind(assembly);
        const auto thread=GetWindowThreadProcessId(hwnd,nullptr);
        require(thread!=0,"NA: Unity window thread disappeared");
        hooks.install(contract,thread,native_fault);
        log("Validated sample PE identity and all code anchors; installed getter/recompute/setter hooks, owner thread="+
            std::to_string(thread));
        while(phase.load(std::memory_order_acquire)==Phase::Waiting&&GetTickCount64()<deadline) {
            if(hooks.completed()&&hooks.active()&&!hooks.fault()) {
                auto expected=Phase::Waiting;
                if(phase.compare_exchange_strong(expected,Phase::Ready,std::memory_order_acq_rel)) {
                    require(SetEvent(ready)!=FALSE,"NA: cannot publish UI key verification");
                    log("READY: original UI setter returned and platform key=1 read back on game window thread; changes="+
                        std::to_string(hooks.changes())+". Visible mobile HUD and touch input remain unverified.");
                }
                break;
            }
            if(!IsWindow(hwnd)){fail("Unity window destroyed before UI selection");break;}
            Sleep(20);
        }
        if(phase.load(std::memory_order_acquire)==Phase::Waiting)
            fail("no eligible UI-manager callback verified key=1 before startup deadline");
        return phase.load(std::memory_order_acquire)==Phase::Ready?ERROR_SUCCESS:ERROR_DLL_INIT_FAILED;
    }catch(const std::exception& error){fail(error.what());return ERROR_DLL_INIT_FAILED;}
    catch(...){fail("unexpected NA payload failure");return ERROR_DLL_INIT_FAILED;}
}
}
