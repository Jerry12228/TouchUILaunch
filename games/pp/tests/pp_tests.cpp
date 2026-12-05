#include "pp_hooks.hpp"
#include "pp_launch.hpp"
#include "pp_diagnostics.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

namespace {
using namespace touchui::pp;
unsigned checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F operation,const char* message) {
    bool rejected=false;try {operation();}catch(const std::exception&){rejected=true;}
    check(rejected,message);
}
void parser_tests() {
    std::vector<uint8_t> code;Table expected{};std::vector<size_t> stores;
    constexpr uintptr_t base=0x190000000;
    const auto append32=[&](int32_t x){auto p=reinterpret_cast<const uint8_t*>(&x);code.insert(code.end(),p,p+4);};
    for(size_t i=0;i<api_slots;++i) {
        expected[i]=base+(i%2?0x10000:0)-i*8;
        const auto displacement=static_cast<int32_t>(expected[i]-(base+code.size()+7));
        code.insert(code.end(),{0x48,0x8d,0x05});append32(displacement);stores.push_back(code.size());
        if(!i)code.insert(code.end(),{0x48,0x89,0x01});
        else if(i<16)code.insert(code.end(),{0x48,0x89,0x41,static_cast<uint8_t>(i*8)});
        else {code.insert(code.end(),{0x48,0x89,0x81});append32(static_cast<int32_t>(i*8));}
    }
    code.push_back(0xc3);
    check(parse_api_table(code,base)==expected,"all 236 slots, signed RIP displacements and store widths");
    auto relocated=expected;for(auto& p:relocated)p+=0x500000;
    check(parse_api_table(code,base+0x500000)==relocated,"ASLR relocation follows getter address");
    for(size_t length:{size_t{0},size_t{6},size_t{10},code.size()-1})
        rejects([&]{parse_api_table(std::span(code).first(length),base);},"reject truncated table getter");
    auto bad=code;bad[2]=0x0d;
    rejects([&]{parse_api_table(bad,base);},"reject non-RAX LEA");
    bad=code;bad[stores[1]+3]=0;
    rejects([&]{parse_api_table(bad,base);},"reject duplicate table slot");
    bad=code;bad[stores[20]+3]+=8;
    rejects([&]{parse_api_table(bad,base);},"reject missing table slot");
    bad=code;bad[stores[0]+2]=0x02;
    rejects([&]{parse_api_table(bad,base);},"reject wrong table destination register");
    bad=code;bad.back()=0x48;
    rejects([&]{parse_api_table(bad,base);},"reject enlarged or unterminated API ABI");
}
void thread_storage_tests() {
    constexpr uintptr_t base=0x180010000;
    std::vector<uint8_t> code={0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x05,0,0,0,0,0x8b,0x08,0xff,0x15,0,0,0,0};
    const int32_t holder_relative=-0x1000,getter_relative=0x2000;
    std::memcpy(code.data()+8,&holder_relative,4);std::memcpy(code.data()+16,&getter_relative,4);
    auto storage=parse_thread_storage(code,base);
    check(storage.holder_slot==base+12-0x1000&&storage.getter_import==base+20+0x2000,"decode TLS storage and import with signed RIP displacements");
    auto relocated=parse_thread_storage(code,base+0x100000);
    check(relocated.holder_slot==storage.holder_slot+0x100000&&relocated.getter_import==storage.getter_import+0x100000,"TLS storage follows ASLR");
    rejects([&]{parse_thread_storage(std::span(code).first(19),base);},"reject truncated TLS accessor");
    auto bad=code;bad[13]=0x10;rejects([&]{parse_thread_storage(bad,base);},"reject different TLS key dereference");
    bad=code;bad[15]=0xd0;rejects([&]{parse_thread_storage(bad,base);},"reject accessor without expected import call");
    Api api;void* holder{};api.thread_key_storage=&holder;
    api.thread_current=[]()->void*{throw std::runtime_error("unsafe original must never run");};
    check(api.current_thread()==nullptr,"null runtime TLS holder waits instead of dereferencing null");
    DWORD key=TLS_OUT_OF_INDEXES;holder=&key;
    check(api.current_thread()==nullptr,"unallocated TLS key remains pending");
    key=TlsAlloc();check(key!=TLS_OUT_OF_INDEXES,"allocate owned TLS fixture");
    struct Cleanup {DWORD key;~Cleanup(){TlsFree(key);}} cleanup{key};
    check(api.current_thread()==nullptr,"allocated but unattached window thread waits");
    int token{};check(TlsSetValue(key,&token)!=FALSE,"attach owned TLS fixture token");
    check(api.current_thread()==&token,"initialized TLS returns the real attached-thread token");
    bool independent=false;std::thread other([&]{independent=api.current_thread()==nullptr;});other.join();
    check(independent,"TLS readiness is checked per calling thread");
    TlsSetValue(key,nullptr);check(api.current_thread()==nullptr,"detached thread returns pending");
    holder=reinterpret_cast<void*>(uintptr_t{1});rejects([&]{api.current_thread();},"unreadable TLS key fails without native fault");
    api.thread_key_storage=reinterpret_cast<void*>(uintptr_t{1});rejects([&]{api.current_thread();},"unreadable TLS slot fails without native fault");
}
void diagnostics_tests() {
    EXCEPTION_RECORD record{};CONTEXT context{};EXCEPTION_POINTERS info{&record,&context};Fault fault;
    record.ExceptionCode=EXCEPTION_ACCESS_VIOLATION;record.ExceptionAddress=reinterpret_cast<void*>(&parser_tests);
    record.NumberParameters=2;record.ExceptionInformation[0]=0;record.ExceptionInformation[1]=0x1234;
    context.Rax=0x10;context.Rcx=0x20;context.Rdx=0x30;note("field_static_get_value","TouchScreen");
    check(fault.capture(&info,GetModuleHandleW(nullptr))==EXCEPTION_EXECUTE_HANDLER,"capture native exception before unwinding");
    check(fault.rva==reinterpret_cast<uintptr_t>(&parser_tests)-reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))&&fault.target==0x1234,
        "fault captures module-relative PC and failed memory address");
    note("different operation");auto message=fault.message();
    check(message.find("operation=field_static_get_value subject=TouchScreen")!=std::string::npos&&
        message.find("code=0xC0000005")!=std::string::npos&&message.find("RAX=0x10 RCX=0x20 RDX=0x30")!=std::string::npos,
        "diagnostic retains fault-time operation, exception code and registers");
    record.ExceptionCode=0xe06d7363;
    check(fault.capture(&info,nullptr)==EXCEPTION_CONTINUE_SEARCH,"C++ errors retain ordinary exception handling");
}
void bound_api_tests() {
    const auto path=std::filesystem::path(module_path()).parent_path()/L"PPApiFixture.dll";
    HMODULE module=LoadLibraryW(path.c_str());check(module!=nullptr,"load owned API-table DLL fixture");
    struct Unload {HMODULE module;~Unload(){FreeLibrary(module);}} unload{module};
    const auto api=Api::bind(module);
    auto* writes=reinterpret_cast<unsigned*>(GetProcAddress(module,"PPFixtureWrites"));
    check(writes&&*writes==0,"fixture tracks forbidden field writes");
    const int32_t literal=17;int32_t value=-1;
    api.field_static_get_value(const_cast<int32_t*>(&literal),&value);
    check(value==literal&&*writes==0,"bound StaticGetValue uses slot 90 and never invokes StaticSetValue slot 91");
    struct Object {uint64_t prefix;void* reference;int32_t mode;} object{0x1234,&value,5};
    check(api.object_get_class(&object)==reinterpret_cast<void*>(uintptr_t{0x1234}),"bound object class accessor uses audited slot 157");
    const uint32_t ref_field[]={static_cast<uint32_t>(offsetof(Object,reference)),sizeof(void*)};
    const uint32_t int_field[]={static_cast<uint32_t>(offsetof(Object,mode)),sizeof(int32_t)};
    void* reference{};int32_t mode=-1;
    api.field_get_value(&object,const_cast<uint32_t*>(ref_field),&reference);
    api.field_get_value(&object,const_cast<uint32_t*>(int_field),&mode);
    check(reference==object.reference&&mode==object.mode&&object.prefix==0x1234&&*writes==0,
        "bound GetValue uses slot 86, preserves object fields, and never invokes SetValue slot 89");
    int32_t target=23;api.field_set_value(&object,const_cast<uint32_t*>(int_field),&target);
    check(object.mode==23&&target==23&&*writes==1,"explicit SetValue uses slot 89 in the correct direction");
    auto** holder=reinterpret_cast<DWORD**>(GetProcAddress(module,"PPFixtureTLSHolder"));
    check(holder&&api.thread_key_storage==holder,"production binder resolves TLS slot from custom export, not a fixed RVA");
    check(api.current_thread()==nullptr,"bound API safely waits before runtime TLS allocation");
    DWORD key=TlsAlloc();check(key!=TLS_OUT_OF_INDEXES,"allocate bound API TLS token");
    struct Cleanup {DWORD key;~Cleanup(){TlsFree(key);}} cleanup{key};*holder=&key;
    check(api.current_thread()==nullptr,"bound API waits before this thread is attached");
    int token{};TlsSetValue(key,&token);
    check(api.current_thread()==&token,"bound API reads real per-thread TLS after initialization");
    *holder=nullptr;TlsSetValue(key,nullptr);
}

