#pragma once
#include "ef_runtime.hpp"
#include <MinHook.h>
#include <atomic>
#include <string_view>

namespace touchui::ef {
struct ButtonLayoutContract {
    void* valid{};
    void* visible{};
    void* query{};
};

inline std::optional<ButtonLayoutContract> resolve_button_layout(const Api& api) {
    require(api.string_length&&api.string_chars&&api.string_new&&api.gc_wbarrier_set_field,
        "EF: HUD layout string/write-barrier exports unavailable");
    auto domain=api.domain_get();if(!domain)return {};
    size_t count{};auto assemblies=api.domain_get_assemblies(domain,&count);
    require(count<=4096,"EF: invalid HUD layout assembly count");
    if(!assemblies||!count)return {};
    void* image{};
    for(size_t i=0;i<count;++i) {
        auto candidate=api.assembly_get_image(assemblies[i]);
        if(candidate&&common_image(api.image_get_name(candidate))) {
            require(!image||image==candidate,"EF: ambiguous HUD layout Common.Beyond image");image=candidate;
        }
    }
    if(!image)return {};
    auto setting=api.class_from_name(image,"Beyond","GameSetting");
    require(setting!=nullptr,"EF: HUD layout GameSetting class unavailable");
    void* context{};void* iterator{};
    while(auto nested=api.class_get_nested_types(setting,&iterator)) {
        if(text_equal(api.class_get_name(nested),"RuleContext")) {
            require(!context,"EF: ambiguous setting RuleContext");context=nested;
        }
    }
    require(context!=nullptr,"EF: HUD layout RuleContext unavailable");
    auto resolve_method=[&](void* klass,const char* name,bool instance,uint32_t parameters) {
        const void* found{};void* it{};
        while(auto method=api.class_get_methods(klass,&it)) {
            if(!text_equal(api.method_get_name(method),name)||api.method_is_instance(method)!=instance||
                api.method_is_generic(method)||api.method_get_param_count(method)!=parameters||
                api.type_get_type(api.method_get_return_type(method))!=0x02||
                api.type_is_byref(api.method_get_return_type(method)))continue;
            bool matches=true;
            for(uint32_t p=0;p<parameters;++p) {
                auto type=api.method_get_param(method,p);
                matches=matches&&api.type_get_type(type)==0x0e&&api.type_is_byref(type)==(p==1);
            }
            if(!matches)continue;
            require(!found,"EF: ambiguous HUD layout method contract");found=method;
        }
        require(found!=nullptr,"EF: HUD layout method signature unavailable");
        return method_entry(api,found);
    };
    ButtonLayoutContract c{resolve_method(setting,"_IsSettingItemValidByRule",false,1),
        resolve_method(setting,"IsSettingItemVisible",false,1),resolve_method(context,"TryGetValue",true,2)};
    require(c.valid!=c.visible&&c.valid!=c.query&&c.visible!=c.query,"EF: HUD layout method entries alias");
    return c;
}

// Only the original rule evaluation for this one item gets a mobile
// UserPlatform value. The real DeviceInfo/platform, rule context dictionaries,
// other setting items, custom validator and original rule results are retained.
class ButtonLayoutHooks {
    using Gate=bool(*)(void*,const void*);
    using Query=bool(*)(void*,void*,void**,const void*);
    using Logger=void(*)(const char*);
    inline static const Api* api_{};
    inline static Contract input_{};
    inline static Gate original_valid_{},original_visible_{};
    inline static Query original_query_{};
    inline static std::atomic_bool enabled_{};
    inline static std::atomic_uint reports_{};
    inline static DWORD thread_{};
    inline static Logger logger_{};
    inline static thread_local bool scope_{};
    ButtonLayoutContract contract_{};
    bool owns_init_{},attempted_{};
    std::array<bool,3> created_{};
    static void note(const char* text)noexcept {try {if(logger_)logger_(text);}catch(...){}}
    static bool equals(void* string,std::u16string_view text) {
        if(!string||api_->string_length(string)!=static_cast<int32_t>(text.size()))return false;
        const auto chars=api_->string_chars(string);
        return chars&&std::char_traits<char16_t>::compare(chars,text.data(),text.size())==0;
    }
    static void fault()noexcept {
        if(enabled_.exchange(false,std::memory_order_acq_rel))
            note("HUD button layout: runtime access failed; hooks now forward original calls");
    }
    static bool eligible(void* id) {
        __try {
            if(!enabled_.load(std::memory_order_acquire)||GetCurrentThreadId()!=thread_||!api_->thread_current()||
                !equals(id,u"controller_goto_hud_layout"))return false;
            int32_t current{};api_->field_static_get_value(input_.input_field,&current);
            return current==input_.touch;
        } __except(EXCEPTION_EXECUTE_HANDLER) {fault();return false;}
    }
    struct Scope {
        bool previous=scope_;
        explicit Scope(bool active){scope_=active;}
        ~Scope(){scope_=previous;}
    };
    static bool valid(void* id,const void* method) {
        Scope scope(eligible(id));return original_valid_(id,method);
    }
    static bool visible(void* id,const void* method) {
        Scope scope(eligible(id));return original_visible_(id,method);
    }
    static void replace_platform(void* key,void** result) {
        __try {
            if(!enabled_.load(std::memory_order_acquire)||!scope_||!result||!equals(key,u"UserPlatform")||
                !equals(*result,u"WindowsPlayer"))return;
            // Allocate only for a matching query. The output is rooted by the
            // caller; no managed reference is retained in native static state.
            if(auto android=api_->string_new("Android")) {
                api_->gc_wbarrier_set_field(nullptr,result,android);
                if(reports_.fetch_add(1,std::memory_order_relaxed)<8)
                    note("HUD button layout: scoped UserPlatform=Android for controller_goto_hud_layout");
            }
        } __except(EXCEPTION_EXECUTE_HANDLER) {fault();}
    }
    static bool query(void* instance,void* key,void** result,const void* method) {
        const bool found=original_query_(instance,key,result,method);
        if(found)replace_platform(key,result);
        return found;
    }
public:
    bool install(const Api& api,const Contract& input,Logger logger) {
        require(!attempted_,"EF: duplicate HUD layout hook attempt");
        auto contract=resolve_button_layout(api);if(!contract)return false;
        require(api.thread_current()&&input.input_field,"EF: HUD layout installation requires attached window thread");
        require(!original_valid_&&!original_visible_&&!original_query_,"EF: HUD layout hooks already have an owner");
        attempted_=true;api_=&api;input_=input;contract_=*contract;logger_=logger;thread_=GetCurrentThreadId();
        enabled_.store(false,std::memory_order_release);reports_.store(0);
        const auto initialized=MH_Initialize();owns_init_=initialized==MH_OK;
        require(initialized==MH_OK||initialized==MH_ERROR_ALREADY_INITIALIZED,"EF: HUD layout hook initialization failed");
        const std::array entries{contract_.valid,contract_.visible,contract_.query};
        const std::array detours{reinterpret_cast<void*>(&valid),reinterpret_cast<void*>(&visible),reinterpret_cast<void*>(&query)};
        const std::array originals{reinterpret_cast<void**>(&original_valid_),reinterpret_cast<void**>(&original_visible_),
            reinterpret_cast<void**>(&original_query_)};
        for(size_t i=0;i<entries.size();++i) {
            require(MH_CreateHook(entries[i],detours[i],originals[i])==MH_OK,"EF: cannot prepare HUD layout hook");created_[i]=true;
        }
        // Publish behavior only after all detours are live. A partial install
        // remains pass-through with resident trampolines, like EF pointer hooks.
        for(auto entry:entries)require(MH_EnableHook(entry)==MH_OK,"EF: cannot enable HUD layout hook");
        enabled_.store(true,std::memory_order_release);
        note("HUD button layout: scoped setting rules ready; editor/save/load remain game-owned");return true;
    }
    void deactivate()noexcept {enabled_.store(false,std::memory_order_release);}
    // Fixtures only, once all callers have stopped. Production pins callbacks.
    void remove_fixture() {
        if(!attempted_)return;
        deactivate();const std::array entries{contract_.valid,contract_.visible,contract_.query};
        for(size_t i=0;i<entries.size();++i) {
            if(!created_[i])continue;
            const auto disabled=MH_DisableHook(entries[i]);
            require(disabled==MH_OK||disabled==MH_ERROR_DISABLED,"EF HUD fixture: disable failed");
            require(MH_RemoveHook(entries[i])==MH_OK,"EF HUD fixture: removal failed");
        }
        if(owns_init_)require(MH_Uninitialize()==MH_OK,"EF HUD fixture: MinHook cleanup failed");
        original_valid_=original_visible_=nullptr;original_query_=nullptr;api_=nullptr;logger_=nullptr;
        created_={};owns_init_=attempted_=false;scope_=false;
    }
};
}
