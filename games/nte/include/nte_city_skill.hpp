#pragma once
#include "nte_discovery.hpp"
#include <atomic>
#include <optional>

namespace touchui::nte::city_skill {
// The mobile UI also forwards some buttons through the client's key mapping.
// Its native swing press/release paths must remain available at those two
// verified predicate callers. Character/state eligibility stays in the game.
struct Site {
    uintptr_t call{},return_site{};std::array<uint8_t,16> bytes{};
    int key_base{dx::none};int32_t key_displacement{};uintptr_t compare{};
    std::array<uint8_t,16> compare_bytes{};
    uintptr_t eligibility{},eligibility_return{};
};
struct Plan {
    uintptr_t bridge{},input{},key{};std::array<Site,2> sites{};
};
struct DiscoveryTrace {
    std::vector<std::string> rows;
    void note(const std::string& text){if(rows.size()<16)rows.push_back(text);}
};
template<class Message> inline void trace_note(DiscoveryTrace* trace,Message message)noexcept {
    if(trace)try {trace->note(message());}catch(...){}
}
inline std::string address(uintptr_t value){std::ostringstream text;text<<"0x"<<std::hex<<value;return text.str();}
inline std::vector<dx::Ins> linear_until(const ModuleImage& module,uintptr_t start,uintptr_t end) {
    require(start<end&&end-start<=4096&&module.code(start,end-start),"city-skill instruction scope is unsupported");
    std::vector<dx::Ins> result;
    for(auto at=start;at<end;) {
        auto ins=dx::decode(module.image(),at);require(ins.next()<=end,"city-skill call is not an instruction boundary");
        result.push_back(ins);at=ins.next();
    }
    return result;
}
inline Plan discover(const ModuleImage& module,const touchui::nte::Plan& core,DiscoveryTrace* trace=nullptr) {
    const auto& image=module.image();
    const auto regs=registrations(module,{"K2_InputSwing"});
    std::set<uintptr_t> arrays;for(const auto& r:regs.native)arrays.insert(r.array);
    const auto refs=lea_references(module,arrays);std::set<uintptr_t> execs;
    for(const auto& reg:regs.native)if(reg.name=="K2_InputSwing") {
        const auto found=refs.find(reg.array);if(found==refs.end())continue;
        for(const auto registrar:found->second)try {
            (void)class_getter(module,registrar,L"HTCharacterSwingState");execs.insert(reg.exec);
        }catch(const std::exception&){}
    }
    require(execs.size()==1,"city-skill swing exec owner is missing or ambiguous");
    trace_note(trace,[&]{return "swing exec RVA="+address(*execs.begin());});
    const auto exec=reachable_instructions(module,*execs.begin(),512);
    std::vector<uintptr_t> calls;for(const auto& ins:exec)if(ins.call())calls.push_back(ins.relative(image));
    require(!calls.empty(),"city-skill swing exec has no native bridge");
    Plan out;out.bridge=calls.back();
    require(module.code(out.bridge)&&module.function_start(out.bridge)==out.bridge,"city-skill bridge is not a native entry");
    trace_note(trace,[&] {
        std::ostringstream entry;entry<<"bridge RVA="<<address(out.bridge)<<"; bytes="<<std::hex<<std::setfill('0');
        for(const auto byte:image.view(out.bridge,32))entry<<std::setw(2)<<unsigned(byte);
        return entry.str();
    });
    const auto bridge=reachable_instructions(module,out.bridge,256);calls.clear();
    std::vector<size_t> saved,forwarded,call_indexes;
    for(size_t i=0;i<bridge.size();++i) {
        const auto& ins=bridge[i];
        if(ins.h.opcode==0x0f&&ins.h.opcode2==0xb6&&ins.h.modrm_mod==3&&ins.reg()==3&&ins.rm()==2)saved.push_back(i);
        if(ins.h.opcode==0x0f&&ins.h.opcode2==0xb6&&ins.h.modrm_mod==3&&ins.reg()==2&&ins.rm()==3)forwarded.push_back(i);
        if(ins.call()){calls.push_back(ins.relative(image));call_indexes.push_back(i);}
    }
    require(calls.size()==2&&saved.size()==1&&forwarded.size()==1&&saved[0]+1==call_indexes[0]&&
        call_indexes[0]<forwarded[0]&&forwarded[0]+2==call_indexes[1]&&bridge[forwarded[0]+1].mov(1,0,true),
        "city-skill bridge bool/controller forwarding is unsupported");
    for(size_t i=call_indexes[0]+1;i<forwarded[0];++i)
        require((bridge[i].test(0)&&bridge[i].h.rex_w)||bridge[i].nop()||
            (bridge[i].condition(4)&&bridge[i].relative(image)>=bridge[call_indexes[1]].next()),
            "city-skill bridge can clobber its saved bool before forwarding");
    out.input=calls.back();
    require(module.code(out.input)&&module.function_start(out.input)==out.input,"city-skill controller input is not a native entry");
    trace_note(trace,[&]{return "native input RVA="+address(out.input);});
    std::array<std::vector<Site>,2> candidates;std::set<uintptr_t> keys;
    for(const auto at:dx::calls_to(image,out.input))try {
        const auto start=module.function_start(at);if(start==out.bridge)continue;
        const auto body=linear_until(module,start,at+5);
        require(body.back().at==at&&body.back().call(),"city-skill controller reference is not a call");
        if(body.size()<4)continue;
        const auto& self=body[body.size()-2];const auto& argument=body[body.size()-3];
        if(!self.mov(1,self.rm(),true)||self.rm()<0||self.rm()==1)continue;
        const auto saved_this=self.rm();
        if(!std::any_of(body.begin(),body.end(),[&](const auto& i){return i.mov(saved_this,1,true);}))continue;
        const bool pressed=argument.h.opcode==0xb2&&argument.imm()==1;
        const bool released=argument.zero(2)&&!argument.h.rex_w;
        if(pressed==released)continue;
        std::vector<size_t> mobile;
        for(size_t i=3;i+4<body.size();++i)if(body[i].call()&&body[i].relative(image)==core.mobile_predicate)mobile.push_back(i);
        if(mobile.empty())continue;
        require(mobile.size()==1,"city-skill native mobile gate is ambiguous");
        const auto i=mobile.front();const auto& test=body[i+1];const auto& skip=body[i+2];
        require(test.test(0,true)&&skip.condition(5)&&skip.relative(image)>at&&
            skip.relative(image)-at<1024&&module.function_start(skip.relative(image))==start,
            "city-skill native mobile gate does not skip the input call");
        require(body[i-1].condition(4)&&body[i-2].test(0,true)&&body[i-3].call()&&
            body[i-1].relative(image)==skip.relative(image),"city-skill desktop gate is unsupported");
        const auto desktop=instructions(module,body[i-3].relative(image),16);
        require(desktop.size()==2&&desktop[0].h.opcode==0xb0&&desktop[0].imm()==1&&desktop[1].ret(),
            "city-skill desktop gate is not the observed true leaf");
        std::vector<uintptr_t> key;Site site;
        for(size_t n=i+3;n+2<body.size();++n)if(body[n].mov_load()&&body[n].reg()==1&&body[n].base()==dx::rip) {
            const auto& compare=body[n+1];const auto& branch=body[n+2];
            if(compare.h.opcode==0x39&&compare.h.rex_w&&compare.reg()==1&&compare.base()>=0&&
                branch.condition(5)&&branch.relative(image)==skip.relative(image)) {
                key.push_back(body[n].storage(image));
                // Only nonvolatile bases survive the predicate call. Nothing
                // may change the base between that call and the comparison.
                const auto base=compare.base();
                bool stable=compare.index()==dx::none&&(base==3||base==5||base==6||base==7||base>=12);
                for(size_t j=i+3;j<n;++j)stable=stable&&body[j].nop();
                if(stable) {
                    site.key_base=base;site.key_displacement=compare.disp();site.compare=compare.at;
                    const auto bytes=image.view(compare.at,site.compare_bytes.size());
                    std::copy(bytes.begin(),bytes.end(),site.compare_bytes.begin());
                }
                // This optional observer is a single-argument bool gate. Keep
                // it unavailable unless the whole path to InputSwing matches.
                if(pressed&&n+9==body.size()-1&&body[n+3].mov(1,body[n+3].rm(),true)&&
                    body[n+4].call()&&body[n+5].test(0,true)&&body[n+6].condition(4)&&
                    body[n+6].relative(image)==skip.relative(image)) {
                    const auto target=body[n+4].relative(image);
                    try {if(module.function_start(target)==target) {
                        const auto prefix=linear_until(module,target,target+12);
                        if(prefix.size()==4&&prefix[0].push()&&prefix[0].stack_reg()==3&&
                            prefix[1].stack_adjust(true)&&prefix[1].imm()==0x20&&prefix[2].mov(3,1,true)&&
                            prefix[3].test(1)&&prefix[3].h.rex_w) {
                            site.eligibility=target;site.eligibility_return=body[n+4].next();
                        }
                    }}catch(const std::exception&){} // Diagnostics never selects the city behavior.
                }
            }
        }
        require(key.size()==1&&key[0]%8==0&&module.data(key[0],8,true),"city-skill native key comparison is unsupported");
        keys.insert(key[0]);site.call=body[i].at;site.return_site=body[i].next();
        const auto bytes=image.view(site.call,site.bytes.size());std::copy(bytes.begin(),bytes.end(),site.bytes.begin());
        candidates[pressed?0:1].push_back(site);
        trace_note(trace,[&]{return std::string(pressed?"press":"release")+" caller RVA="+address(start)+
            "; predicate return RVA="+address(site.return_site)+"; native key storage RVA="+address(key[0]);});
    }catch(const std::exception& error){
        // An unrelated/native-data reference is not an instruction oracle.
        // Complete press/release uniqueness is still required below.
        trace_note(trace,[&]{return "controller reference RVA="+address(at)+" declined: "+error.what();});
    }
    require(candidates[0].size()==1&&candidates[1].size()==1&&keys.size()==1,
        "city-skill native press/release callers are missing or ambiguous");
    out.key=*keys.begin();out.sites={candidates[0][0],candidates[1][0]};
    require(out.sites[0].return_site!=out.sites[1].return_site,"city-skill callers overlap");return out;
}
inline std::optional<Plan> discover_optional(const ModuleImage& module,const touchui::nte::Plan& core,std::string& reason,DiscoveryTrace* trace=nullptr) {
    try {auto plan=discover(module,core,trace);reason.clear();return plan;}
    catch(const std::exception& error){reason=error.what();return {};}
}
struct State {
    std::array<uintptr_t,2> returns{};bool preserve{true};std::array<std::atomic<uint64_t>,2> calls{};
    uintptr_t key{};std::array<Site,2> sites{};std::atomic<bool> observe_keys{};
    std::array<std::atomic<uint64_t>,2> match{},mismatch{},unreadable{};
    std::array<std::atomic<uint64_t>,2> expected_zero{};
};
// Shared with city_probe.asm. Only the eight nonvolatile GPR slots are read.
struct NativeRegisters {uintptr_t caller{};std::array<uintptr_t,16> reg{};};
static_assert(offsetof(NativeRegisters,reg)==8&&sizeof(NativeRegisters)==136);
inline std::atomic<State*> active{};
inline bool native_key_caller(uintptr_t caller)noexcept {
    const auto* state=active.load(std::memory_order_acquire);
    return state&&(caller==state->returns[0]||caller==state->returns[1]);
}
inline bool native_mobile_result(uintptr_t caller)noexcept {
    if(auto* state=active.load(std::memory_order_acquire))for(size_t i=0;i<state->returns.size();++i)if(caller==state->returns[i]) {
        state->calls[i].fetch_add(1,std::memory_order_relaxed);return !state->preserve;
    }
    return true;
}
inline bool native_mobile_probe(const NativeRegisters& registers)noexcept {
    auto* state=active.load(std::memory_order_acquire);
    if(state&&state->observe_keys.load(std::memory_order_acquire))for(size_t i=0;i<2;++i)if(registers.caller==state->returns[i]) {
        const auto error=GetLastError();const auto& site=state->sites[i];uint64_t actual{},expected{};
        bool readable=false;
        if(site.key_base>=0&&site.key_base<16) {
            const auto base=registers.reg[site.key_base];
            const auto displacement=static_cast<int64_t>(site.key_displacement);
            if((displacement>=0&&base<=UINTPTR_MAX-displacement)||(displacement<0&&base>=uintptr_t(-displacement)))
                readable=read_memory(base+displacement,{reinterpret_cast<uint8_t*>(&actual),sizeof(actual)})&&
                    read_memory(state->key,{reinterpret_cast<uint8_t*>(&expected),sizeof(expected)});
        }
        if(!readable)++state->unreadable[i];
        else {if(!expected)++state->expected_zero[i];if(actual==expected)++state->match[i];else ++state->mismatch[i];}
        SetLastError(error);break;
    }
    return native_mobile_result(registers.caller);
}
inline void publish(uintptr_t base,const Plan& plan,bool preserve=true) {
    auto state=std::make_unique<State>();
    state->preserve=preserve;state->key=base+plan.key;state->sites=plan.sites;
    for(size_t i=0;i<plan.sites.size();++i) {
        const auto& site=plan.sites[i];std::array<uint8_t,16> bytes{};
        require(site.return_site==site.call+5&&read_memory(base+site.call,bytes)&&bytes==site.bytes,
            "city-skill caller changed before publication");
        state->returns[i]=base+site.return_site;
    }
    State* expected{};
    require(active.compare_exchange_strong(expected,state.get(),std::memory_order_release,std::memory_order_relaxed),
        "city-skill caller scope is already owned");
    (void)state.release(); // A published native callback keeps this state until process exit.
}
}
