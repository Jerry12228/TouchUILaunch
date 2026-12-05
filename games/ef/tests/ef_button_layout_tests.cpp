#include "ef_button_layout.hpp"
#include <functional>
#include <iostream>
#include <thread>

namespace {
using namespace touchui::ef;
unsigned checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F run,const char* message) {
    bool rejected{};try{run();}catch(const std::runtime_error&){rejected=true;}check(rejected,message);
}
struct Type {int kind;bool byref{};};
struct Method {void* entry;const char* name;bool instance;Type* result;std::vector<Type*> args;bool generic{};};
struct Class {const char* name;std::vector<Method*> methods;std::vector<Class*> nested;};
struct Fixture;
Fixture* current{};
__declspec(noinline) bool valid_original(void*,const void*);
__declspec(noinline) bool visible_original(void*,const void*);
__declspec(noinline) bool query_original(void*,void*,void**,const void*);
struct Fixture {
    Type boolean{0x02},string{0x0e},out_string{0x0e,true},integer{0x08};
    Method valid{reinterpret_cast<void*>(&valid_original),"_IsSettingItemValidByRule",false,&boolean,{&string}};
    Method visible{reinterpret_cast<void*>(&visible_original),"IsSettingItemVisible",false,&boolean,{&string}};
    Method query{reinterpret_cast<void*>(&query_original),"TryGetValue",true,&boolean,{&string,&out_string}};
    Class context{"RuleContext",{&query}},setting{"GameSetting",{&valid,&visible},{&context}};
    std::u16string id=u"controller_goto_hud_layout",other=u"video_quality",key=u"UserPlatform";
    std::u16string platform=u"WindowsPlayer",android=u"Android",input_key=u"InputType",input=u"Touch";
    int32_t input_value=17;
    bool registered=true,domain=true,attached=true,found=true,allow=true,table=true,allocate=true;
    unsigned queries{},gates{},visible_gates{},writes{},allocations{},reports{};
    const void* last_gate_method{};const void* last_query_method{};void* last_instance{};void* last_key{};
    bool nested_result{};std::function<void()> reenter;
    Fixture(){current=this;}
    Api api() {
        Api a;a.module=GetModuleHandleW(nullptr);
        a.domain_get=[]()->void*{return current->domain?current:nullptr;};
        a.domain_get_assemblies=[](void*,size_t* count)->const void** {
            static const void* assembly;assembly=&current->setting;*count=current->registered?1:0;return &assembly;
        };
        a.assembly_get_image=[](const void* value)->void*{return const_cast<void*>(value);};
        a.image_get_name=[](void*){return "Common.Beyond.dll";};
        a.class_from_name=[](void*,const char* ns,const char* name)->void* {
            return text_equal(ns,"Beyond")&&text_equal(name,"GameSetting")?&current->setting:nullptr;
        };
        a.class_get_nested_types=[](void* klass,void** it)->void* {
            const auto& v=static_cast<Class*>(klass)->nested;const auto i=reinterpret_cast<uintptr_t>(*it);
            if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];
        };
        a.class_get_name=[](void* klass){return static_cast<Class*>(klass)->name;};
        a.class_get_methods=[](void* klass,void** it)->const void* {
            const auto& v=static_cast<Class*>(klass)->methods;const auto i=reinterpret_cast<uintptr_t>(*it);
            if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];
        };
        a.method_get_name=[](const void* m){return static_cast<const Method*>(m)->name;};
        a.method_is_instance=[](const void* m){return static_cast<const Method*>(m)->instance;};
        a.method_is_generic=[](const void* m){return static_cast<const Method*>(m)->generic;};
        a.method_get_param_count=[](const void* m){return static_cast<uint32_t>(static_cast<const Method*>(m)->args.size());};
        a.method_get_param=[](const void* m,uint32_t p)->const void*{return static_cast<const Method*>(m)->args.at(p);};
        a.method_get_return_type=[](const void* m)->const void*{return static_cast<const Method*>(m)->result;};
        a.type_get_type=[](const void* t){return static_cast<const Type*>(t)->kind;};
        a.type_is_byref=[](const void* t){return static_cast<const Type*>(t)->byref;};
        a.thread_current=[]()->void*{return current->attached?current:nullptr;};
        a.field_static_get_value=[](void* f,void* out) {
            check(f==&current->input_value,"reads only resolved real input field");*static_cast<int32_t*>(out)=current->input_value;
        };
        a.string_length=[](void* s){return static_cast<int32_t>(static_cast<std::u16string*>(s)->size());};
        a.string_chars=[](void* s)->const char16_t*{return static_cast<std::u16string*>(s)->data();};
        a.string_new=[](const char* s)->void* {
            check(text_equal(s,"Android"),"allocates only Android query result");++current->allocations;
            return current->allocate?&current->android:nullptr;
        };
        a.gc_wbarrier_set_field=[](void* object,void** target,void* value) {
            check(!object&&value==&current->android,"uses reference write barrier without retaining object");
            *target=value;++current->writes;
        };
        return a;
    }
    Contract contract(){Contract c;c.input_field=&input_value;c.touch=17;return c;}
    static void log(const char*){++current->reports;}
};
__declspec(noinline) bool query_original(void* instance,void* key,void** out,const void* method) {
    ++current->queries;current->last_query_method=method;current->last_instance=instance;current->last_key=key;
    if(out)*out=key==&current->input_key?&current->input:&current->platform;
    return current->found;
}
bool evaluate(void* id,const void* method) {
    ++current->gates;current->last_gate_method=method;
    if(!current->table)return false;
    if(current->reenter)current->reenter();
    void* result{};
    const auto ok=query_original(&current->context,&current->key,&result,&current->query);
    return id&&ok&&result==&current->android&&current->allow;
}
__declspec(noinline) bool valid_original(void* id,const void* method) {
    const bool result=evaluate(id,method);volatile bool forwarded=result;return forwarded;
}
__declspec(noinline) bool visible_original(void* id,const void* method) {
    ++current->visible_gates; // distinct body: prevent Release linker ICF aliasing
    const bool result=evaluate(id,method);volatile bool forwarded=result;return forwarded;
}
void contract_tests() {
    Fixture f;auto api=f.api();f.domain=false;check(!resolve_button_layout(api),"pending domain");f.domain=true;
    f.registered=false;check(!resolve_button_layout(api),"pending image");f.registered=true;
    check(resolve_button_layout(api)->query==f.query.entry,"resolves exact live entries");
    auto duplicate=f.valid;f.setting.methods.push_back(&duplicate);
    rejects([&]{resolve_button_layout(api);},"ambiguous gate rejected");f.setting.methods.pop_back();
    f.query.args[1]=&f.string;rejects([&]{resolve_button_layout(api);},"out string required");f.query.args[1]=&f.out_string;
    f.query.instance=false;rejects([&]{resolve_button_layout(api);},"instance query required");f.query.instance=true;
    f.valid.result=&f.integer;rejects([&]{resolve_button_layout(api);},"boolean gate required");f.valid.result=&f.boolean;
    f.visible.entry=f.valid.entry;rejects([&]{resolve_button_layout(api);},"aliased gates rejected");
    f.visible.entry=reinterpret_cast<void*>(&visible_original);
    f.visible.entry=&f.setting;rejects([&]{resolve_button_layout(api);},"non-executable entry rejected");
    f.visible.entry=reinterpret_cast<void*>(&visible_original);
    api.string_chars=nullptr;rejects([&]{resolve_button_layout(api);},"optional export absence isolated");
}
void routing_tests() {
    Fixture f;auto api=f.api();ButtonLayoutHooks hooks;
    check(hooks.install(api,f.contract(),Fixture::log),"actual MinHook installation");
    const auto tag=reinterpret_cast<const void*>(0x1234);
    check(valid_original(&f.id,tag)&&visible_original(&f.id,tag),"target validation and visibility use mobile rule");
    check(f.last_gate_method==tag&&f.last_query_method==&f.query&&f.last_instance==&f.context&&f.last_key==&f.key,
        "forwards every original ABI argument and MethodInfo");
    check(f.platform==u"WindowsPlayer"&&f.input_value==17,"actual device state and source platform unchanged");
    check(!valid_original(&f.other,tag)&&!visible_original(&f.other,tag),"other setting items unchanged");
    auto similar=f.id+u"_other";check(!valid_original(&similar,tag),"exact setting ID required");
    check(!valid_original(nullptr,tag),"null setting ID preserved");
    void* result{};check(query_original(&f.context,&f.key,&result,tag)&&result==&f.platform,"query outside scope unchanged");
    f.allow=false;check(!valid_original(&f.id,tag),"non-platform rule rejection preserved");f.allow=true;
    f.table=false;check(!visible_original(&f.id,tag),"missing table/item not fabricated");f.table=true;
    f.found=false;const auto before=f.writes;
    check(!valid_original(&f.id,tag)&&f.writes==before,"failed query not replaced");f.found=true;
    f.input_value=0;check(!visible_original(&f.id,tag),"non-Touch input unchanged");f.input_value=17;
    f.attached=false;check(!visible_original(&f.id,tag),"unattached callback unchanged");f.attached=true;
    bool thread_result=true;std::thread other([&]{thread_result=valid_original(&f.id,tag);});other.join();
    check(!thread_result,"off-window thread unchanged");
    f.platform=u"IPhonePlayer";check(!valid_original(&f.id,tag),"existing non-Windows platform unchanged");f.platform=u"WindowsPlayer";
    f.allocate=false;check(!valid_original(&f.id,tag),"allocation failure preserves original output");f.allocate=true;
    f.reenter=[&] {
        auto callback=std::move(f.reenter);f.reenter={};
        f.nested_result=valid_original(&f.other,tag);
        f.reenter=std::move(callback);
    };
    check(valid_original(&f.id,tag)&&!f.nested_result,"nested unrelated gate suspends scope and restores parent");f.reenter={};
    f.reenter=[]{throw std::runtime_error("original rule callback exception");};
    rejects([&]{valid_original(&f.id,tag);},"original exception propagated");f.reenter={};
    check(query_original(&f.context,&f.key,&result,tag)&&result==&f.platform,"scope unwound after original exception");
    f.reenter=[&] {
        void* value{};check(query_original(&f.context,&f.input_key,&value,tag)&&value==&f.input,
            "InputType rule value remains unchanged inside scope");
    };
    check(valid_original(&f.id,tag),"input predicate still evaluated");f.reenter={};
    for(int i=0;i<16;++i)valid_original(&f.id,tag);
    check(f.reports==9,"ready plus eight bounded query reports");
    rejects([&]{hooks.install(api,f.contract(),Fixture::log);},"duplicate installation rejected");
    check(!valid_original(reinterpret_cast<void*>(1),tag),"native string fault deactivates optional capability");
    check(!valid_original(&f.id,tag),"runtime fault leaves later rules unchanged");
    hooks.deactivate();check(!valid_original(&f.id,tag),"deactivation forwards original rule result");
    hooks.remove_fixture();check(!valid_original(&f.id,tag),"fixture restores original code");
}
void conflict_test() {
    Fixture f;auto api=f.api();ButtonLayoutHooks hooks;
    check(MH_Initialize()==MH_OK,"conflict fixture owns MinHook");void* trampoline{};
    check(MH_CreateHook(f.visible.entry,reinterpret_cast<void*>(&valid_original),&trampoline)==MH_OK,"competing hook exists");
    rejects([&]{hooks.install(api,f.contract(),Fixture::log);},"partial install conflict rejected");
    check(!valid_original(&f.id,nullptr),"partial installation never activates behavior");
    hooks.remove_fixture();
    check(MH_RemoveHook(f.visible.entry)==MH_OK,"competing hook preserved");
    check(MH_Uninitialize()==MH_OK,"existing MinHook owner preserved");
}
}
int main() {
    try{contract_tests();routing_tests();conflict_test();std::cout<<"PASS: "<<checks<<" Endfield HUD setting rule, scope, ABI and ownership checks\n";return 0;}
    catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<"\n";return 1;}
}
