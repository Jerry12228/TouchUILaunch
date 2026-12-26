#pragma once
#include "nte_nitsa_hud.hpp"
#include "nte_fixture.hpp"

namespace nitsa_hud_tests {
using namespace touchui::nte;
inline unsigned checks{};inline bool cloud_value{},mobile_value{true};
inline bool cloud_original(){SetLastError(6789);return cloud_value;}
inline bool mobile_original(){return mobile_value;}
inline uintptr_t ability_original(void* self){return static_cast<uint8_t*>(self)[0x18]?1:0;}
inline void show_original(void*,void* panel,bool show){*static_cast<uint8_t*>(panel)=show?1:0;}
inline void check(bool value,const char* message){++checks;require(value,message);}
struct Fixture:nte_fixture::Fixture {
    static constexpr uintptr_t cloud=0x3b00,update=0x4100,table=0x7800,panel_offset=0x100;
    uintptr_t cloud_call{};std::array<uintptr_t,8> branches{};
    Fixture() {
        text(0x5400,"IsCloudGame");pair(0x6010,0x5400,0x3a00);
        text(0x5420,"OnInputDeviceChanged");pair(0x6440,0x5420,0x3c00);
        wide(0x5480,L"HTUI_SkillController");wide(0x5500,L"NitsaLogicObj");text(0x5580,"GSkillPanel");
        emit(0x3a00,{0x48,0x83,0xec,0x28,0xe8,0,0,0,0,0x48,0x83,0xc4,0x28,0xc3});rel(0x3a05,0x3a09,cloud);
        emit(0x3c00,{0xc3});lazy(0x3600,0x9180);
        emit(0x360c,{0x48,0x8d,0x15,0,0,0,0,0x48,0x8d,0x05,0,0,0,0,0x49,0x89,0x43,0xd0,0xc3});
        rel(0x360f,0x3613,0x5480);rel(0x3616,0x361a,0x3700);
        emit(0x3700,{0x48,0x8b,0x09,0x48,0x85,0xc9,0x75,0,0xc3});put<int8_t>(0x3707,0x18);
        emit(0x3720,{0x48,0x8d,0x05,0,0,0,0,0x48,0x89,0x01,0xc3});rel(0x3723,0x3727,table);
        emit(0x3800,{0xe8,0,0,0,0,0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x3801,0x3805,0x3600);rel(0x3808,0x380c,0x6440);
        lazy(0x3e00,0x9200);emit(0x3e0c,{0x48,0x8d,0x15,0,0,0,0,0xc3});rel(0x3e0f,0x3e13,0x5500);
        put<uintptr_t>(0x9200,base+0xa400);put<int32_t>(0xa438,0);
        put<uintptr_t>(0xa510,base+0xa600);put<uintptr_t>(0xa630,base+0xa700);put<int32_t>(0xa638,0);
        put<uintptr_t>(0xa700,base+0xa430);
        put<uintptr_t>(0x6600,base+0x5580);put<uint16_t>(0x6630,1);put<uint32_t>(0x6632,panel_offset);put<uintptr_t>(0x6638,base+0x3e00);
        const auto jump=[&](uintptr_t at,uintptr_t target){emit(at,{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0});put<uintptr_t>(at+2,target);};
        jump(cloud,reinterpret_cast<uintptr_t>(&cloud_original));jump(predicate,reinterpret_cast<uintptr_t>(&mobile_original));
        jump(0x3f00,reinterpret_cast<uintptr_t>(&ability_original));jump(0x3d00,reinterpret_cast<uintptr_t>(&show_original));
        put<uintptr_t>(table+0x550,base+0x3d00);put<uintptr_t>(table+0x878,base+update);make_update(update);
        for(const auto [begin,end]:std::array<std::pair<uintptr_t,uintptr_t>,9>{{{0x3600,0x361f},{0x3700,0x3709},{0x3720,0x372b},
            {0x3800,0x380d},{0x3a00,0x3a0e},{cloud,cloud+12},{0x3c00,0x3c01},{0x3e00,0x3e14},{0x3f00,0x3f0c}}})
            functions.emplace_back(static_cast<uint32_t>(begin),static_cast<uint32_t>(end));
        finish();
    }
    void make_update(uintptr_t start) {
        uintptr_t at=start;std::vector<std::pair<uintptr_t,unsigned>> patches;
        const auto op=[&](std::initializer_list<uint8_t> encoded){emit(at,encoded);at+=encoded.size();};
        const auto call=[&](uintptr_t target){op({0xe8,0,0,0,0});rel(at-4,at,target);};
        const auto branch=[&](uint8_t opcode,unsigned destination){op({0x0f,opcode,0,0,0,0});patches.emplace_back(at-4,destination);};
        op({0x53,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9});
        op({0xba,0x23,0,0,0,0x48,0x8b,0xcb});call(0x3f00);op({0x48,0x8b,0xcb,0x48,0x8b,0xf0});
        op({0x48,0x8b,0x7b,8,0x48,0x85,0xff});branch(0x84,0);
        call(0x3e00);op({0x48,0x8b,0x57,0x10,0x4c,0x8d,0x40,0x30,0x48,0x63,0x40,0x38,0x3b,0x42,0x38});
        branch(0x8f,0);op({0x48,0x8b,0xc8,0x48,0x8b,0x42,0x30,0x4c,0x39,0x04,0xc8});branch(0x85,0);
        cloud_call=at;call(cloud);op({0x84,0xc0});branch(0x84,1);call(predicate);op({0x84,0xc0});branch(0x85,0);
        const auto pc=at;op({0xb1,1,0xe9,0,0,0,0});patches.emplace_back(at-4,2);
        const auto allowed=at;op({0x32,0xc9});const auto join=at;
        op({0x48,0x8b,0x03,0x48,0x85,0xf6});branch(0x84,3);op({0x84,0xc9});branch(0x85,3);
        op({0x41,0xb0,1,0xe9,0,0,0,0});patches.emplace_back(at-4,4);
        const auto hide=at;op({0x45,0x33,0xc0});const auto panel=at;
        op({0x48,0x8b,0x93,0,1,0,0,0x48,0x8b,0xcb,0x48,0x83,0xc4,0x20,0x5f,0x5e,0x5b,0xff,0xa0,0x50,5,0,0});
        const std::array<uintptr_t,5> destinations={allowed,pc,join,hide,panel};
        for(const auto [offset,target]:patches)rel(offset,offset+4,destinations[target]);
        functions.emplace_back(static_cast<uint32_t>(start),static_cast<uint32_t>(at));
    }
    void finish() {
        std::sort(functions.begin(),functions.end());size_t at=0xc000;
        put<uint32_t>(0x98+116+3*8,static_cast<uint32_t>(functions.size()*12));
        for(const auto [begin,end]:functions){put<uint32_t>(at,begin);put<uint32_t>(at+4,end);put<uint32_t>(at+8,0xd000);at+=12;}sync();
    }
};
inline unsigned run() {
    checks=0;
    {
        Fixture f;const auto module=f.snapshot();touchui::nte::Plan core;core.mobile_predicate=Fixture::predicate;
        const auto plan=nitsa_hud::discover(module,core);
        check(plan.call==f.cloud_call&&plan.predicate==Fixture::cloud&&plan.panel_offset==Fixture::panel_offset,
            "Nitsa HUD discovery binds the owner, Nitsa class guard, GSkill query and non-production panel offset");
        std::array<uint8_t,0x200> ui{};uint8_t visible=9;
        *reinterpret_cast<uintptr_t*>(ui.data())=f.base+Fixture::table;
        *reinterpret_cast<uintptr_t*>(ui.data()+8)=f.base+0xa500;ui[0x18]=1;
        *reinterpret_cast<uintptr_t*>(ui.data()+Fixture::panel_offset)=reinterpret_cast<uintptr_t>(&visible);
        const auto update=reinterpret_cast<void(*)(void*)>(f.base+Fixture::update);
        const auto cloud=reinterpret_cast<bool(*)()>(f.base+Fixture::cloud);
        cloud_value=false;mobile_value=true;update(ui.data());check(visible==0,"local Nitsa mobile panel is hidden by the original cloud-only display condition");
        for(const bool ability:{false,true})for(const bool nitsa:{false,true})for(const bool mobile:{false,true})for(const bool is_cloud:{false,true}) {
            ui[0x18]=ability;*reinterpret_cast<uintptr_t*>(ui.data()+8)=nitsa?f.base+0xa500:0;
            mobile_value=mobile;cloud_value=is_cloud;update(ui.data());
            check(bool(visible)==(ability&&(!nitsa||(is_cloud&&mobile))),"original panel truth table retains role, ability and cloud/mobile conditions");
        }
        ui[0x18]=1;*reinterpret_cast<uintptr_t*>(ui.data()+8)=f.base+0xa500;cloud_value=false;mobile_value=true;
        auto* state=nitsa_hud::install(module,plan);
        struct Cleanup {void* target;~Cleanup(){MH_RemoveHook(target);delete nitsa_hud::active.exchange(nullptr);}} cleanup{reinterpret_cast<void*>(f.base+Fixture::cloud)};
        update(ui.data());check(visible==1&&state->calls==1&&state->original_false==1,
            "scoped display correction exposes the existing Nitsa panel through the original setter");
        check(!cloud()&&GetLastError()==6789,"unrelated cloud callers retain their original result and last error");
        ui[0x18]=0;update(ui.data());check(visible==0,"the original ability-availability check is not bypassed");
        ui[0x18]=1;mobile_value=false;update(ui.data());check(visible==0,"desktop operation does not expose the mobile-only Nitsa panel");
        mobile_value=true;*reinterpret_cast<uintptr_t*>(ui.data()+8)=0;const auto before=state->calls.load();update(ui.data());
        check(visible==1&&state->calls==before,"non-Nitsa panels keep their original path and never enter the scoped cloud override");
        cloud_value=true;check(cloud(),"genuine cloud callers preserve a true result");
        for(const bool ability:{false,true})for(const bool nitsa:{false,true})for(const bool mobile:{false,true})for(const bool is_cloud:{false,true}) {
            ui[0x18]=ability;*reinterpret_cast<uintptr_t*>(ui.data()+8)=nitsa?f.base+0xa500:0;
            mobile_value=mobile;cloud_value=is_cloud;update(ui.data());
            check(bool(visible)==(ability&&(!nitsa||mobile)),"corrected truth table changes only Nitsa's cloud display gate and preserves other role/ability/mobile paths");
        }
    }
    for(unsigned broken=0;broken<8;++broken) {
        Fixture f;
        if(broken==0)f.wide(0x5500,L"DifferentLogicObj");
        if(broken==1)f.put<uint32_t>(0x6632,Fixture::panel_offset+8);
        if(broken==2)f.put<uintptr_t>(Fixture::table+0x878,0);
        if(broken==3)f.put<uint8_t>(f.cloud_call+5,0x85);
        if(broken==4)f.wide(0x5480,L"OtherSkillController");
        if(broken==5)f.put<uint8_t>(Fixture::update+11,0x22);
        if(broken==6)f.put<uintptr_t>(Fixture::table+0x870,f.base+Fixture::update);
        if(broken==7)f.put<uint8_t>(f.cloud_call-5,0x84);
        f.finish();auto module=f.snapshot();touchui::nte::Plan core;core.mobile_predicate=Fixture::predicate;bool rejected{};
        try{(void)nitsa_hud::discover(module,core);}catch(const std::exception&){rejected=true;}
        check(rejected,"mismatched Nitsa owner/property/vtable/branch evidence declines the HUD correction");
    }
    {
        Fixture f;const auto module=f.snapshot();touchui::nte::Plan core;core.mobile_predicate=Fixture::predicate;
        const auto plan=nitsa_hud::discover(module,core);f.put<uint8_t>(plan.call,0x90);f.sync();bool rejected{};
        try{nitsa_hud::install(module,plan);}catch(const std::exception&){rejected=true;}
        check(rejected&&!nitsa_hud::active.load(),"a changed live UI caller rejects the HUD hook before publication");
        cloud_value=false;check(!reinterpret_cast<bool(*)()>(f.base+Fixture::cloud)(),"failed HUD publication leaves the cloud predicate unchanged");
    }
    return checks;
}
}
