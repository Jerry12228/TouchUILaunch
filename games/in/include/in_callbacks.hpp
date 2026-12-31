#pragma once
#include "in_discovery.hpp"
#include <atomic>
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
    std::atomic<bool> auto_arm_on_input_query{false};
    void (*on_first_call)(SlotId id, const char* detail){};
};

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
    const bool spoof = state().spoof_platform_name.load(std::memory_order_acquire);
    if (spoof && result && rewrite_platform_fstring_in_place(static_cast<UeFString*>(result), state().target_platform, L"Windows"))
        s.rewritten.fetch_add(1, std::memory_order_relaxed);
    note_call(SlotId::PlatformName, spoof ? "GetPlatformName -> Android" : "GetPlatformName (Windows for login)");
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
    const char* detail = nullptr;
    if constexpr (Id == SlotId::X6InputDeviceType) {
        if (state().auto_arm_on_input_query.load(std::memory_order_acquire) &&
            !state().spoof_platform_name.exchange(true, std::memory_order_acq_rel)) {
            detail = "auto-armed GetPlatformName -> Android before HUD creation";
        }
    }
    note_call(Id, detail);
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
        case SlotId::PaperRouterObserve: return &wrap_observe_only<SlotId::PaperRouterObserve>;
        case SlotId::X6InputDeviceType: return &wrap_enum_getter<SlotId::X6InputDeviceType, 4>;      // EX6InputDeviceKeyType::TouchScreen = 4
        case SlotId::PaperInputDeviceType: return &wrap_enum_getter<SlotId::PaperInputDeviceType, 4>; // EPaperInputDeviceKeyType::TouchScreen = 4
        case SlotId::X6MouseDisableObserve: return &wrap_observe_only<SlotId::X6MouseDisableObserve>;
        case SlotId::PaperMouseDisableObserve: return &wrap_observe_only<SlotId::PaperMouseDisableObserve>;
        case SlotId::CameraInputDeviceType: return &wrap_enum_getter<SlotId::CameraInputDeviceType, 3>; // EX6CameraInputDeviceType::TouchScreen = 3
        case SlotId::CameraPlatformType: return &wrap_enum_getter<SlotId::CameraPlatformType, 2>;     // EX6CameraPlatformType::Mobile = 2
        case SlotId::CameraSetInputDeviceObserve: return &wrap_observe_only<SlotId::CameraSetInputDeviceObserve>;
        case SlotId::SetTouchInputEnableObserve: return &wrap_observe_only<SlotId::SetTouchInputEnableObserve>;
        case SlotId::SwitcherWidgetKeyObserve: return &wrap_observe_only<SlotId::SwitcherWidgetKeyObserve>;
        case SlotId::SwitcherCompKeyObserve: return &wrap_observe_only<SlotId::SwitcherCompKeyObserve>;
        case SlotId::ScaleBoxWidgetKeyObserve: return &wrap_observe_only<SlotId::ScaleBoxWidgetKeyObserve>;
        case SlotId::ScaleBoxCompKeyObserve: return &wrap_observe_only<SlotId::ScaleBoxCompKeyObserve>;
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
    s.slot_address = slot.func_slot_address;
    s.original = reinterpret_cast<NativeFunc>(slot.original_exec);
    s.wrapper = wrapper;
    void* prev = InterlockedCompareExchangePointer(
        reinterpret_cast<void* volatile*>(slot.func_slot_address),
        reinterpret_cast<void*>(wrapper),
        reinterpret_cast<void*>(slot.original_exec));
    if (prev != reinterpret_cast<void*>(slot.original_exec)) {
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
        s.slot_address = 0;
        s.original = nullptr;
        s.wrapper = nullptr;
        s.calls.store(0, std::memory_order_relaxed);
        s.rewritten.store(0, std::memory_order_relaxed);
    }
}

}
