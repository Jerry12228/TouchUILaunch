// Synthetic IL2CPP exports. This test-only DLL is built beside the isolated
// fixture host, never beside the launcher or in the installation directory.
#include "ap_uiscene.hpp"
#include <atomic>
#include <cstring>
#include <string>
#include <thread>

namespace {
using namespace touchui::ap;
struct Method {
    void* entry;
    const char* name;
    int param_count;
    int result;
};
struct Image {
    const char* name;
    const char* ns;
    const char* klass;
    Method* methods;
    size_t count;
};
int string_type = 14;
int image_token{};
bool mobile_ui = true, mobile_present{}, pc_present = true, translated{}, reenter{}, nested_ok{};
bool throw_lookup{}, ready_thread = true;
int conversions{}, probes{}, created{};
std::u16string language_override = u"Localized/another.prefab";
std::u16string candidate;
std::atomic_bool incompatible{};

__declspec(noinline) void* convert(void* value, const void*) {
    ++conversions;
    return translated ? &language_override : value;
}

Method assets[] = {
    {reinterpret_cast<void*>(&convert), "ConvertLangLocation", 1, 14},
    {nullptr, "GetLocationPackage", 1, 18},
    {nullptr, "GetLocationPackage", 1, 18},
};
Method config[] = {{nullptr, "get_IsMobilePlatformForUI", 0, 2}};
Image precompile{"AzurPrecompile.dll", "Lens.Framework", "AzurAssets", assets, 2};
Image shell{"AzurShell.dll", "Lens.Framework.Managers", "AppConfigManager", config, 1};
const void* assemblies[]{&precompile, &shell};

void* dispatch(std::u16string& location) {
    auto fn = reinterpret_cast<decltype(&convert)>(assets[0].entry);
    return fn(&location, &assets[0]);
}
}

#define EXPORT extern "C" __declspec(dllexport)
// A data-only atlas marker for the owned launcher integration test.
extern "C" {
__declspec(dllexport) uint8_t fixture_atlas[] = {
    0xC7, 0x40, 0x20, 0xFC, 0, 0, 0, 0x48, 0x8B, 0x05, 1, 2, 3, 4,
    0x48, 0x8B, 0x88, 0xB8, 0, 0, 0, 0xC7, 0x41, 0x24, 6, 0, 0, 0
};
}
EXPORT bool fixture_aligned() {
    return fixture_atlas[3] == 0 && fixture_atlas[4] == 1 && fixture_atlas[24] == 4;
}
EXPORT void* il2cpp_domain_get() { return &image_token; }
EXPORT const void** il2cpp_domain_get_assemblies(void*, size_t* count) {
    *count = std::size(assemblies);
    return assemblies;
}
EXPORT void* il2cpp_assembly_get_image(const void* img) { return const_cast<void*>(img); }
EXPORT const char* il2cpp_image_get_name(Image* img) { return img->name; }
EXPORT void* il2cpp_class_from_name(Image* img, const char* ns, const char* name) {
    return std::strcmp(img->ns, ns) == 0 && std::strcmp(img->klass, name) == 0 ? img : nullptr;
}
EXPORT const void* il2cpp_class_get_methods(Image* img, void** it) {
    const auto i = reinterpret_cast<size_t>(*it);
    if (i >= img->count + (&precompile == img && incompatible.load() ? 1 : 0)) return nullptr;
    *it = reinterpret_cast<void*>(i + 1);
    return &img->methods[i];
}
EXPORT const char* il2cpp_method_get_name(const Method* method) { return method->name; }
EXPORT uint32_t il2cpp_method_get_param_count(const Method* method) { return method->param_count; }
EXPORT const void* il2cpp_method_get_param(const Method*, uint32_t) { return &string_type; }
EXPORT const void* il2cpp_method_get_return_type(const Method* method) { return &method->result; }
EXPORT bool il2cpp_method_is_instance(const void*) { return false; }
EXPORT bool il2cpp_method_is_generic(const void*) { return false; }
EXPORT bool il2cpp_type_is_byref(const void*) { return false; }
EXPORT int il2cpp_type_get_type(const int* type) { return *type; }
EXPORT void* il2cpp_class_from_type(const int* type) { return *type == 18 ? &image_token : nullptr; }
EXPORT const char* il2cpp_class_get_name(void*) { return "ResourcePackage"; }
EXPORT const char* il2cpp_class_get_namespace(void*) { return "YooAsset"; }
EXPORT void* il2cpp_object_unbox(void* box) { return box; }
EXPORT void* il2cpp_thread_current() { return ready_thread ? &image_token : nullptr; }
EXPORT int32_t il2cpp_string_length(std::u16string* value) { return static_cast<int32_t>(value->size()); }
EXPORT const char16_t* il2cpp_string_chars(std::u16string* value) { return value->data(); }
EXPORT void* il2cpp_string_new_utf16(const char16_t* text, int32_t count) {
    ++created;
    candidate.assign(text, count);
    return &candidate;
}
EXPORT void* il2cpp_runtime_invoke(const void* method, void*, void** args, void** error) {
    if (method == &config[0]) return &mobile_ui;
    if (method != &assets[1] || !args || !args[0] || throw_lookup) {
        *error = &image_token;
        return nullptr;
    }
    ++probes;
    auto& path = *static_cast<std::u16string*>(args[0]);
    if (reenter) {
        reenter = false;
        nested_ok = dispatch(path) == &path;
    }
    const bool present = path.find(u"/Mobile/") != path.npos ? mobile_present : pc_present;
    return present ? &image_token : nullptr;
}

EXPORT void fixture_ambiguous(bool value) { incompatible.store(value); }

EXPORT int fixture_check() {
    // Drive the actual production callback. There is no page or game engine.
    for (const auto& scene : scenes) {
        for (auto prefix : {std::u16string_view{}, asset_root}) {
            std::u16string path(prefix);
            path += scene.mobile;
            const auto expected = std::u16string(prefix) + std::u16string(scene.desktop);
            conversions = probes = created = 0;
            for (int i = 0; i < 10; ++i)
                if (dispatch(path) != &candidate || candidate != expected) return 1;
            if (conversions != 10 || probes != 20 || created != 10) return 2;
            mobile_present = true;
            if (dispatch(path) != &path || probes != 21 || created != 10) return 3;
            mobile_present = false;
            pc_present = false;
            if (dispatch(path) != &path || probes != 23) return 4;
            pc_present = true;
            translated = true;
            if (dispatch(path) != &language_override || probes != 23) return 5;
            translated = false;
            mobile_ui = false;
            if (dispatch(path) != &path || probes != 23) return 6;
            mobile_ui = true;
            throw_lookup = true;
            if (dispatch(path) != &path) return 7;
            throw_lookup = false;
            ready_thread = false;
            if (dispatch(path) != &path || probes != 23) return 8;
            ready_thread = true;
            void* background{};
            std::thread worker([&] { background = dispatch(path); });
            worker.join();
            if (background != &path || probes != 23) return 9;
            nested_ok = false;
            reenter = true;
            if (dispatch(path) != &candidate || !nested_ok || probes != 25) return 10;
            std::u16string other = path + u".bak";
            if (dispatch(other) != &other || probes != 25) return 11;
        }
    }
    return 0;
}
