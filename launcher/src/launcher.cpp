#include "profile.hpp"
#include "file_probe.hpp"
#include "win_util.hpp"
#include "elevation.hpp"
#include "game.hpp"
#include "gi_touch.hpp"
#include "sr_mobile.hpp"
#include "ww_launch.hpp"
#include "nte_launch.hpp"
#include "nte_launcher.hpp"
#include "nte_cloud.hpp"
#include "ef_launch.hpp"
#include "ef_parent.hpp"
#include "ak_launch.hpp"
#include "pp_launch.hpp"
#include "ap_launch.hpp"
#include "ap_runtime.hpp"
#include "ap_session.hpp"
#include "in_launch.hpp"
#include "in_launcher.hpp"
#include "wwm_launch.hpp"
#include "launcher_log.hpp"
#include "load_library_diagnostic.hpp"
#include <tlhelp32.h>
#include <iostream>
#include <optional>
#include <algorithm>

namespace fs=std::filesystem;
bool log_enabled{};
struct Module {uintptr_t base{};fs::path path;};
std::vector<Module> modules(DWORD pid) {
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,pid));
    if(snap.value==INVALID_HANDLE_VALUE)return {};
    MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);std::vector<Module> result;
    if(Module32FirstW(snap,&entry))do {result.push_back({reinterpret_cast<uintptr_t>(entry.modBaseAddr),entry.szExePath});}while(Module32NextW(snap,&entry));
    return result;
}
std::optional<Module> find_module(DWORD pid,const fs::path& name) {
    for(auto& m:modules(pid))if(_wcsicmp(m.path.filename().c_str(),name.c_str())==0)return m;
    return {};
}
fs::path process_path(HANDLE process) {
    std::vector<wchar_t> text(32768);DWORD length=static_cast<DWORD>(text.size());
    if(!QueryFullProcessImageNameW(process,0,text.data(),&length))throw std::runtime_error("Cannot read process path");
    return std::wstring(text.data(),length);
}
std::vector<DWORD> find_games(game::Kind kind) {
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0));
    if(snap.value==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot enumerate processes");
    PROCESSENTRY32W entry{};entry.dwSize=sizeof(entry);std::vector<DWORD> result;
    if(Process32FirstW(snap,&entry))do {if(game::accepts(kind,entry.szExeFile))result.push_back(entry.th32ProcessID);}while(Process32NextW(snap,&entry));
    return result;
}
void probe_assembly(const fs::path& path) {
    if(log_enabled)std::wcout<<L"Checking GameAssembly: "<<path<<L"\n";
    const auto result=discovery::probe_file(path);
    if(log_enabled)discovery::print_json(std::cout,result);
}
void* remote_load_library(DWORD pid) {
    auto local=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");
    HMODULE host{};
    if(!local||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(local),&host))throw std::runtime_error("Cannot locate LoadLibraryW host module");
    auto remote=find_module(pid,fs::path(module_path(host)).filename());
    if(!remote)throw std::runtime_error("LoadLibraryW host module not present in target");
    const uintptr_t offset=reinterpret_cast<uintptr_t>(local)-reinterpret_cast<uintptr_t>(host);
    return reinterpret_cast<void*>(remote->base+offset);
}
void inject(const game::Child& child,game::Kind kind,const fs::path& payload) {
    if(!fs::is_regular_file(payload))throw std::runtime_error("Selected payload DLL must be beside the launcher");
    const auto process=child.info.hProcess;const auto pid=child.info.dwProcessId;
    // Use the retained owned-child handle, never reopen an arbitrary PID.
    if(!game::accepts(kind,process_path(process)))throw std::runtime_error("Target process identity changed");
    if(kind!=game::Kind::ZZZ)throw std::runtime_error("Unexpected DLL injection target");
    if(!find_module(pid,L"GameAssembly.dll"))throw std::runtime_error("GameAssembly module disappeared");
    const auto text=payload.wstring();SIZE_T bytes=(text.size()+1)*sizeof(wchar_t);
    auto loader=remote_load_library(pid);
    void* remote=VirtualAllocEx(process,nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!remote)throw std::runtime_error("VirtualAllocEx failed, Windows error "+std::to_string(GetLastError()));
    SIZE_T written{};
    if(!WriteProcessMemory(process,remote,text.c_str(),bytes,&written)||written!=bytes){VirtualFreeEx(process,remote,0,MEM_RELEASE);throw std::runtime_error("WriteProcessMemory failed");}
    Handle thread(CreateRemoteThread(process,nullptr,0,reinterpret_cast<LPTHREAD_START_ROUTINE>(loader),remote,0,nullptr));
    if(!thread.value){auto error=GetLastError();VirtualFreeEx(process,remote,0,MEM_RELEASE);throw std::runtime_error("CreateRemoteThread failed, Windows error "+std::to_string(error));}
    DWORD wait=WaitForSingleObject(thread,30000);
    if(wait!=WAIT_OBJECT_0)throw std::runtime_error("LoadLibrary wait did not complete within 30 s. Remote path allocation retained until process exit; do not reinject blindly.");
    VirtualFreeEx(process,remote,0,MEM_RELEASE);
    // GetExitCodeThread truncates a 64-bit HMODULE. Verify the actual module instead.
    auto loaded=find_module(pid,payload.filename());
    if(!loaded||_wcsicmp(loaded->path.c_str(),payload.c_str())!=0)throw std::runtime_error("Payload module was not loaded at the expected path");
    if(log_enabled)std::cout<<"DLL loaded. Initializing game UI...\n";
}
void usage() {
    std::cout<<"TouchUILaunch (Windows x64, experimental)\n"
        "  --GI | --SR | --ZZZ | --WW | --NTE | --EF | --AK | --PP | --AP | --IN | --WWM  Choose exactly one game\n"
        "  --game <exe>                          Required for GI/SR/WW/NTE/EF/AK/PP/AP/IN/WWM; optional for ZZZ\n"
        "  --extra <arguments>                   Append one raw argument string to the selected game\n"
        "  --WW                                  Launch with -CloudGame -CloudGamePlatform=Android\n"
        "  --WWM                                 Where Winds Meet: zero-injection temporary ntunisdk.cfg cloud touch UI\n"
        "  --AP                                  Launch with -start=azurpromilia_launcher -clientPlatform=android\n"
        "                                        align DXT5 and select formation/sign-in scenes\n"
        "  --EF                                  Endfield: touch UI and independent native UI pointers\n"
        "  --AK                                  Arknights: mobile UI and Windows multitouch input\n"
        "  --PP                                  Petit Planet: experimental forced touch UI/control scheme\n"
        "  --IN                                  Infinity Nikki: xstarter -skiplauncher relay + UE5 touch UI\n"
        "  --in-launcher <exe>                   IN: official xstarter.exe, launcher.exe or InfinityNikki.exe (otherwise auto-detect xstarter)\n"
        "  --ef-launcher <Games.exe>              EF: installed official launcher, CN/global (otherwise auto-detect)\n"
        "  --NTE                                 NTE: independent SDK login host and touch UI by default\n"
        "  --nte-official                        NTE: use the official launcher relay instead\n"
        "  --nte-launcher <exe>                   NTE: select official mode with this launcher path\n"
        "  --nte-no-inject                       NTE: optional zero-injection cloud touch UI + temporary read-only Engine.ini\n"
        "  --nte-direct                          Compatibility alias for default independent NTE login\n"
        "  --nte-region <CN|Global>               NTE independent login region (otherwise auto-detect)\n"
        "  --ZZZ --probe [--game <exe>]           Verify files only; never launch/inject\n"
        "  --probe-auto                          Compatibility alias for --probe (ZZZ)\n"
        "  --log                                 Console + launcher file logs; ZZZ/NTE/EF/AK/PP/AP/IN DLL log\n"
        "  --help                                Show this help\n"
        "Game commands request Windows administrator approval automatically when needed.\n"
        "WW starts with cloud UI arguments after elevation, without injection.\n"
        "WWM stages temporary ntunisdk.cfg beside NtUniSdkBase.dll without injection and cleans up on game exit.\n"
        "NTE --nte-no-inject uses cloud UI arguments and temporary read-only Engine.ini restored on game exit without DLL injection.\n"
        "--help, --probe and --probe-auto run without requesting elevation.\n"
        "Launch only: exit the selected game first. No attaching to running games.\n"
        "No anti-cheat bypass, driver installation or game-file modification.\n";
}
int wmain(int argc,wchar_t** argv) {
    // Read the logging option before validation, including errors preceding --log.
    for(int i=1;i<argc;++i) {
        const std::wstring_view argument=argv[i];
        if((argument==L"--game"||argument==L"--extra"||argument==L"--nte-launcher"||argument==L"--nte-region"||argument==L"--ef-launcher"||argument==L"--in-launcher")&&i+1<argc){++i;continue;}
        if(argument==L"--log")log_enabled=true;
    }
    launcher_log::Session diagnostics(log_enabled);
    bool elevation_relaunch{};
    try {
        fs::path own_dir=fs::path(module_path()).parent_path();
        diagnostics.open(own_dir);
        const auto root=fs::weakly_canonical(own_dir/L".."/L"..");
        fs::path game=root/L"Client"/L"3.2"/L"ZenlessZoneZero.exe";
        if(!fs::is_regular_file(game)) {
            for(const auto& relative:{fs::path(L"Client/ZenlessZoneZero Game/ZenlessZoneZero.exe"),fs::path(L"ZenlessZoneZero Game/ZenlessZoneZero.exe")}) {
                if(fs::is_regular_file(root/relative)){game=root/relative;break;}
            }
        }
        fs::path payload=own_dir/touchui::payload::filename;
        std::wstring action,extra_arguments;bool explicit_game{},explicit_action{},explicit_extra{},explicit_nte_launcher{};
        fs::path nte_launcher;bool nte_direct{},nte_official{},nte_no_inject{};std::wstring nte_region;
        fs::path ef_launcher;bool explicit_ef_launcher{};
        fs::path in_launcher;bool explicit_in_launcher{};
        std::optional<touchui::in::LaunchPlan> in_plan;
        std::optional<touchui::nte::LoginHostPlan> nte_host;
        std::optional<game::Kind> selected;
        std::vector<std::wstring> forwarded_args;
        for(int i=1;i<argc;++i) {
            std::wstring arg=argv[i];
            if(arg==L"--help"||arg==L"-h"){usage();return 0;}
            if(arg==elevation::relaunch_flag){if(elevation_relaunch)throw std::runtime_error("Duplicate elevation marker");elevation_relaunch=true;continue;}
            forwarded_args.push_back(arg);
            if(const auto kind=game::parse(arg)){game::select(selected,*kind);}
            else if(arg==L"--game"&&i+1<argc){if(explicit_game)throw std::runtime_error("Duplicate --game");game=fs::weakly_canonical(fs::absolute(argv[++i]));explicit_game=true;forwarded_args.push_back(game.wstring());}
            else if(arg==L"--extra"&&i+1<argc){if(explicit_extra)throw std::runtime_error("Duplicate --extra");extra_arguments=argv[++i];explicit_extra=true;forwarded_args.push_back(extra_arguments);}
            else if(arg==L"--nte-launcher"&&i+1<argc){if(explicit_nte_launcher)throw std::runtime_error("Duplicate --nte-launcher");nte_launcher=fs::weakly_canonical(fs::absolute(argv[++i]));explicit_nte_launcher=true;forwarded_args.push_back(nte_launcher.wstring());}
            else if(arg==L"--ef-launcher"&&i+1<argc){if(explicit_ef_launcher)throw std::runtime_error("Duplicate --ef-launcher");ef_launcher=fs::weakly_canonical(fs::absolute(argv[++i]));explicit_ef_launcher=true;forwarded_args.push_back(ef_launcher.wstring());}
            else if(arg==L"--in-launcher"&&i+1<argc){if(explicit_in_launcher)throw std::runtime_error("Duplicate --in-launcher");in_launcher=fs::weakly_canonical(fs::absolute(argv[++i]));explicit_in_launcher=true;forwarded_args.push_back(in_launcher.wstring());}
            else if(arg==L"--nte-direct"){if(nte_direct)throw std::runtime_error("Duplicate --nte-direct");nte_direct=true;}
            else if(arg==L"--nte-official"){if(nte_official)throw std::runtime_error("Duplicate --nte-official");nte_official=true;}
            else if(arg==L"--nte-no-inject"){if(nte_no_inject)throw std::runtime_error("Duplicate --nte-no-inject");nte_no_inject=true;}
            else if(arg==L"--nte-region"&&i+1<argc){if(!nte_region.empty())throw std::runtime_error("Duplicate --nte-region");nte_region=argv[++i];forwarded_args.push_back(nte_region);if(nte_region!=L"CN"&&nte_region!=L"Global")throw std::runtime_error("--nte-region must be CN or Global");}
            else if(arg==L"--probe"||arg==L"--probe-auto") {
                if(explicit_action)throw std::runtime_error("Choose only one action");action=arg.substr(2);explicit_action=true;
            } else if(arg==L"--log") {
                // Already applied above; forwarded unchanged for UAC relaunch.
            } else throw std::runtime_error("Unknown or incomplete argument (use --help)");
        }
        game::validate(selected,game,explicit_game,!action.empty());
        std::optional<touchui::ap::LaunchPlan> ap;
        if(*selected==game::Kind::AP)ap=touchui::ap::launch_plan();
        if(explicit_ef_launcher&&*selected!=game::Kind::EF)throw std::runtime_error("--ef-launcher requires --EF");
        if(explicit_in_launcher&&*selected!=game::Kind::InfinityNikki)throw std::runtime_error("--in-launcher requires --IN");
        if(explicit_nte_launcher&&*selected!=game::Kind::NTE)throw std::runtime_error("--nte-launcher requires --NTE");
        if(nte_direct&&*selected!=game::Kind::NTE)throw std::runtime_error("--nte-direct requires --NTE");
        if(nte_official&&*selected!=game::Kind::NTE)throw std::runtime_error("--nte-official requires --NTE");
        if(nte_no_inject&&*selected!=game::Kind::NTE)throw std::runtime_error("--nte-no-inject requires --NTE");
        if(nte_direct&&explicit_nte_launcher)throw std::runtime_error("--nte-direct cannot be combined with --nte-launcher");
        if(nte_direct&&nte_official)throw std::runtime_error("--nte-direct cannot be combined with --nte-official");
        const bool nte_use_official=nte_official||explicit_nte_launcher;
        if(!nte_region.empty()&&(*selected!=game::Kind::NTE||nte_use_official))throw std::runtime_error("--nte-region requires independent --NTE login");
        if(log_enabled)std::cout<<"Selected game: "<<launcher_log::utf8(game::flag(*selected))<<"; executable: "<<launcher_log::utf8(game.wstring())<<std::endl;
        if(action==L"probe"||action==L"probe-auto") {
            diagnostics.stage("ZZZ: read-only file probe");
            if(!fs::is_regular_file(game))throw std::runtime_error("Game executable not found; specify --game");
            probe_assembly(game.parent_path()/L"GameAssembly.dll");
            if(!fs::is_regular_file(payload))throw std::runtime_error("Payload DLL missing");
            if(log_enabled)std::wcout<<L"Payload: "<<payload<<L"\nProbe passed. No game process was launched or modified.\n";return 0;
        }
        if((*selected==game::Kind::ZZZ||(*selected==game::Kind::NTE&&!nte_no_inject)||*selected==game::Kind::EF||*selected==game::Kind::AK||*selected==game::Kind::PP||*selected==game::Kind::AP||*selected==game::Kind::InfinityNikki)&&!fs::is_regular_file(payload))throw std::runtime_error("Selected payload DLL missing");
        game::require_stopped(!find_games(*selected).empty());
        if(*selected==game::Kind::EF)ef_launcher=touchui::ef::parent_for(ef_launcher);
        if(*selected==game::Kind::WWM) {
            (void)touchui::wwm::target_directories(game);
        }
        if(*selected==game::Kind::InfinityNikki) {
            in_plan=touchui::in::plan_for(in_launcher);
            touchui::in::game_root_from_shipping(game);
            if(log_enabled)std::wcout<<L"IN official launcher: "<<in_plan->entry
                <<(in_plan->skip_launcher_ui?L" -skiplauncher":L"")<<L"\n";
            touchui::in::require_launcher_stopped();
        }
        if(*selected==game::Kind::NTE&&nte_use_official) {
            nte_launcher=touchui::nte::launcher_for(game,nte_launcher);
            const auto nte_root=touchui::nte::installation_root(game,nte_launcher);
            if(nte_no_inject)(void)touchui::nte::region_from_launcher(nte_launcher,nte_root);
            if(log_enabled)std::wcout<<L"NTE official launcher: "<<nte_launcher<<L"\n";
            touchui::nte::require_launcher_stopped();
        }
        if(*selected==game::Kind::NTE&&!nte_use_official) {
            nte_host=touchui::nte::login_host_for(game,own_dir,nte_region);
            touchui::nte::require_launcher_stopped();
            if(log_enabled)std::wcout<<L"NTE independent login region: "<<nte_host->region
                <<L"; SDK installation root: "<<nte_host->root<<L"\n";
        }
        // Elevate the launcher before any launch or injection, so the
        // parent cannot perform the action twice. The child verifies its token.
        diagnostics.stage("check administrator privileges");
        if(elevation::needs_relaunch(elevation::is_elevated(),elevation_relaunch)) {
            diagnostics.stage("request administrator privileges");
            forwarded_args.emplace_back(elevation::relaunch_flag);
            if(log_enabled)std::cout<<"Requesting Windows administrator approval...\n"<<std::flush;
            const auto result=elevation::relaunch(module_path(),forwarded_args,fs::current_path().wstring());
            if(log_enabled&&result==ERROR_CANCELLED)std::cerr<<"Administrator approval canceled. No game action was performed.\n";
            if(log_enabled&&result&&result!=ERROR_CANCELLED)std::cerr<<"ERROR: elevated launcher exited with code "<<result<<". See logs/launcher-*.log beside this executable.\n";
            return static_cast<int>(result);
        }
        // Serialize launches of this game type, including launches from other tool copies.
        const auto lock_name=L"Local\\TouchUILaunch.Launch."+std::wstring(game::flag(*selected));
        Handle launch_lock(CreateMutexW(nullptr,FALSE,lock_name.c_str()));
        if(!launch_lock.value)throw std::runtime_error("Cannot create game launch mutex");
        const auto lock_result=WaitForSingleObject(launch_lock,0);
        if(lock_result!=WAIT_OBJECT_0&&lock_result!=WAIT_ABANDONED)throw std::runtime_error("Another launcher is starting this game");
        struct Unlock {HANDLE handle;~Unlock(){ReleaseMutex(handle);}} unlock{launch_lock};
        game::require_stopped(!find_games(*selected).empty());
        if(*selected==game::Kind::NTE) {
            if(nte_no_inject) {
                touchui::nte::launch_no_inject(game,nte_launcher,extra_arguments,
                    [&](std::string_view stage){diagnostics.stage(stage);},nte_host?&*nte_host:nullptr);
            } else {
                touchui::nte::launch_mobile(game,nte_launcher,payload,log_enabled,extra_arguments,
                    [&](std::string_view stage){diagnostics.stage(stage);},!nte_use_official,nte_host?&*nte_host:nullptr);
            }
            return 0;
        }
        if(*selected==game::Kind::InfinityNikki) {
            touchui::in::launch_mobile(game,*in_plan,payload,log_enabled,extra_arguments,
                [&](std::string_view stage){diagnostics.stage(stage);});
            return 0;
        }
        if(*selected==game::Kind::WWM) {
            diagnostics.stage("WWM: stage temporary ntunisdk.cfg for Android cloud touch UI");
            touchui::wwm::ConfigGuard config_guard(game);
            if(log_enabled) {
                for(const auto& entry:config_guard.staged()) {
                    std::wcout<<L"WWM staged config: "<<entry.cfg_path<<L"\n";
                }
            }
            diagnostics.stage("create new game process");
            if(log_enabled&&!extra_arguments.empty())std::cout<<"Game launch arguments: "<<launcher_log::utf8(extra_arguments)<<std::endl;
            game::Child child;
            child.start(game,false,extra_arguments);
            const DWORD pid=child.info.dwProcessId;
            if(log_enabled)std::cout<<"Started game, PID "<<pid<<"\n";
            child.release();
            touchui::wwm::ActiveGuardScope active_guard(config_guard);
            diagnostics.stage("WWM: game launched with temporary ntunisdk.cfg; waiting for exit to clean up");
            if(WaitForSingleObject(child.info.hProcess,INFINITE)!=WAIT_OBJECT_0) {
                throw std::runtime_error("WWM: cannot wait for owned game exit");
            }
            config_guard.restore();
            diagnostics.stage("WWM: game exited and temporary ntunisdk.cfg cleaned up");
            return 0;
        }
        std::unique_ptr<touchui::gi::PreparedImage> gi_image;
        if(*selected==game::Kind::GI) {
            diagnostics.stage("GI: discover and validate UI and joystick instructions");
            gi_image=std::make_unique<touchui::gi::PreparedImage>(game);
        }
        diagnostics.stage("create new game process");
        const bool mobile_patch=*selected==game::Kind::GI||*selected==game::Kind::SR;
        std::wstring arguments=*selected==game::Kind::WW?std::wstring(touchui::ww::cloud_arguments):
            ap?std::wstring(ap->arguments):L"";
        if(!extra_arguments.empty()) {
            if(!arguments.empty())arguments+=L" ";
            arguments+=extra_arguments;
        }
        if(log_enabled&&!arguments.empty())std::cout<<"Game launch arguments: "<<launcher_log::utf8(arguments)<<std::endl;
        std::unique_ptr<touchui::ef::OfficialParent> ef_parent;
        if(*selected==game::Kind::EF) {
            diagnostics.stage("EF: create verified official launcher parent");
            if(log_enabled)std::wcout<<L"EF official parent: "<<ef_launcher<<L"\n";
            ef_parent=std::make_unique<touchui::ef::OfficialParent>(ef_launcher);
        }
        game::Child child;child.start(game,mobile_patch||*selected==game::Kind::EF||*selected==game::Kind::AK||*selected==game::Kind::PP||*selected==game::Kind::AP,arguments,nullptr,ef_parent?ef_parent->process():nullptr);
        const DWORD pid=child.info.dwProcessId;
        if(log_enabled)std::cout<<"Started game, PID "<<pid<<"\n";
        if(*selected==game::Kind::WW) {
            child.release();
            diagnostics.stage("WW: game launched with Android cloud UI arguments");
            return 0;
        }
        if(ap) {
            Handle ap_logging(touchui::ap::create_event(pid,L"Log",log_enabled));
            Handle ap_ready(touchui::ap::create_event(pid,L"Ready"));
            Handle ap_failed(touchui::ap::create_event(pid,L"Failed"));
            diagnostics.stage("AP: preload scene selector before game main thread");
            touchui::loader::load_direct(child.info.hProcess,payload);
            child.resume();
            diagnostics.stage("AP: wait for GameAssembly.dll");
            if(log_enabled)std::cout<<"Waiting for GameAssembly.dll (up to 180 s)...\n";
            touchui::ap::wait_for_game_assembly(child.info.hProcess,pid);
            diagnostics.stage("AP: patch DXT5 dynamic atlas alignment");
            touchui::ap::patch_loaded_atlas(child.info.hProcess,pid);
            diagnostics.stage("AP: wait for Unity scene selector readiness");
            touchui::ap::wait_ready(child.info.hProcess,ap_ready,ap_failed);
            child.release();
            diagnostics.stage("AP: atlas verified and scene selector ready");
            if(log_enabled)std::cout<<"Azur Promilia started with Android UI arguments; atlas alignment patched and scene selector ready.\n";
            return 0;
        }
        if(*selected==game::Kind::PP) {
            Handle pp_logging(touchui::pp::create_event(pid,L"Log",log_enabled));
            Handle pp_ready(touchui::pp::create_event(pid,L"Ready"));
            Handle pp_failed(touchui::pp::create_event(pid,L"Failed"));
            diagnostics.stage("PP: preload touch UI payload before game main thread");
            touchui::loader::load_direct(child.info.hProcess,payload);
            child.resume();diagnostics.stage("PP: verify real control-mode switch and TouchScreen readback");
            touchui::pp::wait_ready(child.info.hProcess,pp_ready,pp_failed);
            child.release();
            if(log_enabled)std::cout<<"Petit Planet TouchScreen state verified; visible HUD and touch input require in-game acceptance.\n";
            return 0;
        }
        if(*selected==game::Kind::AK) {
            Handle ak_logging(touchui::ak::create_event(pid,L"Log",log_enabled));
            Handle ak_ready(touchui::ak::create_event(pid,L"Ready"));
            Handle ak_failed(touchui::ak::create_event(pid,L"Failed"));
            diagnostics.stage("AK: preload touch payload before game main thread");
            const auto loaded=touchui::loader::load_direct(child.info.hProcess,payload);
            if(log_enabled)std::cout<<"AK payload mapped at "<<touchui::loader::hex(loaded.module.base)<<std::endl;
            child.resume();diagnostics.stage("AK: verify mobile UI mode and touch bridge");
            touchui::ak::wait_ready(child.info.hProcess,ak_ready,ak_failed);
            child.release();
            if(log_enabled)std::cout<<"Arknights mobile UI predicate and Windows multitouch bridge verified.\n";
            return 0;
        }
        if(*selected==game::Kind::EF) {
            Handle ef_logging(touchui::ef::create_event(pid,L"Log",log_enabled));
            Handle ef_ready(touchui::ef::create_event(pid,L"Ready"));
            Handle ef_failed(touchui::ef::create_event(pid,L"Failed"));
            diagnostics.stage("EF: preload layout payload before game main thread");
            if(log_enabled)std::cout<<touchui::loader::mitigations(child.info.hProcess)<<std::endl;
            const auto loaded=touchui::loader::load_direct(child.info.hProcess,payload);
            if(log_enabled)std::cout<<"EF payload mapped at "<<touchui::loader::hex(loaded.module.base)
                <<"; loader thread exit="<<touchui::loader::hex(loaded.thread_exit)<<std::endl;
            diagnostics.stage("EF: resume game main thread");child.resume();
            diagnostics.stage("EF: wait for Touch input state confirmation");
            touchui::ef::wait_ready(child.info.hProcess,ef_ready,ef_failed);
            if(log_enabled)std::cout<<"Endfield touch UI state confirmed. Native touch input is unchanged.\n";
            if(log_enabled)std::wcout<<L"Log: "<<own_dir/L"logs"/(L"ef-"+std::to_wstring(pid)+L".log")<<L"\n";
            child.release();
            diagnostics.stage("EF: touch UI ready; retaining official parent until game exit");
            if(WaitForSingleObject(child.info.hProcess,INFINITE)!=WAIT_OBJECT_0)throw std::runtime_error("EF: cannot wait for owned game exit");
            return 0;
        }
        if(mobile_patch) {
            const auto progress=[&](std::string_view stage){diagnostics.stage(stage);};
            if(*selected==game::Kind::GI) {
                touchui::gi::initialize(child,*gi_image,log_enabled,progress);
            } else {
                touchui::sr::initialize(child,game,log_enabled,progress);
            }
            diagnostics.stage("resume game main thread");
            child.resume();child.release();
            if(log_enabled)std::cout<<"Game main thread resumed.\n";
            return 0;
        }
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));
        if(!process.value)throw std::runtime_error("Cannot query game process, Windows error "+std::to_string(GetLastError()));
        if(!game::accepts(*selected,process_path(process)))throw std::runtime_error("New game process identity changed");
        diagnostics.stage("ZZZ: wait for GameAssembly.dll");
        auto assembly=find_module(pid,L"GameAssembly.dll");
        if(!assembly&&log_enabled)std::cout<<"Waiting for GameAssembly.dll (up to 120 s)...\n";
        for(int i=0;!assembly&&i<600;++i) {
            if(WaitForSingleObject(process,200)==WAIT_OBJECT_0)throw std::runtime_error("Game exited before GameAssembly loaded");
            assembly=find_module(pid,L"GameAssembly.dll");
        }
        if(!assembly)throw std::runtime_error("GameAssembly module unavailable");
        if(find_module(pid,payload.filename()))throw std::runtime_error("Payload unexpectedly loaded in newly created game");
        // The DLL retains the logging event after this launcher exits.
        Handle logging(CreateEventW(nullptr,TRUE,log_enabled,log_event_name(pid).c_str()));
        if(!logging.value)throw std::runtime_error("Cannot create payload logging event");
        if(!(log_enabled?SetEvent(logging):ResetEvent(logging)))throw std::runtime_error("Cannot configure payload logging");
        diagnostics.stage("ZZZ: load touch payload");inject(child,*selected,payload);
        HANDLE started{};
        for(int i=0;i<200&&!started;++i) {
            started=OpenEventW(SYNCHRONIZE,FALSE,started_event_name(pid).c_str());
            if(!started)Sleep(100);
        }
        Handle started_handle(started);
        if(!started)throw std::runtime_error("Payload startup unavailable; rerun with --log for diagnostics");
        if(log_enabled)std::cout<<"Payload started. Input hooks and UI initialize asynchronously.\n";
        if(log_enabled)std::wcout<<L"Log: "<<own_dir/L"logs"/(L"touch-"+std::to_wstring(pid)+L".log")<<L"\n";
        child.release();
        return 0;
    } catch(const std::exception& ex){diagnostics.failure(ex.what(),elevation_relaunch);return 2;}
}
