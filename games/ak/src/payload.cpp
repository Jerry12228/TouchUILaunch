#include "payload_entry.hpp"
#include "ak_launch.hpp"
#include "ak_hooks.hpp"
#include <commctrl.h>
#include <windowsx.h>
#include <cstdio>
#include <fstream>
#include <memory>

namespace touchui::ak {
namespace {
enum class Phase {Waiting,Ready,Failed};
std::atomic<Phase> phase{Phase::Waiting};
std::atomic_bool prepared{};
std::atomic<HWND> window{};
std::atomic<UINT_PTR> timer{};
std::atomic<DWORD> ui_thread{};
Handle ready,failed,logging;
std::unique_ptr<Api> api;
std::optional<Contract> contract;
Hooks hooks;
std::ofstream logfile;
std::mutex log_mutex;
const char* stage{"startup"};
DWORD fault_code{};
uintptr_t fault_address{};
bool subclassed{},pumping{},installed{};
constexpr UINT_PTR subclass_id=0x414b7455;
uint64_t started{};
std::atomic<uint64_t> touch_messages{},pointer_messages{},mouse_filtered{};

void log(std::string_view message) {
    std::lock_guard lock(log_mutex);
    if(logfile.is_open())logfile<<"[+"<<(GetTickCount64()-started)<<" ms] "<<message<<"\n"<<std::flush;
}
void mark(const char* next) {
    if(stage==next)return;
    stage=next;
    if(phase.load(std::memory_order_acquire)==Phase::Waiting)log(next);
}
LONG fault_filter(EXCEPTION_POINTERS* info) {
    fault_code=info&&info->ExceptionRecord?info->ExceptionRecord->ExceptionCode:0;
    fault_address=info&&info->ExceptionRecord?reinterpret_cast<uintptr_t>(info->ExceptionRecord->ExceptionAddress):0;
    return EXCEPTION_EXECUTE_HANDLER;
}
void fail(std::string_view why)noexcept {
    hooks.deactivate();phase.store(Phase::Failed,std::memory_order_release);
    if(failed.value)SetEvent(failed);
    try {log(std::string("ERROR: ")+std::string(why));}catch(...){}
}
touch::Vec2 normalize(HWND hwnd,POINT point) {
    RECT rect{};if(!ScreenToClient(hwnd,&point)||!GetClientRect(hwnd,&rect))return {};
    return {static_cast<float>(point.x)/std::max<LONG>(1,rect.right),
            static_cast<float>(point.y)/std::max<LONG>(1,rect.bottom)};
}
LRESULT CALLBACK window_proc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
bool observe_message(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam) {
    if(hooks.active()) {
        if(message==WM_TOUCH) {
            ++touch_messages;std::array<TOUCHINPUT,256> points{};
            const auto count=LOWORD(wparam);
            if(count&&count<=points.size()&&GetTouchInputInfo(reinterpret_cast<HTOUCHINPUT>(lparam),count,points.data(),sizeof(TOUCHINPUT))) {
                for(unsigned i=0;i<count;++i) {
                    const auto& t=points[i];POINT p{TOUCH_COORD_TO_PIXEL(t.x),TOUCH_COORD_TO_PIXEL(t.y)};
                    hooks.input().record(1,t.dwID,normalize(hwnd,p),(t.dwFlags&TOUCHEVENTF_DOWN)!=0,
                        (t.dwFlags&TOUCHEVENTF_UP)!=0,false,GetTickCount64());
                }
            }
            // Preserve the native handler and its ownership of HTOUCHINPUT.
        } else if(message==WM_POINTERDOWN||message==WM_POINTERUPDATE||message==WM_POINTERUP) {
            POINTER_INFO info{};
            if(GetPointerInfo(GET_POINTERID_WPARAM(wparam),&info)&&info.pointerType==PT_TOUCH) {
                ++pointer_messages;
                hooks.input().record(2,info.pointerId,normalize(hwnd,info.ptPixelLocation),message==WM_POINTERDOWN,
                    message==WM_POINTERUP,(info.pointerFlags&POINTER_FLAG_CANCELED)!=0,GetTickCount64());
            }
        } else if(message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST&&
            hooks.input().suppress_promoted_mouse(static_cast<uint64_t>(GetMessageExtraInfo()),GetTickCount64())) {
            ++mouse_filtered;return true;
        }
    }
    if(message==WM_KILLFOCUS||message==WM_CANCELMODE||message==WM_POINTERCAPTURECHANGED)hooks.input().cancel();
    if(message==WM_NCDESTROY) {
        hooks.input().cancel();RemoveWindowSubclass(hwnd,window_proc,subclass_id);subclassed=false;
        KillTimer(hwnd,timer.load());window.store(nullptr,std::memory_order_release);
        fail("Unity game window destroyed; restart to initialize the touch bridge again");
    }
    return false;
}
LRESULT CALLBACK window_proc(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam,UINT_PTR,DWORD_PTR) {
    // Keep our allocation/locking exceptions inside the input observer. Native
    // game dispatch remains outside this catch and receives the original data.
    try {if(observe_message(hwnd,message,wparam,lparam))return 0;}
    catch(const std::exception& e){fail(e.what());}
    catch(...){fail("unexpected AK input observer failure");}
    return DefSubclassProc(hwnd,message,wparam,lparam);
}
void tick(HWND hwnd) {
    if(pumping||phase.load(std::memory_order_acquire)==Phase::Failed)return;
    struct Guard {bool& value;~Guard(){value=false;}} guard{pumping};pumping=true;
    mark("Checking attached IL2CPP thread");
    if(!api->thread_current())return;
    require(GetCurrentThreadId()==ui_thread.load(),"AK: initialization left the game window thread");
    if(!contract) {
        mark("Resolving AK metadata and input contracts");
        contract=resolve(*api);
    }
    if(!contract)return;
    if(!subclassed) {
        mark("Subclassing Unity window for native touch");
        require(SetWindowSubclass(hwnd,window_proc,subclass_id,0)!=FALSE,"AK: cannot subclass game window on its owner thread");
        subclassed=true;
        if(!IsTouchWindow(hwnd,nullptr)) {
            require(RegisterTouchWindow(hwnd,0)!=FALSE,"AK: cannot register native touch input");
        }
    }
    if(!installed) {
        mark("Installing IsPCMode and Unity touch hooks");
        hooks.install(*contract);installed=true;
        log("Installed mobile UI predicate and Unity touch count/support/GetTouch hooks; preserved PC caller ranges="+
            std::to_string(contract->preserved.size()));
    }
    if(phase.load(std::memory_order_acquire)==Phase::Waiting) {
        mark("Verifying IsPCMode on the window thread");
        void* exception{};
        auto boxed=api->runtime_invoke(contract->mode_method,nullptr,nullptr,&exception);
        require(!exception&&boxed,"AK: IsPCMode verification raised a managed exception");
        auto value=static_cast<const bool*>(api->object_unbox(boxed));
        require(value&&!*value&&hooks.active(),"AK: mobile UI mode did not verify");
        phase.store(Phase::Ready,std::memory_order_release);
        require(SetEvent(ready)!=FALSE,"AK: cannot publish verified input readiness");
        log("READY: IsPCMode=false verified on attached Unity window thread; native touch bridge active");
    }
    static uint64_t next_report{};
    const auto now=GetTickCount64();
    if(now>=next_report) {
        next_report=now+10000;
        const auto stats=hooks.statistics();
        log("input WM_TOUCH="+std::to_string(touch_messages.load())+" WM_POINTER="+
            std::to_string(pointer_messages.load())+" promoted_mouse_filtered="+std::to_string(mouse_filtered.load())+
            " mode_calls="+std::to_string(stats.mode)+" preserved_pc="+std::to_string(stats.preserved)+
            " count_calls="+std::to_string(stats.count)+" touch_calls="+std::to_string(stats.touch)+
            " bridge_reads="+std::to_string(stats.bridge_reads));
    }
}
void guarded_tick(HWND hwnd) {
    __try {tick(hwnd);}
    __except(fault_filter(GetExceptionInformation())){
        char detail[192]{};
        sprintf_s(detail,"native memory fault during AK initialization at stage '%s' code=0x%08lX address=%p; restart required",
            stage,static_cast<unsigned long>(fault_code),reinterpret_cast<void*>(fault_address));
        fail(detail);
    }
}
void CALLBACK on_timer(HWND hwnd,UINT,UINT_PTR id,DWORD) {
    if(!prepared.load(std::memory_order_acquire)||hwnd!=window.load()||id!=timer.load())return;
    try {guarded_tick(hwnd);}catch(const std::exception& e){fail(e.what());}catch(...){fail("unexpected AK initialization failure");}
}
BOOL CALLBACK find_window(HWND hwnd,LPARAM output) {
    DWORD pid{};GetWindowThreadProcessId(hwnd,&pid);wchar_t name[128]{};
    if(pid!=GetCurrentProcessId()||GetWindow(hwnd,GW_OWNER)||!IsWindowVisible(hwnd))return TRUE;
    GetClassNameW(hwnd,name,128);RECT rect{};
    if(std::wcscmp(name,L"UnityWndClass")||!GetClientRect(hwnd,&rect)||rect.right<320||rect.bottom<200)return TRUE;
    *reinterpret_cast<HWND*>(output)=hwnd;return FALSE;
}
}
DWORD run_payload(HMODULE module) {
    try {
        started=GetTickCount64();const auto pid=GetCurrentProcessId();
        ready.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Ready").c_str());
        failed.value=OpenEventW(EVENT_MODIFY_STATE,FALSE,event_name(pid,L"Failed").c_str());
        logging.value=OpenEventW(SYNCHRONIZE,FALSE,event_name(pid,L"Log").c_str());
        require(ready.value&&failed.value&&logging.value,"AK: incomplete owned launch session");
        require(_wcsicmp(std::filesystem::path(module_path()).filename().c_str(),L"Arknights.exe")==0,
            "AK: activation requires the newly created Arknights.exe process");
        if(WaitForSingleObject(logging,0)==WAIT_OBJECT_0) {
            auto path=std::filesystem::path(module_path(module)).parent_path()/L"logs";
            std::filesystem::create_directories(path);logfile.open(path/(L"ak-"+std::to_wstring(pid)+L".log"));
        }
        HMODULE pinned{};
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&run_payload),&pinned)!=FALSE,"AK: cannot retain payload");
        log("Waiting for GameAssembly and attached Unity window thread");
        const auto deadline=GetTickCount64()+120000;HMODULE assembly{};HWND hwnd{};
        while(GetTickCount64()<deadline&&(!assembly||!hwnd)) {
            assembly=GetModuleHandleW(L"GameAssembly.dll");EnumWindows(find_window,reinterpret_cast<LPARAM>(&hwnd));
            if(!assembly||!hwnd)Sleep(20);
        }
        require(assembly&&hwnd,"AK: GameAssembly/Unity game window did not appear");
        require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(assembly),&pinned)!=FALSE,"AK: cannot retain GameAssembly");
        api=std::make_unique<Api>(Api::bind(assembly));
        trace_hook=[](const char* message){log(message);};
        window.store(hwnd);ui_thread.store(GetWindowThreadProcessId(hwnd,nullptr));
        timer.store(SetTimer(hwnd,0x414b746d,20,on_timer));require(timer.load()!=0,"AK: cannot schedule window-thread initialization");
        prepared.store(true,std::memory_order_release);
        while(phase.load(std::memory_order_acquire)==Phase::Waiting&&GetTickCount64()<deadline)Sleep(20);
        if(phase.load(std::memory_order_acquire)==Phase::Waiting)fail("attached-thread metadata/input initialization timed out");
        return phase.load(std::memory_order_acquire)==Phase::Ready?ERROR_SUCCESS:ERROR_DLL_INIT_FAILED;
    }catch(const std::exception& e){fail(e.what());return ERROR_DLL_INIT_FAILED;}
}
}
