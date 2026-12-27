#include "ak_hooks.hpp"
#include "ak_launch.hpp"
#include "game.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <vector>

namespace {
using namespace touchui::ak;
unsigned checks{};
void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
template<class F>void rejects(F f,const char* text){bool rejected{};try{f();}catch(const std::exception&){rejected=true;}check(rejected,text);}
volatile int native_count=3;
volatile int current_frame=1;
std::atomic_int preserved_calls{};
__declspec(noinline) bool native_mode(const void*) {return native_count>0;}
using Mode=bool(*)(const void*);
Mode volatile mode_call=native_mode;
__declspec(noinline) bool preserved_caller() {
    const auto value=mode_call(nullptr);preserved_calls.fetch_add(1);return value;
}
__declspec(noinline) int count_call(){return native_count;}
__declspec(noinline) bool support_call(){return native_count<0;}
__declspec(noinline) void touch_call(int index,touch::UnityTouch* output) {
    *output={};output->finger_id=100+index;output->phase=touch::Moved;
}
int frame_call(){return current_frame;}
int width_call(){return 1000;}
int height_call(){return 500;}
struct Method {void* entry;const char* name;};
Method mode{reinterpret_cast<void*>(native_mode),"IsPCMode"};
Method duplicate=mode;
Method preserved[]={
    {reinterpret_cast<void*>(preserved_caller),"CheckIfUseBestHttp"},
    {reinterpret_cast<void*>(preserved_caller),"_UsePCFullResourceMode"},
    {reinterpret_cast<void*>(preserved_caller),"GetCurrentPlatform"},
    {reinterpret_cast<void*>(preserved_caller),"_ApplyEntity"},
    {reinterpret_cast<void*>(preserved_caller),"OnApplicationFocus"},
    {reinterpret_cast<void*>(preserved_caller),"_PCKeySettingTracks"},
    {reinterpret_cast<void*>(preserved_caller),"IsGyroSupported"},
    {reinterpret_cast<void*>(preserved_caller),"_EnableAutoUpdate"},
    {reinterpret_cast<void*>(preserved_caller),"IsSupported"},
    {reinterpret_cast<void*>(preserved_caller),"Init"},
    {reinterpret_cast<void*>(preserved_caller),"MoveNext"},
};
struct Class {const char* name;std::vector<Method*> methods;};
Class device{"DeviceInfoUtil",{&mode}},other{"Other"},network{"Networker",{&preserved[0]}},touch_class{"Touch"};
Class retry{"PostRetryContext",{&preserved[9]}},post{"<_PostImpl>d__987",{&preserved[10]}},proper{"<_PostWithProperNetworkUtil>d__876",{&preserved[10]}};
const void* images[]={"Torappu.Common.dll","Assembly-CSharp.dll","UnityEngine.InputLegacyModule.dll"};
bool pending{},missing_device{},bad_mode_args{},bad_touch{},bad_field{};
size_t finger=16,position=20,raw=28,delta=36,time_delta=44,tap=48,phase_field=52,type_field=56;
Api fixture_api() {
    Api a;a.module=GetModuleHandleW(nullptr);
    a.domain_get=[]()->void*{return pending?nullptr:reinterpret_cast<void*>(1);};
    a.domain_get_assemblies=[](void*,size_t* count)->const void**{*count=3;return images;};
    a.assembly_get_image=[](const void* image)->void*{return const_cast<void*>(image);};
    a.image_get_name=[](void* image){return static_cast<const char*>(image);};
    a.class_from_name=[](void*,const char*,const char* name)->void*{
        if(equal(name,"DeviceInfoUtil"))return missing_device?nullptr:&device;
        if(equal(name,"Networker"))return &network;
        if(equal(name,"Touch"))return &touch_class;
        return &other;
    };
    a.class_get_name=[](void* c){return static_cast<Class*>(c)->name;};
    a.class_get_nested_types=[](void*,void** it)->void*{
        const auto index=reinterpret_cast<uintptr_t>(*it);*it=reinterpret_cast<void*>(index+1);
        void* nested[]={&retry,&post,&proper};return index<3?nested[index]:nullptr;
    };
    a.class_get_methods=[](void* klass,void** it)->const void*{
        const auto index=reinterpret_cast<uintptr_t>(*it);*it=reinterpret_cast<void*>(index+1);
        const auto& methods=static_cast<Class*>(klass)->methods;return index<methods.size()?methods[index]:nullptr;
    };
    a.method_get_name=[](const void* m){return static_cast<const Method*>(m)->name;};
    a.method_get_param_count=[](const void* m)->uint32_t{return m==&mode&&bad_mode_args?1:0;};
    a.method_get_return_type=[](const void*)->const void*{return reinterpret_cast<void*>(2);};
    a.method_is_instance=[](const void*){return false;};a.method_is_generic=a.method_is_instance;
    a.type_get_type=[](const void*){return 2;};
    a.class_value_size=[](void*,uint32_t* align)->int32_t{*align=4;return bad_touch?72:68;};
    a.class_get_field_from_name=[](void*,const char* name)->void*{
        if(equal(name,"m_FingerId"))return &finger;if(equal(name,"m_Position"))return &position;
        if(equal(name,"m_RawPosition"))return &raw;if(equal(name,"m_PositionDelta"))return &delta;
        if(equal(name,"m_TimeDelta"))return &time_delta;if(equal(name,"m_TapCount"))return &tap;
        if(equal(name,"m_Phase"))return bad_field?&type_field:&phase_field;
        if(equal(name,"m_Type"))return &type_field;return nullptr;
    };
    a.field_get_offset=[](void* field){return *static_cast<size_t*>(field);};
    a.resolve_icall=[](const char* name)->void*{
        if(std::strstr(name,"touchCount"))return reinterpret_cast<void*>(count_call);
        if(std::strstr(name,"GetTouch_Injected"))return reinterpret_cast<void*>(touch_call);
        if(std::strstr(name,"touchSupported"))return reinterpret_cast<void*>(support_call);
        if(std::strstr(name,"frameCount"))return reinterpret_cast<void*>(frame_call);
        if(std::strstr(name,"get_width"))return reinterpret_cast<void*>(width_call);
        if(std::strstr(name,"get_height"))return reinterpret_cast<void*>(height_call);return nullptr;
    };
    return a;
}
void input_tests() {
    Input input;bool bridge{};
    check(input.snapshot(1,1000,500,100,bridge).count==0&&!bridge,"no contacts preserve native input");
    check(input.record(1,7,{.2f,.3f},true,false,false,110),"first touch accepted");
    check(!input.record(2,7,{.2f,.3f},true,false,false,110),"parallel WM_POINTER echo rejected");
    auto s=input.snapshot(2,1000,500,120,bridge);
    check(bridge&&s.count==1&&s.touches[0].phase==touch::Began&&s.touches[0].position.x==200&&s.touches[0].position.y==350,"touch coordinate/phase conversion");
    input.record(1,7,{.4f,.4f},false,false,false,125);
    check(input.snapshot(2,1000,500,130,bridge).touches[0].position.x==200,"one stable snapshot per Unity frame");
    input.record(1,8,{.8f,.7f},true,false,false,130);
    s=input.snapshot(3,1000,500,140,bridge);
    check(s.count==2&&s.touches[0].finger_id!=s.touches[1].finger_id&&s.touches[0].phase==touch::Moved,"two independent contacts support pinch");
    check(input.suppress_promoted_mouse(0xff515780,140),"touch-promoted mouse suppressed");
    check(!input.suppress_promoted_mouse(0,140)&&!input.suppress_promoted_mouse(0xff515700,140),"real mouse and pen preserved");
    input.cancel();s=input.snapshot(4,1000,500,150,bridge);
    check(s.count==2&&s.touches[0].phase==touch::Canceled&&s.touches[1].phase==touch::Canceled,"focus loss cancels all contacts");
    input.snapshot(5,1000,500,160,bridge);check(bridge,"empty tail does not mix native indices");
    input.snapshot(6,1000,500,170,bridge);input.snapshot(7,1000,500,180,bridge);
    check(!bridge,"native fallback restored after terminal/tail frames");
    check(input.record(2,1,{.5f,.5f},true,false,false,500),"source can switch after completed gesture");
    input.record(2,1,{.5f,.5f},false,true,false,501);
    s=input.snapshot(8,1000,500,510,bridge);check(s.touches[0].phase==touch::Began,"sub-frame quick tap begins");
    s=input.snapshot(9,1000,500,520,bridge);check(s.touches[0].phase==touch::Ended,"sub-frame quick tap ends next frame");
}
void contract_and_hook_tests() {
    for(auto& m:preserved)other.methods.push_back(&m);
    auto api=fixture_api();pending=true;check(!resolve(api),"pending metadata is not a failure");pending=false;
    missing_device=true;rejects([&]{resolve(api);},"missing DeviceInfo rejected");missing_device=false;
    bad_mode_args=true;rejects([&]{resolve(api);},"wrong IsPCMode ABI rejected");bad_mode_args=false;
    device.methods.push_back(&duplicate);rejects([&]{resolve(api);},"ambiguous IsPCMode rejected");device.methods.pop_back();
    bad_touch=true;rejects([&]{resolve(api);},"wrong native touch size rejected");bad_touch=false;
    bad_field=true;rejects([&]{resolve(api);},"wrong native touch layout rejected");bad_field=false;
    const auto c=resolve(api);check(c&&c->preserved.size()==12,"metadata contract resolves relocated preserved callers");
    other.methods.erase(std::remove_if(other.methods.begin(),other.methods.end(),[](Method* m){
        return equal(m->name,"IsGyroSupported")||equal(m->name,"_EnableAutoUpdate");
    }),other.methods.end());
    const auto without_gyro=resolve(api);
    check(without_gyro&&without_gyro->preserved.size()==10,"missing CameraGyroController PC methods are optional");
    other.methods.push_back(&preserved[6]);other.methods.push_back(&preserved[7]);
    std::vector<uint8_t> image(sizeof(is_pc_mode_bytes)+8,0xCC);
    std::memcpy(image.data()+4,is_pc_mode_bytes,sizeof(is_pc_mode_bytes));
    auto hits=scan_is_pc_mode_buffer(image.data(),image.size());
    check(hits.size()==1&&hits[0]==image.data()+4,"unique IsPCMode signature accepted");
    image[4+6]=0x11;image[4+7]=0x22;image[4+16]=0x33;image[4+21]=0x44;
    hits=scan_is_pc_mode_buffer(image.data(),image.size());
    check(hits.size()==1,"masked IsPCMode displacements still match");
    const auto first_size=image.size();
    image.resize(first_size+sizeof(is_pc_mode_bytes),0xCC);
    std::memcpy(image.data()+first_size,is_pc_mode_bytes,sizeof(is_pc_mode_bytes));
    hits=scan_is_pc_mode_buffer(image.data(),image.size());
    check(hits.size()==2,"duplicate IsPCMode signatures remain visible to the caller");
    Hooks hooks;hooks.install(*c);
    check(!mode_call(nullptr),"actual IsPCMode detour selects mobile");
    check(preserved_caller(),"actual native preserved caller retains original PC result");
    using Count=int(*)();using Touch=void(*)(int,touch::UnityTouch*);using Supported=bool(*)();
    Count volatile count=count_call;Touch volatile touch=touch_call;Supported volatile supported=support_call;
    check(count()==3&&supported(),"native count retained and touch support enabled");
    touch::UnityTouch point{};touch(1,&point);check(point.finger_id==101,"native GetTouch fallback forwards exact index");
    hooks.input().record(1,9,{.25f,.75f},true,false,false,GetTickCount64());current_frame=2;
    check(count()==1,"actual count hook uses bridge source");touch(0,&point);
    check(point.phase==touch::Began&&point.position.x==250&&point.position.y==125,"actual injected-touch ABI and frame agree with count");
    touch(4,&point);check(point.finger_id==-1&&point.phase==touch::Canceled,"invalid bridge index never falls into native array");
    const auto stats=hooks.statistics();
    check(stats.mode>=2&&stats.preserved>=1&&stats.count>=2&&stats.touch>=3&&stats.bridge_reads>=1,"diagnostics observe actual hook calls and source selection");
    hooks.deactivate();check(mode_call(nullptr)&&count()==3&&!supported(),"deactivation restores exact native fallback");
    hooks.remove_fixture();check(mode_call(nullptr),"quiescent fixture restores original entry");
}
}
int main() {
    try {
        input_tests();contract_and_hook_tests();
        check(game::parse(L"--AK")==game::Kind::AK&&game::accepts(game::Kind::AK,L"Arknights.exe"),"explicit AK executable identity");
        rejects([]{game::validate(game::Kind::AK,L"Arknights.exe",false,false);},"AK requires explicit installation path");
        Handle ready(CreateEventW(nullptr,TRUE,FALSE,nullptr)),failed(CreateEventW(nullptr,TRUE,TRUE,nullptr));
        rejects([&]{wait_ready(GetCurrentProcess(),ready,failed,1);},"initialization failure does not report ready");
        std::cout<<"PASS: "<<checks<<" Arknights metadata, UI, hooks, and input checks\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
