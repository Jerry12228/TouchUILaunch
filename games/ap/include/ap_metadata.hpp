#pragma once

#include "win_util.hpp"
#include <cstring>
#include <optional>

namespace touchui::ap {

inline void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

inline bool same(const char* a, const char* b) {
    return a && b && std::strcmp(a, b) == 0;
}

struct Api {
    void* (*domain_get)(){};
    const void** (*domain_get_assemblies)(void*, size_t*){};
    void* (*assembly_get_image)(const void*){};
    const char* (*image_get_name)(void*){};
    void* (*class_from_name)(void*, const char*, const char*){};
    const void* (*class_get_methods)(void*, void**){};
    const char* (*method_get_name)(const void*){};
    uint32_t (*method_get_param_count)(const void*){};
    const void* (*method_get_param)(const void*, uint32_t){};
    const void* (*method_get_return_type)(const void*){};
    bool (*method_is_instance)(const void*){};
    bool (*method_is_generic)(const void*){};
    int (*type_get_type)(const void*){};
    bool (*type_is_byref)(const void*){};
    void* (*class_from_type)(const void*){};
    const char* (*class_get_name)(void*){};
    const char* (*class_get_namespace)(void*){};
    void* (*runtime_invoke)(const void*, void*, void**, void**){};
    void* (*object_unbox)(void*){};
    void* (*thread_current)(){};
    int32_t (*string_length)(void*){};
    const char16_t* (*string_chars)(void*){};
    void* (*string_new_utf16)(const char16_t*, int32_t){};

    static Api bind(HMODULE module) {
        Api a;
#define AP_EXPORT(member) \
        a.member = reinterpret_cast<decltype(a.member)>(GetProcAddress(module, "il2cpp_" #member)); \
        require(a.member != nullptr, "AP: missing il2cpp_" #member)
        AP_EXPORT(domain_get); AP_EXPORT(domain_get_assemblies); AP_EXPORT(assembly_get_image);
        AP_EXPORT(image_get_name); AP_EXPORT(class_from_name); AP_EXPORT(class_get_methods);
        AP_EXPORT(method_get_name); AP_EXPORT(method_get_param_count); AP_EXPORT(method_get_param);
        AP_EXPORT(method_get_return_type); AP_EXPORT(method_is_instance); AP_EXPORT(method_is_generic);
        AP_EXPORT(type_get_type); AP_EXPORT(type_is_byref); AP_EXPORT(class_from_type);
        AP_EXPORT(class_get_name); AP_EXPORT(class_get_namespace); AP_EXPORT(runtime_invoke);
        AP_EXPORT(object_unbox); AP_EXPORT(thread_current); AP_EXPORT(string_length);
        AP_EXPORT(string_chars); AP_EXPORT(string_new_utf16);
#undef AP_EXPORT
        return a;
    }
};

struct SceneMethods {
    void* convert_entry;
    const void* package;
    const void* mobile_ui;
};

enum class ResultType : int { Boolean = 2, String = 14, Package = 18 };

inline const void* find_method(const Api& api, void* klass, const char* name, ResultType result) {
    void* it{};
    const void* found{};
    const uint32_t count = result == ResultType::Boolean ? 0 : 1;
    while (auto method = api.class_get_methods(klass, &it)) {
        if (!same(api.method_get_name(method), name) || api.method_is_instance(method) ||
            api.method_is_generic(method) || api.method_get_param_count(method) != count) continue;
        if (count) {
            auto param = api.method_get_param(method, 0);
            if (!param || api.type_is_byref(param) ||
                api.type_get_type(param) != static_cast<int>(ResultType::String)) continue;
        }
        auto type = api.method_get_return_type(method);
        if (!type || api.type_is_byref(type) || api.type_get_type(type) != static_cast<int>(result)) continue;
        if (result == ResultType::Package) {
            auto cls = api.class_from_type(type);
            if (!cls || !same(api.class_get_namespace(cls), "YooAsset") ||
                !same(api.class_get_name(cls), "ResourcePackage")) continue;
        }
        require(!found, "AP: ambiguous scene method");
        found = method;
    }
    require(found != nullptr, name);
    return found;
}

inline std::optional<SceneMethods> resolve_scenes(const Api& api, HMODULE module) {
    auto domain = api.domain_get();
    if (!domain) return {};
    size_t count{};
    const auto assemblies = api.domain_get_assemblies(domain, &count);
    if (!assemblies || !count) return {};
    require(count <= 4096, "AP: invalid assembly count");
    void* precompile{};
    void* shell{};
    for (size_t i = 0; i < count; ++i) {
        auto image = assemblies[i] ? api.assembly_get_image(assemblies[i]) : nullptr;
        if (!image) continue;
        auto name = api.image_get_name(image);
        if (same(name, "AzurPrecompile.dll") || same(name, "AzurPrecompile")) {
            require(!precompile || precompile == image, "AP: duplicate AzurPrecompile");
            precompile = image;
        }
        if (same(name, "AzurShell.dll") || same(name, "AzurShell")) {
            require(!shell || shell == image, "AP: duplicate AzurShell");
            shell = image;
        }
    }
    if (!precompile || !shell) return {};
    auto assets = api.class_from_name(precompile, "Lens.Framework", "AzurAssets");
    auto config = api.class_from_name(shell, "Lens.Framework.Managers", "AppConfigManager");
    require(assets && config, "AP: missing AzurAssets or AppConfigManager");
    auto convert = find_method(api, assets, "ConvertLangLocation", ResultType::String);
    auto package = find_method(api, assets, "GetLocationPackage", ResultType::Package);
    auto mobile = find_method(api, config, "get_IsMobilePlatformForUI", ResultType::Boolean);

    // IL2CPP MethodInfo starts with methodPointer on the supported Windows ABI.
    void* entry{};
    std::memcpy(&entry, convert, sizeof(entry));
    MEMORY_BASIC_INFORMATION info{};
    require(executable_pointer(entry) && VirtualQuery(entry, &info, sizeof(info)) == sizeof(info) &&
            info.Type == MEM_IMAGE && info.AllocationBase == module, "AP: invalid location converter entry");
    return SceneMethods{entry, package, mobile};
}

} // namespace touchui::ap
