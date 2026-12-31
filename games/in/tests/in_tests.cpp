#include "game.hpp"
#include "in_callbacks.hpp"
#include "in_discovery.hpp"
#include "in_launch.hpp"
#include "in_launcher.hpp"
#include "in_relay.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
unsigned g_checks = 0;

void check(bool condition, const char* message) {
    ++g_checks;
    if (!condition) throw std::runtime_error(message);
}

void fake_platform_exec(void*, void*, void* result) {
    auto* str = static_cast<touchui::in::callbacks::UeFString*>(result);
    if (!str || !str->data || str->max < 8) return;
    std::memcpy(str->data, L"Windows", 8 * sizeof(wchar_t));
    str->num = 8;
}

void fake_enum_exec(void*, void*, void* result) {
    if (result) *static_cast<uint8_t*>(result) = 1; // MouseAndKeyboard
}

void fake_void_exec(void*, void*, void*) {}

int fake_lua_getstack(void*, int level, touchui::in::lua_probe::Lua54Debug* ar) {
    if (!ar || level < 0 || level >= 2) return 0;
    ar->event = level;
    return 1;
}

int fake_lua_getinfo(void*, const char*, touchui::in::lua_probe::Lua54Debug* ar) {
    if (!ar) return 0;
    if (ar->event == 0) {
        ar->what = "C";
        ar->source = "=[C]";
        ar->currentline = -1;
    } else {
        ar->what = "Lua";
        ar->source = "@Game/Script/UI/PlatformMgr.lua";
        ar->currentline = 42;
    }
    return 1;
}

struct SyntheticNamePool {
    alignas(16) uint8_t pool_storage[0x80]{};
    alignas(16) uint8_t block0[0x10000]{};
    uint32_t cursor{0};

    SyntheticNamePool() {
        std::memset(pool_storage, 0, sizeof(pool_storage));
        std::memset(block0, 0, sizeof(block0));
        auto* block_ptr_slot = reinterpret_cast<uintptr_t*>(pool_storage + 0x10);
        *block_ptr_slot = reinterpret_cast<uintptr_t>(block0);
        add("None");
        add("ByteProperty");
    }

    uint32_t add(std::string_view text) {
        if (cursor & 1u) ++cursor;
        const uint32_t comp_idx = cursor / 2u;
        const uint16_t header = static_cast<uint16_t>(text.size() << 6);
        std::memcpy(block0 + cursor, &header, sizeof(header));
        std::memcpy(block0 + cursor + 2, text.data(), text.size());
        cursor += static_cast<uint32_t>(2 + text.size());
        if (cursor & 1u) ++cursor;
        *reinterpret_cast<uint32_t*>(pool_storage + 0x08) = 0; // CurrentBlock
        *reinterpret_cast<uint32_t*>(pool_storage + 0x0C) = cursor;
        return comp_idx;
    }

    uintptr_t address() const { return reinterpret_cast<uintptr_t>(pool_storage); }
};

struct alignas(16) SyntheticUObject {
    uint8_t bytes[0x100]{};
};

struct SyntheticGObjects {
    alignas(16) uint8_t header[0x30]{};
    std::vector<uintptr_t> chunks;
    std::vector<uint8_t> chunk0;
    std::vector<std::unique_ptr<SyntheticUObject>> owned;
    uintptr_t dummy_vtable[4]{};

    static constexpr uint32_t kItemSize = 0x18;

    SyntheticGObjects() : chunk0(0x10000 * kItemSize, 0) {
        dummy_vtable[0] = reinterpret_cast<uintptr_t>(&fake_void_exec);
        chunks.push_back(reinterpret_cast<uintptr_t>(chunk0.data()));
        *reinterpret_cast<uintptr_t*>(header + 0x00) = reinterpret_cast<uintptr_t>(chunks.data());
        *reinterpret_cast<int32_t*>(header + 0x10) = 0x10000;
        *reinterpret_cast<int32_t*>(header + 0x14) = 0;
        *reinterpret_cast<int32_t*>(header + 0x18) = 1;
        *reinterpret_cast<int32_t*>(header + 0x1C) = 1;
    }

