#include "payload_entry.hpp"
#include "nte_launch.hpp"
#include "ef_launch.hpp"
#include "ak_launch.hpp"
#include "pp_launch.hpp"
#include "ap_session.hpp"
#include "in_launch.hpp"
#include "game.hpp"
#include <iostream>
#include <thread>

namespace {
unsigned checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
bool boot_failure_matches(HANDLE event,bool expected) {
    // Per-game Failed and dispatcher BootFailed are published separately.
    // Observing the first event does not make a zero-time poll of the second safe.
    return WaitForSingleObject(event,expected?5000:0)==(expected?WAIT_OBJECT_0:WAIT_TIMEOUT);
}
void child(std::wstring_view mode) {
    const auto pid=GetCurrentProcessId();
    const bool zzz=mode==L"zzz"||mode==L"mixed"||mode==L"partial"||mode==L"efmixed"||mode==L"akzzz"||mode==L"ppzzz";
    const bool nte=mode==L"nte"||mode==L"mixed"||mode==L"aknte"||mode==L"ppnte";
    const bool ef=mode==L"ef"||mode==L"efmixed"||mode==L"efpartial"||mode==L"akef"||mode==L"ppef";
    const bool ak=mode.starts_with(L"ak")||mode==L"ppak";
    const bool ap=mode.starts_with(L"ap")||mode==L"inap";
    const bool pp=mode.starts_with(L"pp")||mode==L"appp";
    const bool in=mode.starts_with(L"in");
    Handle logging(zzz?CreateEventW(nullptr,TRUE,FALSE,log_event_name(pid).c_str()):nullptr);
    Handle ready(nte?CreateEventW(nullptr,TRUE,FALSE,touchui::nte::event_name(pid,L"Ready").c_str()):nullptr);
    Handle failed(nte||mode==L"partial"?CreateEventW(nullptr,TRUE,FALSE,touchui::nte::event_name(pid,L"Failed").c_str()):nullptr);
    Handle boot_failed(CreateEventW(nullptr,TRUE,FALSE,touchui::nte::event_name(pid,L"BootFailed").c_str()));
    Handle in_ready(in&&mode!=L"inpartial"?CreateEventW(nullptr,TRUE,FALSE,touchui::in::event_name(pid,L"Ready").c_str()):nullptr);
    Handle in_failed(in?CreateEventW(nullptr,TRUE,FALSE,touchui::in::event_name(pid,L"Failed").c_str()):nullptr);
    Handle in_boot_failed(CreateEventW(nullptr,TRUE,FALSE,touchui::in::event_name(pid,L"BootFailed").c_str()));
    Handle ef_logging(ef?touchui::ef::create_event(pid,L"Log"):nullptr);
    Handle ef_ready(ef&&mode!=L"efpartial"?touchui::ef::create_event(pid,L"Ready"):nullptr);
    Handle ef_failed(ef?touchui::ef::create_event(pid,L"Failed"):nullptr);
    Handle ak_logging(ak?touchui::ak::create_event(pid,L"Log"):nullptr);
    Handle ak_ready(ak&&mode!=L"akpartial"?touchui::ak::create_event(pid,L"Ready"):nullptr);
    Handle ak_failed(ak?touchui::ak::create_event(pid,L"Failed"):nullptr);
    Handle pp_logging(pp?touchui::pp::create_event(pid,L"Log"):nullptr);
    Handle pp_ready(pp&&mode!=L"pppartial"?touchui::pp::create_event(pid,L"Ready"):nullptr);
    Handle pp_failed(pp?touchui::pp::create_event(pid,L"Failed"):nullptr);
    Handle ap_logging(ap?touchui::ap::create_event(pid,L"Log"):nullptr);
    Handle ap_ready(ap&&mode!=L"appartial"?touchui::ap::create_event(pid,L"Ready"):nullptr);
    Handle ap_failed(ap?touchui::ap::create_event(pid,L"Failed"):nullptr);
    check((!zzz||logging.value)&&(!nte||ready.value)&&boot_failed.value&&in_boot_failed.value,"create owned activation events");
    const auto dll=std::filesystem::path(module_path()).parent_path()/touchui::payload::filename;
    check(LoadLibraryW(dll.c_str())!=nullptr,"load unified production DLL in owned fixture");
    // The production DLL and its globals remain loaded until this child exits.
    if(in) {
        check(in_failed.value&&WaitForSingleObject(in_failed,5000)==WAIT_OBJECT_0,"IN wrong process/conflict/partial activation fails");
        Handle started(OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str()));
        check(!started.value,"IN activation never accidentally starts ZZZ");
        check(boot_failure_matches(in_boot_failed,mode!=L"in"),"only complete exclusive IN activation reaches worker");
        for(auto event:{in_ready.value,ap_ready.value,ready.value})
            if(event)check(WaitForSingleObject(event,0)==WAIT_TIMEOUT,"wrong or conflicting IN process never reports Ready");
    } else if(ap) {
        check(WaitForSingleObject(ap_failed,5000)==WAIT_OBJECT_0,"AP wrong process/conflict/partial activation fails");
        check(boot_failure_matches(boot_failed,mode!=L"ap"),"only complete exclusive AP activation reaches worker");
        for(auto event:{ap_ready.value,pp_ready.value})
            if(event)check(WaitForSingleObject(event,0)==WAIT_TIMEOUT,"wrong AP process never reports Ready");
    } else if(pp) {
        check(pp_failed.value&&WaitForSingleObject(pp_failed,5000)==WAIT_OBJECT_0,"PP wrong process/conflict/partial activation fails");
        Handle started(OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str()));
        check(!started.value,"PP activation never accidentally starts ZZZ");
        check(boot_failure_matches(boot_failed,mode!=L"pp"),"only exclusive complete PP activation reaches its worker");
        for(auto event:{pp_ready.value,ak_ready.value,ef_ready.value,ready.value})
            if(event)check(WaitForSingleObject(event,0)==WAIT_TIMEOUT,"wrong or conflicting PP process never reports Ready");
    } else if(ak) {
        check(ak_failed.value&&WaitForSingleObject(ak_failed,5000)==WAIT_OBJECT_0,"AK wrong process/conflict/partial activation fails");
        Handle started(OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str()));
        check(!started.value,"AK activation never accidentally starts ZZZ");
        check(boot_failure_matches(boot_failed,mode!=L"ak"),"only exclusive complete AK activation reaches its worker");
        if(ak_ready.value)check(WaitForSingleObject(ak_ready,0)==WAIT_TIMEOUT,"wrong AK process never reports input ready");
        if(ef_ready.value)check(WaitForSingleObject(ef_ready,0)==WAIT_TIMEOUT,"AK/EF conflict never starts EF");
        if(ready.value)check(WaitForSingleObject(ready,0)==WAIT_TIMEOUT,"AK/NTE conflict never starts NTE");
    } else if(mode==L"zzz") {
        Handle started;
        const auto deadline=GetTickCount64()+5000;
        while(!started.value&&GetTickCount64()<deadline) {
            started.value=OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str());
            if(!started.value)Sleep(10);
        }
        check(started.value&&WaitForSingleObject(started,0)==WAIT_OBJECT_0,"ZZZ worker publishes its own startup event");
        check(WaitForSingleObject(boot_failed,0)==WAIT_TIMEOUT,"ZZZ activation never starts or rejects NTE");
    } else if(ef) {
        check(ef_failed.value&&WaitForSingleObject(ef_failed,5000)==WAIT_OBJECT_0,"EF invalid process or mixed/incomplete activation signals failure");
        Handle started(OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str()));
        check(!started.value,"EF and rejected EF activation never start ZZZ");
        check(boot_failure_matches(boot_failed,mode!=L"ef"),
            "only complete exclusive EF activation reaches EF worker");
        if(ef_ready.value)check(WaitForSingleObject(ef_ready,0)==WAIT_TIMEOUT,"wrong EF process never claims Touch readiness");
    } else {
        check(failed.value&&WaitForSingleObject(failed,5000)==WAIT_OBJECT_0,"NTE or rejected activation signals failure");
        Handle started(OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str()));
        check(!started.value,"NTE and rejected activation never start the ZZZ worker");
        check(boot_failure_matches(boot_failed,mode!=L"nte"),
            "conflicting/incomplete activation rejected before entering a game worker");
        if(ready.value)check(WaitForSingleObject(ready,0)==WAIT_TIMEOUT,"unsupported fixture never claims UI Ready");
    }
}
void run() {
    using touchui::payload::Kind;
    using touchui::payload::select;
    {
        Handle delayed(CreateEventW(nullptr,TRUE,FALSE,nullptr));check(delayed.value!=nullptr,"create delayed dispatcher failure fixture");
        check(boot_failure_matches(delayed,false),"valid activation rejects unexpected dispatcher failure");
        std::jthread publish([&]{Sleep(20);SetEvent(delayed);});
        check(boot_failure_matches(delayed,true),"rejected activation waits for independently published BootFailed");
        check(!boot_failure_matches(delayed,false),"signaled BootFailed cannot pass valid activation expectation");
    }
    check(select(false,false,false,false)==Kind::Inactive,"unconfigured DLL stays inactive");
    check(select(true,false,false,false)==Kind::ZZZ,"existing quiet ZZZ logging object selects ZZZ");
    check(select(false,true,true,false)==Kind::NTE,"owned legacy NTE fixture events supported");
    check(select(false,true,true,true)==Kind::NTE,"coordinated NTE session supported");
    check(select(true,true,true,true)==Kind::Inactive,"mixed activation rejected");
    check(select(false,false,false,true)==Kind::Inactive,"config without lifecycle events rejected");
    check(select(false,true,false,false)==Kind::Inactive,"partial NTE activation rejected");
    check(select(false,false,false,false,true,true,true)==Kind::EF,"complete quiet EF session selects EF");
    check(select(true,false,false,false,true,true,true)==Kind::Inactive,"EF/ZZZ conflict rejected");
    check(select(false,true,true,true,true,true,true)==Kind::Inactive,"EF/NTE conflict rejected");
    check(select(false,false,false,false,false,true,true)==Kind::Inactive,"EF missing logging object rejected");
    check(select(false,false,false,false,true,false,true)==Kind::Inactive,"EF missing ready object rejected");
    check(select(false,false,false,false,true,true,false)==Kind::Inactive,"EF missing failure object rejected");
    for(unsigned mask=1;mask<8;++mask) {
        const bool log=(mask&1)!=0,ready=(mask&2)!=0,failed=(mask&4)!=0;
        const auto with_ap=[&](bool zzz,bool nte,bool ef,bool ak,bool pp) {
            return select(zzz,nte,nte,nte,ef,ef,ef,ak,ak,ak,pp,pp,pp,log,ready,failed);
        };
        check(with_ap(false,false,false,false,false)==(mask==7?Kind::AP:Kind::Inactive),"AP requires all launch events");
        for(int i=0;i<5;++i)
            check(with_ap(i==0,i==1,i==2,i==3,i==4)==Kind::Inactive,"AP conflicts with every other worker");
        check(select(false,false,false,false,false,false,false,log,ready,failed)==(mask==7?Kind::AK:Kind::Inactive),"AK requires all three coordination objects");
        check(select(true,false,false,false,false,false,false,log,ready,failed)==Kind::Inactive,"every AK/ZZZ conflict rejected");
        check(select(false,true,true,true,false,false,false,log,ready,failed)==Kind::Inactive,"every AK/NTE conflict rejected");
        check(select(false,false,false,false,true,true,true,log,ready,failed)==Kind::Inactive,"every AK/EF conflict rejected");
        check(select(false,false,false,false,false,false,false,false,false,false,log,ready,failed)==(mask==7?Kind::PP:Kind::Inactive),"PP requires all coordination objects");
        check(select(true,false,false,false,false,false,false,false,false,false,log,ready,failed)==Kind::Inactive,"every PP/ZZZ conflict rejected");
        check(select(false,true,true,true,false,false,false,false,false,false,log,ready,failed)==Kind::Inactive,"every PP/NTE conflict rejected");
        check(select(false,false,false,false,true,true,true,false,false,false,log,ready,failed)==Kind::Inactive,"every PP/EF conflict rejected");
        check(select(false,false,false,false,false,false,false,true,true,true,log,ready,failed)==Kind::Inactive,"every PP/AK conflict rejected");
    }
    check(select(false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true,true,false)==Kind::InfinityNikki,"owned IN fixture events select InfinityNikki");
    check(select(false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true,true,true)==Kind::InfinityNikki,"coordinated IN session selects InfinityNikki");
    check(select(false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true)==Kind::Inactive,"IN config without lifecycle events rejected");
    check(select(false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true,false,false)==Kind::Inactive,"partial IN activation rejected");
    check(select(true,false,false,false,false,false,false,false,false,false,false,false,false,false,false,false,true,true,true)==Kind::Inactive,"IN/ZZZ conflict rejected");
    check(select(false,true,true,true,false,false,false,false,false,false,false,false,false,false,false,false,true,true,true)==Kind::Inactive,"IN/NTE conflict rejected");
    check(select(false,false,false,false,false,false,false,false,false,false,false,false,false,true,true,true,true,true,true)==Kind::Inactive,"IN/AP conflict rejected");
    for(const auto mode:{L"zzz",L"nte",L"mixed",L"partial",L"ef",L"efmixed",L"efpartial",L"ak",L"akzzz",L"aknte",L"akef",L"akpartial",
        L"pp",L"ppzzz",L"ppnte",L"ppef",L"ppak",L"pppartial",L"ap",L"appp",L"appartial",L"in",L"inap",L"inpartial"}) {
        game::Child process;process.start(module_path(),false,L"--child "+std::wstring(mode));
        check(WaitForSingleObject(process.info.hProcess,15000)==WAIT_OBJECT_0,"owned dispatch fixture finishes");
        DWORD code{};check(GetExitCodeProcess(process.info.hProcess,&code)&&code==0,"unified DLL dispatch fixture passes");
    }
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3&&std::wstring_view(argv[1])==L"--child")child(argv[2]);
        else {check(argc==1,"fixture command arguments");run();}
        std::cout<<"PASS: "<<checks<<" unified payload dispatch checks\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<"\n";return 1;}
}