struct Class;
struct Type {int kind{};Class* klass{};bool byref{};};
struct Method {
    void* invoker{};void* entry{}; // Deliberately the custom, non-stock prefix.
    const char* name{};Type* result{};std::vector<Type*> params;uint32_t flags{};bool generic{};
};
struct Field {const char* name{};Type* type{};int flags{};};
struct Class {std::vector<Field*> fields;std::vector<Method*> methods;};
struct Mode {int type{};};
struct Manager {Mode* touch{};Mode* current{};int type=1;};
struct Call {void* self{};void* mode{};const void* method{};uint32_t item{};int value{};};
Call object_call,enum_call,prefab_call;
int object_calls{},enum_calls{},prefab_calls{},notifications{};
bool skip_apply{},throw_apply{},attached=true,initialized=true,singleton_exists=true,domain_ready=true,image_ready=true;
uint8_t boxed_initialized{};
bool invoke_noop{},managed_exception{};int boxed{};Manager manager;Mode touch_mode{9},keyboard{1},joypad{2};
Layout* reentrant{};
Class input_class,mode_class,item_class,config_class,bridge_class,object_class;
Type void_type{1},bool_type{2},int_type{8},uint_type{9},ref_type{0x12,&object_class},mode_type{0x11,&mode_class},item_type{0x11,&item_class};
Field literal{"TouchScreen",&mode_type,0x50},underlying{"value__",&int_type},item_underlying{"value__",&uint_type},
    touch_field{"touch",&ref_type},current_field{"_currentCtrlMode",&ref_type},current_type_field{"_curCtrlModeType",&mode_type};
