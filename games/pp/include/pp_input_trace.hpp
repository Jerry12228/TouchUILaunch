#pragma once
#include "pp_pointer.hpp"

namespace touchui::pp {
// Read-only observations at the game's actual UI consumers, independently of
// layout Ready and of the UI module's pointer allocation policy.
struct InputTraceContract {
    void* extended{};void* pointer_id{};void* touch_id{};void* pointer_type{};
    void* device{};void* control{};void* device_id{};void* device_flags{};
    int32_t native_mask{},touch_type{},mouse_type{};
    std::array<void*,7> device_classes{};
    std::array<void*,6> entries{};
    std::array<void*,2> active_id{};
};
inline void* trace_field(const Api& a,void* owner,const char* name,int kind,void* expected=nullptr) {
    auto f=field(a,owner,name);auto t=a.field_get_type(f);
    require(!(a.field_get_flags(f)&0x10)&&a.type_get_type(t)==kind&&
        (!expected||a.class_from_type(t)==expected),"PP: input trace instance field ABI changed");return f;
}
inline int32_t trace_literal(const Api& a,void* owner,const char* name) {
    auto f=field(a,owner,name);
    require((a.field_get_flags(f)&0x50)==0x50&&a.class_from_type(a.field_get_type(f))==owner&&
        a.type_get_type(a.field_get_type(field(a,owner,"value__")))==8,"PP: input trace literal ABI changed");
    int32_t value{};a.field_static_get_value(f,&value);return value;
}
inline std::optional<InputTraceContract> resolve_input_trace(const Api& a) {
    auto input=image_named(a,"Unity.InputSystem.dll"),game=image_named(a,"Assembly-CSharp.dll");
    auto ui=image_named(a,"UnityEngine.UI.dll");if(!input||!game||!ui)return {};
    const auto find=[&](const char* name){return a.class_from_name(input,"UnityEngine.InputSystem",name);};
    auto device=find("InputDevice");
    auto control=find("InputControl");
    auto event=a.class_from_name(ui,"UnityEngine.EventSystems","PointerEventData");
    auto type=a.class_from_name(input,"UnityEngine.InputSystem.UI","UIPointerType");
    InputTraceContract c;
    c.extended=a.class_from_name(input,"UnityEngine.InputSystem.UI","ExtendedPointerEventData");
    require(device&&control&&event&&type&&c.extended,"PP: input trace classes missing");
    c.pointer_id=trace_field(a,event,"<pointerId>k__BackingField",8);
    c.touch_id=trace_field(a,c.extended,"<touchId>k__BackingField",8);
    c.pointer_type=trace_field(a,c.extended,"<pointerType>k__BackingField",0x11,type);
    c.device=trace_field(a,c.extended,"<device>k__BackingField",0x12,device);
    c.control=trace_field(a,c.extended,"<control>k__BackingField",0x12,control);
    c.device_id=trace_field(a,device,"m_DeviceId",8);
    c.device_flags=trace_field(a,device,"m_DeviceFlags",0x11);
    auto flags=a.class_from_type(a.field_get_type(c.device_flags));
    require(flags!=nullptr,"PP: input trace device flags missing");
    c.native_mask=trace_literal(a,flags,"Native");require(c.native_mask>0,"PP: invalid native device mask");
    c.touch_type=trace_literal(a,type,"Touch");c.mouse_type=trace_literal(a,type,"MouseOrPen");
    require(c.touch_type!=c.mouse_type,"PP: input trace pointer types alias");
    const char* names[]={"Touchscreen","FastTouchscreen","Mouse","FastMouse","Pen","FastPen"};
    for(size_t i=0;i<6;++i)c.device_classes[i]=find(names[i]);
    c.device_classes[6]=a.class_from_name(game,"miHoYo.HYG.Input","TouchScreenVirtualTouch");
    require(c.device_classes[0]&&c.device_classes[2]&&c.device_classes[6],"PP: input trace device classes missing");
    const char* consumers[]={"VirtualDrag","JoyStickDragProxy"};
    const char* active[]={"_curPointId","_activePointerId"};
    const char* callbacks[]={"OnPointerDown","OnDrag","OnPointerUp"};
    void* classes[]={event};int kinds[]={0x12};
    for(size_t i=0;i<2;++i) {
        auto owner=a.class_from_name(game,"miHoYo.HYG.Input",consumers[i]);
        require(owner!=nullptr,"PP: input trace consumer missing");c.active_id[i]=trace_field(a,owner,active[i],8);
        for(size_t j=0;j<3;++j) {
            auto entry=method_entry(a,method(a,owner,callbacks[j],false,1,classes,kinds));
            require(std::find(c.entries.begin(),c.entries.end(),entry)==c.entries.end(),"PP: input trace callbacks alias");
            c.entries[i*3+j]=entry;
        }
    }
    return c;
}

class InputTrace {
    using Callback=void(*)(void*,void*,const void*);
    using Logger=void(*)(const char*);
    inline static InputTrace* owner_{};
    const Api* api_{};InputTraceContract contract_{};Logger logger_{};
    std::array<Callback,6> originals_{};std::vector<void*> entries_;
    std::atomic_bool active_{};bool owns_init_{};DWORD thread_{};
    std::array<unsigned,6> reports_{};std::array<uint64_t,6> next_{};
    struct Snapshot {
        bool valid{},extended{};int32_t pointer=-1,touch=-1,type=-1,device=-1,flags{},active=-1;
        void* control{};void* device_class{};
    };
    void report(const char* text)noexcept {try {if(logger_)logger_(text);}catch(...){}}
    Snapshot read(size_t index,void* self,void* event) {
        Snapshot s;if(!self||!event||!api_->current_thread())return s;
        api_->field_get_value(self,contract_.active_id[index/3],&s.active);
        api_->field_get_value(event,contract_.pointer_id,&s.pointer);
        s.extended=api_->object_get_class(event)==contract_.extended;
        if(s.extended) {
            api_->field_get_value(event,contract_.touch_id,&s.touch);
            api_->field_get_value(event,contract_.pointer_type,&s.type);
            api_->field_get_value(event,contract_.control,&s.control);
            void* device{};api_->field_get_value(event,contract_.device,&device);
            if(device) {
                s.device_class=api_->object_get_class(device);
                api_->field_get_value(device,contract_.device_id,&s.device);
                api_->field_get_value(device,contract_.device_flags,&s.flags);
            }
        }
        s.valid=true;return s;
    }
    Snapshot read_cpp(size_t index,void* self,void* event) {
        try {return read(index,self,event);}catch(...){return {};}
    }
    Snapshot guarded(size_t index,void* self,void* event) {
        Snapshot s;
        __try {s=read_cpp(index,self,event);}
        __except(EXCEPTION_EXECUTE_HANDLER){s.valid=false;}
        if(!s.valid) {
            active_.store(false,std::memory_order_release);
            report("INPUT_SOURCE unavailable: observation failed; original input callbacks preserved");
        }
        return s;
    }
    bool due(size_t index) {
        auto& count=reports_[index];const auto now=GetTickCount64();
        if(count>=512)return false;
        if(index%3!=1||count<16||now>=next_[index]){++count;next_[index]=now+500;return true;}
        return false;
    }
    void write(size_t index,void* self,const Snapshot& before,const Snapshot& after) {
        if(!before.valid||!after.valid)return;
        const char* device="Unknown";
        const char* names[]={"Touchscreen","FastTouchscreen","Mouse","FastMouse","Pen","FastPen","GameVirtualTouch"};
        for(size_t i=0;i<contract_.device_classes.size();++i)
            if(before.device_class&&before.device_class==contract_.device_classes[i]){device=names[i];break;}
        const char* type=before.extended?(before.type==contract_.touch_type?"Touch":
            before.type==contract_.mouse_type?"MouseOrPen":"Other"):"Unavailable";
        const char* consumers[]={"VirtualDrag","JoyStickDragProxy"};const char* events[]={"down","drag","up"};
        char text[512]{};
        std::snprintf(text,sizeof(text),"INPUT_SOURCE consumer=%s event=%s self=%p extended=%d pointer_id=%d pointer_type=%s(%d) touch_id=%d device=%d device_class=%s class=%p native=%d flags=0x%X control=%p active_before=%d active_after=%d",
            consumers[index/3],events[index%3],self,before.extended,before.pointer,type,before.type,before.touch,
            before.device,device,before.device_class,before.device_class?((before.flags&contract_.native_mask)!=0):-1,
            static_cast<unsigned>(before.flags),before.control,before.active,after.active);report(text);
    }
    template<size_t Index> static void callback(void* self,void* event,const void* method) {
        auto& h=*owner_;const auto observe=h.active_.load(std::memory_order_acquire)&&
            GetCurrentThreadId()==h.thread_&&h.due(Index);
        Snapshot before;if(observe)before=h.guarded(Index,self,event);
        h.originals_[Index](self,event,method);
        if(observe&&before.valid)h.write(Index,self,before,h.guarded(Index,self,event));
    }
    void rollback() {
        deactivate();
        for(auto entry:entries_) {
            auto status=MH_DisableHook(entry);require(status==MH_OK||status==MH_ERROR_DISABLED,"PP: input trace disable failed");
            require(MH_RemoveHook(entry)==MH_OK,"PP: input trace removal failed");
        }
        entries_.clear();owner_=nullptr;
        if(owns_init_){require(MH_Uninitialize()==MH_OK,"PP: input trace MinHook cleanup failed");owns_init_=false;}
    }
public:
    void deactivate()noexcept {active_.store(false,std::memory_order_release);}
    void install(const Api& a,const InputTraceContract& c,Logger logger) {
        require(!owner_&&entries_.empty()&&logger,"PP: invalid input trace ownership/logger");
        api_=&a;contract_=c;logger_=logger;thread_=GetCurrentThreadId();
        auto status=MH_Initialize();require(status==MH_OK||status==MH_ERROR_ALREADY_INITIALIZED,"PP: input trace MinHook initialization failed");
        owns_init_=status==MH_OK;
        const std::array<Callback,6> callbacks={callback<0>,callback<1>,callback<2>,callback<3>,callback<4>,callback<5>};
        try {
            for(size_t i=0;i<c.entries.size();++i) {
                require(MH_CreateHook(c.entries[i],reinterpret_cast<void*>(callbacks[i]),reinterpret_cast<void**>(&originals_[i]))==MH_OK,"PP: input trace hook creation failed");
                entries_.push_back(c.entries[i]);
            }
            owner_=this;
            for(auto entry:entries_)require(MH_QueueEnableHook(entry)==MH_OK,"PP: input trace hook queue failed");
            require(MH_ApplyQueued()==MH_OK,"PP: input trace hook enable failed");active_.store(true,std::memory_order_release);
            report("INPUT_SOURCE enabled: read-only consumer tracing; Native is Unity device provenance, not proof of local hardware");
        }catch(...){rollback();throw;}
    }
    void remove_fixture(){rollback();}
};
}
