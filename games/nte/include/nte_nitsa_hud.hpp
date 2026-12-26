#pragma once
#include "nte_city_skill.hpp"
#include "MinHook.h"
#include <intrin.h>

namespace touchui::nte::nitsa_hud {
struct Plan {
    uintptr_t predicate{},call{},owner_table{},owner_slot{},update{};
    uint32_t panel_offset{};std::array<uint8_t,16> call_bytes{},entry_bytes{};
};
inline bool named_getter(const ModuleImage& module,uintptr_t target,std::wstring_view name) {
    if(!lazy_cache(module,target))return false;
    for(const auto& ins:instructions(module,target,192))if(ins.h.opcode==0x8d&&ins.reg()==2&&ins.base()==dx::rip&&
        module.wide_equals(ins.storage(module.image()),name))return true;
    return false;
}
inline uint32_t object_property_offset(const ModuleImage& module,std::string_view name) {
    const auto& image=module.image();std::set<uintptr_t> names;
    for(const auto& section:image.sections)if(!section.code()&&(section.flags&IMAGE_SCN_MEM_READ)) {
        const auto bytes=image.view(section.rva,section.size);
        for(auto at=bytes.begin();at!=bytes.end();) {
            const auto found=std::search(at,bytes.end(),name.begin(),name.end());if(found==bytes.end())break;
            const auto offset=static_cast<uintptr_t>(found-bytes.begin());
            if(offset+name.size()<bytes.size()&&bytes[offset+name.size()]==0)names.insert(module.base+section.rva+offset);
            at=found+1;
        }
    }
    std::set<uint32_t> offsets;
    for(const auto& section:image.sections)if(!section.code()&&(section.flags&IMAGE_SCN_MEM_READ))
        for(uintptr_t at=(section.rva+7)&~uintptr_t{7};at+0x40<=section.rva+section.size;at+=8) {
            if(!names.contains(image.read<uint64_t>(at))||image.read<uint16_t>(at+0x30)!=1)continue;
            const auto type=image.read<uint64_t>(at+0x38);const auto offset=image.read<uint32_t>(at+0x32);
            if(type>=module.base&&module.code(type-module.base)&&offset>=0x100&&offset<0x4000&&offset%8==0)offsets.insert(offset);
        }
    require(offsets.size()==1,"Nitsa GSkillPanel property offset is missing or ambiguous");return *offsets.begin();
}
inline Plan discover(const ModuleImage& module,const touchui::nte::Plan& core) {
    const auto& image=module.image();const auto regs=registrations(module,{"IsCloudGame","OnInputDeviceChanged"});
    std::set<uintptr_t> arrays;for(const auto& reg:regs.native)arrays.insert(reg.array);
    const auto refs=lea_references(module,arrays);std::set<uintptr_t> predicates,tables;
    for(const auto& reg:regs.native)if(const auto found=refs.find(reg.array);found!=refs.end())for(const auto registrar:found->second)try {
        if(reg.name=="IsCloudGame") {
            (void)class_getter(module,registrar,L"HTOneSDKUtil");std::set<uintptr_t> calls;
            for(const auto& ins:reachable_instructions(module,reg.exec,192))if(ins.call())calls.insert(ins.relative(image));
            require(calls.size()==1,"cloud-game exec does not have one native predicate");predicates.insert(*calls.begin());
        } else if(reg.name=="OnInputDeviceChanged")tables.insert(primary_vtable(module,class_getter(module,registrar,L"HTUI_SkillController")));
    }catch(const std::exception&){}
    require(predicates.size()==1&&tables.size()==1,"Nitsa HUD owner or cloud predicate is missing or ambiguous");
    Plan plan;plan.predicate=*predicates.begin();plan.owner_table=*tables.begin();
    require(module.function_start(plan.predicate)==plan.predicate,"cloud predicate is not a native entry");
    plan.panel_offset=object_property_offset(module,"GSkillPanel");std::vector<Plan> matches;
    for(const auto call:dx::calls_to(image,plan.predicate))try {
        auto candidate=plan;candidate.call=call;candidate.update=module.function_start(call);
        std::vector<uintptr_t> slots;
        for(uintptr_t offset=0;offset<0x900;offset+=8)if(module.data(plan.owner_table+offset,8)&&
            image.read<uint64_t>(plan.owner_table+offset)==module.base+candidate.update)slots.push_back(plan.owner_table+offset);
        if(slots.size()!=1)continue;candidate.owner_slot=slots.front();
        const auto body=reachable_instructions(module,candidate.update,1024);
        const auto found=std::find_if(body.begin(),body.end(),[&](const auto& ins){return ins.at==call;});
        if(found==body.end())continue;const auto i=static_cast<size_t>(found-body.begin());
        require(i>=10&&i+19<body.size(),"Nitsa panel cloud gate is truncated");
        // The native class/IsA guard must precede the cloud check. Only an
        // actual NitsaLogicObj can reach this exact return address.
        require(body[i-10].call()&&named_getter(module,body[i-10].relative(image),L"NitsaLogicObj")&&
            body[i-9].mov_load()&&body[i-9].reg()==2&&body[i-9].disp()==0x10&&
            body[i-8].h.opcode==0x8d&&body[i-8].reg()==8&&body[i-8].memory(0,0x30)&&
            body[i-7].h.opcode==0x63&&body[i-7].reg()==0&&body[i-7].memory(0,0x38)&&
            body[i-6].h.opcode==0x3b&&body[i-6].reg()==0&&body[i-6].memory(2,0x38)&&
            body[i-4].mov(1,0,true)&&body[i-3].mov_load()&&body[i-3].reg()==0&&body[i-3].memory(2,0x30)&&
            body[i-2].h.opcode==0x39&&body[i-2].h.rex_w&&body[i-2].reg()==8&&body[i-2].memory(0,0,1,8)&&
            body[i-5].condition(15)&&body[i-1].condition(5)&&
            body[i-5].relative(image)==body[i-1].relative(image),"Nitsa panel native class guard is unsupported");
        const auto hide=body[i-1].relative(image);
        require(body[i+1].test(0,true)&&body[i+2].condition(4)&&body[i+2].relative(image)==body[i+6].at&&
            body[i+3].call()&&body[i+3].relative(image)==core.mobile_predicate&&body[i+4].test(0,true)&&
            body[i+5].condition(5)&&body[i+5].relative(image)==hide&&body[i+8].at==hide&&
            body[i+6].h.opcode==0xb1&&body[i+6].imm()==1&&body[i+7].jump()&&body[i+7].relative(image)==body[i+9].at,
            "Nitsa panel cloud/mobile visibility condition is unsupported");
        require((body[i+8].h.opcode==0x30||body[i+8].h.opcode==0x32)&&body[i+8].h.modrm_mod==3&&
            body[i+8].reg()==1&&body[i+8].rm()==1,"Nitsa panel allowed path is unsupported");
        const auto& panel=body[i+17];const auto self=panel.base();
        require(panel.mov_load()&&panel.reg()==2&&panel.disp()==static_cast<int32_t>(plan.panel_offset)&&panel.index()==dx::none&&
            self>=0&&body[i+18].mov(1,self,true)&&body[i+10].test(body[i+10].reg())&&body[i+10].h.rex_w&&
            body[i+11].condition(4)&&body[i+11].relative(image)==body[i+16].at&&body[i+12].test(1,true)&&
            body[i+13].condition(5)&&body[i+13].relative(image)==body[i+16].at&&
            body[i+14].h.opcode==0xb0&&body[i+14].h.rex_b&&body[i+14].imm()==1&&
            body[i+15].jump()&&body[i+15].relative(image)==panel.at&&body[i+16].zero(8),
            "Nitsa panel original ability/show checks are unsupported");
        bool gskill{};
        for(size_t n=0;n+4<i;++n)if(body[n].immediate(2,0x23)&&body[n+1].mov(1,self,true)&&body[n+2].call()&&
            body[n+3].mov(1,self,true)&&body[n+4].mov(body[i+10].reg(),0,true))gskill=true;
        require(gskill,"Nitsa visibility does not preserve the GSkill ability query");
        bool setter{};for(size_t n=i+19;n<body.size();++n)if(body[n].h.opcode==0xff&&body[n].h.modrm_reg==4&&
            body[n].memory(0,0x550))setter=true;
        require(setter,"Nitsa panel does not use the original widget visibility route");
        auto bytes=image.view(call,candidate.call_bytes.size());std::copy(bytes.begin(),bytes.end(),candidate.call_bytes.begin());
        bytes=image.view(plan.predicate,candidate.entry_bytes.size());std::copy(bytes.begin(),bytes.end(),candidate.entry_bytes.begin());
        matches.push_back(candidate);
    }catch(const std::exception&){}
    require(matches.size()==1,"Nitsa GSkillPanel visibility gate is missing or ambiguous");return matches.front();
}
struct State {
    using Predicate=bool(*)();uintptr_t caller{};std::atomic<void*> original{};
    std::atomic<uint64_t> calls{},original_false{},other_calls{};
};
inline std::atomic<State*> active{};
__declspec(noinline) inline bool cloud_game() {
    auto& state=*active.load(std::memory_order_acquire);
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto original=reinterpret_cast<State::Predicate>(state.original.load(std::memory_order_acquire));
    const bool result=original();
    if(caller!=state.caller){++state.other_calls;return result;}
    ++state.calls;if(!result)++state.original_false;return true;
}
class PublicationError:public std::runtime_error {public:using std::runtime_error::runtime_error;};
inline State* install(const ModuleImage& module,const Plan& plan) {
    std::array<uint8_t,16> bytes{};uintptr_t owner{};
    require(read_memory(module.base+plan.call,bytes)&&bytes==plan.call_bytes&&
        read_value(module.base+plan.owner_slot,owner)&&owner==module.base+plan.update,
        "Nitsa panel caller/owner changed before publication");
    const auto unchanged=[&]{return read_memory(module.base+plan.predicate,bytes)&&bytes==plan.entry_bytes;};
    require(unchanged(),"cloud predicate entry changed before Nitsa HUD publication");
    const auto initialized=MH_Initialize();require(initialized==MH_OK||initialized==MH_ERROR_ALREADY_INITIALIZED,"cannot initialize Nitsa HUD detour");
    auto state=std::make_unique<State>();state->caller=module.base+plan.call+5;
    const auto target=reinterpret_cast<void*>(module.base+plan.predicate);void* original{};MEMORY_BASIC_INFORMATION prior{};
    require(VirtualQuery(target,&prior,sizeof(prior))==sizeof(prior),"cannot query Nitsa HUD predicate page");
    const auto created=MH_CreateHook(target,reinterpret_cast<void*>(&cloud_game),&original);
    require(created==MH_OK,std::string("cannot prepare Nitsa HUD predicate: ")+MH_StatusToString(created));
    if(!unchanged()){MH_RemoveHook(target);throw std::runtime_error("Nitsa HUD predicate changed during preparation");}
    state->original.store(original,std::memory_order_release);State* expected{};
    if(!active.compare_exchange_strong(expected,state.get(),std::memory_order_release,std::memory_order_relaxed)) {
        MH_RemoveHook(target);throw std::runtime_error("Nitsa HUD scope is already owned");
    }
    auto* result=state.release(); // Pinned code/original retain this state until process exit.
    const auto enabled=MH_EnableHook(target);
    if(enabled!=MH_OK)throw PublicationError(std::string("Nitsa HUD enable attempted: ")+MH_StatusToString(enabled)+"; owned child must exit");
    MEMORY_BASIC_INFORMATION after{};
    if(VirtualQuery(target,&after,sizeof(after))!=sizeof(after)||after.Protect!=prior.Protect||
        !FlushInstructionCache(GetCurrentProcess(),target,16))throw PublicationError("Nitsa HUD published but protection/cache check failed; owned child must exit");
    return result;
}
}
