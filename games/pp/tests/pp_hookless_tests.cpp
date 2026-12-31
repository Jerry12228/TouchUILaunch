#include "pp_hookless.hpp"
#include <iostream>
#include <thread>
#include <vector>

namespace {
using namespace touchui::pp;

unsigned checks{};
void check(bool value,const char* message) {
    ++checks;
    if(!value)throw std::runtime_error(message);
}
template<class F>
void rejects(F f,const char* message) {
    bool rejected{};
    try {
        f();
    } catch(const std::exception&) {
        rejected=true;
    }
    check(rejected,message);
}

struct Class;
struct Type {
    int kind;
    Class* klass{};
    bool byref{};
};
struct Field {
    const char* name;
    Type* type;
    int flags{};
    int32_t literal{};
};
struct Method {
    const char* name;
    Type* returns;
    std::vector<Type*> args;
    uint32_t flags{};
    bool generic{};
};
struct Class {
    std::vector<Field*> fields;
    std::vector<Method*> methods;
};
struct ManagedObject {
    Class* klass{};
};
struct FakeModule : ManagedObject {
    int32_t behavior=0;
};
struct FakeEventSystem : ManagedObject {
    ManagedObject* input_module{};
};

struct Fixture;
Fixture* active{};

struct Fixture {
    int image_game{},image_ui{},image_input{};
    bool has_game=true,has_ui=true,has_input=true;
    bool attached=true;
    bool initialized=false;
    int32_t cur_mode=1;
    int32_t ui_mode=1;
    uint8_t multi_touch=0;
    FakeEventSystem* current_event_system{};

    bool throw_change{};
    bool throw_multi{};
    bool throw_event_current{};
    bool throw_pointer_set{};
    bool reject_pointer_write{};
    bool ignore_mode_write{};

    unsigned change_calls{},multi_calls{},pointer_set_calls{},pointer_get_calls{};
    std::vector<std::string> logs;

    Class mode_cls,bridge_cls,old_input_cls,event_system_cls,base_module_cls,ui_module_cls,other_module_cls,behavior_cls;
    Type void_t{1},bool_t{2},i4_t{8};
    Type mode_t{0x11,&mode_cls},behavior_t{0x11,&behavior_cls};
    Type event_system_t{0x12,&event_system_cls},base_module_t{0x12,&base_module_cls};

    Field f_touch{"TouchScreen",&mode_t,0x50,9};
    Field f_mode_value{"value__",&i4_t,0,0};
    Field f_independent{"AllPointersAsIs",&behavior_t,0x50,7};
    Field f_behavior_value{"value__",&i4_t,0,0};

    Method m_init{"get_initialized",&bool_t,{},0x10};
    Method m_change{"ChangeControlModeByGM",&void_t,{&i4_t},0x10};
    Method m_cur{"get_curCtrlModeType",&mode_t,{},0x10};
    Method m_ui{"get_UIControlModeType",&mode_t,{},0x10};
    Method m_set_multi{"set_multiTouchEnabled",&void_t,{&bool_t},0x10};
    Method m_get_multi{"get_multiTouchEnabled",&bool_t,{},0x10};
    Method m_es_current{"get_current",&event_system_t,{},0x10};
    Method m_es_module{"get_currentInputModule",&base_module_t,{},0};
    Method m_get_behavior{"get_pointerBehavior",&behavior_t,{},0};
    Method m_set_behavior{"set_pointerBehavior",&void_t,{&behavior_t},0};

    int32_t boxed_i32{};
    uint8_t boxed_u8{};
    int fake_exception{};

    Fixture() {
        active=this;
        mode_cls.fields={&f_touch,&f_mode_value};
        bridge_cls.methods={&m_init,&m_change,&m_cur,&m_ui};
        old_input_cls.methods={&m_set_multi,&m_get_multi};
        event_system_cls.methods={&m_es_current,&m_es_module};
        ui_module_cls.methods={&m_get_behavior,&m_set_behavior};
        behavior_cls.fields={&f_independent,&f_behavior_value};
    }

    static void log_cb(const char* text) {
        if(active&&text)active->logs.emplace_back(text);
    }

