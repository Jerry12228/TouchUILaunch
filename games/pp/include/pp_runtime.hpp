#pragma once
#include "pp_api.hpp"
#include <atomic>

namespace touchui::pp {
inline void* field(const Api& a,void* klass,const char* name) {
    void* result{};void* it{};size_t count{};
    note("class_get_fields",name);
    while(auto f=a.class_get_fields(klass,&it)) {
        require(++count<=4096,"PP: invalid field iterator");
        note("field_get_name",name);
        if(equal(a.field_get_name(f),name)){require(!result,"PP: ambiguous field");result=f;}
        note("class_get_fields",name);
    }
    require(result!=nullptr,"PP: required input/enum field missing");return result;
}
inline const void* method(const Api& a,void* klass,const char* name,bool is_static,
                          int return_kind,std::span<void* const> parameter_classes,std::span<const int> parameter_kinds) {
    require(parameter_classes.size()==parameter_kinds.size(),"PP: invalid method specification");
    const void* result{};void* it{};size_t count{};std::string candidates;
    note("class_get_methods",name);
    while(auto m=a.class_get_methods(klass,&it)) {
        note("inspect method ABI",name);
        require(++count<=8192,"PP: invalid method iterator");
        if(!equal(a.method_get_name(m),name)){note("class_get_methods",name);continue;}
        const auto flags=a.method_get_flags(m,nullptr),argc=a.method_get_param_count(m);
        auto ret=a.method_get_return_type(m);const auto ret_kind=a.type_get_type(ret);
        const bool generic=a.method_is_generic(m),ret_byref=a.type_is_byref(ret);
        candidates+=" [static="+std::to_string((flags&0x10)!=0)+" generic="+std::to_string(generic)+
            " argc="+std::to_string(argc)+" ret="+std::to_string(ret_kind)+" byref="+std::to_string(ret_byref)+"]";
        if(generic||((flags&0x10)!=0)!=is_static||argc!=parameter_kinds.size()||ret_byref||ret_kind!=return_kind) {
            note("class_get_methods",name);continue;
        }
        bool valid=true;
        for(uint32_t i=0;i<parameter_kinds.size();++i) {
            auto t=a.method_get_param(m,i);
            const auto kind=a.type_get_type(t);const bool byref=a.type_is_byref(t);
            const bool class_matches=!parameter_classes[i]||a.class_from_type(t)==parameter_classes[i];
            candidates+=" arg"+std::to_string(i)+"="+std::to_string(kind)+"/byref="+std::to_string(byref)+"/class="+std::to_string(class_matches);
            if(byref||kind!=parameter_kinds[i]||!class_matches)valid=false;
        }
        if(valid){require(!result,"PP: ambiguous input method ABI");result=m;}
        note("class_get_methods",name);
    }
    if(!result)throw std::runtime_error("PP: method ABI missing: "+std::string(name)+" expected static="+
        std::to_string(is_static)+" argc="+std::to_string(parameter_kinds.size())+" ret="+std::to_string(return_kind)+"; candidates:"+candidates);
    return result;
}
struct Contract {
    const void* apply_object{};
    const void* apply_enum{};
    const void* prefab{};
    const void* change_static{};
    const void* read_static{};
    const void* initialized_static{};
    void* object_entry{};void* enum_entry{};void* prefab_entry{};
    void* touch_field{};void* current_field{};void* current_type_field{};
    int32_t touch{};
};
inline std::optional<Contract> resolve(const Api& a) {
    note("domain_get");auto domain=a.domain_get();if(!domain)return {};
    note("domain_get_assemblies");
    size_t count{};auto assemblies=a.domain_get_assemblies(domain,&count);
    require(count<=4096,"PP: invalid assembly count");if(!count||!assemblies)return {};
    void* image{};
    for(size_t i=0;i<count;++i) {
        note("assembly_get_image");auto im=a.assembly_get_image(assemblies[i]);
        note("image_get_name");
        if(im&&equal(a.image_get_name(im),"Assembly-CSharp.dll")) {
            require(!image||image==im,"PP: ambiguous game image");image=im;
        }
    }
    if(!image)return {};
    const auto find_class=[&](const char* ns,const char* name){note("class_from_name",name);return a.class_from_name(image,ns,name);};
    auto input=find_class("miHoYo.HYG.Input","InputManager");
    auto mode=find_class("miHoYo.HYG.Input","ControlModeType");
    auto item=find_class("miHoYo.HYG.Input","PlayerCtrlUIItem");
    auto config=find_class("miHoYo.HYG.Input","PlayerControlConfig");
    auto bridge=find_class("miHoYo.HYG.LuaBridge","CsInputManagerUtil");
    require(input&&mode&&item&&config&&bridge,"PP: input/UI classes missing");
    auto literal=field(a,mode,"TouchScreen");auto underlying=field(a,mode,"value__");
    auto item_underlying=field(a,item,"value__");
    note("validate enum field types","TouchScreen/PlayerCtrlUIItem");
    require((a.field_get_flags(literal)&0x50)==0x50&&a.class_from_type(a.field_get_type(literal))==mode&&
        a.type_get_type(a.field_get_type(underlying))==8&&a.type_get_type(a.field_get_type(item_underlying))==9,
        "PP: input/UI enum ABI changed");
    note("field_static_get_value","TouchScreen");Contract c;a.field_static_get_value(literal,&c.touch);
    require(c.touch>=0,"PP: invalid TouchScreen value");
    c.touch_field=field(a,input,"touch");c.current_field=field(a,input,"_currentCtrlMode");
    c.current_type_field=field(a,input,"_curCtrlModeType");
    note("validate input field types","InputManager");
    require(!(a.field_get_flags(c.touch_field)&0x10)&&!(a.field_get_flags(c.current_field)&0x10)&&
        !(a.field_get_flags(c.current_type_field)&0x10),"PP: input fields must be instance fields");
    auto object=a.class_from_type(a.field_get_type(c.touch_field));
    require(object&&a.type_get_type(a.field_get_type(c.touch_field))==0x12&&
        a.type_get_type(a.field_get_type(c.current_field))==0x12&&a.class_from_type(a.field_get_type(c.current_field))==object&&
        a.type_get_type(a.field_get_type(c.current_type_field))==0x11&&a.class_from_type(a.field_get_type(c.current_type_field))==mode,
        "PP: input field types changed");
    void* object_classes[]={object};int object_kinds[]={0x12};
    void* enum_classes[]={mode};int enum_kinds[]={0x11};
    void* int_classes[]={nullptr};int int_kinds[]={8};
    void* prefab_classes[]={item,mode};int prefab_kinds[]={0x11,0x11};
    c.apply_object=method(a,input,"ApplyControlMode",false,1,object_classes,object_kinds);
    c.apply_enum=method(a,input,"ApplyControlMode",false,1,enum_classes,enum_kinds);
    c.prefab=method(a,config,"GetPlatformElementPrefab",true,0x12,prefab_classes,prefab_kinds);
    c.change_static=method(a,bridge,"ChangeControlModeByGM",true,1,int_classes,int_kinds);
    c.read_static=method(a,bridge,"get_UIControlModeType",true,0x11,{},{});
    c.initialized_static=method(a,bridge,"get_initialized",true,2,{},{});
    note("validate method entries");
    require(a.class_from_type(a.method_get_return_type(c.read_static))==mode,"PP: UI mode getter return enum changed");
    c.object_entry=method_entry(a,c.apply_object);c.enum_entry=method_entry(a,c.apply_enum);c.prefab_entry=method_entry(a,c.prefab);
    require(c.object_entry!=c.enum_entry&&c.object_entry!=c.prefab_entry&&c.enum_entry!=c.prefab_entry,"PP: conflicting input entries");
    return c;
}
enum class Tick {WaitingThread,WaitingMetadata,WaitingInput,Deferred,Retry,Applied};
struct Observation {int32_t current=-1;uint64_t completed{};unsigned attempts{};};
// No managed instance is retained. The game bridge reacquires its own singleton
// for each invoke; only immutable metadata handles live across timer callbacks.
class Layout {
    const Api& api_;const Contract& contract_;const std::atomic<uint64_t>& completed_;
    DWORD thread_{};bool pumping_{};uint64_t next_{};Observation observed_;
public:
    Layout(const Api& a,const Contract& c,const std::atomic<uint64_t>& completed):api_(a),contract_(c),completed_(completed){}
    const Observation& observation()const{return observed_;}
    Tick pump(uint64_t now) {
        if(pumping_||now<next_)return Tick::Deferred;
        if(!api_.current_thread())return Tick::WaitingThread;
        require(!thread_||thread_==GetCurrentThreadId(),"PP: UI pump moved away from the attached window thread");thread_=GetCurrentThreadId();
        struct Guard {bool& flag;~Guard(){flag=false;}} guard{pumping_};pumping_=true;next_=now+250;
        void* exception{};
        note("runtime_invoke","get_initialized");auto boxed=api_.runtime_invoke(contract_.initialized_static,nullptr,nullptr,&exception);
        if(exception||!boxed)return Tick::WaitingInput;
        note("object_unbox","get_initialized");uint8_t initialized{};std::memcpy(&initialized,api_.object_unbox(boxed),1);
        if(!initialized)return Tick::WaitingInput;
        note("runtime_invoke","get_UIControlModeType");boxed=api_.runtime_invoke(contract_.read_static,nullptr,nullptr,&exception);
        if(exception||!boxed)return Tick::WaitingInput;
        note("object_unbox","get_UIControlModeType");std::memcpy(&observed_.current,api_.object_unbox(boxed),4);
        const auto before=completed_.load(std::memory_order_acquire);observed_.completed=before;
        if(observed_.current==contract_.touch&&before&&observed_.attempts)return Tick::Applied;
        int32_t target=contract_.touch;void* args[]={&target};++observed_.attempts;
        note("runtime_invoke","ChangeControlModeByGM");api_.runtime_invoke(contract_.change_static,nullptr,args,&exception);
        if(exception)throw std::runtime_error("PP: control switch raised a managed exception; UI event completion is unknown");
        note("runtime_invoke","get_UIControlModeType readback");boxed=api_.runtime_invoke(contract_.read_static,nullptr,nullptr,&exception);
        if(exception||!boxed)return Tick::Retry;
        note("object_unbox","get_UIControlModeType readback");std::memcpy(&observed_.current,api_.object_unbox(boxed),4);
        observed_.completed=completed_.load(std::memory_order_acquire);
        return observed_.current==target&&observed_.completed>before?Tick::Applied:Tick::Retry;
    }
};
}
