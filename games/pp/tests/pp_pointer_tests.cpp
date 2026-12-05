#include "pp_pointer.hpp"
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
}
int main(){try{contracts();hooks();std::cout<<"PASS: "<<checks<<" PP pointer ABI, independent contacts and feedback-filter checks\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