    Api api() {
        Api a;
        a.module=GetModuleHandleW(nullptr);
        a.domain_get=[]()->void*{return active;};
        a.domain_get_assemblies=[](void*,size_t* count)->const void** {
            static const void* list[3];
            size_t n=0;
            if(active->has_game)list[n++]=&active->image_game;
            if(active->has_ui)list[n++]=&active->image_ui;
            if(active->has_input)list[n++]=&active->image_input;
            *count=n;
            return list;
        };
        a.assembly_get_image=[](const void* item)->void*{return const_cast<void*>(item);};
        a.image_get_name=[](void* img)->const char* {
            if(img==&active->image_game)return "Assembly-CSharp.dll";
            if(img==&active->image_ui)return "UnityEngine.UI.dll";
            if(img==&active->image_input)return "Unity.InputSystem.dll";
            return "";
        };
        a.class_from_name=[](void* img,const char* ns,const char* name)->void* {
            if(img==&active->image_game) {
                if(equal(ns,"miHoYo.HYG.Input")&&equal(name,"ControlModeType"))return &active->mode_cls;
                if(equal(ns,"miHoYo.HYG.LuaBridge")&&equal(name,"CsInputManagerUtil"))return &active->bridge_cls;
                if(equal(ns,"UnityEngine")&&equal(name,"OldInput"))return &active->old_input_cls;
            } else if(img==&active->image_ui) {
                if(equal(ns,"UnityEngine.EventSystems")&&equal(name,"EventSystem"))return &active->event_system_cls;
                if(equal(ns,"UnityEngine.EventSystems")&&equal(name,"BaseInputModule"))return &active->base_module_cls;
            } else if(img==&active->image_input) {
                if(equal(ns,"UnityEngine.InputSystem.UI")&&equal(name,"InputSystemUIInputModule"))return &active->ui_module_cls;
                if(equal(ns,"UnityEngine.InputSystem.UI")&&equal(name,"UIPointerBehavior"))return &active->behavior_cls;
            }
            return nullptr;
        };
        a.class_get_fields=[](void* cls,void** it)->void* {
            auto& fields=static_cast<Class*>(cls)->fields;
            const auto index=reinterpret_cast<size_t>(*it);
            if(index>=fields.size())return nullptr;
            *it=reinterpret_cast<void*>(index+1);
            return fields[index];
        };
        a.class_get_methods=[](void* cls,void** it)->const void* {
            auto& methods=static_cast<Class*>(cls)->methods;
            const auto index=reinterpret_cast<size_t>(*it);
            if(index>=methods.size())return nullptr;
            *it=reinterpret_cast<void*>(index+1);
            return methods[index];
        };
        a.field_get_name=[](void* f){return static_cast<Field*>(f)->name;};
        a.field_get_type=[](void* f)->const void*{return static_cast<Field*>(f)->type;};
        a.field_get_flags=[](void* f){return static_cast<Field*>(f)->flags;};
        a.field_static_get_value=[](void* f,void* out){*static_cast<int32_t*>(out)=static_cast<Field*>(f)->literal;};
        a.class_from_type=[](const void* t)->void*{return static_cast<const Type*>(t)->klass;};
        a.type_get_type=[](const void* t){return static_cast<const Type*>(t)->kind;};
        a.type_is_byref=[](const void* t){return static_cast<const Type*>(t)->byref;};
        a.method_get_name=[](const void* m){return static_cast<const Method*>(m)->name;};
        a.method_get_flags=[](const void* m,uint32_t*){return static_cast<const Method*>(m)->flags;};
        a.method_is_generic=[](const void* m){return static_cast<const Method*>(m)->generic;};
        a.method_get_param_count=[](const void* m){return static_cast<uint32_t>(static_cast<const Method*>(m)->args.size());};
        a.method_get_param=[](const void* m,uint32_t i)->const void*{return static_cast<const Method*>(m)->args.at(i);};
        a.method_get_return_type=[](const void* m)->const void*{return static_cast<const Method*>(m)->returns;};
        a.thread_current=[]()->void*{return active->attached?active:nullptr;};
        a.object_get_class=[](void* obj)->void*{return static_cast<ManagedObject*>(obj)->klass;};
        a.object_unbox=[](void* boxed)->void*{return boxed;};
        a.runtime_invoke=[](const void* m,void* obj,void** params,void** exc)->void* {
            if(exc)*exc=nullptr;
            if(m==&active->m_init) {
                active->boxed_u8=active->initialized?1:0;
                return &active->boxed_u8;
            }
            if(m==&active->m_cur) {
                active->boxed_i32=active->cur_mode;
                return &active->boxed_i32;
            }
            if(m==&active->m_ui) {
                active->boxed_i32=active->ui_mode;
                return &active->boxed_i32;
            }
            if(m==&active->m_change) {
                ++active->change_calls;
                if(active->throw_change){if(exc)*exc=&active->fake_exception;return nullptr;}
                if(!active->ignore_mode_write) {
                    const auto v=*static_cast<int32_t*>(params[0]);
                    active->cur_mode=v;
                    active->ui_mode=v;
                }
                return nullptr;
            }
            if(m==&active->m_get_multi) {
                active->boxed_u8=active->multi_touch;
                return &active->boxed_u8;
            }
            if(m==&active->m_set_multi) {
                ++active->multi_calls;
                if(active->throw_multi){if(exc)*exc=&active->fake_exception;return nullptr;}
                active->multi_touch=*static_cast<uint8_t*>(params[0]);
                return nullptr;
            }
            if(m==&active->m_es_current) {
                if(active->throw_event_current){if(exc)*exc=&active->fake_exception;return nullptr;}
                return active->current_event_system;
            }
            if(m==&active->m_es_module) {
                check(obj!=nullptr,"get_currentInputModule requires EventSystem instance");
                return static_cast<FakeEventSystem*>(obj)->input_module;
            }
            if(m==&active->m_get_behavior) {
                ++active->pointer_get_calls;
                check(obj!=nullptr,"get_pointerBehavior requires InputSystemUIInputModule instance");
                active->boxed_i32=static_cast<FakeModule*>(obj)->behavior;
                return &active->boxed_i32;
            }
            if(m==&active->m_set_behavior) {
                ++active->pointer_set_calls;
                check(obj!=nullptr,"set_pointerBehavior requires InputSystemUIInputModule instance");
                if(active->throw_pointer_set){if(exc)*exc=&active->fake_exception;return nullptr;}
                if(!active->reject_pointer_write) {
                    static_cast<FakeModule*>(obj)->behavior=*static_cast<int32_t*>(params[0]);
                }
                return nullptr;
            }
            throw std::runtime_error("unexpected method in hookless fixture");
        };
        return a;
    }
};

void test_contract_resolution() {
    Fixture f;
    auto a=f.api();

    f.has_ui=false;
    check(!resolve_hookless(a),"pending when UnityEngine.UI.dll is absent");
    f.has_ui=true;
    f.has_input=false;
    check(!resolve_hookless(a),"pending when Unity.InputSystem.dll is absent");
    f.has_input=true;
    f.has_game=false;
    check(!resolve_hookless(a),"pending when Assembly-CSharp.dll is absent");
    f.has_game=true;

    auto c=*resolve_hookless(a);
    check(c.touch==9,"TouchScreen literal read from runtime metadata");
    check(c.independent_pointer==7,"AllPointersAsIs literal read from runtime metadata");
    check(c.input_module_class==&f.ui_module_cls,"InputSystemUIInputModule class resolved");

    f.m_es_current.flags=0;
    rejects([&]{resolve_hookless(a);},"reject non-static EventSystem.get_current");
    f.m_es_current.flags=0x10;

    f.m_es_module.flags=0x10;
    rejects([&]{resolve_hookless(a);},"reject static EventSystem.get_currentInputModule");
    f.m_es_module.flags=0;

    f.m_set_behavior.flags=0x10;
    rejects([&]{resolve_hookless(a);},"reject static set_pointerBehavior");
    f.m_set_behavior.flags=0;

    f.f_independent.flags=0;
    rejects([&]{resolve_hookless(a);},"reject non-literal AllPointersAsIs");
    f.f_independent.flags=0x50;

    f.behavior_t.byref=true;
    rejects([&]{resolve_hookless(a);},"reject byref pointerBehavior type");
    f.behavior_t.byref=false;

    f.ui_module_cls.methods.push_back(&f.m_set_behavior);
    rejects([&]{resolve_hookless(a);},"reject ambiguous set_pointerBehavior overload");
    f.ui_module_cls.methods.pop_back();

    auto missing_api=a;
    missing_api.object_get_class=nullptr;
    rejects([&]{resolve_hookless(missing_api);},"reject missing object_get_class");
}

void test_normal_startup_and_scene_reload() {
    Fixture f;
    auto a=f.api();
    auto c=*resolve_hookless(a);

    FakeModule mod1;
    mod1.klass=&f.ui_module_cls;
    mod1.behavior=0;
    FakeEventSystem es1;
    es1.klass=&f.event_system_cls;
    es1.input_module=&mod1;
    f.current_event_system=&es1;

    HooklessTouch controller(a,c,Fixture::log_cb);

    f.attached=false;
    check(controller.pump(100)==Tick::WaitingThread,"waits for attached Unity thread");
    f.attached=true;

    // Input manager not initialized yet, but EventSystem is already live.
    check(controller.pump(100)==Tick::WaitingInput,"waits for CsInputManagerUtil.get_initialized");
    check(mod1.behavior==7,"pointerBehavior applied via EventSystem.current even before input init");
    check(controller.pointer_verified(),"pointer sync verified");
    check(f.pointer_set_calls==1,"pointerBehavior written once");
    check(f.change_calls==0&&f.multi_calls==0,"no mode writes before input init");

    // Throttled inside 250ms window.
    check(controller.pump(200)==Tick::Deferred,"respects poll interval");

    // Now input manager finishes init.
    f.initialized=true;
    check(controller.pump(400)==Tick::Applied,"switches control mode and multi-touch via pure reflection");
    check(controller.ready(),"controller reports ready");
    check(f.cur_mode==9&&f.ui_mode==9&&f.multi_touch==1,"verified readback of TouchScreen and multiTouchEnabled");
    check(f.change_calls==1&&f.multi_calls==1,"single write each on startup");

    // Steady-state polling performs zero redundant writes.
    const auto prev_change=f.change_calls,prev_multi=f.multi_calls,prev_ptr=f.pointer_set_calls;
    check(controller.pump(1000)==Tick::Applied,"steady state stays applied");
    check(f.change_calls==prev_change&&f.multi_calls==prev_multi&&f.pointer_set_calls==prev_ptr,
        "steady state performs zero redundant writes");

    // Scene reload replaces EventSystem with null briefly, then a fresh InputSystemUIInputModule.
    f.current_event_system=nullptr;
    check(controller.pump(1600)==Tick::Applied,"null EventSystem during scene unload does not fail session");
    check(controller.state().pointer_state==PointerSyncState::NoEventSystem,"tracks NoEventSystem cleanly");

    FakeModule mod2;
    mod2.klass=&f.ui_module_cls;
    mod2.behavior=0;
    FakeEventSystem es2;
    es2.klass=&f.event_system_cls;
    es2.input_module=&mod2;
    f.current_event_system=&es2;

    check(controller.pump(2200)==Tick::Applied,"new scene EventSystem synced cleanly");
    check(mod2.behavior==7,"new InputSystemUIInputModule receives AllPointersAsIs without MinHook");
    check(controller.state().pointer_writes==2,"tracks second pointer update after scene reload");

    // Control mode drift is repaired via pure reflection.
    f.cur_mode=1;
    f.ui_mode=1;
    f.multi_touch=0;
    check(controller.pump(3500)==Tick::Applied,"repairs post-Ready control mode and multi-touch drift");
    check(f.cur_mode==9&&f.ui_mode==9&&f.multi_touch==1,"drift repaired back to TouchScreen");
    check(f.change_calls==2&&f.multi_calls==2,"drift repair incremented write counts");
}

void test_other_module_and_degraded_pointer() {
    Fixture f;
    auto a=f.api();
    auto c=*resolve_hookless(a);

    ManagedObject other_mod;
    other_mod.klass=&f.other_module_cls;
    FakeEventSystem es;
    es.klass=&f.event_system_cls;
    es.input_module=&other_mod;
    f.current_event_system=&es;
    f.initialized=true;

    HooklessTouch controller(a,c,Fixture::log_cb);
    check(controller.pump(100)==Tick::Applied,"non-InputSystem module does not block Touch Ready");
    check(controller.state().pointer_state==PointerSyncState::OtherInputModule,"classifies unrelated BaseInputModule");
    check(f.pointer_get_calls==0&&f.pointer_set_calls==0,"never invokes InputSystemUIInputModule methods on wrong class");

    // Swap in a real module whose write fails readback -> pointer sync degrades cleanly.
    FakeModule bad_mod;
    bad_mod.klass=&f.ui_module_cls;
    bad_mod.behavior=0;
    es.input_module=&bad_mod;
    f.reject_pointer_write=true;
    check(controller.pump(700)==Tick::Applied,"pointer readback failure degrades without breaking touch mode");
    check(controller.state().pointer_state==PointerSyncState::Failed,"marks pointer sync failed");
    const auto set_calls=f.pointer_set_calls;
    check(controller.pump(1300)==Tick::Applied,"disabled pointer sync stays quiescent");
    check(f.pointer_set_calls==set_calls,"no retry spam after pointer readback failure");
}

void test_thread_confinement_and_mode_exception() {
    Fixture f;
    auto a=f.api();
    auto c=*resolve_hookless(a);
    f.initialized=true;

    HooklessTouch controller(a,c,Fixture::log_cb);
    Tick worker_result=Tick::Applied;
    std::thread worker([&]{worker_result=controller.pump(100);});
    worker.join();
    check(worker_result==Tick::Deferred,"rejects pumping from non-window thread");
    check(f.change_calls==0,"non-window thread performs no IL2CPP calls");

    f.throw_change=true;
    rejects([&]{controller.pump(100);},"managed exception in ChangeControlModeByGM fails explicitly");
}

}

int main() {
    try {
        test_contract_resolution();
        test_normal_startup_and_scene_reload();
        test_other_module_and_degraded_pointer();
        test_thread_confinement_and_mode_exception();
        std::cout<<"PetitPlanetHooklessTests passed ("<<checks<<" checks)\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<"FAIL: "<<e.what()<<"\n";
        return 1;
    }
}