    uintptr_t add_object(uint32_t name_idx, uintptr_t cls, uintptr_t outer) {
        auto obj = std::make_unique<SyntheticUObject>();
        const auto idx = static_cast<int32_t>(owned.size());
        const auto addr = reinterpret_cast<uintptr_t>(obj->bytes);
        *reinterpret_cast<uintptr_t*>(obj->bytes + 0x00) = reinterpret_cast<uintptr_t>(dummy_vtable);
        *reinterpret_cast<uint32_t*>(obj->bytes + 0x08) = 1;
        *reinterpret_cast<int32_t*>(obj->bytes + 0x0C) = idx;
        *reinterpret_cast<uintptr_t*>(obj->bytes + 0x10) = cls;
        *reinterpret_cast<uint32_t*>(obj->bytes + 0x18) = name_idx;
        *reinterpret_cast<uintptr_t*>(obj->bytes + 0x20) = outer;
        *reinterpret_cast<uintptr_t*>(chunk0.data() + static_cast<size_t>(idx) * kItemSize) = addr;
        owned.push_back(std::move(obj));
        *reinterpret_cast<int32_t*>(header + 0x14) = static_cast<int32_t>(owned.size());
        return addr;
    }

    uintptr_t add_function(uint32_t name_idx, uintptr_t func_class, uintptr_t owner, uintptr_t exec_fn, uint32_t flags = 0x04000401u) {
        const auto addr = add_object(name_idx, func_class, owner);
        *reinterpret_cast<uint32_t*>(addr + 0xB0) = flags;
        *reinterpret_cast<uintptr_t*>(addr + 0xD8) = exec_fn;
        return addr;
    }

    uintptr_t address() const { return reinterpret_cast<uintptr_t>(header); }
};

void test_cli_registry() {
    const auto parsed = game::parse(L"--IN");
    check(parsed && *parsed == game::Kind::InfinityNikki, "--IN parses to Kind::InfinityNikki");
    check(std::wstring_view(game::flag(game::Kind::InfinityNikki)) == L"--IN", "flag returns --IN");
    check(game::accepts(game::Kind::InfinityNikki, L"G:\\InfinityNikkiGlobal\\X6Game\\Binaries\\Win64\\X6Game-Win64-Shipping.exe"),
        "accepts X6Game-Win64-Shipping.exe");
    check(game::accepts(game::Kind::InfinityNikki, L"x6game-win64-shipping.exe"), "case-insensitive exe check");
    check(!game::accepts(game::Kind::InfinityNikki, L"InfinityNikki.exe"), "rejects bootstrap as --game");
    check(!game::accepts(game::Kind::InfinityNikki, L"HTGame.exe"), "rejects other games");
}

void test_relay_classify() {
    using namespace touchui::in::relay;
    Shared shared{};
    copy(shared.game, L"G:\\InfinityNikkiGlobal\\X6Game\\Binaries\\Win64\\X6Game-Win64-Shipping.exe");
    copy(shared.launcher_root, L"C:\\Program Files\\InfinityNikkiGlobal Launcher");
    copy(shared.game_root, L"G:\\InfinityNikkiGlobal");

    const auto r_launcher = classify(shared, L"C:\\Program Files\\InfinityNikkiGlobal Launcher\\launcher.exe");
    check(r_launcher && *r_launcher == Role::Bridge, "launcher.exe under launcher_root -> Bridge");

    const auto r_xstarter = classify(shared, L"C:\\Program Files\\InfinityNikkiGlobal Launcher\\1.3.4\\xstarter.exe");
    check(r_xstarter && *r_xstarter == Role::Bridge, "1.3.4/xstarter.exe under launcher_root -> Bridge");

    const auto r_bootstrap = classify(shared, L"G:\\InfinityNikkiGlobal\\InfinityNikki.exe");
    check(r_bootstrap && *r_bootstrap == Role::Bridge, "InfinityNikki.exe under game_root -> Bridge");

    const auto r_shipping = classify(shared, L"G:\\InfinityNikkiGlobal\\X6Game\\Binaries\\Win64\\X6Game-Win64-Shipping.exe");
    check(r_shipping && *r_shipping == Role::Game, "exact shipping exe -> Game");

    check(!classify(shared, L"C:\\Program Files\\InfinityNikkiGlobal Launcher\\QtWebEngineProcess.exe").has_value(),
        "QtWebEngineProcess excluded");
    check(!classify(shared, L"C:\\Temp\\launcher.exe").has_value(), "launcher outside launcher_root excluded");
    check(!classify(shared, L"C:\\Temp\\InfinityNikki.exe").has_value(), "bootstrap outside game_root excluded");
    check(!classify(shared, L"G:\\Other\\X6Game\\Binaries\\Win64\\X6Game-Win64-Shipping.exe").has_value(),
        "other installation shipping exe excluded");
}

