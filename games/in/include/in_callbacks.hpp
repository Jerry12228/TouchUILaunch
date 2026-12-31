#pragma once
#include "in_discovery.hpp"
#include "in_lua_probe.hpp"
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

namespace touchui::in::callbacks {

// Matches UE5 FString / TArray<TCHAR> ABI on Windows x64.
struct UeFString {
    wchar_t* data{};
    int32_t num{};
    int32_t max{};
};

// Rewrites an existing UE-allocated FString in place without calling any custom
// allocator, so UE's FMemory::Free remains 100% valid.
// "Windows" has num=8 (7 chars + NUL) and max>=8; "Android" (num=8) and "IOS" (num=4)
// both fit in place without reallocation.
inline bool rewrite_platform_fstring_in_place(UeFString* value, std::wstring_view replacement,
    std::wstring_view expected_original = L"Windows") {
    if (!value || !value->data || value->num <= 0 || value->max < value->num)
        return false;
    if (!discovery::writable_range(reinterpret_cast<uintptr_t>(value->data), static_cast<size_t>(value->max) * sizeof(wchar_t)))
        return false;
    if (!expected_original.empty()) {
        const size_t expected_num = expected_original.size() + 1;
        if (static_cast<size_t>(value->num) != expected_num)
            return false;
        if (std::wcsncmp(value->data, expected_original.data(), expected_original.size()) != 0 ||
            value->data[expected_original.size()] != L'\0')
            return false;
    }
    const int32_t needed = static_cast<int32_t>(replacement.size() + 1);
    if (needed > value->max)
        return false;
    std::memcpy(value->data, replacement.data(), replacement.size() * sizeof(wchar_t));
    value->data[replacement.size()] = L'\0';
    value->num = needed;
    return true;
}

using NativeFunc = void (*)(void* context, void* stack, void* result);

enum class SlotId : size_t {
    PlatformName = 0,
    PreviewPlatformObserve,
    StreamingPreviewPlatform,
    DefaultDeviceProfileObserve,
    PaperRouterObserve,
    X6InputDeviceType,
    PaperInputDeviceType,
    X6MouseDisableObserve,
    PaperMouseDisableObserve,
    CameraInputDeviceType,
    CameraPlatformType,
    CameraSetInputDeviceObserve,
    SetTouchInputEnableObserve,
    SwitcherWidgetKeyObserve,
    SwitcherCompKeyObserve,
    ScaleBoxWidgetKeyObserve,
    ScaleBoxCompKeyObserve,
    Count
};

struct SlotState {
    uintptr_t ufunction_object{};
    uintptr_t slot_address{};
    NativeFunc original{};
    NativeFunc wrapper{};
    std::atomic<uint64_t> calls{};
    std::atomic<uint64_t> rewritten{};
    bool installed{};
};

struct RuntimeState {
    SlotState slots[static_cast<size_t>(SlotId::Count)]{};
    wchar_t target_platform[16]{L"Android"};
    std::atomic<bool> spoof_platform_name{true};
    std::atomic<bool> lua_caller_selective{false};
    std::atomic<uint64_t> boot_spoof_limit{0};
    std::atomic<bool> auto_arm_on_camera_init{false};
    std::atomic<uint64_t> platform_no_lua_calls{0};
    lua_probe::LiveLuaTracker lua_tracker;
    void (*on_first_call)(SlotId id, const char* detail){};
    void (*on_detail)(SlotId id, const char* detail){};
    void (*on_platform_lua_caller)(uint64_t call_num, bool spoofed, const char* lua_stack){};
};

// Safely reads an ASCII preview of a UE FString from a native ProcessEvent FFrame::Locals
// by self-verifying FFrame::Node == expected UFunction* before reading Code/Locals.
inline bool read_locals_fstring_preview(void* stack, uintptr_t expected_ufunc, size_t field_offset,
    char* out, size_t out_cap) {
    if (!stack || !expected_ufunc || !out || out_cap < 4) return false;
    out[0] = '\0';
    const auto base = reinterpret_cast<uintptr_t>(stack);
    __try {
        uintptr_t locals = 0;
        for (size_t node_off : {size_t{0x10}, size_t{0x08}, size_t{0x18}, size_t{0x20}}) {
            if (!discovery::readable_range(base + node_off, 0x20)) continue;
            if (*reinterpret_cast<const uintptr_t*>(base + node_off) != expected_ufunc) continue;
            const auto code = *reinterpret_cast<const uintptr_t*>(base + node_off + 0x10);
            const auto loc = *reinterpret_cast<const uintptr_t*>(base + node_off + 0x18);
            if (code == 0 && discovery::is_user_pointer(loc)) {
                locals = loc;
                break;
            }
        }
        if (!locals || !discovery::readable_range(locals + field_offset, sizeof(UeFString))) return false;
        const auto* str = reinterpret_cast<const UeFString*>(locals + field_offset);
        if (!str->data || str->num <= 1 || str->num > 512) return false;
        const size_t chars = static_cast<size_t>(str->num - 1);
        if (!discovery::readable_range(reinterpret_cast<uintptr_t>(str->data), chars * sizeof(wchar_t))) return false;
        const size_t copy_len = chars < (out_cap - 1) ? chars : (out_cap - 1);
        for (size_t i = 0; i < copy_len; ++i) {
            const wchar_t ch = str->data[i];
            out[i] = (ch >= 0x20 && ch < 0x7F) ? static_cast<char>(ch) : '?';
        }
        out[copy_len] = '\0';
        return true;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        out[0] = '\0';
        return false;
    }
}

inline bool read_locals_u8(void* stack, uintptr_t expected_ufunc, size_t field_offset, uint8_t& out) {
    if (!stack || !expected_ufunc) return false;
    const auto base = reinterpret_cast<uintptr_t>(stack);
    __try {
        for (size_t node_off : {size_t{0x10}, size_t{0x08}, size_t{0x18}, size_t{0x20}}) {
            if (!discovery::readable_range(base + node_off, 0x20)) continue;
            if (*reinterpret_cast<const uintptr_t*>(base + node_off) != expected_ufunc) continue;
            const auto code = *reinterpret_cast<const uintptr_t*>(base + node_off + 0x10);
            const auto loc = *reinterpret_cast<const uintptr_t*>(base + node_off + 0x18);
            if (code == 0 && discovery::is_user_pointer(loc) && discovery::readable_range(loc + field_offset, 1)) {
                out = *reinterpret_cast<const uint8_t*>(loc + field_offset);
                return true;
            }
        }
        return false;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline RuntimeState& state() {
    static RuntimeState instance;
    return instance;
}

inline void note_call(SlotId id, const char* detail = nullptr) {
    auto& s = state().slots[static_cast<size_t>(id)];
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if ((n == 1 || n == 10 || n == 100) && state().on_first_call)
        state().on_first_call(id, detail);
}

inline void wrap_platform_name(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::PlatformName)];
    if (s.original) s.original(ctx, stack, result);
    const auto call_num = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    const bool selective = state().lua_caller_selective.load(std::memory_order_acquire);
    char lua_stack[384]{};
    bool has_lua_stack = false;
    if (selective || state().on_platform_lua_caller)
        has_lua_stack = state().lua_tracker.capture_caller_stack(lua_stack, sizeof(lua_stack));

    bool spoof = false;
    if (selective) {
        spoof = has_lua_stack && lua_probe::should_spoof_platform_for_lua_stack(lua_stack);
    } else {
        const auto boot_limit = state().boot_spoof_limit.load(std::memory_order_acquire);
        const auto paper_calls = state().slots[static_cast<size_t>(SlotId::PaperRouterObserve)].calls.load(std::memory_order_relaxed);
        const bool in_boot_window = boot_limit > 0 && call_num <= boot_limit && paper_calls == 0;
        spoof = in_boot_window || state().spoof_platform_name.load(std::memory_order_acquire);
    }
    if (spoof && result && rewrite_platform_fstring_in_place(static_cast<UeFString*>(result), state().target_platform, L"Windows"))
        s.rewritten.fetch_add(1, std::memory_order_relaxed);
    if (!has_lua_stack)
        state().platform_no_lua_calls.fetch_add(1, std::memory_order_relaxed);
    if (state().on_platform_lua_caller) {
        if (has_lua_stack)
            state().on_platform_lua_caller(call_num, spoof, lua_stack);
        else
            state().on_platform_lua_caller(call_num, spoof, "<no-lua-frame>");
    }
    if (state().on_first_call && (call_num == 1 || call_num == 10 || call_num == 100)) {
        state().on_first_call(SlotId::PlatformName,
            selective ? (spoof ? "GetPlatformName -> Android (Lua-selective)" : "GetPlatformName -> Windows (Lua-selective)")
            : (spoof ? "GetPlatformName -> Android" : "GetPlatformName -> Windows"));
    }
}

inline void wrap_preview_platform_observe(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::PreviewPlatformObserve)];
    if (s.original) s.original(ctx, stack, result);
    note_call(SlotId::PreviewPlatformObserve, "GetPlatformNameInEditorPreviewAndRuntime (preserved for PC 3D lighting)");
}

