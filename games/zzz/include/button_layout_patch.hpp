#pragma once
#include "button_layout.hpp"
#include <windows.h>

namespace touchui::zzz {
// The policy permits fault injection against owned fixtures. Production uses
// only these Windows calls; no process suspension, forced store or disk write.
struct ButtonLayoutMemory {
    static bool query(uintptr_t address,MEMORY_BASIC_INFORMATION& region) {
        return VirtualQuery(reinterpret_cast<const void*>(address),&region,sizeof(region))==sizeof(region);
    }
    static bool read(uintptr_t address,std::span<uint8_t> bytes) {
        SIZE_T count{};
        return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),bytes.data(),bytes.size(),&count) && count==bytes.size();
    }
    static bool protect(uintptr_t address,DWORD desired,DWORD& old) {
        return VirtualProtect(reinterpret_cast<void*>(address),8,desired,&old)!=FALSE;
    }
    static bool flush(uintptr_t address) {
        return FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<const void*>(address),8)!=FALSE;
    }
    static bool exchange(uintptr_t address,uint64_t expected,uint64_t desired,uint64_t& previous) {
        // A page can become inaccessible after VirtualProtect. Handle only
        // memory faults; never force access, suspend threads or use a raw store.
        __try {
            previous=static_cast<uint64_t>(InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(address),
                static_cast<LONG64>(desired),static_cast<LONG64>(expected)));
            return true;
        } __except((GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION || GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR)?
            EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH) {return false;}
    }
};
template<class Memory=ButtonLayoutMemory> class BasicButtonLayoutPatch {
    struct State {
        bool owned{},protection_pending{},flush_pending{},abandoned{};
        DWORD protection{};
    };
    discovery::button_layout::Plan plan_{};
    uintptr_t base_{};
    std::vector<State> states_;
    bool conflict_{};
    static bool executable(DWORD protection) {
        return !(protection&(PAGE_GUARD|PAGE_NOACCESS)) &&
            (protection==PAGE_EXECUTE_READ || protection==PAGE_EXECUTE_READWRITE || protection==PAGE_EXECUTE_WRITECOPY);
    }
    static bool region(uintptr_t base,uintptr_t rva,size_t size,MEMORY_BASIC_INFORMATION& result) {
        if(!base || !size || rva>UINTPTR_MAX-base || size>UINTPTR_MAX-(base+rva))return false;
        if(!Memory::query(base+rva,result) || result.AllocationBase!=reinterpret_cast<void*>(base) || result.State!=MEM_COMMIT ||
            !executable(result.Protect))return false;
        const auto start=reinterpret_cast<uintptr_t>(result.BaseAddress);
        return base+rva>=start && base+rva-start<result.RegionSize && size<=result.RegionSize-(base+rva-start);
    }
    static bool read(uintptr_t base,uintptr_t rva,std::span<uint8_t> bytes) {
        if(!base || rva>UINTPTR_MAX-base || bytes.size()>UINTPTR_MAX-(base+rva))return false;
        size_t done{};
        while(done<bytes.size()) {
            MEMORY_BASIC_INFORMATION part{};
            if(!region(base,rva+done,1,part))return false;
            const auto available=part.RegionSize-(base+rva+done-reinterpret_cast<uintptr_t>(part.BaseAddress));
            const auto length=std::min(available,bytes.size()-done);
            if(!Memory::read(base+rva+done,bytes.subspan(done,length)))return false;
            done+=length;
        }
        return true;
    }
    static bool word(uintptr_t base,uintptr_t rva,uint64_t& value) {
        return rva%8==0 && read(base,rva,{reinterpret_cast<uint8_t*>(&value),8});
    }
    bool finish(size_t index) {
        auto& state=states_[index];const auto at=base_+plan_.sites[index].word;
        if(state.flush_pending && Memory::flush(at))state.flush_pending=false;
        if(state.protection_pending) {
            MEMORY_BASIC_INFORMATION current{};
            // Only return the temporary RWX protection we installed. A later
            // owner's protection must never be forced back to our saved value.
            if(Memory::query(at,current) && current.AllocationBase==reinterpret_cast<void*>(base_) && current.State==MEM_COMMIT) {
                if(current.Protect==state.protection)state.protection_pending=false;
                else if(current.Protect==PAGE_EXECUTE_READWRITE) {
                    DWORD old{};
                    if(Memory::protect(at,state.protection,old))state.protection_pending=false;
                } else {state.protection_pending=false;state.owned=false;state.abandoned=true;conflict_=true;}
            }
        }
        return !state.flush_pending && !state.protection_pending;
    }
    bool exchange(size_t index,bool installing) {
        auto& state=states_[index];const auto& site=plan_.sites[index];
        if(!finish(index) || state.abandoned)return false;
        const auto expected=installing?site.expected:site.replacement;
        const auto desired=installing?site.replacement:site.expected;
        uint64_t value{};MEMORY_BASIC_INFORMATION current{};
        if(!word(base_,site.word,value))return false;
        if(value!=expected){state.owned=false;conflict_=true;return false;}
        if(!region(base_,site.word,8,current))return false;
        if(!installing && current.Protect!=state.protection) {
            state.owned=false;state.abandoned=true;conflict_=true;return false;
        }
        // Do not reopen pages after a competing writer revoked executability.
        DWORD old{};
        if(!Memory::protect(base_+site.word,PAGE_EXECUTE_READWRITE,old))return false;
        state.protection=old;state.protection_pending=true;
        if(!executable(old) || old!=current.Protect){finish(index);return false;}
        uint64_t previous{};
        const bool accessible=Memory::exchange(base_+site.word,expected,desired,previous);
        const bool changed=accessible && previous==expected;
        if(changed){state.owned=installing;state.flush_pending=true;}
        else if(accessible){state.owned=false;conflict_=true;}
        const bool complete=finish(index);
        return changed && complete;
    }
    static bool valid_native(const discovery::button_layout::Plan& plan) {
        using namespace discovery::button_layout;
        if(plan.sites.size()<2 || plan.sites.size()>4 || plan.evidence.empty() || plan.evidence.size()>16 ||
            !plan.device_slot || plan.device_slot%8 || plan.device_getter || plan.device_cache || plan.device_ready ||
            plan.sites[0].gate==plan.sites[1].gate)return false;
        const auto bytes=[&](uintptr_t at,size_t length)->std::span<const uint8_t> {
            for(const auto& evidence:plan.evidence)if(at>=evidence.rva && at-evidence.rva<=evidence.bytes.size() &&
                length<=evidence.bytes.size()-(at-evidence.rva))
                return std::span<const uint8_t>(evidence.bytes).subspan(at-evidence.rva,length);
            return {};
        };
        const auto target=[](uintptr_t at,size_t length,std::span<const uint8_t> instruction) {
            int32_t delta{};std::memcpy(&delta,instruction.data()+length-4,4);
            return int64_t(at)+int64_t(length)+delta;
        };
        std::set<uintptr_t> words,joined;
        for(size_t index=0;index<plan.sites.size();++index) {
            const auto& site=plan.sites[index];
            if(!site.gate || !site.apply || !site.mobile || !site.layout || !site.native_call ||
                site.gate>=site.mobile || site.gate>=site.native_call || site.gate>=site.patch ||
                site.mobile-site.gate>1024 || site.native_call-site.gate>1024 || site.patch-site.gate>1024 ||
                !words.insert(site.word).second)return false;
            const auto word=bytes(site.word,8),compare=bytes(site.compare,3),mobile=bytes(site.mobile,8),native=bytes(site.native_call,13);
            uint64_t expected{};if(word.size()!=8)return false;std::memcpy(&expected,word.data(),8);
            if(expected!=site.expected || compare.size()!=3 || compare[0]!=0x83 || compare[1]!=0xf8 || compare[2]!=1 ||
                mobile.size()!=8 || mobile[0]!=0xe8 || target(site.mobile,5,mobile)!=int64_t(site.layout) ||
                mobile[5]!=0x83 || mobile[6]!=0xf8 || mobile[7]!=1 || native.size()!=13 ||
                native[0]!=0xff || native[1]!=0x15 || target(site.native_call,6,native)!=int64_t(plan.device_slot) ||
                native[6]!=0x83 || native[7]!=0xf8 || native[8]!=1 ||
                native[9]!=0x40 || native[10]!=0x0f || native[11]!=0x94 || native[12]!=0xc6 ||
                bytes(site.layout,0x60).empty())return false;
            const auto replacement=discovery::button_layout::replacement_word(site);
            if(!replacement || *replacement!=site.replacement)return false;
            if(index<2) {
                if(site.mobile>=site.native_call)return false;
                if(site.edit==Edit::layout_call) {
                    if(site.patch!=site.native_call || site.compare!=site.patch+6 || site.accepted!=site.layout)return false;
                } else if(site.edit==Edit::layout_return) {
                    const auto branch=bytes(site.patch,6),join=bytes(site.accepted,1);
                    if(site.compare!=site.mobile+5 || site.patch!=site.compare+3 || site.accepted!=site.native_call+13 ||
                        branch.size()!=6 || branch[0]!=0x0f || branch[1]!=0x85 ||
                        join.empty() || (join[0]!=0xe9 && join[0]!=0xeb))return false;
                } else return false;
            } else {
                const Site* primary=nullptr;
                for(size_t i=0;i<2;++i)if(plan.sites[i].gate==site.gate)primary=&plan.sites[i];
                if(!primary || primary->edit!=Edit::layout_return || primary->apply!=site.apply ||
                    primary->native_call!=site.native_call || primary->layout!=site.layout || site.accepted!=primary->patch ||
                    site.mobile<=site.native_call || site.compare!=site.mobile+5 || !joined.insert(site.gate).second)return false;
                if(site.edit==Edit::layout_rejoin_equal) {
                    const auto instruction=bytes(site.patch,6);
                    if(site.patch!=site.compare+3 || instruction.size()!=6 || instruction[0]!=0x0f || instruction[1]!=0x84 ||
                        target(site.patch,6,instruction)!=int64_t(site.native_call))return false;
                } else if(site.edit==Edit::layout_rejoin_jump) {
                    const auto instruction=bytes(site.patch,5);
                    if((site.patch!=site.compare+5 && site.patch!=site.compare+9) || instruction.size()!=5 || instruction[0]!=0xe9 ||
                        target(site.patch,5,instruction)!=int64_t(site.native_call))return false;
                } else return false;
            }
        }
        for(size_t i=0;i<2;++i)if((plan.sites[i].edit==Edit::layout_return)!=joined.contains(plan.sites[i].gate))return false;
        return true;
    }
    static bool valid(const discovery::button_layout::Plan& plan) {
        if(plan.device_slot)return valid_native(plan);
        if((plan.sites.size()!=2 && plan.sites.size()!=4) || plan.evidence.empty() || plan.evidence.size()>16 ||
            plan.sites[0].gate==plan.sites[1].gate)return false;
        std::set<uintptr_t> words;
        for(size_t index=0;index<plan.sites.size();++index) {
            const auto& site=plan.sites[index];
            if(index<2 && site.edit!=discovery::button_layout::Edit::comparison)return false;
            if(!site.gate || !site.apply || site.gate>=site.compare || site.compare-site.gate>1024 ||
                site.patch<site.compare || site.patch-site.compare>3 || site.word!=(site.patch&~uintptr_t{7}) ||
                !words.insert(site.word).second)return false;
            if(site.edit==discovery::button_layout::Edit::equal_branch &&
                (site.accepted<=site.gate || site.accepted>=site.compare))return false;
            const auto replacement=discovery::button_layout::replacement_word(site);
            if(!replacement || *replacement!=site.replacement)return false;
            bool covered{},comparison_covered{};
            for(const auto& evidence:plan.evidence)if(evidence.rva<=site.word && site.word-evidence.rva<=evidence.bytes.size() &&
                8<=evidence.bytes.size()-(site.word-evidence.rva)) {
                uint64_t expected{};std::memcpy(&expected,evidence.bytes.data()+site.word-evidence.rva,8);
                if(expected==site.expected)covered=true;
            }
            for(const auto& evidence:plan.evidence)if(evidence.rva<=site.compare && site.compare-evidence.rva<=evidence.bytes.size() &&
                3<=evidence.bytes.size()-(site.compare-evidence.rva)) {
                const auto offset=site.compare-evidence.rva;
                if(evidence.bytes[offset]==0x83 && evidence.bytes[offset+1]==0xf8 && evidence.bytes[offset+2]==1)comparison_covered=true;
            }
            if(!covered || !comparison_covered)return false;
        }
        if(plan.sites.size()==4)for(size_t i=0;i<2;++i)
            if(plan.sites[i+2].gate!=plan.sites[i].gate || plan.sites[i+2].apply!=plan.sites[i].apply ||
                plan.sites[i+2].compare<=plan.sites[i].compare)return false;
        return true;
    }
public:
    // Read-only structural/evidence check. install() additionally verifies live
    // allocation, permissions and bytes before any conditional mutation.
    static bool accepts_plan(const discovery::button_layout::Plan& plan){return valid(plan);}
    BasicButtonLayoutPatch()=default;
    BasicButtonLayoutPatch(const BasicButtonLayoutPatch&)=delete;
    BasicButtonLayoutPatch& operator=(const BasicButtonLayoutPatch&)=delete;
    ~BasicButtonLayoutPatch(){restore();}
    bool has_pending()const {
        for(const auto& state:states_)if(state.owned || state.protection_pending || state.flush_pending)return true;
        return false;
    }
    bool installed()const {
        if(states_.empty())return false;
        for(const auto& state:states_)if(!state.owned || state.protection_pending || state.flush_pending)return false;
        return true;
    }
    bool intact()const {
        if(!installed())return false;
        for(size_t i=0;i<states_.size();++i) {
            const auto& site=plan_.sites[i];uint64_t value{};MEMORY_BASIC_INFORMATION current{};
            if(!region(base_,site.word,8,current) || current.Protect!=states_[i].protection ||
                !word(base_,site.word,value) || value!=site.replacement)return false;
        }
        return true;
    }
    bool install(uintptr_t base,const discovery::button_layout::Plan& plan) {
        if(has_pending() || !valid(plan))return false;
        // Validate all semantic evidence before the first mutation. The only
        // later writes remain conditional exchanges of the exact bounded words.
        for(const auto& evidence:plan.evidence) {
            if(evidence.bytes.empty() || evidence.bytes.size()>1024)return false;
            std::vector<uint8_t> live(evidence.bytes.size());
            if(!read(base,evidence.rva,live) || live!=evidence.bytes)return false;
        }
        for(const auto& site:plan.sites){uint64_t value{};if(!word(base,site.word,value) || value!=site.expected)return false;}
        base_=base;plan_=plan;states_=std::vector<State>(plan.sites.size());conflict_=false;
        for(size_t i=0;i<states_.size();++i)if(!exchange(i,true)){restore();return false;}
        return true;
    }
    bool restore() {
        for(size_t i=states_.size();i-->0;) {
            if(states_[i].owned)exchange(i,false);
            else finish(i);
        }
        return !has_pending() && !conflict_;
    }
};
using ButtonLayoutPatch=BasicButtonLayoutPatch<>;
}
