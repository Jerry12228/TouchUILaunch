#pragma once
#include "pp_runtime.hpp"
#include <cstdio>
#include <string>

namespace touchui::pp {

inline void* find_image(const Api& a,const char* name) {
    note("domain_get");
    auto domain=a.domain_get();
    if(!domain)return nullptr;
    note("domain_get_assemblies");
    size_t count{};
    auto assemblies=a.domain_get_assemblies(domain,&count);
    require(count<=4096,"PP hookless: invalid assembly count");
    if(!assemblies||!count)return nullptr;
    void* image{};
    for(size_t i=0;i<count;++i) {
        note("assembly_get_image");
        auto candidate=a.assembly_get_image(assemblies[i]);
        note("image_get_name");
        if(candidate&&equal(a.image_get_name(candidate),name)) {
            require(!image||image==candidate,"PP hookless: ambiguous assembly image");
            image=candidate;
        }
    }
    return image;
}

// Pure IL2CPP reflection contract for PP touch UI and independent UI pointers.
// Installs zero MinHook detours and patches zero code bytes in GameAssembly.dll.
struct HooklessContract {
    const void* initialized{};
    const void* change_mode{};
    const void* current_mode{};
    const void* ui_mode{};
    const void* set_multi_touch{};
    const void* get_multi_touch{};
    int32_t touch{};

    void* input_module_class{};
    const void* event_system_current{};
    const void* current_input_module{};
    const void* get_pointer_behavior{};
    const void* set_pointer_behavior{};
    int32_t independent_pointer{};
};

inline std::optional<HooklessContract> resolve_hookless(const Api& a) {
    require(a.runtime_invoke&&a.object_unbox&&a.object_get_class,
        "PP hookless: required IL2CPP reflection API missing");
    auto game=find_image(a,"Assembly-CSharp.dll");
    auto ui_image=find_image(a,"UnityEngine.UI.dll");
    auto input_image=find_image(a,"Unity.InputSystem.dll");
    if(!game||!ui_image||!input_image)return {};

    const auto find_cls=[&](void* image,const char* ns,const char* name) {
        note("class_from_name",name);
        return a.class_from_name(image,ns,name);
    };

    auto mode=find_cls(game,"miHoYo.HYG.Input","ControlModeType");
    auto bridge=find_cls(game,"miHoYo.HYG.LuaBridge","CsInputManagerUtil");
    auto old_input=find_cls(game,"UnityEngine","OldInput");
    require(mode&&bridge&&old_input,"PP hookless: control or OldInput class missing");

    auto touch_literal=field(a,mode,"TouchScreen");
    auto mode_underlying=field(a,mode,"value__");
    require((a.field_get_flags(touch_literal)&0x50)==0x50&&
        a.type_get_type(a.field_get_type(touch_literal))==0x11&&
        a.class_from_type(a.field_get_type(touch_literal))==mode&&
        a.type_get_type(a.field_get_type(mode_underlying))==8,
        "PP hookless: ControlModeType ABI changed");
    HooklessContract c;
    c.touch=-1;
    note("field_static_get_value","TouchScreen");
    a.field_static_get_value(touch_literal,&c.touch);
    require(c.touch>=0,"PP hookless: invalid TouchScreen literal");

    void* primitive[]={nullptr};
    const int int32_kind[]={8};
    const int bool_kind[]={2};
    c.initialized=method(a,bridge,"get_initialized",true,2,{},{});
    c.change_mode=method(a,bridge,"ChangeControlModeByGM",true,1,primitive,int32_kind);
    c.current_mode=method(a,bridge,"get_curCtrlModeType",true,0x11,{},{});
    c.ui_mode=method(a,bridge,"get_UIControlModeType",true,0x11,{},{});
    require(a.class_from_type(a.method_get_return_type(c.current_mode))==mode&&
        a.class_from_type(a.method_get_return_type(c.ui_mode))==mode,
        "PP hookless: control mode getter return type changed");
    c.set_multi_touch=method(a,old_input,"set_multiTouchEnabled",true,1,primitive,bool_kind);
    c.get_multi_touch=method(a,old_input,"get_multiTouchEnabled",true,2,{},{});

    auto event_system=find_cls(ui_image,"UnityEngine.EventSystems","EventSystem");
    auto base_module=find_cls(ui_image,"UnityEngine.EventSystems","BaseInputModule");
    auto ui_module=find_cls(input_image,"UnityEngine.InputSystem.UI","InputSystemUIInputModule");
    auto pointer_behavior=find_cls(input_image,"UnityEngine.InputSystem.UI","UIPointerBehavior");
    require(event_system&&base_module&&ui_module&&pointer_behavior,
        "PP hookless: EventSystem or InputSystemUIInputModule class missing");

    auto independent_literal=field(a,pointer_behavior,"AllPointersAsIs");
    auto behavior_underlying=field(a,pointer_behavior,"value__");
    require((a.field_get_flags(independent_literal)&0x50)==0x50&&
        a.type_get_type(a.field_get_type(independent_literal))==0x11&&
        a.class_from_type(a.field_get_type(independent_literal))==pointer_behavior&&
        a.type_get_type(a.field_get_type(behavior_underlying))==8,
        "PP hookless: UIPointerBehavior ABI changed");
    c.independent_pointer=-1;
    note("field_static_get_value","AllPointersAsIs");
    a.field_static_get_value(independent_literal,&c.independent_pointer);
    require(c.independent_pointer>=0,"PP hookless: invalid AllPointersAsIs literal");

    c.input_module_class=ui_module;
    c.event_system_current=method(a,event_system,"get_current",true,0x12,{},{});
    require(a.class_from_type(a.method_get_return_type(c.event_system_current))==event_system,
        "PP hookless: EventSystem.get_current return type changed");
    c.current_input_module=method(a,event_system,"get_currentInputModule",false,0x12,{},{});
    require(a.class_from_type(a.method_get_return_type(c.current_input_module))==base_module,
        "PP hookless: EventSystem.get_currentInputModule return type changed");
    c.get_pointer_behavior=method(a,ui_module,"get_pointerBehavior",false,0x11,{},{});
    require(a.class_from_type(a.method_get_return_type(c.get_pointer_behavior))==pointer_behavior,
        "PP hookless: get_pointerBehavior return type changed");
    void* behavior_arg[]={pointer_behavior};
    const int behavior_kind[]={0x11};
    c.set_pointer_behavior=method(a,ui_module,"set_pointerBehavior",false,1,behavior_arg,behavior_kind);
    return c;
}

enum class PointerSyncState {
    Pending,
    NoEventSystem,
    NoInputModule,
    OtherInputModule,
    AlreadyIndependent,
    Applied,
    Failed
};

struct HooklessState {
    int32_t current=-1;
    int32_t ui=-1;
    int multi=-1;
    int32_t pointer_behavior=-1;
    PointerSyncState pointer_state=PointerSyncState::Pending;
    unsigned mode_writes{};
    unsigned multi_writes{};
    unsigned pointer_writes{};
    bool operator==(const HooklessState&) const = default;
};

// Drives PP touch mode, multi-touch, and InputSystemUIInputModule.pointerBehavior
// exclusively through public IL2CPP reflection on the attached Unity window thread.
// No managed objects are retained across callbacks, and no code hooks are installed.
class HooklessTouch {
    using Logger=void(*)(const char*);
    const Api& api_;
    const HooklessContract c_;
    Logger logger_{};
    const DWORD owner_=GetCurrentThreadId();
    bool pumping_{};
    bool ready_{};
    bool pointer_disabled_{};
    bool pointer_already_logged_{};
    uint64_t next_poll_{};
    uint64_t next_mode_write_{};
    uint64_t next_multi_write_{};
    unsigned pointer_log_count_{};
    HooklessState state_{};