inline void wrap_streaming_preview_platform(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::StreamingPreviewPlatform)];
    if (s.original) s.original(ctx, stack, result);
    if (result && rewrite_platform_fstring_in_place(static_cast<UeFString*>(result), state().target_platform, L"Windows"))
        s.rewritten.fetch_add(1, std::memory_order_relaxed);
    note_call(SlotId::StreamingPreviewPlatform, "GetEffectivePreviewPlatformName -> Android");
}

template<SlotId Id, uint8_t ForcedValue>
inline void wrap_enum_getter(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(Id)];
    if (s.original) s.original(ctx, stack, result);
    if (result) {
        *static_cast<uint8_t*>(result) = ForcedValue;
        s.rewritten.fetch_add(1, std::memory_order_relaxed);
    }
    note_call(Id);
}

inline void wrap_paper_router_observe(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::PaperRouterObserve)];
    char router[160]{};
    const bool got = read_locals_fstring_preview(stack, s.ufunction_object, 0, router, sizeof(router));
    if (s.original) s.original(ctx, stack, result);
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (state().on_detail && n <= 80) {
        char msg[220]{};
        const bool spoof = state().spoof_platform_name.load(std::memory_order_acquire);
        std::snprintf(msg, sizeof(msg), "router=%s spoof=%s", got ? router : "<bp-or-unavail>", spoof ? "Android" : "Windows");
        state().on_detail(SlotId::PaperRouterObserve, msg);
    }
}

