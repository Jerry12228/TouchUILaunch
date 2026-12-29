#include "nte_fixture.hpp"
#include "nitsa_hud_tests.hpp"
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace touchui::nte;
unsigned checks{},input_calls{};bool input_pressed{};void* input_context{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
void native_input(void* context,bool pressed){++input_calls;input_context=context;input_pressed=pressed;SetLastError(pressed?1234:5678);}
struct CityFixture:nte_fixture::Fixture {
    static constexpr uintptr_t bridge=0x3900,input=0x3a00,press=0x3b00,release=0x3c00,key=0x9200;
    static constexpr uint64_t key_value=0x13572468;
    explicit CityFixture(bool saved=false):Fixture(saved) {
        text(0x5400,"K2_InputSwing");wide(0x5480,L"HTCharacterSwingState");pair(0x6440,0x5400,0x3700);
        lazy(0x3600,0x9180);emit(0x360c,{0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x360f,0x3613,0x5480);
        emit(0x3800,{0xe8,0,0,0,0,0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x3801,0x3805,0x3600);rel(0x3808,0x380c,0x6440);
        emit(0x3700,{0x48,0x83,0xec,0x28,0xe8,0,0,0,0,0x48,0x83,0xc4,0x28,0xc3});rel(0x3705,0x3709,bridge);
        emit(bridge,{0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0xe8,0,0,0,0,0x0f,0xb6,0xd3,
            0x48,0x8b,0xc8,0xe8,0,0,0,0,0x48,0x83,0xc4,0x20,0x5b,0xc3});
        rel(bridge+9,bridge+13,0x3d00);rel(bridge+20,bridge+24,input);
        emit(0x3d00,{0x48,0x8b,0xc1,0xc3});
        emit(input,{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0});put<uintptr_t>(input+2,reinterpret_cast<uintptr_t>(&native_input));
        put<uint64_t>(key,key_value);
        functions.emplace_back(0x3800,0x380d);functions.emplace_back(0x3700,0x370e);
        functions.emplace_back(static_cast<uint32_t>(bridge),static_cast<uint32_t>(bridge+30));
        functions.emplace_back(static_cast<uint32_t>(input),static_cast<uint32_t>(input+12));
        make_caller(press,true);make_caller(release,false);finish();
    }
    // Simulated game key handlers skip the native keyboard path on mobile.
    void make_caller(uintptr_t start,bool pressed) {
        uintptr_t at=start;
        const auto op=[&](std::initializer_list<uint8_t> encoded){emit(at,encoded);at+=encoded.size();};
        op({0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9});
        op({0xe8,0,0,0,0});rel(at-4,at,predicate);
        op({0x84,0xc0,0x0f,0x85,0,0,0,0});const auto mobile=at;
        op({0x48,0x8b,0x0d,0,0,0,0});rel(at-4,at,key);
        op({0x48,0x39,0x0b,0x0f,0x85,0,0,0,0});const auto mismatch=at;
        if(pressed)op({0xb2,1});else op({0x33,0xd2});
        op({0x48,0x8b,0xcb,0xe8,0,0,0,0});rel(at-4,at,input);
        rel(mobile-4,mobile,at);rel(mismatch-4,mismatch,at);
        op({0x48,0x83,0xc4,0x20,0x5b,0xc3});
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
    {
        CityFixture f;const auto module=f.snapshot();
        const auto city=city_skill::discover(module);
        check(city.bridge==CityFixture::bridge&&city.input==CityFixture::input,
            "native owner and bool bridge identify the controller target");
        city_skill::DiscoveryTrace trace;trace.rows.resize(16);
        check(city_skill::discover(module,&trace).input==city.input&&trace.rows.size()==16,
            "bounded diagnostics preserve the same native target");
    }
    for(unsigned broken=0;broken<3;++broken) {
        CityFixture f;
        if(broken==0)f.wide(0x5480,L"OtherSwingState");
        if(broken==1)f.put<uint8_t>(CityFixture::bridge+15,0xd1);
        if(broken==2) {
            f.emit(CityFixture::bridge+13,{0x33,0xdb,0x0f,0xb6,0xd3,0x48,0x8b,0xc8,0xe8,0,0,0,0,0x48,0x83,0xc4,0x20,0x5b,0xc3});
            f.rel(CityFixture::bridge+22,CityFixture::bridge+26,CityFixture::input);
            for(auto& range:f.functions)if(range.first==CityFixture::bridge)range.second=static_cast<uint32_t>(CityFixture::bridge+32);
        }
        f.finish();auto module=f.snapshot();const auto core=discover(module);std::string reason;
        check(!city_skill::discover_optional(module,reason)&&!reason.empty(),
            "wrong owner or broken bool forwarding is declined");
        check(f.live<uint32_t>(CityFixture::predicate)==core.predicate_original,"optional city discovery never changes native code");
    }
    nte_fixture::Fixture old;auto module=old.snapshot();std::string reason;
    check(!city_skill::discover_optional(module,reason)&&!reason.empty(),"pre-swing clients retain the existing mobile path");
}
void callback_tests() {
    for(const bool saved:{false,true}) {
        CityFixture f(saved);const auto module=f.snapshot();const auto core=discover(module);
        Hooks hooks;const auto target=reinterpret_cast<void*>(f.base+CityFixture::predicate);
        struct Cleanup {
            void* target;Hooks& hooks;
            ~Cleanup(){MH_RemoveHook(target);hooks.rollback_pointers();}
        } cleanup{target,hooks};
        uint64_t key=CityFixture::key_value;input_calls=0;input_context=nullptr;
        const auto press=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::press);
        const auto release=reinterpret_cast<void(*)(void*)>(f.base+CityFixture::release);
        const auto predicate=reinterpret_cast<bool(*)()>(target);
        press(&key);check(input_calls==1&&input_pressed&&input_context==&key,"original native key press reaches controller fixture");
        release(&key);check(input_calls==2&&!input_pressed,"original native key release reaches controller fixture");
        hooks.install(module,core,prepare_callbacks(f.base,core));
        check(hooks.code_published&&predicate(),"native callers see mobile mode for both prologues");
        press(&key);release(&key);
        check(input_calls==2,"mobile mode no longer makes keyboard exceptions for swing press or release");
        auto touch=reinterpret_cast<void(*)(void*,bool)>(f.base+CityFixture::bridge);
        touch(&key,true);
        check(input_calls==3&&input_pressed&&input_context==&key,"the touch bridge still forwards a press");
        touch(&key,false);
        check(input_calls==4&&!input_pressed,"the touch bridge still forwards a release");
    }
}
void diagnostic_tests() {
    CityFixture f;auto module=f.snapshot();const auto city=city_skill::discover(module);
    const auto directory=std::filesystem::temp_directory_path()/(L"touchui-city-diagnostics-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    std::filesystem::create_directory(directory);const auto path=directory/L"city.log";
    auto* state=city_diagnostics::start(module,&city,path);
    struct Cleanup {
        city_diagnostics::State* state;void* target;
        ~Cleanup(){state->stop=true;WaitForSingleObject(state->writer,5000);CloseHandle(state->writer);MH_RemoveHook(target);
            city_diagnostics::active.store(nullptr);delete state;}
    } cleanup{state,reinterpret_cast<void*>(f.base+city.input)};
    check(state->observer=="installed","passive native input observer installs on an owned target");
    check(city_diagnostics::entry_integrity(state->input_entry)==1,"published input entry has a byte-integrity reference");
    auto changed=state->input_entry;changed.bytes[0]^=1;
    city_diagnostics::EntryObservation missing,unreadable;unreadable.address=1;
    check(city_diagnostics::entry_integrity(changed)==0&&city_diagnostics::entry_integrity(missing)==256&&
        city_diagnostics::entry_integrity(unreadable)==257,"entry diagnostics distinguish mismatch, no reference and unreadable bytes");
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
        text.find("_key_")==std::string::npos&&text.find("eligibility_")==std::string::npos&&
        text.find("nitsa_prompt_enabled=0")!=std::string::npos&&
        text.find("nav_forwarded=2")!=std::string::npos&&text.find("nav_requested1_count=1")!=std::string::npos&&
        text.find("nav_forwarded2_count=1")!=std::string::npos&&
        text.find("stopped=requested")!=std::string::npos,"diagnostic log distinguishes build, forwarded requests, navigation and original mobile result");
}
void sample(const std::filesystem::path& path,bool expect_hud) {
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
    const auto city=city_skill::discover_optional(module,reason);
    if(city)std::cout<<"PASS: read-only swing input observer discovery; bridge=0x"<<std::hex<<city->bridge<<"; input=0x"<<city->input<<"\n";
    else std::cout<<"SKIP: swing input observer unavailable: "<<reason<<"\n";
    const auto selected=nitsa_hud::discover_optional(module,core,reason);
    if(!expect_hud) {
        require(!selected&&!reason.empty()&&!nitsa_hud::active.load(),"expected unsupported HUD to be skipped");
        std::cout<<"PASS: read-only Nitsa HUD fallback; original HUD retained: "<<reason<<"\n";
        return;
    }
    require(selected.has_value(),reason);
    const auto& hud=*selected;
    std::cout<<"PASS: Nitsa panel visibility discovery; cloud=0x"<<std::hex<<hud.predicate<<"; caller=0x"<<hud.call
        <<"; panel offset=0x"<<hud.panel_offset<<"; owner slot=0x"<<hud.owner_slot<<"\n";
    require(hud.prompt.has_value(),hud.prompt_reason);
    std::cout<<"PASS: Nitsa PC prompt discovery; callback=0x"<<hud.prompt->callback<<"; refresh=0x"<<hud.prompt->refresh
        <<"; caller=0x"<<hud.prompt->call<<"; canvas offset=0x"<<hud.prompt->canvas_offset<<"\n";
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3&&std::wstring_view(argv[1])==L"--sample"){sample(argv[2],true);return 0;}
        if(argc==3&&std::wstring_view(argv[1])==L"--sample-no-hud"){sample(argv[2],false);return 0;}
        require(argc==1,"usage: NteCitySkillTests [--sample|--sample-no-hud <RVA-layout module>]");
        discovery_tests();callback_tests();diagnostic_tests();checks+=nitsa_hud_tests::run();
        std::cout<<"PASS: "<<checks<<" city-skill fixture checks\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<"\n";return 1;}
}
