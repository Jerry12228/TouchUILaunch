#pragma once
#include "nte_discovery.hpp"
#include "MinHook.h"
#include <atomic>
#include <intrin.h>

namespace touchui::nte::nitsa_hud {
struct Prompt {
    uintptr_t slot{},callback{},refresh{},call{};
    size_t callback_size{},refresh_size{};
    uint32_t canvas_offset{};
};
struct Plan {
    uintptr_t predicate{},call{},owner_table{},owner_slot{},update{};
    uint32_t panel_offset{};std::array<uint8_t,16> call_bytes{},entry_bytes{};
    std::optional<Prompt> prompt;
    std::string prompt_reason;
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
    require(offsets.size()==1,"Nitsa "+std::string(name)+" property offset is missing or ambiguous");return *offsets.begin();
}
// The PC hint belongs to the character HUD, separate from the skill controller.
// Follow the owner callback's tail jump and verify the actual visibility write.
inline std::optional<Prompt> match_prompt(const ModuleImage& module,uintptr_t slot,uint32_t offset,
        uintptr_t cloud,uintptr_t mobile) {
    const auto& image=module.image();
    const auto callback=module.rva(image.read<uint64_t>(slot));
    if(!module.code(callback)||module.function_start(callback)!=callback)return {};
    const auto wrapper=instructions(module,callback,48);
    if(wrapper.size()!=8||!wrapper[0].push()||wrapper[0].stack_reg()!=3||!wrapper[1].stack_adjust(true)||
        !wrapper[2].mov(3,1,true)||!wrapper[3].call()||!wrapper[4].mov(1,3,true)||
        !wrapper[5].stack_adjust(false)||wrapper[1].imm()!=wrapper[5].imm()||
        !wrapper[6].pop()||wrapper[6].stack_reg()!=3||!wrapper[7].jump()||
        module.function_start(wrapper[7].at)!=callback)return {};
    const auto refresh=wrapper.back().relative(image);
    if(module.function_start(refresh)!=refresh)return {};
    dx::Cursor cursor(image,refresh,128);
    std::array<dx::Ins,19> op{};
    for(auto& ins:op)ins=cursor.take();
    const auto& canvas=op[2];
    if(!op[0].push()||op[0].stack_reg()!=3||!op[1].stack_adjust(true)||
        canvas.h.opcode!=0x83||!canvas.h.rex_w||canvas.h.modrm_reg!=7||canvas.imm()!=0||
        !canvas.memory(1,static_cast<int32_t>(offset))||!op[3].mov(3,1,true)||
        !op[4].condition(4)||op[4].relative(image)!=cursor.at)return {};
    // Cloud + mobile falls through to false. Both other paths must branch
    // beyond this setter, leaving the original desktop/gamepad logic intact.
    if(!op[5].call()||op[5].h.len!=5||op[5].relative(image)!=cloud||!op[6].test(0,true)||
        !op[7].condition(4)||!op[8].call()||op[8].relative(image)!=mobile||!op[9].test(0,true)||
        !op[10].condition(4))return {};
    for(const auto index:{7,10}) {
        const auto branch=op[index].relative(image);
        if(branch<=cursor.at||module.function_start(branch)!=refresh)return {};
    }
    const auto& clear=op[11];
    if((clear.h.opcode!=0x32&&clear.h.opcode!=0x30)||clear.h.modrm_mod!=3||clear.reg()!=8||clear.rm()!=8||
        !op[12].mov_load()||op[12].reg()!=1||!op[12].memory(3,static_cast<int32_t>(offset))||
        !op[13].test(8,true)||!op[14].immediate(2,1)||!op[15].immediate(9,4)||
        op[16].h.opcode!=0x0f||op[16].h.opcode2!=0x45||op[16].h.modrm_mod!=3||
        op[16].reg()!=2||op[16].rm()!=9||op[16].h.rex_w||op[16].h.p_66||
        !op[17].mov_load()||op[17].reg()!=0||!op[17].memory(1,0)||
        !op[18].indirect_call()||!op[18].memory(0,0x2c0)||module.function_start(cursor.at-1)!=refresh)return {};
    return Prompt{slot,callback,refresh,op[5].at,wrapper.back().next()-callback,cursor.at-refresh,offset};
}
inline Prompt discover_prompt(const ModuleImage& module,const std::set<uintptr_t>& owners,
        uintptr_t cloud,uintptr_t mobile) {
    require(owners.size()==1,"Nitsa character HUD owner is missing or ambiguous");
    const auto offset=object_property_offset(module,"SwingTraversalCanvas");
    std::vector<Prompt> matches;
    for(uintptr_t i=0;i<0x800;i+=8) {
        const auto slot=*owners.begin()+i;
        if(!module.data(slot,8))break;
        try {
            if(auto prompt=match_prompt(module,slot,offset,cloud,mobile))matches.push_back(*prompt);
        }catch(const std::exception&){} // Unrelated virtual entries can be external or lack unwind data.
    }
    require(matches.size()==1,"Nitsa PC swing canvas refresh is missing or ambiguous");
    return matches.front();
}
inline Plan discover(const ModuleImage& module,const touchui::nte::Plan& core) {
    const auto& image=module.image();const auto regs=registrations(module,{"IsCloudGame","OnInputDeviceChanged","RefreshRuntimeState"});
    std::set<uintptr_t> arrays;for(const auto& reg:regs.native)arrays.insert(reg.array);
    const auto refs=lea_references(module,arrays);std::set<uintptr_t> predicates,tables,prompt_tables;
    for(const auto& reg:regs.native)if(const auto found=refs.find(reg.array);found!=refs.end())for(const auto registrar:found->second)try {
        if(reg.name=="IsCloudGame") {
            (void)class_getter(module,registrar,L"HTOneSDKUtil");std::set<uintptr_t> calls;
            for(const auto& ins:reachable_instructions(module,reg.exec,192))if(ins.call())calls.insert(ins.relative(image));
            require(calls.size()==1,"cloud-game exec does not have one native predicate");predicates.insert(*calls.begin());
        } else if(reg.name=="OnInputDeviceChanged")tables.insert(primary_vtable(module,class_getter(module,registrar,L"HTUI_SkillController")));
        else if(reg.name=="RefreshRuntimeState")prompt_tables.insert(primary_vtable(module,class_getter(module,registrar,L"HTUI_NitsaMain")));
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
    require(matches.size()==1,"Nitsa GSkillPanel visibility gate is missing or ambiguous");
    auto& result=matches.front();
    try {result.prompt=discover_prompt(module,prompt_tables,result.predicate,core.mobile_predicate);}
    catch(const std::exception& error){result.prompt_reason=error.what();}
    return result;
}
// Only snapshot discovery can decline an unsupported client. Live validation
// and installation must still propagate failures to the launch coordinator.
inline std::optional<Plan> discover_optional(const ModuleImage& module,const touchui::nte::Plan& core,std::string& reason) {
    reason.clear();
    try {return discover(module,core);}
    catch(const std::runtime_error& error){reason=error.what();return std::nullopt;}
}
struct State {
    using Predicate=bool(*)();uintptr_t caller{},prompt_caller{};std::atomic<void*> original{};
    std::atomic<uint64_t> calls{},original_false{},other_calls{};
    std::atomic<uint64_t> prompt_calls{},prompt_false{};
};
inline std::atomic<State*> active{};
__declspec(noinline) inline bool cloud_game() {
    auto& state=*active.load(std::memory_order_acquire);
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    const auto original=reinterpret_cast<State::Predicate>(state.original.load(std::memory_order_acquire));
    const bool result=original();
    if(state.prompt_caller&&caller==state.prompt_caller) {
        ++state.prompt_calls;if(!result)++state.prompt_false;return true;
    }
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
    if(plan.prompt) {
        const auto& hint=*plan.prompt;
        const auto intact=[&](uintptr_t rva,size_t length) {
            std::array<uint8_t,128> live{};
            return length&&length<=live.size()&&read_memory(module.base+rva,{live.data(),length})&&
                std::equal(live.begin(),live.begin()+length,module.image().view(rva,length).begin());
        };
        uintptr_t callback{};
        if(read_value(module.base+hint.slot,callback)&&callback==module.base+hint.callback&&
            intact(hint.callback,hint.callback_size)&&intact(hint.refresh,hint.refresh_size))
            state->prompt_caller=module.base+hint.call+5;
    }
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