inline void wrap_camera_set_input_device(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::CameraSetInputDeviceObserve)];
    uint8_t val = 0xFF;
    const bool got = read_locals_u8(stack, s.ufunction_object, 0, val);
    if (s.original) s.original(ctx, stack, result);
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    bool armed_now = false;
    if (state().auto_arm_on_camera_init.load(std::memory_order_acquire) &&
        !state().spoof_platform_name.exchange(true, std::memory_order_acq_rel)) {
        armed_now = true;
    }
    if ((armed_now || n == 1 || n == 10 || n == 100) && state().on_detail) {
        char msg[160]{};
        std::snprintf(msg, sizeof(msg), "arg=%s%s",
            got ? std::to_string(val).c_str() : "?",
            armed_now ? " [auto-armed GetPlatformName -> Android]" : "");
        state().on_detail(SlotId::CameraSetInputDeviceObserve, msg);
    }
}

inline void dump_platform_key_map(void* widget_obj, size_t map_offset, char* out, size_t out_cap) {
    if (!widget_obj || !out || out_cap < 4) return;
    out[0] = '\0';
    const auto map_addr = reinterpret_cast<uintptr_t>(widget_obj) + map_offset;
    __try {
        if (!discovery::readable_range(map_addr, 0x10)) return;
        const auto data_ptr = *reinterpret_cast<const uintptr_t*>(map_addr);
        const auto count = *reinterpret_cast<const int32_t*>(map_addr + 8);
        if (!discovery::is_user_pointer(data_ptr) || count <= 0 || count > 16) return;
        if (!discovery::readable_range(data_ptr, static_cast<size_t>(count) * 0x20)) return;
        size_t pos = 0;
        for (int32_t i = 0; i < count && pos + 20 < out_cap; ++i) {
            const auto elem = data_ptr + static_cast<uintptr_t>(i) * 0x20;
            const auto* str = reinterpret_cast<const UeFString*>(elem);
            if (!str->data || str->num <= 1 || str->num > 64) continue;
            const size_t chars = static_cast<size_t>(str->num - 1);
            if (!discovery::readable_range(reinterpret_cast<uintptr_t>(str->data), chars * sizeof(wchar_t))) continue;
            if (pos > 0 && pos + 1 < out_cap) out[pos++] = ',';
            for (size_t c = 0; c < chars && pos + 2 < out_cap; ++c) {
                const wchar_t ch = str->data[c];
                out[pos++] = (ch >= 0x20 && ch < 0x7F) ? static_cast<char>(ch) : '?';
            }
            out[pos] = '\0';
        }
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        out[0] = '\0';
    }
}