void test_skip_launcher_discovery() {
    using namespace touchui::in;
    check(version_directory_name(L"1.3.4"), "1.3.4 is a version directory");
    check(!version_directory_name(L"bearer"), "non-version directory rejected");
    check(version_greater(L"1.3.4", L"1.3.3"), "1.3.4 is newer than 1.3.3");
    check(version_greater(L"1.10.0", L"1.9.9"), "numeric version compare is not lexical");
    check(!version_greater(L"1.3.4", L"1.3.4"), "equal versions are not greater");

    const auto root = std::filesystem::temp_directory_path() /
        (L"touchui-in-xstarter-" + std::to_wstring(GetCurrentProcessId()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / L"1.3.3");
    std::filesystem::create_directories(root / L"1.3.4");
    std::filesystem::create_directories(root / L"bearer");
    std::ofstream(root / L"1.3.3" / L"xstarter.exe") << "old";
    std::ofstream(root / L"1.3.4" / L"xstarter.exe") << "new";
    std::ofstream(root / L"bearer" / L"xstarter.exe") << "ignored";
    const auto found = find_latest_xstarter(root);
    check(found == root / L"1.3.4" / L"xstarter.exe", "latest versioned xstarter.exe is selected");
    check(combine_arguments(L"-skiplauncher", L"") == L"-skiplauncher", "skip flag alone");
    check(combine_arguments(L"-skiplauncher", L"-dx11") == L"-skiplauncher -dx11", "skip flag keeps extra args");
    check(combine_arguments(L"", L"-dx11") == L"-dx11", "empty prefix keeps extra args");
    std::filesystem::remove_all(root);
}

void test_fstring_rewrite() {
    using namespace touchui::in::callbacks;
    wchar_t buf[16] = L"Windows";
    UeFString s{buf, 8, 16};
    check(rewrite_platform_fstring_in_place(&s, L"Android", L"Windows"), "Windows -> Android in place succeeds");
    check(s.num == 8 && std::wstring_view(s.data) == L"Android", "FString mutated cleanly to Android");

    // Non-Windows string rejected when expecting Windows
    check(!rewrite_platform_fstring_in_place(&s, L"IOS", L"Windows"), "non-Windows rejected");

    // Shorter replacement ("IOS") also works
    std::memcpy(buf, L"Windows", 8 * sizeof(wchar_t));
    s.num = 8;
    check(rewrite_platform_fstring_in_place(&s, L"IOS", L"Windows"), "Windows -> IOS in place succeeds");
    check(s.num == 4 && std::wstring_view(s.data) == L"IOS", "FString mutated cleanly to IOS");

    // Too-small max rejected
    wchar_t small_buf[8] = L"Windows";
    UeFString tight{small_buf, 8, 8};
    check(!rewrite_platform_fstring_in_place(&tight, L"AndroidLongName", L"Windows"), "overflowing replacement rejected");
    check(std::wstring_view(tight.data) == L"Windows", "original preserved on failure");

    // Null rejected
    check(!rewrite_platform_fstring_in_place(nullptr, L"Android", L"Windows"), "null FString rejected");
}

void test_synthetic_reflection_and_hooks() {
    using namespace touchui::in;
    SyntheticNamePool pool;
    const auto n_pkg = pool.add("Package");
    const auto n_obj = pool.add("Object");
    const auto n_cls = pool.add("Class");
    const auto n_fn = pool.add("Function");
    const auto n_core = pool.add("/Script/CoreUObject");
    const auto n_gs = pool.add("GameplayStatics");
    const auto n_preview = pool.add("GetPlatformNameInEditorPreviewAndRuntime");
    const auto n_plat = pool.add("GetPlatformName");
    const auto n_x6in = pool.add("X6InputProcessorHelper");
    const auto n_paperin = pool.add("PaperInputProcessorHelper");
    const auto n_keytype = pool.add("GetCurInputDeviceKeyType");
    const auto n_cam = pool.add("X6PlayerCameraManagerBase");
    const auto n_cam_dev = pool.add("GetX6CameraInputDeviceType");
    const auto n_cam_plat = pool.add("GetX6CameraPlatformType");
    const auto n_cam_set = pool.add("SetX6CameraInputDeviceType");
    const auto n_pc = pool.add("X6PlayerControllerBase");
    const auto n_touch = pool.add("SetTouchInputEnable");
    const auto n_stream = pool.add("PaperStreamingSubsystem");
    const auto n_stream_plat = pool.add("GetEffectivePreviewPlatformName");
    const auto n_filler = pool.add("FillerObject");

    SyntheticGObjects gobjects;
    const auto core_pkg = gobjects.add_object(n_core, 0, 0);
    const auto pkg_cls = gobjects.add_object(n_pkg, 0, core_pkg);
    const auto obj_cls = gobjects.add_object(n_obj, 0, core_pkg);
    const auto cls_cls = gobjects.add_object(n_cls, 0, core_pkg);
    const auto fn_cls = gobjects.add_object(n_fn, cls_cls, core_pkg);
    *reinterpret_cast<uintptr_t*>(core_pkg + 0x10) = pkg_cls;
    *reinterpret_cast<uintptr_t*>(pkg_cls + 0x10) = cls_cls;
    *reinterpret_cast<uintptr_t*>(obj_cls + 0x10) = cls_cls;
    *reinterpret_cast<uintptr_t*>(cls_cls + 0x10) = cls_cls;

    const auto gs_cls = gobjects.add_object(n_gs, cls_cls, core_pkg);
    const auto x6in_cls = gobjects.add_object(n_x6in, cls_cls, core_pkg);
    const auto paperin_cls = gobjects.add_object(n_paperin, cls_cls, core_pkg);
    const auto cam_cls = gobjects.add_object(n_cam, cls_cls, core_pkg);
    const auto pc_cls = gobjects.add_object(n_pc, cls_cls, core_pkg);
    const auto stream_cls = gobjects.add_object(n_stream, cls_cls, core_pkg);

    const auto fn_preview = gobjects.add_function(n_preview, fn_cls, gs_cls, reinterpret_cast<uintptr_t>(&fake_platform_exec));
    const auto fn_plat = gobjects.add_function(n_plat, fn_cls, gs_cls, reinterpret_cast<uintptr_t>(&fake_platform_exec));
    const auto fn_x6in = gobjects.add_function(n_keytype, fn_cls, x6in_cls, reinterpret_cast<uintptr_t>(&fake_enum_exec));
    const auto fn_paperin = gobjects.add_function(n_keytype, fn_cls, paperin_cls, reinterpret_cast<uintptr_t>(&fake_enum_exec));
    const auto fn_cam_dev = gobjects.add_function(n_cam_dev, fn_cls, cam_cls, reinterpret_cast<uintptr_t>(&fake_enum_exec));
    const auto fn_cam_plat = gobjects.add_function(n_cam_plat, fn_cls, cam_cls, reinterpret_cast<uintptr_t>(&fake_enum_exec));
    const auto fn_cam_set = gobjects.add_function(n_cam_set, fn_cls, cam_cls, reinterpret_cast<uintptr_t>(&fake_void_exec));
    const auto fn_touch = gobjects.add_function(n_touch, fn_cls, pc_cls, reinterpret_cast<uintptr_t>(&fake_void_exec));
    const auto fn_stream_plat = gobjects.add_function(n_stream_plat, fn_cls, stream_cls, reinterpret_cast<uintptr_t>(&fake_platform_exec));

    // Populate to >= 2000 elements so find_gobjects thresholds are exercised too.
    while (gobjects.owned.size() < 2048)
        gobjects.add_object(n_filler, obj_cls, core_pkg);

    const std::vector<discovery::SectionView> synthetic_sections = {
        {gobjects.address(), sizeof(gobjects.header), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE},
        {pool.address(), sizeof(pool.pool_storage), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE},
    };
    const auto found_objs = discovery::find_gobjects(synthetic_sections);
    check(found_objs && found_objs->address == gobjects.address() && found_objs->item_size == 0x18,
        "find_gobjects discovers synthetic GObjects");

    const auto found_pool = discovery::find_namepool(synthetic_sections);
    check(found_pool && found_pool->address == pool.address() && found_pool->blocks_offset == 0x10,
        "find_namepool discovers synthetic FNamePool");

    discovery::ObjectLayout layout{};
    check(discovery::verify_object_layout(*found_objs, *found_pool, layout),
        "verify_object_layout succeeds on synthetic UE5.4 objects");
    check(layout.name_offset == 0x18 && layout.outer_offset == 0x20,
        "verified Name=+0x18 and Outer=+0x20");

    const std::vector<discovery::TargetQuery> queries = {
        {"GameplayStatics", "GetPlatformNameInEditorPreviewAndRuntime", true},
        {"GameplayStatics", "GetPlatformName", true},
        {"X6InputProcessorHelper", "GetCurInputDeviceKeyType", true},
        {"PaperInputProcessorHelper", "GetCurInputDeviceKeyType", true},
        {"X6PlayerCameraManagerBase", "GetX6CameraInputDeviceType", true},
        {"X6PlayerCameraManagerBase", "GetX6CameraPlatformType", true},
        {"X6PlayerCameraManagerBase", "SetX6CameraInputDeviceType", false},
        {"X6PlayerControllerBase", "SetTouchInputEnable", true},
        {"PaperStreamingSubsystem", "GetEffectivePreviewPlatformName", false},
    };
    const auto resolved = discovery::resolve_ufunctions(*found_objs, *found_pool, layout, synthetic_sections, queries, false);
    check(resolved.size() == queries.size(), "resolve_ufunctions resolves all 8 synthetic UFunctions");
    check(resolved.at("GameplayStatics.GetPlatformNameInEditorPreviewAndRuntime").ufunction_object == fn_preview,
        "preview UFunction object matches");
    check(resolved.at("GameplayStatics.GetPlatformName").ufunction_object == fn_plat,
        "GetPlatformName UFunction object matches");
    check(resolved.at("X6InputProcessorHelper.GetCurInputDeviceKeyType").ufunction_object == fn_x6in,
        "X6InputProcessorHelper UFunction object matches");
    check(resolved.at("PaperInputProcessorHelper.GetCurInputDeviceKeyType").ufunction_object == fn_paperin,
        "PaperInputProcessorHelper UFunction object matches");
    check(resolved.at("X6PlayerCameraManagerBase.GetX6CameraInputDeviceType").ufunction_object == fn_cam_dev,
        "CameraInputDeviceType UFunction object matches");
    check(resolved.at("X6PlayerCameraManagerBase.GetX6CameraPlatformType").ufunction_object == fn_cam_plat,
        "CameraPlatformType UFunction object matches");
    check(resolved.at("X6PlayerControllerBase.SetTouchInputEnable").ufunction_object == fn_touch,
        "SetTouchInputEnable UFunction object matches");
    check(resolved.at("PaperStreamingSubsystem.GetEffectivePreviewPlatformName").ufunction_object == fn_stream_plat,
        "StreamingPreviewPlatform UFunction object matches");

    // Install slots and execute through the live +0xD8 pointers.
    check(callbacks::install_slot(callbacks::SlotId::PlatformName,
        resolved.at("GameplayStatics.GetPlatformName")), "install PlatformName");
    check(callbacks::install_slot(callbacks::SlotId::PreviewPlatformObserve,
        resolved.at("GameplayStatics.GetPlatformNameInEditorPreviewAndRuntime")), "install PreviewPlatformObserve");
    check(callbacks::install_slot(callbacks::SlotId::X6InputDeviceType,
        resolved.at("X6InputProcessorHelper.GetCurInputDeviceKeyType")), "install X6InputDeviceType");
    check(callbacks::install_slot(callbacks::SlotId::CameraInputDeviceType,
        resolved.at("X6PlayerCameraManagerBase.GetX6CameraInputDeviceType")), "install CameraInputDeviceType");
    check(callbacks::install_slot(callbacks::SlotId::CameraPlatformType,
        resolved.at("X6PlayerCameraManagerBase.GetX6CameraPlatformType")), "install CameraPlatformType");
    check(callbacks::install_slot(callbacks::SlotId::CameraSetInputDeviceObserve,
        resolved.at("X6PlayerCameraManagerBase.SetX6CameraInputDeviceType")), "install CameraSetInputDeviceObserve");

    // Conflict rejection: installing again with stale original_exec must fail without wiping original.
    check(!callbacks::install_slot(callbacks::SlotId::PlatformName,
        resolved.at("GameplayStatics.GetPlatformName")), "reject already-swapped slot");

    // Call GetPlatformName with spoof disabled -> stays "Windows"
    wchar_t out_buf[16]{};
    callbacks::UeFString fstr{out_buf, 0, 16};
    auto exec_plat = *reinterpret_cast<callbacks::NativeFunc*>(fn_plat + 0xD8);
    callbacks::state().boot_spoof_limit.store(0, std::memory_order_release);
    callbacks::state().spoof_platform_name.store(false, std::memory_order_release);
    exec_plat(nullptr, nullptr, &fstr);
    check(std::wstring_view(fstr.data) == L"Windows" && fstr.num == 8, "GetPlatformName stays Windows when spoof is off");
    check(callbacks::state().slots[static_cast<size_t>(callbacks::SlotId::PlatformName)].rewritten.load() == 0,
        "GetPlatformName rewrite counter stays 0 when spoof is off");

    // Early boot window (boot_spoof_limit >= current call) rewrites to Android while PaperRouter == 0
    std::memset(out_buf, 0, sizeof(out_buf));
    fstr.num = 0;
    callbacks::state().boot_spoof_limit.store(2, std::memory_order_release);
    exec_plat(nullptr, nullptr, &fstr);
    check(std::wstring_view(fstr.data) == L"Android" && fstr.num == 8, "GetPlatformName returns Android in early boot window");
    // Call 3 exceeds boot_spoof_limit=2 -> returns Windows
    std::memset(out_buf, 0, sizeof(out_buf));
    fstr.num = 0;
    exec_plat(nullptr, nullptr, &fstr);
    check(std::wstring_view(fstr.data) == L"Windows" && fstr.num == 8, "GetPlatformName returns Windows after boot window");
    callbacks::state().boot_spoof_limit.store(0, std::memory_order_release);

    // Enable spoof -> returns "Android"
    std::memset(out_buf, 0, sizeof(out_buf));
    fstr.num = 0;
    callbacks::state().spoof_platform_name.store(true, std::memory_order_release);
    exec_plat(nullptr, nullptr, &fstr);
    check(std::wstring_view(fstr.data) == L"Android" && fstr.num == 8, "GetPlatformName returns Android when spoof is on");
    check(callbacks::state().slots[static_cast<size_t>(callbacks::SlotId::PlatformName)].rewritten.load() == 2,
        "GetPlatformName rewrite counter incremented");

    // Call GetPlatformNameInEditorPreviewAndRuntime -> stays "Windows" (observe-only)
    std::memset(out_buf, 0, sizeof(out_buf));
    fstr.num = 0;
    auto exec_preview = *reinterpret_cast<callbacks::NativeFunc*>(fn_preview + 0xD8);
    exec_preview(nullptr, nullptr, &fstr);
    check(std::wstring_view(fstr.data) == L"Windows" && fstr.num == 8, "PreviewPlatform preserved as Windows");
    check(callbacks::state().slots[static_cast<size_t>(callbacks::SlotId::PreviewPlatformObserve)].calls.load() == 1,
        "PreviewPlatform observe counter incremented");

    // Call enum getters -> TouchScreen(4), TouchScreen(3), Mobile(2), plus auto-arm on SetX6CameraInputDeviceType
    callbacks::state().spoof_platform_name.store(false, std::memory_order_release);
    callbacks::state().auto_arm_on_camera_init.store(true, std::memory_order_release);
    uint8_t enum_out = 0;
    (*reinterpret_cast<callbacks::NativeFunc*>(fn_x6in + 0xD8))(nullptr, nullptr, &enum_out);
    check(enum_out == 4, "X6InputDeviceType returns TouchScreen=4");
    check(!callbacks::state().spoof_platform_name.load(std::memory_order_acquire),
        "GetCurInputDeviceKeyType no longer arms prematurely before SDK routers finish");
    (*reinterpret_cast<callbacks::NativeFunc*>(fn_cam_set + 0xD8))(nullptr, nullptr, nullptr);
    check(callbacks::state().spoof_platform_name.load(std::memory_order_acquire),
        "first SetX6CameraInputDeviceType call auto-arms GetPlatformName -> Android");
    (*reinterpret_cast<callbacks::NativeFunc*>(fn_cam_dev + 0xD8))(nullptr, nullptr, &enum_out);
    check(enum_out == 3, "CameraInputDeviceType returns TouchScreen=3");
    (*reinterpret_cast<callbacks::NativeFunc*>(fn_cam_plat + 0xD8))(nullptr, nullptr, &enum_out);
    check(enum_out == 2, "CameraPlatformType returns Mobile=2");
    callbacks::state().auto_arm_on_camera_init.store(false, std::memory_order_release);

    // Rollback restores original exec pointers cleanly.
    callbacks::rollback_all();
    check(*reinterpret_cast<uintptr_t*>(fn_plat + 0xD8) == reinterpret_cast<uintptr_t>(&fake_platform_exec),
        "rollback restores GetPlatformName");
    check(*reinterpret_cast<uintptr_t*>(fn_x6in + 0xD8) == reinterpret_cast<uintptr_t>(&fake_enum_exec),
        "rollback restores X6InputDeviceType");

    // Synthetic Lua 5.4 state + stack capture verification
    alignas(16) uint8_t fake_l[0x40]{};
    alignas(16) uint8_t fake_g[0x40]{};
    alignas(16) uint8_t fake_ci[0x40]{};
    fake_l[0x08] = 0x08; // LUA_VTHREAD
    fake_l[0x0A] = 0x00; // LUA_OK
    *reinterpret_cast<uint16_t*>(fake_l + 0x0C) = 3; // nci
    *reinterpret_cast<uintptr_t*>(fake_l + 0x18) = reinterpret_cast<uintptr_t>(fake_g);
    *reinterpret_cast<uintptr_t*>(fake_l + 0x20) = reinterpret_cast<uintptr_t>(fake_ci);
    check(lua_probe::looks_like_lua54_state(reinterpret_cast<uintptr_t>(fake_l)), "synthetic Lua 5.4 state recognized");
    fake_l[0x08] = 0x04;
    check(!lua_probe::looks_like_lua54_state(reinterpret_cast<uintptr_t>(fake_l)), "non-thread Lua object rejected");
    fake_l[0x08] = 0x08;

    lua_probe::LuaDebugApi fake_api;
    fake_api.lua_getstack_addr = reinterpret_cast<uintptr_t>(&fake_lua_getstack);
    fake_api.lua_getinfo_addr = reinterpret_cast<uintptr_t>(&fake_lua_getinfo);
    char trace_buf[256]{};
    check(lua_probe::format_lua_stack_seh(fake_api, fake_l, trace_buf, sizeof(trace_buf)), "format_lua_stack_seh succeeds");
    check(std::string_view(trace_buf) == "@Game/Script/UI/PlatformMgr.lua:42", "formats Lua 5.4 source:line skipping level-0 C wrapper");

    // Synthetic direct Lua 5.4 CallInfo -> StackValue -> LClosure -> Proto -> TString walker check
    alignas(16) uint8_t fake_ts[0x60]{};
    fake_ts[0x08] = 0x04; // LUA_VSHRSTR
    const char* src_path = "@Game/Script/MultiPlatform/PlatformMgr.lua";
    fake_ts[0x0B] = static_cast<uint8_t>(std::strlen(src_path));
    std::memcpy(fake_ts + 0x18, src_path, std::strlen(src_path) + 1);

    alignas(16) uint8_t fake_proto[0x90]{};
    fake_proto[0x08] = 0x09; // LUA_VPROTO
    *reinterpret_cast<uintptr_t*>(fake_proto + 0x68) = reinterpret_cast<uintptr_t>(fake_ts);

    alignas(16) uint8_t fake_lcl[0x28]{};
    fake_lcl[0x08] = 0x06; // LUA_VLCL
    *reinterpret_cast<uintptr_t*>(fake_lcl + 0x18) = reinterpret_cast<uintptr_t>(fake_proto);

    alignas(16) uint8_t fake_stk[0x18]{};
    *reinterpret_cast<uintptr_t*>(fake_stk + 0x00) = reinterpret_cast<uintptr_t>(fake_lcl);
    fake_stk[0x08] = 0x46; // LUA_VLCL | BIT_ISCOLLECTABLE

    *reinterpret_cast<uintptr_t*>(fake_ci + 0x00) = reinterpret_cast<uintptr_t>(fake_stk);
    *reinterpret_cast<uintptr_t*>(fake_ci + 0x10) = 0;

    char direct_buf[256]{};
    check(lua_probe::walk_lua54_stack_direct_seh(reinterpret_cast<uintptr_t>(fake_l), direct_buf, sizeof(direct_buf)),
        "direct Lua 5.4 CallInfo->Proto walker succeeds without lua_getinfo");
    check(std::string_view(direct_buf) == src_path, "direct walker recovers exact Lua source path");

    // Verify per-Lua-module platform routing policy against real captured Infinity Nikki stacks
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @GameBP/Manager/BP_PaperMultiPlatformManager_C.lua <- @X6GameLauncher.lua"),
        "BP_PaperMultiPlatformManager init gets Android");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @GameBP/Manager/BP_PaperMultiPlatformManager_C.lua <- @PaperLuaFramework/PaperSDK/PaperSDKMgr.lua"),
        "BP_PaperMultiPlatformManager called by PaperSDKMgr stays Windows");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/Input/InputModule.lua <- @Logics/Login/LoginModule.lua"),
        "InputModule gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/UI/UIModule.lua <- @GameBP/Manager/PaperPanelManagerV2.lua"),
        "UIModule and PaperPanelManagerV2 get Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@Logics/Setting/SettingModule.lua <- @Logics/ModuleServiceAnchor.lua"),
        "SettingModule gets Android");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/Setting/DisplaySettingHelper.lua <- @Logics/Setting/SettingConfig.lua"),
        "DisplaySettingHelper stays Windows");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/HotUpdate/PaperHotUpdateMgr.lua <- @PaperLuaFramework/HotUpdate/HotUpdateViewModel.lua"),
        "HotUpdate stays Windows");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@UI/SysLogin/Mobile/MobileLoginViewModel.lua <- @UI/SysLogin/PC/WBP_Login_PC_C.lua"),
        "SysLogin stays Windows");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@Logics/PackageDownload/PackageDownloadModule.lua <- @UI/SysLogin/PC/WBP_Login_PC_C.lua"),
        "PackageDownload stays Windows");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/Clothes/ClothesChangeCore.lua"),
        "ClothesChange stays Windows to preserve PC graphics");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@Logics/Setting/SettingModule.lua <- @GameBP/GameMode/NikkiLoginGM_BP_C.lua <- @PaperLuaFramework/HotUpdate/PaperHotUpdateMgr.lua"),
        "SettingModule init triggered by HotUpdate transition gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @X6GameLauncher.lua <- @PaperLuaFramework/PaperLuaApp.lua"),
        "X6GameLauncher direct caller gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/CenterInfo/CenterInfoModule.lua <- @UI/SysLogin/Mobile/MobileLoginViewModel.lua"),
        "CenterInfoModule triggered from SysLogin gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@UI/SysSettings/PC/SettingViewModel.lua <- @UI/SysLogin/Mobile/MobileLoginViewModel.lua"),
        "SettingViewModel opened from SysLogin gets Android");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Data/PaperDataMgr.lua <- @X6GameLauncher.lua <- @PaperLuaFramework/PaperLuaApp.lua"),
        "PaperDataMgr direct caller stays Windows");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@GameAdapter.lua <- @PaperLuaFramework/Core/PaperSandbox.lua <- @X6GameLauncher.lua <- @PaperLuaFramework/PaperLuaApp.lua"),
        "GameAdapter launched by X6GameLauncher gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/Loading/LoadingModule.lua <- @Logics/Loading/LoadingModule.lua"),
        "LoadingModule gets Android");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@Utils/GameplayHelpers.lua <- @Logics/Loading/LoadingModule.lua <- @PaperLuaFramework/Level/PaperLevelMgr.lua"),
        "LoadingModule via GameplayHelpers wrapper gets Android");
    check(!lua_probe::should_spoof_platform_for_lua_stack(
        "@Utils/GameplayHelpers.lua <- @Logics/Login/LoginModule.lua <- @PaperLuaFramework/Misc/PaperUtility.lua"),
        "LoginModule via GameplayHelpers wrapper stays Windows");
    check(lua_probe::should_spoof_platform_for_lua_stack(
        "@PaperLuaFramework/Misc/PaperGlobalFunctions.lua <- @Logics/MainHUd/MainHudModule.lua <- @Logics/ModuleServiceAnchor.lua"),
        "MainHudModule gets Android");
}
}

int main() {
    try {
        test_cli_registry();
        test_relay_classify();
        test_skip_launcher_discovery();
        test_fstring_rewrite();
        test_synthetic_reflection_and_hooks();
        std::cout << "PASS: " << g_checks << " Infinity Nikki offline checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << "\n";
        return 1;
    }
}
