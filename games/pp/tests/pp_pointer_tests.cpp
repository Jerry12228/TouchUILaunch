#include "pp_pointer.hpp"
#include "pp_input_trace.hpp"
#include <iostream>
#include <unordered_map>

namespace {
using namespace touchui::pp;
unsigned checks{};
void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
template<class F> void rejects(F f,const char* text){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}check(rejected,text);}
struct Class;
struct Type {int kind;Class* klass{};bool byref{};};
struct Field {const char* name;Type* type;int flags{};int literal{};};
struct Method {void* invoker{};void* entry{};const char* name;Type* returns;std::vector<Type*> args;uint32_t flags{};};
struct Class {std::vector<Field*> fields;std::vector<Method*> methods;};
struct Device {Class* klass;int id;};
struct Control {Device* device;int contact;};
struct Module {int policy=1;std::unordered_map<int,int> records;int next=1;};
struct Fixture;Fixture* current{};
__declspec(noinline) void process_original(void*,const void*);
__declspec(noinline) int32_t route_original(void*,void*,bool,const void*);
struct Fixture {
    Class module,behavior,control,device,virtual_touch,physical_touch;
    Type i4{8},nothing{1},boolean{2},behavior_type{0x11,&behavior},control_type{0x12,&control},device_type{0x12,&device};
    Field policy{"m_PointerBehavior",&behavior_type},device_field{"m_Device",&device_type},id{"m_DeviceId",&i4},
        independent{"AllPointersAsIs",&behavior_type,0x50,7},underlying{"value__",&i4};
    Method process{nullptr,reinterpret_cast<void*>(&process_original),"Process",&nothing,{}},
        route{nullptr,reinterpret_cast<void*>(&route_original),"GetPointerStateIndexFor",&i4,{&control_type,&boolean}};
    bool registered=true,attached=true,reject_write{};unsigned reads{},writes{},routes{},processes{},reports{};
    void* last_self{};void* last_control{};bool last_create{};const void* last_method{};
    Fixture() {
        current=this;module.fields={&policy};module.methods={&process,&route};behavior.fields={&independent,&underlying};
        control.fields={&device_field};device.fields={&id};
    }
    static void report(const char*){++current->reports;}
    Api api() {
        Api a;a.module=GetModuleHandleW(nullptr);
        a.domain_get=[]()->void*{return current;};
        a.domain_get_assemblies=[](void*,size_t* size)->const void**{static const void* images[2];images[0]=&current->module;images[1]=&current->virtual_touch;*size=current->registered?2:0;return images;};
        a.assembly_get_image=[](const void* image)->void*{return const_cast<void*>(image);};
        a.image_get_name=[](void* image){return image==&current->module?"Unity.InputSystem.dll":"Assembly-CSharp.dll";};
        a.class_from_name=[](void*,const char*,const char* name)->void* {
            if(equal(name,"InputSystemUIInputModule"))return &current->module;
            if(equal(name,"UIPointerBehavior"))return &current->behavior;
            if(equal(name,"InputControl"))return &current->control;
            if(equal(name,"InputDevice"))return &current->device;
            if(equal(name,"TouchScreenVirtualTouch"))return &current->virtual_touch;
            if(equal(name,"Touchscreen"))return &current->physical_touch;return nullptr;
        };
        a.class_get_fields=[](void* klass,void** it)->void*{auto& v=static_cast<Class*>(klass)->fields;auto i=reinterpret_cast<size_t>(*it);if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];};
        a.class_get_methods=[](void* klass,void** it)->const void*{auto& v=static_cast<Class*>(klass)->methods;auto i=reinterpret_cast<size_t>(*it);if(i>=v.size())return nullptr;*it=reinterpret_cast<void*>(i+1);return v[i];};
        a.field_get_name=[](void* f){return static_cast<Field*>(f)->name;};
        a.field_get_type=[](void* f)->const void*{return static_cast<Field*>(f)->type;};
        a.field_get_flags=[](void* f){return static_cast<Field*>(f)->flags;};
        a.class_from_type=[](const void* t)->void*{return static_cast<const Type*>(t)->klass;};
        a.type_get_type=[](const void* t){return static_cast<const Type*>(t)->kind;};
        a.type_is_byref=[](const void* t){return static_cast<const Type*>(t)->byref;};
        a.method_get_name=[](const void* m){return static_cast<const Method*>(m)->name;};
        a.method_get_flags=[](const void* m,uint32_t*){return static_cast<const Method*>(m)->flags;};
        a.method_is_generic=[](const void*){return false;};
        a.method_get_param_count=[](const void* m){return static_cast<uint32_t>(static_cast<const Method*>(m)->args.size());};
        a.method_get_param=[](const void* m,uint32_t i)->const void*{return static_cast<const Method*>(m)->args.at(i);};
        a.method_get_return_type=[](const void* m)->const void*{return static_cast<const Method*>(m)->returns;};
        a.field_static_get_value=[](void* f,void* out){*static_cast<int*>(out)=static_cast<Field*>(f)->literal;};
        a.thread_current=[]()->void*{return current->attached?current:nullptr;};
        a.object_get_class=[](void* d)->void*{return static_cast<Device*>(d)->klass;};
        a.field_get_value=[](void* self,void* f,void* out){
            ++current->reads;
            if(f==&current->policy)*static_cast<int*>(out)=static_cast<Module*>(self)->policy;
            else if(f==&current->device_field)*static_cast<Device**>(out)=static_cast<Control*>(self)->device;
            else if(f==&current->id)*static_cast<int*>(out)=static_cast<Device*>(self)->id;
            else throw std::runtime_error("unexpected pointer field");
        };
        a.field_set_value=[](void* self,void* f,void* value){++current->writes;check(f==&current->policy,"only pointer behavior may be written");if(!current->reject_write)static_cast<Module*>(self)->policy=*static_cast<int*>(value);};
        return a;
    }
};
__declspec(noinline) void process_original(void* self,const void* method) {
    ++current->processes;current->last_self=self;current->last_method=method;
}
__declspec(noinline) int32_t route_original(void* self,void* pointer,bool create,const void* method) {
    ++current->routes;current->last_self=self;current->last_control=pointer;current->last_create=create;current->last_method=method;
    if(!pointer)return -1;auto& m=*static_cast<Module*>(self);const auto& c=*static_cast<Control*>(pointer);
    const auto key=m.policy==current->independent.literal?c.device->id*100+c.contact:0;
    if(auto it=m.records.find(key);it!=m.records.end())return it->second;
    if(!create)return -1;return m.records[key]=m.next++;
}
void contracts() {
    Fixture f;auto a=f.api();f.registered=false;check(!resolve_pointers(a),"pending InputSystem images");f.registered=true;
    auto c=*resolve_pointers(a);check(c.independent==7&&c.virtual_touch==&f.virtual_touch,"metadata-derived policy and virtual device identity");
    f.policy.flags=0x10;rejects([&]{resolve_pointers(a);},"reject static pointer behavior");f.policy.flags=0;
    f.device_field.type=&f.i4;rejects([&]{resolve_pointers(a);},"reject wrong device field type");f.device_field.type=&f.device_type;
    f.independent.flags=0;rejects([&]{resolve_pointers(a);},"reject nonliteral pointer policy");f.independent.flags=0x50;
    f.route.flags=0x10;rejects([&]{resolve_pointers(a);},"reject static route ABI");f.route.flags=0;
    f.control_type.byref=true;rejects([&]{resolve_pointers(a);},"reject byref control argument");f.control_type.byref=false;
    f.module.methods.push_back(&f.route);rejects([&]{resolve_pointers(a);},"reject ambiguous routing overload");f.module.methods.pop_back();
    a.field_set_value=nullptr;rejects([&]{resolve_pointers(a);},"pointer capability requires explicit field write API");
}
void hooks() {
    Fixture f;auto a=f.api();const auto c=*resolve_pointers(a);PointerHooks h;h.install(a,c,Fixture::report);
    PointerHooks duplicate;rejects([&]{duplicate.install(a,c);},"duplicate cannot replace live pointer owner");
    Module first,second;Device physical{&f.physical_touch,11},synthetic{&f.virtual_touch,22},mouse{&f.device,33};
    Control left{&physical,1},right{&physical,2},virtual_input{&synthetic,1},mouse_input{&mouse,0};
    const void* method=&f.route;
    const auto li=route_original(&first,&left,true,method),ri=route_original(&first,&right,true,method);
    check(li!=ri&&first.records.size()==2&&first.policy==7,"held joystick and camera contacts keep independent records");
    check(route_original(&first,&left,false,method)==li&&route_original(&first,&right,false,method)==ri,"interleaved updates preserve finger ownership");
    const auto before=f.routes;
    check(route_original(&first,&virtual_input,true,method)==-1&&f.routes==before,"virtual gameplay touchscreen cannot feed back into UI drag creation");
    check(virtual_input.device==&synthetic&&synthetic.id==22,"virtual gameplay device itself is unchanged");
    virtual_input.device=&physical;
    check(route_original(&first,&virtual_input,true,method)>0,"source identity is read fresh on every route");virtual_input.device=&synthetic;
    check(route_original(&first,&mouse_input,true,method)>0&&f.last_control==&mouse_input&&f.last_create&&f.last_method==method&&f.last_self==&first,"real mouse and all original arguments remain supported");
    process_original(&second,&f.process);check(f.processes==1&&second.policy==7,"policy applies independently per UI module");
    auto writes=f.writes;process_original(&second,&f.process);check(writes==f.writes,"no redundant field writes");
    second.policy=1;f.attached=false;auto reads=f.reads;
    route_original(&second,&virtual_input,true,method);check(f.reads==reads&&second.policy==1,"unattached callback forwards original and retains device input");f.attached=true;
    f.reject_write=true;const auto forwarded=f.routes;route_original(&second,&virtual_input,true,method);
    check(!h.active()&&f.routes==forwarded+1&&second.policy==1,"failed readback disables policy/filter and forwards original call");
    f.reject_write=false;h.remove_fixture();
    Module plain;check(route_original(&plain,&left,true,method)==route_original(&plain,&right,true,method),"quiescent cleanup restores original unification");
    check(f.reports>0,"opt-in source and policy diagnostics exercised");
    check(MH_Initialize()==MH_OK,"external pointer hook owner initializes");void* original{};
    check(MH_CreateHook(c.route,reinterpret_cast<void*>(&process_original),&original)==MH_OK,"external route hook fixture");
    PointerHooks conflict;rejects([&]{conflict.install(a,c);},"partial pointer install rolls back on conflict");
    check(MH_RemoveHook(c.route)==MH_OK,"rollback preserves external route hook and MinHook state");
    check(MH_CreateHook(c.process,reinterpret_cast<void*>(&route_original),&original)==MH_OK,"rollback removed its owned Process hook");
    check(MH_RemoveHook(c.process)==MH_OK&&MH_Uninitialize()==MH_OK,"external fixture cleans its own hooks");
}
struct TraceDevice {void* klass;int32_t id,flags;};
struct TraceEvent {void* klass;int32_t pointer,touch,type;TraceDevice* device;void* control;};
struct TraceConsumer {int32_t active=-1;unsigned calls{},moves{},marker{};void* event{};const void* method{};};
bool trace_read_failure{},trace_logger_failure{};
std::vector<std::string> trace_lines;
template<size_t Index> __declspec(noinline) void trace_original(void* object,void* data,const void* method) {
    auto& self=*static_cast<TraceConsumer*>(object);auto& event=*static_cast<TraceEvent*>(data);
    ++self.calls;self.marker+=static_cast<unsigned>(Index+1);self.event=data;self.method=method;
    if constexpr(Index%3==0) {if(self.active==-1)self.active=event.pointer;}
    if constexpr(Index%3==1) {if(self.active==event.pointer)++self.moves;}
    if constexpr(Index%3==2) {if(self.active==event.pointer)self.active=-1;}
}
void trace_report(const char* text) {if(trace_logger_failure)throw std::runtime_error("fixture logger");trace_lines.emplace_back(text);}
void input_trace() {
    InputTraceContract c;unsigned char classes[8]{};
    c.extended=&classes[0];for(size_t i=0;i<7;++i)c.device_classes[i]=&classes[i+1];
    c.active_id={reinterpret_cast<void*>(1),reinterpret_cast<void*>(1)};
    c.pointer_id=reinterpret_cast<void*>(2);c.touch_id=reinterpret_cast<void*>(3);
    c.pointer_type=reinterpret_cast<void*>(4);c.device=reinterpret_cast<void*>(5);
    c.control=reinterpret_cast<void*>(6);c.device_id=reinterpret_cast<void*>(7);c.device_flags=reinterpret_cast<void*>(8);
    c.native_mask=0x40;c.touch_type=9;c.mouse_type=8;
    const std::array<void(*)(void*,void*,const void*),6> originals={trace_original<0>,trace_original<1>,trace_original<2>,trace_original<3>,trace_original<4>,trace_original<5>};
    for(size_t i=0;i<6;++i)c.entries[i]=reinterpret_cast<void*>(originals[i]);
    Api a;a.thread_current=[]()->void*{return &trace_lines;};
    a.object_get_class=[](void* o)->void*{return *static_cast<void**>(o);};
    a.field_get_value=[](void* self,void* field,void* out) {
        if(trace_read_failure)throw std::runtime_error("fixture field read");
        switch(reinterpret_cast<size_t>(field)) {
        case 1:*static_cast<int32_t*>(out)=static_cast<TraceConsumer*>(self)->active;break;
        case 2:*static_cast<int32_t*>(out)=static_cast<TraceEvent*>(self)->pointer;break;
        case 3:*static_cast<int32_t*>(out)=static_cast<TraceEvent*>(self)->touch;break;
        case 4:*static_cast<int32_t*>(out)=static_cast<TraceEvent*>(self)->type;break;
        case 5:*static_cast<void**>(out)=static_cast<TraceEvent*>(self)->device;break;
        case 6:*static_cast<void**>(out)=static_cast<TraceEvent*>(self)->control;break;
        case 7:*static_cast<int32_t*>(out)=static_cast<TraceDevice*>(self)->id;break;
        case 8:*static_cast<int32_t*>(out)=static_cast<TraceDevice*>(self)->flags;break;
        default:throw std::runtime_error("unexpected trace field");
        }
    };
    a.field_set_value=[](void*,void*,void*){throw std::runtime_error("trace attempted field write");};
    InputTrace h;h.install(a,c,trace_report);InputTrace duplicate;
    rejects([&]{duplicate.install(a,c,trace_report);},"trace ownership rejects duplicate");
    TraceDevice fast_touch{c.device_classes[1],71,0x40},fast_mouse{c.device_classes[3],72,0x40};
    TraceEvent touch{c.extended,1001,1,9,&fast_touch,&classes[0]},second{c.extended,1002,2,9,&fast_touch,&classes[1]};
    TraceConsumer camera,joystick;const void* method=&c;
    originals[0](&camera,&touch,method);originals[3](&joystick,&second,method);
    originals[1](&camera,&touch,method);originals[4](&joystick,&second,method);
    check(camera.active==1001&&joystick.active==1002&&camera.moves==1&&joystick.moves==1,"trace preserves two independent accepted consumers");
    check(camera.calls==2&&camera.marker==3&&joystick.calls==2&&joystick.marker==9,"trace forwards each original exactly once");
    check(camera.event==&touch&&camera.method==method,"trace forwards event and MethodInfo unchanged");
    check(std::any_of(trace_lines.begin(),trace_lines.end(),[](const auto& s){return s.find("device_class=FastTouchscreen")!=s.npos&&s.find("pointer_type=Touch(9)")!=s.npos&&s.find("active_before=-1 active_after=1001")!=s.npos;}),"trace observes FastTouchscreen, Touch enum and actual ownership");
    check(std::any_of(trace_lines.begin(),trace_lines.end(),[](const auto& s){return s.find("consumer=JoyStickDragProxy")!=s.npos&&s.find("pointer_id=1002")!=s.npos&&s.find("touch_id=2")!=s.npos;}),"trace distinguishes the second contact at joystick consumption");
    originals[2](&camera,&touch,method);originals[5](&joystick,&second,method);
    TraceEvent mouse{c.extended,72,0,8,&fast_mouse,nullptr};originals[0](&camera,&mouse,method);
    check(std::any_of(trace_lines.begin(),trace_lines.end(),[](const auto& s){return s.find("device_class=FastMouse")!=s.npos&&s.find("pointer_type=MouseOrPen(8)")!=s.npos;}),"trace distinguishes native mouse from touch");
    trace_logger_failure=true;originals[1](&camera,&mouse,method);trace_logger_failure=false;
    check(camera.moves==2,"logger failure preserves original callback");
    TraceDevice synthetic{c.device_classes[6],73,0};TraceEvent virtual_event{c.extended,1003,3,9,&synthetic,nullptr};
    originals[3](&joystick,&virtual_event,method);originals[5](&joystick,&virtual_event,method);
    check(std::any_of(trace_lines.begin(),trace_lines.end(),[](const auto& s){return s.find("device_class=GameVirtualTouch")!=s.npos&&s.find("native=0")!=s.npos;}),"game virtual touch is not reported as native device input");
    TraceEvent plain{&classes[7],74,0,0,nullptr,nullptr};originals[3](&joystick,&plain,method);originals[5](&joystick,&plain,method);
    check(std::any_of(trace_lines.begin(),trace_lines.end(),[](const auto& s){return s.find("extended=0")!=s.npos&&s.find("pointer_type=Unavailable(-1)")!=s.npos&&s.find("native=-1")!=s.npos;}),"unknown event provenance stays unknown instead of being labeled mouse or touch");
    trace_read_failure=true;originals[2](&camera,&mouse,method);trace_read_failure=false;
    check(camera.active==-1,"observation failure preserves original release");
    auto lines=trace_lines.size();originals[0](&camera,&touch,method);
    check(trace_lines.size()==lines&&camera.active==1001,"failed observation disables only tracing");h.remove_fixture();
    check(MH_Initialize()==MH_OK,"external trace conflict owner initializes");void* original{};
    check(MH_CreateHook(c.entries[1],reinterpret_cast<void*>(originals[4]),&original)==MH_OK,"external trace conflict installs");
    InputTrace conflict;rejects([&]{conflict.install(a,c,trace_report);},"partial trace install rolls back on conflict");
    check(MH_RemoveHook(c.entries[1])==MH_OK,"trace rollback preserves external hook");
    check(MH_CreateHook(c.entries[0],reinterpret_cast<void*>(originals[4]),&original)==MH_OK,"trace rollback removed its owned earlier hook");
    check(MH_RemoveHook(c.entries[0])==MH_OK&&MH_Uninitialize()==MH_OK,"trace conflict fixture cleans up");
}
}
int main(){try{contracts();hooks();input_trace();std::cout<<"PASS: "<<checks<<" PP pointer ABI, independent contacts, feedback-filter and consumer-source trace checks\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