template<SlotId Id>
inline void wrap_platform_key_observe(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(Id)];
    char key[96]{};
    const bool got = read_locals_fstring_preview(stack, s.ufunction_object, 0, key, sizeof(key));
    char map_keys[160]{};
    const auto prev = s.calls.load(std::memory_order_relaxed);
    if (prev < 5) {
        if constexpr (Id == SlotId::SwitcherWidgetKeyObserve) dump_platform_key_map(ctx, 0x1B8, map_keys, sizeof(map_keys));
        else if constexpr (Id == SlotId::ScaleBoxWidgetKeyObserve) dump_platform_key_map(ctx, 0x1C0, map_keys, sizeof(map_keys));
    }
    if (s.original) s.original(ctx, stack, result);
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (state().on_detail && n <= 20) {
        char lua_stack[256]{};
        const bool has_lua = state().lua_tracker.capture_caller_stack(lua_stack, sizeof(lua_stack));
        char msg[512]{};
        if (map_keys[0])
            std::snprintf(msg, sizeof(msg), "key=%s map_keys=[%s] lua=%s",
                got ? key : "<bp-or-unavail>", map_keys, has_lua ? lua_stack : "<none>");
        else
            std::snprintf(msg, sizeof(msg), "key=%s lua=%s",
                got ? key : "<bp-or-unavail>", has_lua ? lua_stack : "<none>");
        state().on_detail(Id, msg);
    }
}

template<SlotId Id>
inline void wrap_mouse_disable_observe(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(Id)];
    uint8_t val = 0xFF;
    const bool got = read_locals_u8(stack, s.ufunction_object, 0, val);
    if (s.original) s.original(ctx, stack, result);
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (state().on_detail && n <= 20) {
        char msg[64]{};
        std::snprintf(msg, sizeof(msg), "bDisable=%s", got ? (val ? "true" : "false") : "?");
        state().on_detail(Id, msg);
    }
}

inline void wrap_set_touch_enable_observe(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(SlotId::SetTouchInputEnableObserve)];
    uint8_t val = 0xFF;
    const bool got = read_locals_u8(stack, s.ufunction_object, 0, val);
    if (s.original) s.original(ctx, stack, result);
    const auto n = s.calls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (state().on_detail && n <= 20) {
        char msg[64]{};
        std::snprintf(msg, sizeof(msg), "enable=%s", got ? (val ? "true" : "false") : "?");
        state().on_detail(SlotId::SetTouchInputEnableObserve, msg);
    }
}

template<SlotId Id>
inline void wrap_observe_only(void* ctx, void* stack, void* result) {
    auto& s = state().slots[static_cast<size_t>(Id)];
    if (s.original) s.original(ctx, stack, result);
    note_call(Id);
}

inline NativeFunc wrapper_for(SlotId id) {
    switch (id) {
        case SlotId::PlatformName: return &wrap_platform_name;
        case SlotId::PreviewPlatformObserve: return &wrap_preview_platform_observe;
        case SlotId::StreamingPreviewPlatform: return &wrap_streaming_preview_platform;
        case SlotId::DefaultDeviceProfileObserve: return &wrap_observe_only<SlotId::DefaultDeviceProfileObserve>;
        case SlotId::PaperRouterObserve: return &wrap_paper_router_observe;
        case SlotId::X6InputDeviceType: return &wrap_enum_getter<SlotId::X6InputDeviceType, 4>;      // EX6InputDeviceKeyType::TouchScreen = 4
        case SlotId::PaperInputDeviceType: return &wrap_enum_getter<SlotId::PaperInputDeviceType, 4>; // EPaperInputDeviceKeyType::TouchScreen = 4
        case SlotId::X6MouseDisableObserve: return &wrap_mouse_disable_observe<SlotId::X6MouseDisableObserve>;
        case SlotId::PaperMouseDisableObserve: return &wrap_mouse_disable_observe<SlotId::PaperMouseDisableObserve>;
        case SlotId::CameraInputDeviceType: return &wrap_enum_getter<SlotId::CameraInputDeviceType, 3>; // EX6CameraInputDeviceType::TouchScreen = 3
        case SlotId::CameraPlatformType: return &wrap_enum_getter<SlotId::CameraPlatformType, 2>;     // EX6CameraPlatformType::Mobile = 2
        case SlotId::CameraSetInputDeviceObserve: return &wrap_camera_set_input_device;
        case SlotId::SetTouchInputEnableObserve: return &wrap_set_touch_enable_observe;
        case SlotId::SwitcherWidgetKeyObserve: return &wrap_platform_key_observe<SlotId::SwitcherWidgetKeyObserve>;
        case SlotId::SwitcherCompKeyObserve: return &wrap_platform_key_observe<SlotId::SwitcherCompKeyObserve>;
        case SlotId::ScaleBoxWidgetKeyObserve: return &wrap_platform_key_observe<SlotId::ScaleBoxWidgetKeyObserve>;
        case SlotId::ScaleBoxCompKeyObserve: return &wrap_platform_key_observe<SlotId::ScaleBoxCompKeyObserve>;
        default: return nullptr;
    }
}

