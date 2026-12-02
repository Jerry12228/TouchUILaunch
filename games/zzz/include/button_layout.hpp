#pragma once
#include "x64_reader.hpp"
#include <array>
#include <map>
#include <optional>
#include <set>

namespace discovery::button_layout {
enum class Edit { comparison, equal_branch, layout_call, layout_return, layout_rejoin_equal, layout_rejoin_jump };
inline const char* edit_name(Edit edit) {
    switch(edit) {
    case Edit::comparison:return "comparison";
    case Edit::equal_branch:return "equal_branch";
    case Edit::layout_call:return "layout_call";
    case Edit::layout_return:return "layout_return";
    case Edit::layout_rejoin_equal:return "layout_rejoin_equal";
    case Edit::layout_rejoin_jump:return "layout_rejoin_jump";
    }return "unknown";
}
struct Site {
    uintptr_t gate{}, compare{}, word{}, apply{};
    uint64_t expected{}, replacement{};
    Edit edit{Edit::comparison};
    uintptr_t patch{}, accepted{};
    // Native-source edits prove both the original local call and the existing
    // effective-layout call; these are evidence RVAs, never version addresses.
    uintptr_t mobile{},layout{},native_call{};
};
inline std::optional<uint64_t> replacement_word(const Site& site) {
    if(site.word%8 || site.patch>UINT32_MAX-6 || site.accepted>UINT32_MAX ||
        ((site.edit!=Edit::layout_rejoin_equal && site.edit!=Edit::layout_rejoin_jump) &&
         (site.patch<site.word || site.patch-site.word>=8)))return {};
    std::array<uint8_t,8> bytes{};std::memcpy(bytes.data(),&site.expected,8);
    const auto offset=site.patch>=site.word?site.patch-site.word:uintptr_t{0};
    if(site.edit==Edit::comparison) {
        if(site.patch!=site.compare || offset>5 || bytes[offset]!=0x83 || bytes[offset+1]!=0xf8 || bytes[offset+2]!=1)return {};
        bytes[offset]=0x39;bytes[offset+1]=0xc0;bytes[offset+2]=0x90;
    } else if(site.edit==Edit::equal_branch) {
        if(site.compare>UINTPTR_MAX-3 || site.patch!=site.compare+3 || offset>2 ||
            bytes[offset]!=0x0f || bytes[offset+1]!=0x84)return {};
        int32_t old{};std::memcpy(&old,bytes.data()+offset+2,4);
        if(int64_t(site.patch)+6+old!=int64_t(site.accepted))return {};
        const auto displacement=int64_t(site.accepted)-int64_t(site.patch)-5;
        if(displacement<INT32_MIN || displacement>INT32_MAX)return {};
        const auto delta=static_cast<int32_t>(displacement);
        bytes[offset]=0xe9;std::memcpy(bytes.data()+offset+1,&delta,4);bytes[offset+5]=0x90;
    } else if(site.edit==Edit::layout_call) {
        if(offset>2 || site.patch!=site.native_call || site.compare!=site.patch+6 || site.accepted!=site.layout ||
            bytes[offset]!=0xff || bytes[offset+1]!=0x15)return {};
        const auto delta=int64_t(site.accepted)-int64_t(site.patch)-5;
        if(delta<INT32_MIN || delta>INT32_MAX)return {};
        const auto displacement=static_cast<int32_t>(delta);
        bytes[offset]=0xe8;std::memcpy(bytes.data()+offset+1,&displacement,4);bytes[offset+5]=0x90;
    } else if(site.edit==Edit::layout_return) {
        if(offset>2 || site.compare>UINTPTR_MAX-3 || site.patch!=site.compare+3 ||
            bytes[offset]!=0x0f || bytes[offset+1]!=0x85)return {};
        const auto delta=int64_t(site.accepted)-int64_t(site.patch)-6;
        if(delta<INT8_MIN || delta>INT8_MAX)return {};
        const uint8_t replacement[]{0x40,0x0f,0x94,0xc6,0xeb,static_cast<uint8_t>(static_cast<int8_t>(delta))};
        std::copy(std::begin(replacement),std::end(replacement),bytes.begin()+offset);
    } else if(site.edit==Edit::layout_rejoin_equal || site.edit==Edit::layout_rejoin_jump) {
        const auto width=site.edit==Edit::layout_rejoin_equal?6u:5u;
        const auto operand=site.patch+width-4;
        if(operand<site.word || operand-site.word>4 || (operand&~uintptr_t{7})!=site.word)return {};
        int32_t old{};std::memcpy(&old,bytes.data()+operand-site.word,4);
        if(int64_t(site.patch)+width+old!=int64_t(site.native_call))return {};
        const auto delta=int64_t(site.accepted)-int64_t(site.patch)-width;
        if(delta<INT32_MIN || delta>INT32_MAX)return {};
        const auto displacement=static_cast<int32_t>(delta);
        std::memcpy(bytes.data()+operand-site.word,&displacement,4);
    } else return {};
    uint64_t result{};std::memcpy(&result,bytes.data(),8);return result;
}
struct CodeEvidence {
    uintptr_t rva{};
    std::vector<uint8_t> bytes;
};
inline void remember(const Image& image,std::vector<CodeEvidence>& evidence,uintptr_t at,size_t length) {
    require(length>0 && length<=1024,"button layout evidence exceeds bound");
    image.code(at,length);
    const auto bytes=image.view(at,length);
    evidence.push_back({at,{bytes.begin(),bytes.end()}});
}
struct Plan {
    // Primary position/size checks first; duplicated initialization checks follow.
    std::vector<Site> sites;
    uintptr_t device_getter{}, device_cache{}, device_ready{},device_slot{};
    std::vector<CodeEvidence> evidence;
};
struct Resolution {
    std::optional<Plan> plan;
    std::string error;
};
struct Gate {
    Site site;
    uintptr_t device_getter{}, device_class{};
    int object{}, busy=-1;
    std::vector<CodeEvidence> evidence;
    std::optional<Site> initialization_site;
    uintptr_t shortcut{};
};
inline void writable(const Image& image,uintptr_t at,size_t size) {
    const auto* section=image.section(at,size);
    require(section && section->data(),"button layout storage is not writable module data");
}
inline bool byte_store(const x64::Ins& i,int base,int offset) {
    return i.h.opcode==0xc6 && i.h.modrm_reg==0 && i.memory(base,offset) && i.imm()==1;
}
inline uintptr_t boolean_return(const Image& image,uintptr_t at,int saved,uint64_t stack) {
    x64::Cursor c(image,at,32);
    require(c.take().mov(0,saved,false),"button gate does not return its saved boolean");
    const auto release=c.take();
    require(release.stack_adjust(false) && release.imm()==stack,"button gate stack cleanup differs");
    const auto pop=c.take();
    require(pop.pop() && pop.stack_reg()==saved && c.take().ret(),"button gate return differs");
    return c.at;
}
inline Site comparison_site(const Image& image,uintptr_t entry,const x64::Ins& compare,
                            const x64::Ins* equal=nullptr) {
    require(compare.cmp(0,1) && compare.h.len==3,"button hardware comparison differs");
    Site site{entry,compare.at,compare.at&~uintptr_t{7}};site.patch=compare.at;
    if(compare.at-site.word>5) {
        // A copied cold check can straddle an atomic word. Preserve its getter
        // and comparison; only make the proven equality-to-success edge taken.
        require(equal && equal->condition(4) && equal->h.len==6 && equal->at==compare.next(),
            "button hardware comparison has no aligned supported edit");
        site.edit=Edit::equal_branch;site.patch=equal->at;site.word=equal->at&~uintptr_t{7};
        site.accepted=equal->relative(image);
    }
    site.expected=image.read<uint64_t>(site.word);
    const auto replacement=replacement_word(site);
    require(replacement.has_value(),"button hardware edit crosses an atomic word");site.replacement=*replacement;
    return site;
}
inline Gate gate(const Image& image,uintptr_t entry,uintptr_t call,uintptr_t ui_getter,uintptr_t initialized) {
    using namespace x64;
    Cursor prefix(image,entry,512);
    const auto push=prefix.take(), stack=prefix.take();
    require(push.push() && stack.stack_adjust(true),"button gate prologue differs");
    const int self=push.stack_reg();
    require(self==3 || self==6 || self==7,"button gate saved receiver differs");
    require(prefix.take().mov(self,1,true),"button gate does not preserve its receiver");
    std::vector<Ins> before;
    while(prefix.at<call)before.push_back(prefix.take());
    require(prefix.at==call,"button gate layout call is not instruction aligned");
    Cursor c(image,call,128);
    auto ui=c.take();
    require(ui.call() && ui.relative(image)==ui_getter && c.take().cmp(0,1),"button gate Mobile condition differs");
    const auto reject=c.take();require(reject.condition(5),"button gate must reject non-Mobile UI");
    uintptr_t shortcut{},accepted{};
    if(c.peek().cmp_zero_byte(rip)) {
        shortcut=c.take().storage(image);writable(image,shortcut,1);
        const auto branch=c.take();require(branch.condition(5),"button shortcut must accept only a nonzero flag");
        accepted=branch.relative(image);
    }
    const auto klass=c.take();require(klass.mov_load() && klass.reg()==1 && klass.base()==rip,"button gate device class differs");
    image.slot(klass.storage(image));
    const auto ready=c.take();
    require(ready.cmp_zero_byte(1) && ready.disp()==int64_t(initialized),"button gate class initialization differs");
    const auto slow=c.take();require(slow.condition(4),"button gate initialization branch differs");
    const auto argument=c.take();
    require(argument.h.opcode==0xb1 && argument.h.len==2 && argument.imm()==1,"button gate device argument differs");
    const auto device=c.take();require(device.call(),"button gate device getter missing");
    const auto compare=c.take();require(compare.cmp(0,1) && compare.h.len==3,"button gate Handheld comparison differs");
    const auto equal=c.take();
    if(shortcut) {
        require(equal.condition(5) && equal.relative(image)==reject.relative(image) && c.at==accepted,
            "button hardware rejection/shortcut edges differ");
        const auto truth=c.take();
        require(truth.h.opcode==0xb0+self && truth.imm()==1 && !truth.h.rex_b && (self<4 || truth.h.rex),
            "button gate success is not a saved true boolean");
    } else require(equal.h.opcode==0x0f && equal.h.opcode2==0x94 && equal.h.modrm_mod==3 && equal.rm()==self && (self<4 || equal.h.rex),
        "button gate does not return device equality");
    const auto done=c.take();require(done.jump(),"button gate result does not join its return");
    const auto success_end=boolean_return(image,done.relative(image),self,stack.imm());
    Cursor failure(image,reject.relative(image),32);
    require(failure.take().zero(self),"button gate rejection is not false");
    require(done.relative(image)==failure.at,"button true/false paths do not share their return");
    const auto failure_end=boolean_return(image,failure.at,self,stack.imm());
    Cursor initialize(image,slow.relative(image),32);
    require(initialize.take().call(),"button gate initialization call missing");
    std::optional<Site> initialization_site;
    if(shortcut) {
        const auto argument_again=initialize.take();
        require(argument_again.h.opcode==0xb1 && argument_again.h.len==2 && argument_again.imm()==1,
            "button initialization device argument differs");
        const auto device_again=initialize.take();
        require(device_again.call() && device_again.relative(image)==device.relative(image),
            "button initialization uses another device getter");
        const auto compare_again=initialize.take(), success=initialize.take();
        require(success.condition(4) && success.relative(image)==accepted,"button initialization equality must join success");
        const auto rejected=initialize.take();
        require(rejected.jump() && rejected.relative(image)==reject.relative(image),"button initialization failure differs");
        initialization_site=comparison_site(image,entry,compare_again,&success);
    } else {
        const auto retry=initialize.take();
        require(retry.jump() && retry.relative(image)==argument.at,"button gate initialization does not rejoin device check");
    }
    size_t active{};int busy=-1;
    for(size_t i=0;i+3<before.size();++i) {
        const auto& move=before[i];
        if(move.mov(1,self,true) && before[i+1].indirect_call() && before[i+1].base()==rip &&
            before[i+2].test(0,true) && before[i+3].condition(4) &&
            before[i+3].relative(image)==reject.relative(image)) {
            image.slot(before[i+1].storage(image));++active;
        }
        if(move.cmp_zero_byte(self)) {
            require(busy==-1 && move.disp()>=0x10 && move.disp()<0x1000,"ambiguous button gate reentrancy flag");
            const auto& branch=before[i+1];
            require(branch.condition(4) && branch.next()==reject.relative(image),"button gate reentrancy rejection differs");
            const auto target=branch.relative(image);
            require(target>=failure_end && target<=call &&
                (target==call || std::any_of(before.begin(),before.end(),[&](const auto& ins){return ins.at==target;})),
                "button gate reentrancy continuation differs");
            busy=move.disp();
        }
    }
    require(active==1,"button gate active-component check missing or ambiguous");
    Gate result{comparison_site(image,entry,compare),device.relative(image),klass.storage(image),self,busy};
    result.initialization_site=initialization_site;result.shortcut=shortcut;
    const auto end=std::max({c.at,success_end,failure_end,initialize.at});
    require(end>entry && end-entry<=1024,"button gate evidence is reversed or too large");
    size_t device_calls{};Cursor all(image,entry,end-entry);
    while(all.at<end) {const auto instruction=all.take();if(instruction.call() && instruction.relative(image)==result.device_getter)++device_calls;}
    require(device_calls==(shortcut?2u:1u),"button gate has unproven additional hardware calls");
    remember(image,result.evidence,entry,end-entry);
    return result;
}
inline uintptr_t application(const Image& image,Gate& current) {
    using namespace x64;
    std::map<uintptr_t,std::vector<CodeEvidence>> matches;
    for(auto call:calls_to(image,current.site.gate)) {
        for(uintptr_t start=call>32?call-32:0;start<call;++start)try {
            Cursor c(image,start,64);
            const auto ready=c.take();
            require(ready.h.opcode==0x80 && ready.h.modrm_reg==7 && ready.imm()==0 && ready.base()>=0 &&
                ready.index()==none && ready.disp()>=0x10 && ready.disp()<0x1000,"button apply readiness differs");
            const int self=ready.base();
            require(c.take().condition(4) && c.take().mov(1,self,true) && c.at==call,"button apply receiver differs");
            require(c.take().call() && c.take().test(0,true),"button apply gate result missing");
            const auto accepted=c.take();require(accepted.condition(5),"button apply success branch differs");
            require(c.take().jump(),"button apply failure does not exit");
            const auto marker=decode(image,accepted.relative(image));
            const int expected=current.busy<0?ready.disp()+2:current.busy;
            require(byte_store(marker,self,expected),"button apply marker does not match its gate");
            if(current.busy>=0)require(current.busy==ready.disp()+3,"position readiness and reentrancy flags differ");
            std::vector<CodeEvidence> evidence;
            remember(image,evidence,start,c.at-start);
            remember(image,evidence,marker.at,marker.h.len);
            matches.emplace(call,std::move(evidence));
        }catch(const std::runtime_error&){}
    }
    require(matches.size()==1,"expected one validated button application caller, got "+std::to_string(matches.size()));
    const auto& selected=*matches.begin();
    current.evidence.insert(current.evidence.end(),selected.second.begin(),selected.second.end());
    return selected.first;
}
inline std::pair<uintptr_t,uintptr_t> cached_device(const Image& image,uintptr_t fn,uintptr_t owner,uintptr_t initialized,std::vector<CodeEvidence>& evidence) {
    using namespace x64;Cursor c(image,fn,128);
    const auto saved=c.take(),stack=c.take();
    require(saved.push() && stack.stack_adjust(true) && c.take().mov(saved.stack_reg(),1,false),"device cache prologue differs");
    for(int i=0;i<2;++i)require(c.take().cmp_zero_byte(rip) && c.take().condition(i?5:4),"device cache dispatch guards differ");
    const auto klass=c.take();require(klass.mov_load() && klass.reg()==1 && klass.base()==rip && klass.storage(image)==owner,"device cache owner differs");
    const auto ready=c.take();
    require(ready.h.opcode==0x0f && ready.h.opcode2==0xb6 && ready.reg()==0 && ready.memory(1,static_cast<int32_t>(initialized)),"device cache initialization differs");
    require(c.take().test(0,true) && c.take().condition(4),"device cache initialization branch differs");
    const auto cached=c.take();require(cached.cmp_zero_byte(rip),"device cache ready flag missing");
    require(c.take().condition(4) && c.take().test(0,true) && c.take().condition(4),"device cache warm path differs");
    const auto value=c.take();
    require(value.h.opcode==0x8b && !value.h.rex_w && value.reg()==0 && value.base()==rip,"device cache integer load missing");
    const auto release=c.take(),pop=c.take();
    require(release.stack_adjust(false) && release.imm()==stack.imm() && pop.pop() && pop.stack_reg()==saved.stack_reg() && c.take().ret(),"device cache return differs");
    const auto cache=value.storage(image),flag=cached.storage(image);
    writable(image,cache,4);writable(image,flag,1);
    require(cache%4==0 && (flag<cache || flag>=cache+4),"device cache and flag overlap");
    remember(image,evidence,fn,c.at-fn);
    return {cache,flag};
}
// Native-source handlers use a shared indirect integer predicate. Redirect only
// local calls to the already-proven effective UI getter where atomically aligned.
// Otherwise return the proven Mobile comparison on ordinary/cold paths. In particular,
// do not turn the following comparison into unconditional success: a hot-update
// path can reach this call without passing the ordinary Mobile branch.
namespace native_layout {
struct Handler {
    Site site;
    int busy=-1;
    uintptr_t source{},active{},initialize{},ui_class{};
    std::vector<CodeEvidence> evidence;
    std::optional<Site> rejoin;
};
inline bool saved_boolean(const x64::Ins& i) {
    return i.h.opcode==0x0f && i.h.opcode2==0x94 && i.h.modrm_mod==3 &&
        i.h.modrm_reg==0 && i.rm()==6 && i.h.rex==0x40 && i.h.len==4;
}
inline Handler gate(const Image& image,uintptr_t entry,uintptr_t call,uintptr_t ui_getter,
                    uintptr_t initialized,uintptr_t ui_class) {
    using namespace x64;
    require(ui_class!=0,"native layout needs the proven UI owner");
    Cursor prefix(image,entry,512);
    require(prefix.take().push() && decode(image,entry).stack_reg()==6,"native layout receiver is not saved RSI");
    const auto stack=prefix.take();
    require(stack.stack_adjust(true) && stack.imm()==0x20 && prefix.take().mov(6,1,true),
        "native layout prologue differs");
    std::vector<Ins> before;
    while(prefix.at<call)before.push_back(prefix.take());
    require(prefix.at==call && before.size()>=3,"native layout call is not aligned");
    const auto& owner=before[before.size()-3];
    const auto& ready=before[before.size()-2];
    const auto& cold=before.back();
    require(owner.mov_load() && owner.reg()==1 && owner.base()==rip && owner.storage(image)==ui_class &&
        ready.cmp_zero_byte(1) && ready.disp()==int64_t(initialized) && cold.condition(4),
        "native layout UI initialization differs");
    image.slot(ui_class);
    Cursor c(image,call,64);
    const auto mobile=c.take();
    require(mobile.call() && mobile.h.len==5 && mobile.relative(image)==ui_getter,"native layout UI getter differs");
    const auto mobile_compare=c.take();
    require(mobile_compare.cmp(0,1) && mobile_compare.h.len==3,"native layout Mobile condition differs");
    const auto rejected=c.take();require(rejected.condition(5),"native layout must reject non-Mobile");
    const auto source=c.take();
    require(source.indirect_call() && source.base()==rip && source.h.len==6,"native layout source is not an indirect call");
    const auto compare=c.take();
    require(compare.cmp(0,1) && compare.h.len==3 && saved_boolean(c.take()),"native layout predicate return differs");
    const auto done=c.take();require(done.jump(),"native layout result does not join return");
    Cursor failure(image,rejected.relative(image),32);
    require(failure.take().zero(6) && failure.at==done.relative(image),"native layout false/true paths differ");
    const auto return_end=boolean_return(image,failure.at,6,stack.imm());
    Cursor initialize(image,cold.relative(image),64);
    const auto init=initialize.take();require(init.call(),"native layout initialization call missing");
    const auto again=initialize.take();
    require(again.call() && again.h.len==5 && again.relative(image)==ui_getter,"native layout cold getter differs");
    const auto cold_compare=initialize.take();
    require(cold_compare.cmp(0,1) && cold_compare.h.len==3,"native layout cold comparison differs");
    const auto branch=initialize.take();auto cold_edge=branch;
    if(branch.condition(4)) {
        require(branch.relative(image)==source.at && initialize.at==rejected.relative(image),
            "native layout cold equality does not rejoin the same source");
    } else {
        require(branch.condition(5) && branch.relative(image)==rejected.relative(image),
            "native layout cold rejection differs");
        const auto retry=initialize.take();
        require(retry.jump() && retry.relative(image)==source.at,"native layout cold path does not rejoin source");
        cold_edge=retry;
    }
    uintptr_t active{};int busy=-1;size_t active_count{};
    for(size_t i=0;i<before.size();++i) {
        const auto& ins=before[i];
        if(i+3<before.size() && ins.mov(1,6,true) && before[i+1].indirect_call() && before[i+1].base()==rip &&
            before[i+2].test(0,true) && before[i+3].condition(4) &&
            before[i+3].relative(image)==rejected.relative(image)) {
            active=before[i+1].storage(image);image.slot(active);++active_count;
        }
        if(ins.cmp_zero_byte(6)) {
            require(busy==-1 && ins.disp()>=0x10 && ins.disp()<0x1000 && i+1<before.size(),
                "native layout reentrancy flag is ambiguous");
            const auto& stop=before[i+1];
            require(stop.condition(5) && stop.relative(image)==rejected.relative(image),
                "native layout reentrancy rejection differs");
            busy=ins.disp();
        }
    }
    require(active_count==1,"native layout active check missing or ambiguous");
    const auto slot=source.storage(image);image.slot(slot);
    require(slot!=active && slot!=ui_class && active!=ui_class,"native layout storage aliases");
    const auto end=std::max({c.at,return_end,initialize.at});
    require(end>entry && end-entry<=1024,"native layout gate exceeds bound");
    size_t sources{},layouts{};Cursor all(image,entry,end-entry);
    while(all.at<end) {
        const auto ins=all.take();
        if(ins.indirect_call() && ins.base()==rip && ins.storage(image)==slot)++sources;
        if(ins.call() && ins.relative(image)==ui_getter)++layouts;
    }
    require(sources==1 && layouts==2,"native layout has additional or missing predicate/layout calls");
    Site site{entry,compare.at,source.at&~uintptr_t{7}};
    site.edit=Edit::layout_call;site.patch=source.at;site.accepted=ui_getter;
    site.mobile=mobile.at;site.layout=ui_getter;site.native_call=source.at;
    std::optional<Site> rejoin;
    if(source.at-site.word>2) {
        // Do not split an indirect call across atomic words. The aligned UI
        // branch can instead return its equality flag via the existing join.
        site.edit=Edit::layout_return;site.compare=mobile.next();site.patch=rejected.at;
        site.word=rejected.at&~uintptr_t{7};site.accepted=done.at;
        require(rejected.h.len==6,"native layout return needs a near UI rejection branch");
        Site cold_site{entry,cold_compare.at,0};
        cold_site.edit=cold_edge.condition(4)?Edit::layout_rejoin_equal:Edit::layout_rejoin_jump;
        cold_site.patch=cold_edge.at;cold_site.accepted=site.patch;
        cold_site.mobile=again.at;cold_site.layout=ui_getter;cold_site.native_call=source.at;
        const auto width=cold_site.edit==Edit::layout_rejoin_equal?6u:5u;
        require(cold_edge.h.len==width,"native layout rejoin instruction width differs");
        cold_site.word=(cold_edge.next()-4)&~uintptr_t{7};
        cold_site.expected=image.read<uint64_t>(cold_site.word);
        const auto changed=replacement_word(cold_site);
        require(changed.has_value(),"native layout cold operand crosses an atomic word");
        cold_site.replacement=*changed;rejoin=cold_site;
    }
    site.expected=image.read<uint64_t>(site.word);
    const auto replacement=replacement_word(site);
    require(replacement.has_value(),"native layout call cannot be edited in one aligned word");
    site.replacement=*replacement;
    Handler result{site,busy,slot,active,init.relative(image),ui_class};result.rejoin=rejoin;
    remember(image,result.evidence,entry,end-entry);
    // A cold operand can end at the function boundary while its atomic word
    // also contains untouched padding/next-instruction bytes. Own evidence for
    // the complete word before allowing the existing CAS installer to touch it.
    for(const auto* edit:{&result.site,result.rejoin?&*result.rejoin:nullptr})
        if(edit && edit->word+8>end)remember(image,result.evidence,edit->word,8);
    return result;
}
inline bool load_receiver(const x64::Ins& i,int reg,int32_t offset) {
    return i.mov_load() && i.reg()==reg && i.memory(5,offset);
}
inline bool float_move(const x64::Ins& i,int dst,int src) {
    return i.h.opcode==0x0f && i.h.opcode2==0x28 && i.h.modrm_mod==3 && i.reg()==dst && i.rm()==src;
}
inline uintptr_t application(const Image& image,Handler& handler) {
    using namespace x64;
    std::map<uintptr_t,std::vector<CodeEvidence>> matches;
    for(const auto call:calls_to(image,handler.site.gate)) {
        const auto lower=call>128?call-128:0;
        for(uintptr_t entry=(lower+15)&~uintptr_t{15};entry<call;entry+=16)try {
            Cursor c(image,entry,768);
            const auto frame=c.take(),saved=c.take(),stack=c.take(),frame_base=c.take();
            require(frame.push() && frame.stack_reg()==5 && saved.push() && saved.stack_reg()==6 &&
                stack.stack_adjust(true) && stack.imm()>=0x80 && stack.imm()<=0x400 &&
                frame_base.h.opcode==0x8d && frame_base.h.rex_w && frame_base.reg()==5 && frame_base.memory(4,0x80),
                "native layout application frame differs");
            std::vector<Ins> prefix;size_t receivers{};
            while(c.at<call) {
                const auto ins=c.take();prefix.push_back(ins);
                require(!ins.call() && !ins.indirect_call() && !ins.ret() && !ins.jump(),"native layout application has an earlier call/exit");
                if(ins.mov(6,1,true))++receivers;
            }
            require(c.at==call && receivers==1 && prefix.size()>=3,"native layout application receiver missing");
            const auto& flag=prefix[prefix.size()-3];const auto& hot=prefix[prefix.size()-2];
            require(flag.cmp_zero_byte(rip) && hot.condition(5) && prefix.back().mov(1,6,true),
                "native layout application dispatch differs");
            writable(image,flag.storage(image),1);
            for(size_t i=0;i+2<prefix.size();++i)require(!prefix[i].conditional(),"native layout application has an extra conditional");
            const auto invoke=c.take();
            require(invoke.call() && invoke.relative(image)==handler.site.gate && c.take().test(0,true),
                "native layout application gate differs");
            const auto failure=c.take();require(failure.condition(4),"native layout application rejection differs");
            int marker=-1;
            if(handler.busy<0) {
                const auto store=c.take();marker=store.disp();
                require(marker>=0x10 && marker<0x1000 && byte_store(store,6,marker),"native size marker differs");
            }
            require(c.take().mov(1,6,true),"native layout preparation receiver differs");
            const auto saved_receiver=c.take();
            require(saved_receiver.mov_store() && saved_receiver.reg()==6 && saved_receiver.base()==5 && saved_receiver.index()==none,
                "native layout receiver spill differs");
            const auto receiver=saved_receiver.disp();
            require(receiver>=0 && uint64_t(receiver+8)<=stack.imm(),"native layout receiver spill outside frame");
            const auto prepare=c.take();require(prepare.call(),"native layout preparation missing");
            require(load_receiver(c.take(),1,receiver),"native layout factor receiver differs");
            if(handler.busy>=0) {
                require(byte_store(c.take(),1,handler.busy),"native position marker differs");marker=handler.busy;
            }
            const auto first=c.take();require(first.call(),"native layout first factor missing");
            uintptr_t second{};
            if(handler.busy>=0) {
                require(float_move(c.take(),6,0) && load_receiver(c.take(),1,receiver),"native position first factor is not preserved");
                const auto next=c.take();require(next.call(),"native position second factor missing");second=next.relative(image);
            }
            const auto output=c.take();
            require(output.h.opcode==0x8d && output.h.rex_w && output.reg()==1 && output.base()==5 && output.index()==none &&
                output.disp()>=-0x80 && output.disp()<=0x80,"native layout output buffer differs");
            require(load_receiver(c.take(),2,receiver) && float_move(c.take(),2,handler.busy<0?0:6),
                "native layout compute arguments differ");
            if(handler.busy>=0)require(float_move(c.take(),3,0),"native position second factor is not forwarded");
            const auto compute=c.take();require(compute.call(),"native layout computation missing");
            std::vector<Ins> copies;
            while(c.at<failure.relative(image)) {
                const auto ins=c.peek();if(ins.call())break;
                require(copies.size()<32 && !ins.conditional() && !ins.jump() && !ins.indirect_call() && !ins.ret(),
                    "native layout result transport has an extra transfer");
                const bool integer=ins.mov_load() || ins.mov_store() || (ins.h.modrm_mod==3 && (ins.h.opcode==0x89 || ins.h.opcode==0x8b));
                const bool vector=ins.h.opcode==0x0f && (ins.h.opcode2==0x10 || ins.h.opcode2==0x11 || ins.h.opcode2==0x28 || ins.h.opcode2==0x29);
                require(integer || vector,"native layout result transport instruction differs");
                copies.push_back(c.take());
            }
            require(copies.size()>=2 && copies[copies.size()-2].mov(2,5,true) && load_receiver(copies.back(),1,receiver),
                "native layout application arguments differ");
            const auto apply=c.take();require(apply.call(),"native layout apply call missing");
            require(load_receiver(c.take(),0,receiver),"native layout cleanup receiver differs");
            const auto clear=c.take();
            require(clear.h.opcode==0xc6 && clear.h.modrm_reg==0 && clear.memory(0,marker) && clear.imm()==0 &&
                c.at==failure.relative(image),"native layout marker is not cleared before the exit");
            if(handler.busy>=0) {
                const auto restore=c.take();
                require(restore.h.opcode==0x0f && restore.h.opcode2==0x28 && restore.reg()==6 && restore.base()==5 && restore.index()==none,
                    "native position float register restore differs");
            }
            const auto release=c.take(),pop_self=c.take(),pop_frame=c.take();
            require(release.stack_adjust(false) && release.imm()==stack.imm() && pop_self.pop() && pop_self.stack_reg()==6 &&
                pop_frame.pop() && pop_frame.stack_reg()==5 && c.take().ret() && hot.relative(image)==c.at,
                "native layout application exit/dispatch differs");
            std::set<uintptr_t> stages{handler.site.gate,prepare.relative(image),first.relative(image),compute.relative(image),apply.relative(image)};
            require(stages.size()==5 && (!second || stages.insert(second).second),"native layout application stages alias");
            for(auto target:stages)image.code(target);
            std::vector<CodeEvidence> evidence;remember(image,evidence,entry,c.at-entry);
            matches.emplace(call,std::move(evidence));
        }catch(const std::runtime_error&){}
    }
    require(matches.size()==1,"expected one native layout application caller, got "+std::to_string(matches.size()));
    const auto& selected=*matches.begin();
    handler.evidence.insert(handler.evidence.end(),selected.second.begin(),selected.second.end());
    return selected.first;
}
inline Plan plan(const Image& image,std::map<uintptr_t,Handler>& handlers,uintptr_t ui_getter) {
    require(handlers.size()==2,"expected exactly two native layout handlers, got "+std::to_string(handlers.size()));
    Handler *position=nullptr,*size=nullptr;
    for(auto& [entry,current]:handlers) {
        auto& role=current.busy<0?size:position;require(role==nullptr,"native layout roles are ambiguous");role=&current;
    }
    require(position && size && position->source==size->source && position->active==size->active &&
        position->initialize==size->initialize && position->ui_class==size->ui_class,"native layout handlers disagree on sources");
    require(position->site.word!=size->site.word,"native layout patch words alias");
    Plan result;result.sites={position->site,size->site};result.device_slot=position->source;
    for(auto* handler:{position,size})if(handler->rejoin) {
        auto site=*handler->rejoin;site.apply=handler->site.apply;result.sites.push_back(site);
    }
    std::set<uintptr_t> words;
    for(const auto& site:result.sites)require(words.insert(site.word).second,"native layout patch words alias");
    result.evidence=std::move(position->evidence);
    result.evidence.insert(result.evidence.end(),size->evidence.begin(),size->evidence.end());
    // Discovery has already proved this getter's dispatch/owner semantics. Keep
    // its choice core as live installation evidence too, not a hash/RVA oracle.
    remember(image,result.evidence,ui_getter,0x60);
    return result;
}
}

inline Plan discover(const Image& image,uintptr_t ui_getter,uintptr_t initialized,const std::vector<uintptr_t>& references,uintptr_t ui_class=0) {
    std::map<uintptr_t,Gate> gates;
    std::map<uintptr_t,native_layout::Handler> native;
    for(auto call:references) {
        const auto lower=call>512?call-512:0;
        for(uintptr_t entry=(lower+15)&~uintptr_t{15};entry<call;entry+=16)try {
            auto found=gate(image,entry,call,ui_getter,initialized);
            found.site.apply=application(image,found);
            gates.emplace(entry,found);
        }catch(const std::runtime_error&){}
        if(ui_class)for(uintptr_t entry=(lower+15)&~uintptr_t{15};entry<call;entry+=16)try {
            auto found=native_layout::gate(image,entry,call,ui_getter,initialized,ui_class);
            found.site.apply=native_layout::application(image,found);
            native.emplace(entry,std::move(found));
        }catch(const std::runtime_error&){}
    }
    require(gates.empty() || native.empty(),"legacy/native button layout shapes are mixed");
    if(!native.empty())return native_layout::plan(image,native,ui_getter);
    require(gates.size()==2,"expected exactly two validated button layout gates, got "+std::to_string(gates.size()));
    std::optional<Gate> position,size;
    for(const auto& [entry,current]:gates) {
        auto& selected=current.busy<0?size:position;
        require(!selected,"button layout handler roles are ambiguous");selected=current;
    }
    require(position && size && position->device_getter==size->device_getter && position->device_class==size->device_class,
        "button layout handlers do not share a device source");
    require(position->shortcut==size->shortcut && position->initialization_site.has_value()==size->initialization_site.has_value(),
        "button layout handlers disagree on shortcut/initialization shape");
    require(position->site.word!=size->site.word,"button layout patch words alias");
    Plan result{{position->site,size->site},position->device_getter};
    if(position->initialization_site) {
        auto first=*position->initialization_site,second=*size->initialization_site;
        first.apply=position->site.apply;second.apply=size->site.apply;
        result.sites.push_back(first);result.sites.push_back(second);
    }
    std::set<uintptr_t> words;
    for(const auto& site:result.sites)require(words.insert(site.word).second,"button layout patch words alias");
    result.evidence=std::move(position->evidence);
    result.evidence.insert(result.evidence.end(),size->evidence.begin(),size->evidence.end());
    const auto [cache,flag]=cached_device(image,position->device_getter,position->device_class,initialized,result.evidence);
    result.device_cache=cache;result.device_ready=flag;
    return result;
}
inline Resolution resolve(const Image& image,uintptr_t ui_getter,uintptr_t initialized,const std::vector<uintptr_t>& references,uintptr_t ui_class=0) {
    try {return {discover(image,ui_getter,initialized,references,ui_class),{}};}
    // A read failure in this matcher rejects the entire layout correction,
    // never just a candidate. Core capture/discovery must succeed separately.
    catch(const std::exception& ex){return {{},ex.what()};}
}
}
