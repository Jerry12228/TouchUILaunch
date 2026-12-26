#include "nte_fixture.hpp"
#include "nitsa_hud_tests.hpp"
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace touchui::nte;
unsigned checks{},input_calls{};bool input_pressed{};void* input_context{};
bool eligible=true;
bool native_eligibility(void*){SetLastError(4321);return eligible;}
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
template<class Action> void rejects(Action action,const char* message) {
    bool rejected{};try {action();}catch(const std::exception&){rejected=true;}check(rejected,message);
}
void native_input(void* context,bool pressed){++input_calls;input_context=context;input_pressed=pressed;SetLastError(pressed?1234:5678);}
struct CityFixture:nte_fixture::Fixture {
    static constexpr uintptr_t bridge=0x3900,input=0x3a00,press=0x3b00,release=0x3c00,key=0x9200,eligibility=0x3d40;
    static constexpr uint64_t key_value=0x13572468;
    std::array<uintptr_t,2> predicate_calls{},key_loads{};
    explicit CityFixture(bool saved=false,int key_base=3):Fixture(saved) {
        text(0x5400,"K2_InputSwing");wide(0x5480,L"HTCharacterSwingState");pair(0x6440,0x5400,0x3700);
        lazy(0x3600,0x9180);emit(0x360c,{0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x360f,0x3613,0x5480);
        emit(0x3800,{0xe8,0,0,0,0,0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x3801,0x3805,0x3600);rel(0x3808,0x380c,0x6440);
        emit(0x3700,{0x48,0x83,0xec,0x28,0xe8,0,0,0,0,0x48,0x83,0xc4,0x28,0xc3});rel(0x3705,0x3709,bridge);
        emit(bridge,{0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0xe8,0,0,0,0,0x0f,0xb6,0xd3,
            0x48,0x8b,0xc8,0xe8,0,0,0,0,0x48,0x83,0xc4,0x20,0x5b,0xc3});
        rel(bridge+9,bridge+13,0x3d00);rel(bridge+20,bridge+24,input);
        emit(0x3d00,{0x48,0x8b,0xc1,0xc3});emit(0x3d20,{0xb0,1,0xc3});
        emit(eligibility,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x85,0xc9,
            0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xd0,0x48,0x83,0xc4,0x20,0x5b,0xc3});
        put<uintptr_t>(eligibility+14,reinterpret_cast<uintptr_t>(&native_eligibility));
        emit(input,{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0});put<uintptr_t>(input+2,reinterpret_cast<uintptr_t>(&native_input));
        put<uint64_t>(key,key_value);
        functions.emplace_back(0x3800,0x380d);functions.emplace_back(0x3700,0x370e);
        functions.emplace_back(static_cast<uint32_t>(bridge),static_cast<uint32_t>(bridge+30));
        functions.emplace_back(static_cast<uint32_t>(input),static_cast<uint32_t>(input+12));
        functions.emplace_back(static_cast<uint32_t>(eligibility),static_cast<uint32_t>(eligibility+30));
        make_caller(press,true,0,key_base);make_caller(release,false,1,key_base);finish();
    }
    void make_caller(uintptr_t start,bool pressed,size_t index,int key_base=3) {
        uintptr_t at=start;std::vector<uintptr_t> branches;
        const auto op=[&](std::initializer_list<uint8_t> encoded){emit(at,encoded);at+=encoded.size();};
        const auto call=[&](uintptr_t target){op({0xe8,0,0,0,0});rel(at-4,at,target);};
        const auto branch=[&](uint8_t condition){op({0x0f,condition,0,0,0,0});branches.push_back(at-4);};
        if(key_base==12)op({0x53,0x41,0x54,0x48,0x83,0xec,0x28,0x4c,0x8b,0xe1,0x48,0x8b,0xd9});
        else if(key_base==5)op({0x53,0x55,0x48,0x83,0xec,0x28,0x48,0x8d,0x69,0x91,0x48,0x8b,0xd9});
        else op({0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9});
        call(0x3d20);op({0x84,0xc0});branch(0x84);
        if(index<2)predicate_calls[index]=at;
        call(predicate);op({0x84,0xc0});branch(0x85);
        if(index<2)key_loads[index]=at;
        op({0x48,0x8b,0x0d,0,0,0,0});rel(at-4,at,key);
        if(key_base==12)op({0x49,0x39,0x0c,0x24});else if(key_base==5)op({0x48,0x39,0x4d,0x6f});else op({0x48,0x39,0x0b});
        branch(0x85);
        if(pressed){op({0x48,0x8b,0xcb});call(eligibility);op({0x84,0xc0});branch(0x84);}
        if(pressed)op({0xb2,1});else op({0x33,0xd2});
        op({0x48,0x8b,0xcb});call(input);
        const auto exit=at;
        if(key_base==12)op({0x48,0x83,0xc4,0x28,0x41,0x5c,0x5b,0xc3});
        else if(key_base==5)op({0x48,0x83,0xc4,0x28,0x5d,0x5b,0xc3});
        else op({0x48,0x83,0xc4,0x20,0x5b,0xc3});
        for(const auto offset:branches)rel(offset,offset+4,exit);
        functions.emplace_back(static_cast<uint32_t>(start),static_cast<uint32_t>(at));
    }
    void finish() {
        std::sort(functions.begin(),functions.end());size_t entry=0xc000;
        put<uint32_t>(0x98+116+3*8,static_cast<uint32_t>(functions.size()*12));
        for(const auto& [begin,end]:functions){put<uint32_t>(entry,begin);put<uint32_t>(entry+4,end);put<uint32_t>(entry+8,0xd000);entry+=12;}
        sync();
    }
};
void discovery_tests() {
    for(const bool saved:{false,true}) {
        CityFixture f(saved);const auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
        check(city.bridge==CityFixture::bridge&&city.input==CityFixture::input&&city.key==CityFixture::key,
            "native owner, bool bridge, controller target and shared key discovered");
        check(city.sites[0].call==f.predicate_calls[0]&&city.sites[1].call==f.predicate_calls[1],
            "press and release retain distinct validated predicate callers");
        check(city.sites[0].eligibility==CityFixture::eligibility&&city.sites[0].key_base==3&&city.sites[1].key_base==3,
            "diagnostic operand and single-argument press gate contracts are decoded");
        city_skill::DiscoveryTrace trace;const auto observed=city_skill::discover(module,core,&trace);
        check(observed.sites[0].return_site==city.sites[0].return_site&&trace.rows.size()>=5,
            "discovery diagnostics identify the bridge and both accepted callers");
        trace.rows.resize(16);const auto bounded=city_skill::discover(module,core,&trace);
        check(bounded.input==city.input&&trace.rows.size()==16,"bounded diagnostic storage does not select another city implementation");
    }
    for(unsigned broken=0;broken<7;++broken) {
        CityFixture f;
        if(broken==0)f.wide(0x5480,L"OtherSwingState");
        if(broken==1)f.put<uint8_t>(CityFixture::bridge+15,0xd1);
        if(broken==2)f.rel(f.key_loads[1]+3,f.key_loads[1]+7,CityFixture::key+8);
        if(broken==3)f.put<uint8_t>(f.predicate_calls[1]+8,0x84);
        if(broken==4)f.make_caller(0x3e00,true,2);
        if(broken==5)f.put<uint8_t>(0x3d21,0);
        if(broken==6) {
            f.emit(CityFixture::bridge+13,{0x33,0xdb,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,0xe8,0,0,0,0,0x48,0x83,0xc4,0x20,0x5b,0xc3});
            f.rel(CityFixture::bridge+22,CityFixture::bridge+26,CityFixture::input);
            for(auto& range:f.functions)if(range.first==CityFixture::bridge)range.second=static_cast<uint32_t>(CityFixture::bridge+32);
        }
        f.finish();auto module=f.snapshot();const auto core=discover(module);std::string reason;
        check(!city_skill::discover_optional(module,core,reason)&&!reason.empty(),
            "wrong owner, bool forwarding, key pair, branch, ambiguity or desktop leaf is declined");
        check(f.live<uint32_t>(CityFixture::predicate)==core.predicate_original,"optional city discovery never changes native code");
    }
    nte_fixture::Fixture old;auto module=old.snapshot();std::string reason;const auto core=discover(module);
    check(!city_skill::discover_optional(module,core,reason)&&!reason.empty(),"pre-swing clients retain the existing mobile path");
    {
        CityFixture f;f.put<uint8_t>(f.key_loads[0]+9,0x08);f.finish();const auto snapshot=f.snapshot();
        const auto plan=city_skill::discover(snapshot,discover(snapshot));
        check(plan.sites[0].key_base==dx::none&&plan.sites[1].key_base==3,
            "volatile comparison bases disable the operand probe without selecting different city behavior");
    }
}
void key_probe_tests() {
    for(const auto base:{3,5,12}) {
        CityFixture f(false,base);const auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
        Hooks hooks;const auto target=reinterpret_cast<void*>(f.base+CityFixture::predicate);
        struct Cleanup {void* target;Hooks& hooks;~Cleanup(){MH_RemoveHook(target);hooks.rollback_pointers();delete city_skill::active.exchange(nullptr);}}
            cleanup{target,hooks};
        hooks.install(module,core,prepare_callbacks(f.base,core),&city);
        auto& scope=*city_skill::active.load();scope.observe_keys=true;
        const auto press=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press);
        const auto release=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::release);
        uint64_t key=CityFixture::key_value,other=key+1;eligible=true;
        press(&key);release(&key);press(&other);release(&other);
        check(scope.match[0]==1&&scope.match[1]==1&&scope.mismatch[0]==1&&scope.mismatch[1]==1&&scope.unreadable[0]==0,
            "real assembly callback captures RBX, RBP+displacement and R12 key operands without changing native comparisons");
        city_skill::NativeRegisters registers;registers.caller=scope.returns[0];registers.reg[base]=1;
        SetLastError(3456);check(!city_skill::native_mobile_probe(registers)&&GetLastError()==3456&&scope.unreadable[0]==1,
            "unreadable diagnostic operand leaves native policy and last error intact");
        registers.caller++;city_skill::native_mobile_probe(registers);
        check(scope.unreadable[0]==1,"adjacent callers cannot trigger an operand read");
        *reinterpret_cast<uint64_t*>(f.base+CityFixture::key)=0;
        uint64_t zero{};registers.caller=scope.returns[0];registers.reg[base]=reinterpret_cast<uintptr_t>(&zero)-(base==5?0x6f:0);
        city_skill::native_mobile_probe(registers);
        check(scope.expected_zero[0]==1&&scope.match[0]==2,"a readable zero expected key is explicit rather than an unreadable false positive");
    }
}
void callback_tests() {
    for(const bool saved:{false,true}) {
        CityFixture f(saved);const auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
        Hooks hooks;const auto target=reinterpret_cast<void*>(f.base+CityFixture::predicate);
        struct Cleanup {
            void* target;Hooks& hooks;
            ~Cleanup(){MH_RemoveHook(target);hooks.rollback_pointers();delete city_skill::active.exchange(nullptr);}
        } cleanup{target,hooks};
        uint64_t key=CityFixture::key_value,other=key+1;input_calls=0;input_context=nullptr;
        const auto press=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press);
        const auto release=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::release);
        const auto predicate=reinterpret_cast<bool(*)()>(target);
        press(&key);check(input_calls==1&&input_pressed&&input_context==&key,"original native key press reaches controller fixture");
        release(&key);check(input_calls==2&&!input_pressed,"original native key release reaches controller fixture");
        hooks.install(module,core,prepare_callbacks(f.base,core),&city);
        check(hooks.code_published&&predicate()&&native_mobile(),"unrelated predicate callers remain mobile, including atomic-entry clients");
        const auto before=input_calls;press(&key);
        check(input_calls==before+1&&input_pressed&&input_context==&key,"scoped native key press survives mobile predicate installation");
        release(&key);check(input_calls==before+2&&!input_pressed,"scoped release survives without a stuck held input");
        press(&other);release(&other);check(input_calls==before+2,"native key comparison remains in control for other keys");
        check(city_skill::active.load()->calls[0]==2&&city_skill::active.load()->calls[1]==2,
            "scope counters include both matching and rejected native key checks");
        uint8_t result{};reinterpret_cast<Exec>(f.live<uintptr_t>(0xa0d8))(nullptr,nullptr,&result);
        check(result==1,"reflection mobile selection is independent of scoped native-key preservation");
        check(!city_skill::native_key_caller(f.base+city.sites[0].return_site+1),"neighboring caller addresses cannot enter the scope");
    }
    {
        CityFixture f;auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
        Hooks hooks;const auto target=reinterpret_cast<void*>(f.base+CityFixture::predicate);
        struct Cleanup {void* target;Hooks& hooks;~Cleanup(){MH_RemoveHook(target);hooks.rollback_pointers();delete city_skill::active.exchange(nullptr);}}
            cleanup{target,hooks};
        hooks.install(module,core,prepare_callbacks(f.base,core),&city,false);
        uint64_t key=CityFixture::key_value;input_calls=0;
        reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press)(&key);
        reinterpret_cast<void(*)(void*)>(f.base+CityFixture::release)(&key);
        check(input_calls==0&&city_skill::active.load()->calls[0]==1&&city_skill::active.load()->calls[1]==1,
            "control build counts both callers while retaining the existing mobile result");
    }
    {
        CityFixture f;auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
        f.put<uint8_t>(city.sites[0].call+5,0x90);f.sync();Hooks hooks;
        rejects([&]{hooks.install(module,core,prepare_callbacks(f.base,core),&city);},"changed live caller bytes reject publication");
        check(!city_skill::active.load()&&!hooks.code_published&&f.live<uintptr_t>(0xa0d8)==f.base+0x1800,
            "caller conflict restores only owned callback slots and publishes no scope");
    }
}
void diagnostic_tests() {
    CityFixture f;auto module=f.snapshot();const auto core=discover(module);const auto city=city_skill::discover(module,core);
    Hooks hooks;hooks.install(module,core,prepare_callbacks(f.base,core),&city);
    const auto directory=std::filesystem::temp_directory_path()/(L"touchui-city-diagnostics-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    std::filesystem::create_directory(directory);const auto path=directory/L"city.log";
    auto* state=city_diagnostics::start(module,&city,path);
    struct Cleanup {
        city_diagnostics::State* state;void* target;Hooks& hooks;
        ~Cleanup(){state->stop=true;WaitForSingleObject(state->writer,5000);CloseHandle(state->writer);MH_RemoveHook(target);
            MH_RemoveHook(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(target)-CityFixture::input+CityFixture::eligibility));
            MH_RemoveHook(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(target)-CityFixture::input+CityFixture::predicate));
            hooks.rollback_pointers();delete city_skill::active.exchange(nullptr);
            city_diagnostics::active.store(nullptr);delete state;}
    } cleanup{state,reinterpret_cast<void*>(f.base+city.input),hooks};
    check(state->observer=="installed","passive native input observer installs on an owned target");
    check(state->eligibility_observer=="installed","passive eligibility observer installs on the validated bool gate");
    check(city_diagnostics::entry_integrity(state->input_entry)==1&&city_diagnostics::entry_integrity(state->eligibility_entry)==1,
        "both published entries have an explicit byte-integrity reference");
    auto changed=state->input_entry;changed.bytes[0]^=1;
    city_diagnostics::EntryObservation missing,unreadable;unreadable.address=1;
    check(city_diagnostics::entry_integrity(changed)==0&&city_diagnostics::entry_integrity(missing)==256&&
        city_diagnostics::entry_integrity(unreadable)==257,"entry diagnostics distinguish mismatch, no reference and unreadable bytes");
    check(city_skill::active.load()->observe_keys,"validated comparison bytes enable only the opt-in diagnostic probe");
    const auto gate=reinterpret_cast<city_diagnostics::Eligibility>(f.base+CityFixture::eligibility);
    state->eligibility_return=0;eligible=true;
    check(gate(reinterpret_cast<uintptr_t>(&f))&&GetLastError()==4321&&state->eligibility_other==1,
        "unrelated eligibility calls forward their bool result and last error");
    // The press fixture's direct call supplies the exact scoped return address.
    state->eligibility_return=f.base+city.sites[0].eligibility_return;
    uint64_t matching_key=CityFixture::key_value;eligible=false;
    reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press)(&matching_key);
    eligible=true;reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press)(&matching_key);
    check(state->eligibility_entered==2&&state->eligibility_passed==1&&state->eligibility_failed==1,
        "press gate observer distinguishes rejected and accepted eligibility without forcing either result");
    state->entered[0]=0;state->returned[0]=0;
    MEMORY_BASIC_INFORMATION input_page{};VirtualQuery(reinterpret_cast<void*>(f.base+city.input),&input_page,sizeof(input_page));
    check(input_page.Protect==PAGE_EXECUTE_READ,"input observer restores the native page protection");
    const auto invoke=reinterpret_cast<city_diagnostics::Input>(f.base+city.input);
    uint64_t context=7;input_calls=0;invoke(reinterpret_cast<uintptr_t>(&context),true);
    check(GetLastError()==1234,"observer preserves the original press last-error value");
    invoke(reinterpret_cast<uintptr_t>(&context),false);check(GetLastError()==5678,"observer preserves the original release last-error value");
    check(input_calls==2&&!input_pressed&&input_context==&context&&state->entered[0]==1&&state->entered[1]==1&&
        state->returned[0]==1&&state->returned[1]==1,"observer preserves original context and both input edges exactly once");
    city_diagnostics::observe_mobile(0,0);city_diagnostics::observe_navigation(1,0,2,2);
    state->stop=true;check(WaitForSingleObject(state->writer,5000)==WAIT_OBJECT_0,"bounded diagnostic writer stops after its final snapshot");
    std::ifstream file(path,std::ios::binary);const std::string text((std::istreambuf_iterator<char>(file)),{});
    check(text.find(std::string("Build: ")+touchui::diagnostic_build_id)!=std::string::npos&&text.find("input_press=1 input_release=1")!=std::string::npos&&
        text.find("nav_requested=1 nav_before=0 nav_after=2")!=std::string::npos&&text.find("mobile0_calls=1 mobile0_original=0")!=std::string::npos&&
        text.find("press_key_probe=available")!=std::string::npos&&text.find("press_key_match=2")!=std::string::npos&&
        text.find("eligibility_entered=2 eligibility_passed=1 eligibility_failed=1")!=std::string::npos&&
        text.find("nav_forwarded=2")!=std::string::npos&&text.find("nav_requested1_count=1")!=std::string::npos&&
        text.find("nav_forwarded2_count=1")!=std::string::npos&&
        text.find("stopped=requested")!=std::string::npos,"diagnostic log distinguishes build, forwarded requests, navigation and original mobile result");
}
void sample(const std::filesystem::path& path) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);require(file.good(),"cannot open module sample");
    const auto size=file.tellg();require(size>0&&size<=0x40000000,"invalid module sample size");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));file.seekg(0);file.read(reinterpret_cast<char*>(bytes.data()),size);require(file.good(),"truncated module sample");
    ModuleImage module(std::move(bytes),0x140000000);Plan core;std::string reason;
    // This explicit offline sample can have the existing mobile predicate
    // already detoured. Recover its identity from the unchanged owner/exec
    // registration, without treating patched bytes as an original prologue.
    const auto regs=registrations(module,{"IsMobileCloudGameOperation"});
    std::set<uintptr_t> arrays,predicates;for(const auto& reg:regs.native)arrays.insert(reg.array);
    const auto refs=lea_references(module,arrays);
    for(const auto& reg:regs.native)for(const auto registrar:refs.at(reg.array))try {
        (void)class_getter(module,registrar,L"HTOneSDKUtil");
        std::set<uintptr_t> calls;
        for(const auto& ins:reachable_instructions(module,reg.exec,256))if(ins.call())calls.insert(ins.relative(module.image()));
        require(calls.size()==1,"sample mobile exec has an unexpected native call graph");predicates.insert(*calls.begin());
    }catch(const std::exception&){}
    require(predicates.size()==1,"sample mobile predicate identity is missing or ambiguous");core.mobile_predicate=*predicates.begin();
    const auto city=city_skill::discover_optional(module,core,reason);
    if(!city){std::cout<<"SKIP: city-skill native key preservation unavailable: "<<reason<<"\n";return;}
    std::cout<<"PASS: read-only city-skill discovery; bridge=0x"<<std::hex<<city->bridge<<"; input=0x"<<city->input
        <<"; press return=0x"<<city->sites[0].return_site<<"; release return=0x"<<city->sites[1].return_site<<"\n";
    for(size_t i=0;i<2;++i)std::cout<<(i?"release":"press")<<" operand register="<<std::dec<<city->sites[i].key_base
        <<"; displacement="<<city->sites[i].key_displacement<<"; compare=0x"<<std::hex<<city->sites[i].compare
        <<"; eligibility=0x"<<city->sites[i].eligibility<<"; return=0x"<<city->sites[i].eligibility_return<<"\n";
    const auto hud=nitsa_hud::discover(module,core);
    std::cout<<"PASS: Nitsa panel visibility discovery; cloud=0x"<<std::hex<<hud.predicate<<"; caller=0x"<<hud.call
        <<"; panel offset=0x"<<hud.panel_offset<<"; owner slot=0x"<<hud.owner_slot<<"\n";
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3&&std::wstring_view(argv[1])==L"--sample"){sample(argv[2]);return 0;}
        require(argc==1,"usage: NteCitySkillTests [--sample <RVA-layout module>]");
        discovery_tests();callback_tests();key_probe_tests();diagnostic_tests();checks+=nitsa_hud_tests::run();
        std::cout<<"PASS: "<<checks<<" city-skill fixture checks\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<"\n";return 1;}
}