inline const char* slot_name(SlotId id) {
    switch (id) {
        case SlotId::PlatformName: return "GameplayStatics.GetPlatformName";
        case SlotId::PreviewPlatformObserve: return "GameplayStatics.GetPlatformNameInEditorPreviewAndRuntime";
        case SlotId::StreamingPreviewPlatform: return "PaperStreamingSubsystem.GetEffectivePreviewPlatformName";
        case SlotId::DefaultDeviceProfileObserve: return "PaperLuaBlueprintLibrary.GetDefaultDeviceProfileName";
        case SlotId::PaperRouterObserve: return "PaperSDKBlueprintLibrary.PaperRouter";
        case SlotId::X6InputDeviceType: return "X6InputProcessorHelper.GetCurInputDeviceKeyType";
        case SlotId::PaperInputDeviceType: return "PaperInputProcessorHelper.GetCurInputDeviceKeyType";
        case SlotId::X6MouseDisableObserve: return "X6InputProcessorHelper.SetMouseResponseDisabled";
        case SlotId::PaperMouseDisableObserve: return "PaperInputProcessorHelper.SetMouseResponseDisabled";
        case SlotId::CameraInputDeviceType: return "X6PlayerCameraManagerBase.GetX6CameraInputDeviceType";
        case SlotId::CameraPlatformType: return "X6PlayerCameraManagerBase.GetX6CameraPlatformType";
        case SlotId::CameraSetInputDeviceObserve: return "X6PlayerCameraManagerBase.SetX6CameraInputDeviceType";
        case SlotId::SetTouchInputEnableObserve: return "X6PlayerControllerBase.SetTouchInputEnable";
        case SlotId::SwitcherWidgetKeyObserve: return "X6PlatformWidgetSwitcher.SetWidgetIndexByPlatformKey";
        case SlotId::SwitcherCompKeyObserve: return "SwitcherComponent.SetWidgetIndexByPlatformKey";
        case SlotId::ScaleBoxWidgetKeyObserve: return "X6PlatformScaleBox.SetUserSpecifiedScaleByPlatformKey";
        case SlotId::ScaleBoxCompKeyObserve: return "ScaleBoxComponent.SetSpecifiedScaleByPlatformKey";
        default: return "Unknown";
    }
}

inline bool install_slot(SlotId id, const discovery::FunctionSlot& slot) {
    auto& s = state().slots[static_cast<size_t>(id)];
    const auto wrapper = wrapper_for(id);
    if (s.installed || !wrapper || !slot.func_slot_address || !slot.original_exec)
        return false;
    s.ufunction_object = slot.ufunction_object;
    s.slot_address = slot.func_slot_address;
    s.original = reinterpret_cast<NativeFunc>(slot.original_exec);
    s.wrapper = wrapper;
    void* prev = InterlockedCompareExchangePointer(
        reinterpret_cast<void* volatile*>(slot.func_slot_address),
        reinterpret_cast<void*>(wrapper),
        reinterpret_cast<void*>(slot.original_exec));
    if (prev != reinterpret_cast<void*>(slot.original_exec)) {
        s.ufunction_object = 0;
        s.slot_address = 0;
        s.original = nullptr;
        s.wrapper = nullptr;
        return false;
    }
    s.installed = true;
    return true;
}

inline void rollback_all() {
    for (auto& s : state().slots) {
        if (!s.installed || !s.slot_address) continue;
        InterlockedCompareExchangePointer(
            reinterpret_cast<void* volatile*>(s.slot_address),
            reinterpret_cast<void*>(s.original),
            reinterpret_cast<void*>(s.wrapper));
        s.installed = false;
        s.ufunction_object = 0;
        s.slot_address = 0;
        s.original = nullptr;
        s.wrapper = nullptr;
        s.calls.store(0, std::memory_order_relaxed);
        s.rewritten.store(0, std::memory_order_relaxed);
    }
}

}
