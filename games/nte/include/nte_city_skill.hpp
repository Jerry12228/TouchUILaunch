#pragma once
#include "nte_discovery.hpp"
#include <optional>

namespace touchui::nte::city_skill {
// Resolve the game's bool input bridge only for opt-in touch diagnostics.
struct Plan {uintptr_t bridge{},input{};};
struct DiscoveryTrace {
    std::vector<std::string> rows;
    void note(const std::string& text){if(rows.size()<16)rows.push_back(text);}
};
template<class Message> inline void trace_note(DiscoveryTrace* trace,Message message)noexcept {
    if(trace)try {trace->note(message());}catch(...){}
}
inline std::string address(uintptr_t value){std::ostringstream text;text<<"0x"<<std::hex<<value;return text.str();}
inline Plan discover(const ModuleImage& module,DiscoveryTrace* trace=nullptr) {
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
    return out;
}
inline std::optional<Plan> discover_optional(const ModuleImage& module,std::string& reason,DiscoveryTrace* trace=nullptr) {
    try {auto plan=discover(module,trace);reason.clear();return plan;}
    catch(const std::exception& error){reason=error.what();return {};}
}
}