    void report(const char* text) const noexcept {
        try {
            if(logger_)logger_(text);
        } catch(...) {}
    }

    template<class T>
    std::optional<T> read_value(const void* getter,void* instance,const char* name) const {
        void* exception{};
        note("runtime_invoke",name);
        auto boxed=api_.runtime_invoke(getter,instance,nullptr,&exception);
        if(exception||!boxed)return {};
        note("object_unbox",name);
        auto data=api_.object_unbox(boxed);
        if(!data)return {};
        T value{};
        std::memcpy(&value,data,sizeof(value));
        return value;
    }

    std::optional<void*> read_object(const void* getter,void* instance,const char* name) const {
        void* exception{};
        note("runtime_invoke",name);
        auto obj=api_.runtime_invoke(getter,instance,nullptr,&exception);
        if(exception)return {};
        return obj;
    }

    bool invoke_setter(const void* setter,void* instance,void* value,const char* name) const {
        void* exception{};
        void* args[]={value};
        note("runtime_invoke",name);
        api_.runtime_invoke(setter,instance,args,&exception);
        return !exception;
    }

    void sync_pointer() {
        if(pointer_disabled_)return;
        auto event_system=read_object(c_.event_system_current,nullptr,"EventSystem.get_current");
        if(!event_system) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            state_.pointer_behavior=-1;
            report("PP HOOKLESS: EventSystem.get_current raised an exception; pointer sync disabled");
            return;
        }
        if(!*event_system) {
            state_.pointer_state=PointerSyncState::NoEventSystem;
            state_.pointer_behavior=-1;
            return;
        }
        auto module=read_object(c_.current_input_module,*event_system,"EventSystem.get_currentInputModule");
        if(!module) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            state_.pointer_behavior=-1;
            report("PP HOOKLESS: EventSystem.get_currentInputModule raised an exception; pointer sync disabled");
            return;
        }
        if(!*module) {
            state_.pointer_state=PointerSyncState::NoInputModule;
            state_.pointer_behavior=-1;
            return;
        }
        note("object_get_class","InputSystemUIInputModule");
        if(api_.object_get_class(*module)!=c_.input_module_class) {
            state_.pointer_state=PointerSyncState::OtherInputModule;
            state_.pointer_behavior=-1;
            return;
        }
        auto before=read_value<int32_t>(c_.get_pointer_behavior,*module,"get_pointerBehavior");
        if(!before) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            state_.pointer_behavior=-1;
            report("PP HOOKLESS: get_pointerBehavior failed; pointer sync disabled");
            return;
        }
        state_.pointer_behavior=*before;
        if(*before==c_.independent_pointer) {
            state_.pointer_state=PointerSyncState::AlreadyIndependent;
            if(!pointer_already_logged_&&state_.pointer_writes==0) {
                pointer_already_logged_=true;
                char text[160]{};
                std::snprintf(text,sizeof(text),
                    "PP HOOKLESS: pointerBehavior already AllPointersAsIs (%d) via EventSystem.current",*before);
                report(text);
            }
            return;
        }
        int32_t target=c_.independent_pointer;
        if(!invoke_setter(c_.set_pointer_behavior,*module,&target,"set_pointerBehavior")) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            report("PP HOOKLESS: set_pointerBehavior raised an exception; pointer sync disabled");
            return;
        }
        auto after=read_value<int32_t>(c_.get_pointer_behavior,*module,"get_pointerBehavior readback");
        if(!after||*after!=target) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            state_.pointer_behavior=after?*after:-1;
            report("PP HOOKLESS: pointerBehavior readback mismatch; pointer sync disabled");
            return;
        }
        state_.pointer_behavior=*after;
        state_.pointer_state=PointerSyncState::Applied;
        ++state_.pointer_writes;
        if(pointer_log_count_<16) {
            ++pointer_log_count_;
            char text[192]{};
            std::snprintf(text,sizeof(text),
                "PP HOOKLESS: pointerBehavior applied via EventSystem.current (was %d, now %d, updates=%u)",
                *before,*after,state_.pointer_writes);
            report(text);
        }
    }

    bool guarded_sync_pointer() noexcept {
        __try {
            sync_pointer();
            return true;
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

public:
    HooklessTouch(const Api& api,HooklessContract c,Logger logger=nullptr)
        : api_(api),c_(c),logger_(logger) {}

    const HooklessState& state() const {return state_;}
    bool ready() const {return ready_;}
    bool pointer_verified() const {
        return state_.pointer_state==PointerSyncState::Applied||
               state_.pointer_state==PointerSyncState::AlreadyIndependent;
    }

    Tick pump(uint64_t now) {
        if(GetCurrentThreadId()!=owner_||pumping_||now<next_poll_)return Tick::Deferred;
        struct Guard {bool& flag;~Guard(){flag=false;}} guard{pumping_};
        pumping_=true;
        if(!api_.current_thread())return Tick::WaitingThread;
        next_poll_=now+(ready_?500:250);

        if(!guarded_sync_pointer()) {
            pointer_disabled_=true;
            state_.pointer_state=PointerSyncState::Failed;
            state_.pointer_behavior=-1;
            report("PP HOOKLESS: native fault during EventSystem pointer sync; pointer sync disabled");
        }

        if(read_value<uint8_t>(c_.initialized,nullptr,"get_initialized").value_or(0)!=1) {
            state_.current=-1;
            state_.ui=-1;
            state_.multi=-1;
            return Tick::WaitingInput;
        }

        auto read_modes=[&]() {
            state_.current=read_value<int32_t>(c_.current_mode,nullptr,"get_curCtrlModeType").value_or(-1);
            state_.ui=read_value<int32_t>(c_.ui_mode,nullptr,"get_UIControlModeType").value_or(-1);
            auto multi=read_value<uint8_t>(c_.get_multi_touch,nullptr,"get_multiTouchEnabled");
            state_.multi=multi?static_cast<int>(*multi):-1;
        };
        read_modes();

        bool wrote=false;
        if((state_.current!=c_.touch||state_.ui!=c_.touch)&&now>=next_mode_write_) {
            int32_t target=c_.touch;
            if(!invoke_setter(c_.change_mode,nullptr,&target,"ChangeControlModeByGM")) {
                throw std::runtime_error("PP hookless: managed exception in ChangeControlModeByGM");
            }
            ++state_.mode_writes;
            next_mode_write_=now+(ready_?1000:250);
            wrote=true;
        }
        if(state_.multi!=1&&now>=next_multi_write_) {
            uint8_t enabled=1;
            if(!invoke_setter(c_.set_multi_touch,nullptr,&enabled,"set_multiTouchEnabled")) {
                throw std::runtime_error("PP hookless: managed exception in set_multiTouchEnabled");
            }
            ++state_.multi_writes;
            next_multi_write_=now+(ready_?1000:250);
            wrote=true;
        }
        if(wrote)read_modes();

        if(state_.current!=c_.touch||state_.ui!=c_.touch||state_.multi!=1)return Tick::Retry;
        ready_=true;
        return Tick::Applied;
    }
};

}