__declspec(noinline) void fixture_object(void* self,void* mode,const void* method) {
    ++object_calls;object_call={self,mode,method};
    if(skip_apply)return;
    auto& m=*static_cast<Manager*>(self);m.current=static_cast<Mode*>(mode);m.type=m.current?m.current->type:-1;
    if(throw_apply)throw std::runtime_error("fixture notification fault");
    ++notifications;
}
__declspec(noinline) void fixture_enum(void* self,int value,const void* method) {
    ++enum_calls;enum_call={self,nullptr,method,0,value};
    auto& m=*static_cast<Manager*>(self);
    auto* mode=value==touch_mode.type?m.touch:value==2?&joypad:&keyboard;
    if(mode)fixture_object(self,mode,method);
}
__declspec(noinline) void* fixture_prefab(uint32_t item,int value,const void* method) {
    ++prefab_calls;prefab_call={nullptr,nullptr,method,item,value};
    return value==touch_mode.type?static_cast<void*>(&touch_mode):static_cast<void*>(&keyboard);
}
Method apply_object{nullptr,reinterpret_cast<void*>(&fixture_object),"ApplyControlMode",&void_type,{&ref_type}},
    apply_enum{nullptr,reinterpret_cast<void*>(&fixture_enum),"ApplyControlMode",&void_type,{&mode_type}},
    get_prefab{nullptr,reinterpret_cast<void*>(&fixture_prefab),"GetPlatformElementPrefab",&ref_type,{&item_type,&mode_type},0x10},
    change{nullptr,nullptr,"ChangeControlModeByGM",&void_type,{&int_type},0x10},
    read_mode{nullptr,nullptr,"get_UIControlModeType",&mode_type,{},0x10},
    read_initialized{nullptr,nullptr,"get_initialized",&bool_type,{},0x10};
Api fixture_api() {
    Api a;a.module=GetModuleHandleW(nullptr);
    a.domain_get=[]()->void*{return domain_ready?&manager:nullptr;};
    a.domain_get_assemblies=[](void*,size_t* n)->const void**{static const void* values[]={&input_class};*n=1;return values;};
    a.assembly_get_image=[](const void*)->void*{return image_ready?&input_class:nullptr;};
    a.image_get_name=[](void*){return "Assembly-CSharp.dll";};
    a.class_from_name=[](void*,const char*,const char* name)->void*{
        if(equal(name,"InputManager"))return &input_class;
        if(equal(name,"ControlModeType"))return &mode_class;
        if(equal(name,"PlayerCtrlUIItem"))return &item_class;
        if(equal(name,"PlayerControlConfig"))return &config_class;
        if(equal(name,"CsInputManagerUtil"))return &bridge_class;
        return nullptr;
    };
    a.class_from_type=[](const void* t)->void*{return static_cast<const Type*>(t)->klass;};
    a.class_get_methods=[](void* k,void** it)->const void*{
        auto& v=static_cast<Class*>(k)->methods;const auto i=reinterpret_cast<size_t>(*it);
        if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];
    };
    a.class_get_fields=[](void* k,void** it)->void*{
        auto& v=static_cast<Class*>(k)->fields;const auto i=reinterpret_cast<size_t>(*it);
        if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];
    };
    a.method_get_name=[](const void* m){return static_cast<const Method*>(m)->name;};
    a.method_get_param_count=[](const void* m){return static_cast<uint32_t>(static_cast<const Method*>(m)->params.size());};
    a.method_get_param=[](const void* m,uint32_t i)->const void*{return static_cast<const Method*>(m)->params.at(i);};
    a.method_get_return_type=[](const void* m)->const void*{return static_cast<const Method*>(m)->result;};
    a.method_get_flags=[](const void* m,uint32_t*){return static_cast<const Method*>(m)->flags;};
    a.method_is_generic=[](const void* m){return static_cast<const Method*>(m)->generic;};
    a.type_get_type=[](const void* t){return static_cast<const Type*>(t)->kind;};
    a.type_is_byref=[](const void* t){return static_cast<const Type*>(t)->byref;};
    a.field_get_name=[](void* f){return static_cast<Field*>(f)->name;};
    a.field_get_type=[](void* f)->const void*{return static_cast<Field*>(f)->type;};
    a.field_get_flags=[](void* f){return static_cast<Field*>(f)->flags;};
    a.field_static_get_value=[](void*,void* out){*static_cast<int*>(out)=touch_mode.type;};
    a.field_get_value=[](void* self,void* f,void* out){
        auto& m=*static_cast<Manager*>(self);
        if(f==&touch_field)*static_cast<Mode**>(out)=m.touch;
        else if(f==&current_field)*static_cast<Mode**>(out)=m.current;
        else if(f==&current_type_field)*static_cast<int*>(out)=m.type;
        else throw std::runtime_error("unexpected field");
    };
    a.thread_current=[]()->void*{return attached?&manager:nullptr;};
    a.object_unbox=[](void* o){return o;};
    a.runtime_invoke=[](const void* m,void* self,void** args,void** exception)->void*{
        check(!self,"runtime invokes use static bridge, no retained managed singleton");*exception=nullptr;
        if(reentrant)check(reentrant->pump(10000)==Tick::Deferred,"nested managed callback cannot reenter UI pump");
        if(!singleton_exists){*exception=&manager;return nullptr;}
        if(m==&read_initialized){boxed_initialized=initialized;return &boxed_initialized;}
        if(m==&read_mode){boxed=manager.type;return &boxed;}
        check(m==&change,"only expected bridge setter invoked");
        if(!invoke_noop) {
            try {fixture_enum(&manager,*static_cast<int*>(args[0]),m);}
            catch(...){*exception=&manager;}
        }
        if(managed_exception)*exception=&manager;
        return nullptr;
    };
    return a;
}
void setup() {
    input_class={{&touch_field,&current_field,&current_type_field},{&apply_object,&apply_enum}};
    mode_class={{&literal,&underlying},{}};item_class={{&item_underlying},{}};
    config_class={{},{&get_prefab}};bridge_class={{},{&change,&read_mode,&read_initialized}};
    manager={&touch_mode,&keyboard,1};object_calls=enum_calls=prefab_calls=notifications=0;
    skip_apply=throw_apply=invoke_noop=managed_exception=false;attached=initialized=singleton_exists=domain_ready=image_ready=true;
}
void contract_tests(const Api& a) {
    domain_ready=false;check(!resolve(a),"wait for domain");domain_ready=true;
    image_ready=false;check(!resolve(a),"wait for Assembly-CSharp");image_ready=true;
    const auto c=resolve(a);check(c&&c->touch==9,"Touch enum is metadata-derived, not hardcoded zero");
    check(c->object_entry==reinterpret_cast<void*>(&fixture_object),"custom MethodInfo methodPointer is at +8");
    input_class.methods.push_back(&apply_object);
    rejects([&]{resolve(a);},"reject ambiguous ApplyControlMode");input_class.methods.pop_back();
    apply_enum.flags=0x10;rejects([&]{resolve(a);},"reject static instance-method ABI");apply_enum.flags=0;
    get_prefab.flags=0;rejects([&]{resolve(a);},"prefab selector requires static ABI without self argument");get_prefab.flags=0x10;
    apply_enum.generic=true;rejects([&]{resolve(a);},"reject generic switch");apply_enum.generic=false;
    mode_type.byref=true;rejects([&]{resolve(a);},"reject byref enum parameters/returns");mode_type.byref=false;
    touch_field.flags=0x10;rejects([&]{resolve(a);},"reject static touch field");touch_field.flags=0;
    auto old=literal.flags;literal.flags=0;rejects([&]{resolve(a);},"reject nonliteral touch enum");literal.flags=old;
    uint_type.kind=8;rejects([&]{resolve(a);},"UI item enum requires its observed UInt32 ABI");uint_type.kind=9;
    Type wrong_mode{0x11,&item_class};apply_enum.params[0]=&wrong_mode;
    rejects([&]{resolve(a);},"reject same-width wrong enum class");apply_enum.params[0]=&mode_type;
    auto entry=apply_object.entry;apply_object.entry=&manager;
    rejects([&]{resolve(a);},"reject writable/non-code methodPointer");apply_object.entry=entry;
    apply_enum.entry=entry;rejects([&]{resolve(a);},"reject shared hook addresses");apply_enum.entry=reinterpret_cast<void*>(&fixture_enum);
    mode_class.fields.push_back(&literal);rejects([&]{resolve(a);},"reject duplicate enum fields");mode_class.fields.pop_back();
    rejects([&]{Api::bind(GetModuleHandleW(nullptr));},"missing API table export fails closed");
}
void hook_tests(const Api& a) {
    const auto c=*resolve(a);Hooks h;h.install(a,c);check(h.active(),"three-hook transaction installed");
    const auto* method=reinterpret_cast<const void*>(uintptr_t{0x1234});
    fixture_enum(&manager,2,method);
    check(enum_call.self==&manager&&enum_call.value==9&&enum_call.method==method,"enum switch preserves self/MethodInfo and forces touch");
    check(object_call.mode==&touch_mode&&notifications==1&&h.completed().load()==1,"original object switch and notifications complete exactly once");
    fixture_object(&manager,&keyboard,method);
    check(manager.current==&touch_mode&&object_calls==2,"automatic object switch to keyboard is also forced");
    auto result=fixture_prefab(0xf0000037,1,method);
    check(result==&touch_mode&&prefab_call.item==0xf0000037&&prefab_call.value==9&&prefab_call.method==method,
        "static UI prefab selection preserves unsigned item, MethodInfo and result");
    manager.touch=nullptr;const auto before=h.completed().load();fixture_object(&manager,&keyboard,method);
    check(manager.current==&keyboard&&h.completed().load()==before,"unconstructed touch object passes through without completion");
    manager.touch=&touch_mode;Layout layout(a,c,h.completed());
    attached=false;check(layout.pump(1)==Tick::WaitingThread,"unattached thread makes no managed calls");attached=true;
    initialized=false;manager.type=9;check(layout.pump(1)==Tick::WaitingInput,"uninitialized input waits even when enum defaults to Touch");
    check(layout.observation().attempts==0,"input initialization gate prevents premature mode switching");initialized=true;
    check(layout.pump(2)==Tick::Deferred,"250ms rate limit");
    check(layout.pump(251)==Tick::Applied&&manager.type==9,"real setter plus completion and state readback reaches Ready");
    check(layout.pump(501)==Tick::Applied,"verified touch state remains Ready without redundant switch");
    manager.type=1;reentrant=&layout;
    check(layout.pump(751)==Tick::Applied,"later mode drift is repaired through the real setter");reentrant=nullptr;
    bool moved=false;std::thread other([&]{try {layout.pump(1001);}catch(...){moved=true;}});other.join();
    check(moved,"reject migration away from attached UI thread");
    Layout absent(a,c,h.completed());singleton_exists=false;
    check(absent.pump(1)==Tick::WaitingInput,"missing singleton exception remains pending");singleton_exists=true;
    Layout constructing(a,c,h.completed());manager.touch=nullptr;manager.type=1;
    check(constructing.pump(1)==Tick::Retry,"no Touch object means no switch completion or Ready");manager.touch=&touch_mode;
    check(constructing.pump(251)==Tick::Applied,"retry after Touch construction uses the real switch");
    Layout retry(a,c,h.completed());manager.type=1;skip_apply=true;
    check(retry.pump(1)==Tick::Retry,"no readback/completion means no Ready");skip_apply=false;
    Layout exceptional(a,c,h.completed());manager.type=1;throw_apply=true;
    const auto completed=h.completed().load();
    rejects([&]{exceptional.pump(1);},"throwing UI notification never publishes success");
    check(h.completed().load()==completed,"completion counter excludes exceptional original return");throw_apply=false;
    Layout managed(a,c,h.completed());manager.type=1;managed_exception=true;
    rejects([&]{managed.pump(1);},"managed invocation exception rejects success even after state/notification completion");managed_exception=false;
    h.deactivate();fixture_enum(&manager,2,method);
    check(manager.type==2&&enum_call.value==2,"deactivation restores original switch semantics");
    check(fixture_prefab(5,1,method)==&keyboard,"deactivation preserves original prefab selection");
    h.remove_fixture();fixture_object(&manager,&keyboard,method);check(manager.type==1,"quiescent cleanup restores original code");
    // A state value alone is insufficient when no hook saw normal completion.
    std::atomic<uint64_t> none{};Layout no_completion(a,c,none);manager.type=9;invoke_noop=true;
    check(no_completion.pump(1)==Tick::Retry,"initial Touch enum alone does not establish event completion");invoke_noop=false;
    check(MH_Initialize()==MH_OK,"external MinHook owner");void* original{};
    check(MH_CreateHook(c.prefab_entry,reinterpret_cast<void*>(&fixture_enum),&original)==MH_OK,"external existing hook");
    Hooks failed;rejects([&]{failed.install(a,c);},"partial hook creation rolls back on ownership conflict");
    check(MH_RemoveHook(c.prefab_entry)==MH_OK,"rollback retains another owner's hook and MinHook state");
    check(MH_CreateHook(c.object_entry,reinterpret_cast<void*>(&fixture_enum),&original)==MH_OK,"rollback removed its first owned hook");
    check(MH_RemoveHook(c.object_entry)==MH_OK&&MH_Uninitialize()==MH_OK,"external owner cleans itself");
    Hooks reinstall;reinstall.install(a,c);reinstall.remove_fixture();check(true,"failed transaction permits clean reinstall");
}
void coordination_tests() {
    Handle process(CreateEventW(nullptr,TRUE,FALSE,nullptr));const auto pid=GetCurrentProcessId();
    Handle ready(create_event(pid,L"FixtureReady",true)),failed(create_event(pid,L"FixtureFailed"));
    rejects([&]{Handle duplicate(create_event(pid,L"FixtureReady"));},"reject preexisting coordination event");
    wait_ready(process,ready,failed,0);check(true,"Ready releases initialization wait");
    ResetEvent(ready);rejects([&]{wait_ready(process,ready,failed,0);},"readiness timeout is failure");
    SetEvent(ready);SetEvent(failed);rejects([&]{wait_ready(process,ready,failed,0);},"failure wins over stale Ready");
    ResetEvent(failed);SetEvent(process);rejects([&]{wait_ready(process,ready,failed,0);},"child exit wins over stale Ready");
}
}
int main(int argc,char** argv) {
    try {
        if(argc==4&&std::string_view(argv[1])=="--getter") {
            std::ifstream input(argv[2],std::ios::binary);check(input.good(),"read external getter sample");
            std::vector<uint8_t> code((std::istreambuf_iterator<char>(input)),{});
            auto table=touchui::pp::parse_api_table(code,std::stoull(argv[3],nullptr,0));
            std::cout<<'[';for(size_t i=0;i<table.size();++i){if(i)std::cout<<',';std::cout<<table[i];}std::cout<<"]\n";return 0;
        }
        check(argc==1,"fixture arguments");parser_tests();thread_storage_tests();diagnostics_tests();bound_api_tests();
        setup();const auto a=fixture_api();contract_tests(a);hook_tests(a);coordination_tests();
        std::cout<<"PASS: "<<checks<<" Petit Planet API, metadata, hook and readiness checks\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
