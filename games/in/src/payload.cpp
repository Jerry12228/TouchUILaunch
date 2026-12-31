#include "in_callbacks.hpp"
#include "in_discovery.hpp"
#include "in_launch.hpp"
#include "in_relay.hpp"
#include "build_identity.hpp"
#include "payload_entry.hpp"
#include <cstdio>
#include <mutex>
#include <share.h>
#include <sstream>

namespace {
HMODULE g_self{};
FILE* g_log{};
std::mutex g_log_mutex;

void log_line(const std::string& msg) {
    std::lock_guard lock(g_log_mutex);
    if (!g_log) return;
    std::fprintf(g_log, "tick=%llu %s\n", static_cast<unsigned long long>(GetTickCount64()), msg.c_str());
    std::fflush(g_log);
}

void on_callback_hit(touchui::in::callbacks::SlotId id, const char* detail) {
    const auto& s = touchui::in::callbacks::state().slots[static_cast<size_t>(id)];
    const auto calls = s.calls.load(std::memory_order_relaxed);
    const auto rewritten = s.rewritten.load(std::memory_order_relaxed);
    std::ostringstream out;
    out << "[hook] " << touchui::in::callbacks::slot_name(id)
        << " calls=" << calls << " rewritten=" << rewritten;
    if (detail && *detail) out << " (" << detail << ")";
    log_line(out.str());
}

struct TargetBinding {
    touchui::in::callbacks::SlotId id;
    const char* owner;
    const char* func;
    bool required;
    const char* mode;
};

constexpr TargetBinding kBindings[] = {
    {touchui::in::callbacks::SlotId::PlatformName, "GameplayStatics", "GetPlatformName", true, "auto-post-login(Windows->Android)+F8"},
    {touchui::in::callbacks::SlotId::PreviewPlatformObserve, "GameplayStatics", "GetPlatformNameInEditorPreviewAndRuntime", true, "observe-only"},
    {touchui::in::callbacks::SlotId::X6InputDeviceType, "X6InputProcessorHelper", "GetCurInputDeviceKeyType", true, "force=TouchScreen(4)"},
    {touchui::in::callbacks::SlotId::PaperInputDeviceType, "PaperInputProcessorHelper", "GetCurInputDeviceKeyType", true, "force=TouchScreen(4)"},
    {touchui::in::callbacks::SlotId::CameraInputDeviceType, "X6PlayerCameraManagerBase", "GetX6CameraInputDeviceType", true, "force=TouchScreen(3)"},
    {touchui::in::callbacks::SlotId::CameraPlatformType, "X6PlayerCameraManagerBase", "GetX6CameraPlatformType", true, "force=Mobile(2)"},
    {touchui::in::callbacks::SlotId::SetTouchInputEnableObserve, "X6PlayerControllerBase", "SetTouchInputEnable", true, "observe-only"},
    {touchui::in::callbacks::SlotId::StreamingPreviewPlatform, "PaperStreamingSubsystem", "GetEffectivePreviewPlatformName", false, "rewrite->Android"},
    {touchui::in::callbacks::SlotId::DefaultDeviceProfileObserve, "PaperLuaBlueprintLibrary", "GetDefaultDeviceProfileName", false, "observe-only"},
    {touchui::in::callbacks::SlotId::PaperRouterObserve, "PaperSDKBlueprintLibrary", "PaperRouter", false, "observe-only"},
    {touchui::in::callbacks::SlotId::X6MouseDisableObserve, "X6InputProcessorHelper", "SetMouseResponseDisabled", false, "observe-only"},
    {touchui::in::callbacks::SlotId::PaperMouseDisableObserve, "PaperInputProcessorHelper", "SetMouseResponseDisabled", false, "observe-only"},
    {touchui::in::callbacks::SlotId::CameraSetInputDeviceObserve, "X6PlayerCameraManagerBase", "SetX6CameraInputDeviceType", false, "observe-only"},
    {touchui::in::callbacks::SlotId::SwitcherWidgetKeyObserve, "X6PlatformWidgetSwitcher", "SetWidgetIndexByPlatformKey", false, "observe-only"},
    {touchui::in::callbacks::SlotId::SwitcherCompKeyObserve, "SwitcherComponent", "SetWidgetIndexByPlatformKey", false, "observe-only"},
    {touchui::in::callbacks::SlotId::ScaleBoxWidgetKeyObserve, "X6PlatformScaleBox", "SetUserSpecifiedScaleByPlatformKey", false, "observe-only"},
    {touchui::in::callbacks::SlotId::ScaleBoxCompKeyObserve, "ScaleBoxComponent", "SetSpecifiedScaleByPlatformKey", false, "observe-only"},
};

std::string hex64(uintptr_t v) {
    char buf[32]{};
    std::snprintf(buf, sizeof(buf), "0x%llX", static_cast<unsigned long long>(v));
    return buf;
}

DWORD WINAPI initialize(void*) {
    using namespace touchui::in;
    using namespace touchui;
    const auto pid = GetCurrentProcessId();
    Handle ready(OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name(pid, L"Ready").c_str()));
    Handle failed(OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name(pid, L"Failed").c_str()));
    if (!ready.value || !failed.value) return 1;
    Handle logging_event(OpenEventW(SYNCHRONIZE, FALSE, event_name(pid, L"Log").c_str()));

    relay::Activation activation;
    try {
        activation = relay::activate(g_self);
        if (activation.bridge) return 0;
        if (!activation.configured) {
            const auto exe = relay::image_path(GetCurrentProcess()).filename().wstring();
            loader::require(_wcsicmp(exe.c_str(), L"X6Game-Win64-Shipping.exe") == 0,
                "IN payload only runs in X6Game-Win64-Shipping.exe");
        }

        const bool want_log = (activation.session && activation.session->mapping->logging != 0) ||
            (logging_event.value && WaitForSingleObject(logging_event, 0) == WAIT_OBJECT_0);
        if (want_log) {
            const auto folder = std::filesystem::path(module_path(g_self)).parent_path() / L"logs";
            std::filesystem::create_directories(folder);
            const auto path = folder / (L"in-" + std::to_wstring(pid) + L".log");
            g_log = _wfsopen(path.c_str(), L"a", _SH_DENYNO);
            loader::require(g_log != nullptr, "cannot create IN diagnostic log");
            const auto img = relay::image_path(GetCurrentProcess()).u8string();
            log_line(std::string("Build: ") + touchui::diagnostic_build_id +
                "; game PID=" + std::to_string(pid) +
                "; image=" + std::string(reinterpret_cast<const char*>(img.data()), img.size()) +
                "; mode=pure-UFunction-Func-slot-v6(3-phase-boot1..20+CameraInit+LuaProbe)");
        }

        const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        loader::require(base != 0, "cannot locate IN host module base");
        log_line("Host base=" + hex64(base) + "; polling live UE5.4 reflection (zero hardcoded RVAs)");

        std::vector<discovery::TargetQuery> queries;
        queries.reserve(std::size(kBindings));
        for (const auto& b : kBindings)
            queries.push_back({b.owner, b.func, b.required});

        std::optional<discovery::ChunkedObjectArrayView> gobjects;
        std::optional<discovery::NamePoolView> namepool;
        discovery::ObjectLayout layout{};
        bool layout_verified{};
        std::map<std::string, discovery::FunctionSlot> resolved;
        std::vector<discovery::SectionView> sections;

        const auto deadline = GetTickCount64() + 150000;
        ULONGLONG required_ready_at = 0;
        bool logged_gobjects{}, logged_namepool{};

        for (;;) {
            if (activation.configured)
                loader::require(activation.session->alive(), "IN launch coordinator exited or canceled");
            loader::require(GetTickCount64() < deadline,
                !gobjects ? "IN GObjects not discovered within 150 s"
                : !namepool ? "IN FNamePool not discovered within 150 s"
                : !layout_verified ? "IN UObject layout verification timed out"
                : "IN required UFunctions not resolved within 150 s");

            sections = discovery::module_sections(base);
            if (!gobjects) {
                gobjects = discovery::find_gobjects(sections);
                if (gobjects && !logged_gobjects) {
                    logged_gobjects = true;
                    log_line("Discovered GObjects RVA=" + hex64(gobjects->address - base) +
                        " item_size=" + hex64(gobjects->item_size) +
                        " elements=" + std::to_string(gobjects->num_elements()) +
                        " chunks=" + std::to_string(gobjects->num_chunks()));
                }
            }
            if (gobjects && !namepool) {
                namepool = discovery::find_namepool(sections);
                if (namepool && !logged_namepool) {
                    logged_namepool = true;
                    log_line("Discovered FNamePool RVA=" + hex64(namepool->address - base) +
                        " blocks_offset=" + hex64(namepool->blocks_offset));
                }
            }
            if (gobjects && namepool && !layout_verified) {
                if (discovery::verify_object_layout(*gobjects, *namepool, layout)) {
                    layout_verified = true;
                    log_line("Verified UObject layout: Name=+0x" + hex64(layout.name_offset).substr(2) +
                        " Outer=+0x" + hex64(layout.outer_offset).substr(2) +
                        " elements=" + std::to_string(gobjects->num_elements()));
                }
            }
            if (layout_verified) {
                resolved = discovery::resolve_ufunctions(*gobjects, *namepool, layout, sections, queries, true);
                size_t req_found = 0, req_total = 0;
                for (const auto& b : kBindings) {
                    if (!b.required) continue;
                    ++req_total;
                    if (resolved.contains(std::string(b.owner) + "." + b.func)) ++req_found;
                }
                if (req_found == req_total) {
                    // All required UFunctions are registered; give optional ones up to 500 ms.
                    if (resolved.size() == std::size(kBindings)) break;
                    const auto now = GetTickCount64();
                    if (!required_ready_at) required_ready_at = now;
                    else if (now - required_ready_at >= 500) break;
                }
            }
            Sleep(150);
        }

        // Pin this DLL before publishing any UFunction::Func pointer to the game.
        HMODULE pinned{};
        loader::require(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&initialize), &pinned) != FALSE, "cannot pin IN callback DLL");

        // 3-phase platform strategy:
        // 1) Calls 1..20 (before PaperRouter #1): return "Android" so early Lua PlatformMgr caches mobile UI.
        // 2) PaperRouter #1..#39 (login/patchlist/gosserverlist): return "Windows" so PC SDK succeeds.
        // 3) First X6PlayerCameraManagerBase.SetX6CameraInputDeviceType onward: return "Android" for world HUD.
        callbacks::state().boot_spoof_limit.store(20, std::memory_order_release);
        callbacks::state().spoof_platform_name.store(false, std::memory_order_release);
        callbacks::state().auto_arm_on_camera_init.store(true, std::memory_order_release);
        if (want_log) {
            callbacks::state().on_first_call = &on_callback_hit;
            callbacks::state().on_detail = &on_callback_hit;
            // Read-only probe for Lua version & traceback anchor in unpacked .rdata.
            for (const char* needle : {"Lua 5.", "stack traceback:", "LuaJIT"}) {
                const auto hits = discovery::find_ascii_in_rdata(base, sections, needle, 3);
                if (!hits.empty()) {
                    std::ostringstream oss;
                    oss << "Rdata probe '" << needle << "' hits=" << hits.size() << ":";
                    for (auto rva : hits) {
                        char sample[48]{};
                        if (discovery::readable_range(base + rva, 40)) {
                            for (int i = 0; i < 40; ++i) {
                                const char c = *reinterpret_cast<const char*>(base + rva + i);
                                if (!c) break;
                                sample[i] = (c >= 0x20 && c < 0x7F) ? c : ' ';
                            }
                        }
                        oss << " " << hex64(rva) << "(\"" << sample << "\")";
                    }
                    log_line(oss.str());
                }
            }
        }

        size_t installed_count = 0;
        for (const auto& b : kBindings) {
            const std::string key = std::string(b.owner) + "." + b.func;
            const auto it = resolved.find(key);
            if (it == resolved.end()) {
                if (b.required) {
                    callbacks::rollback_all();
                    throw std::runtime_error("Missing required IN UFunction: " + key);
                }
                log_line("Optional UFunction absent (skipped): " + key);
                continue;
            }
            if (!callbacks::install_slot(b.id, it->second)) {
                if (b.required) {
                    callbacks::rollback_all();
                    throw std::runtime_error("Failed to install UFunction::Func slot for: " + key);
                }
                log_line("Optional UFunction slot install conflict (skipped): " + key);
                continue;
            }
            ++installed_count;
            log_line("Installed [" + std::string(b.mode) + "] " + key +
                " ufunc=" + hex64(it->second.ufunction_object) +
                " slot=" + hex64(it->second.func_slot_address) +
                " orig_rva=" + hex64(it->second.original_exec - base));
        }

        log_line("IN v1 reflection hooks active (" + std::to_string(installed_count) + "/" +
            std::to_string(std::size(kBindings)) + " slots). Signaling Ready.");

        loader::require(SetEvent(ready) != FALSE, "cannot signal IN UI Ready");
        if (activation.session) {
            InterlockedExchange(&activation.session->mapping->state, relay::Ready);
            activation.session->notify();
        }

        // Keep this lightweight worker alive to handle F8 toggle and periodic telemetry (when --log is on).
        bool logged_window{};
        bool prev_f8{};
        uint64_t last_total_calls = 0;
        ULONGLONG last_summary_tick = GetTickCount64();
        for (;;) {
            Sleep(50);
            const bool f8_down = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
            if (f8_down && !prev_f8) {
                const bool now_on = !callbacks::state().spoof_platform_name.load(std::memory_order_acquire);
                callbacks::state().spoof_platform_name.store(now_on, std::memory_order_release);
                MessageBeep(now_on ? MB_OK : MB_ICONASTERISK);
                log_line(std::string("[hotkey] F8 -> GetPlatformName spoof=") + (now_on ? "ON (Android)" : "OFF (Windows)"));
            }
            prev_f8 = f8_down;

            if (!want_log) continue;
            const auto now = GetTickCount64();
            if (now - last_summary_tick < 5000) continue;
            last_summary_tick = now;

            if (!logged_window && window_ready(pid)) {
                logged_window = true;
                log_line("UnrealWindow detected visible. Log in normally, then press F8 before clicking Enter Game.");
            }
            uint64_t total_calls = 0;
            std::ostringstream summary;
            summary << "Telemetry summary (spoof=" << (callbacks::state().spoof_platform_name.load(std::memory_order_acquire) ? "Android" : "Windows") << "):";
            for (const auto& b : kBindings) {
                const auto& s = callbacks::state().slots[static_cast<size_t>(b.id)];
                if (!s.installed) continue;
                const auto c = s.calls.load(std::memory_order_relaxed);
                const auto r = s.rewritten.load(std::memory_order_relaxed);
                total_calls += c;
                if (c > 0) summary << " " << b.func << "=" << c << "(rw=" << r << ")";
            }
            if (total_calls != last_total_calls) {
                last_total_calls = total_calls;
                log_line(summary.str());
            }
        }
    } catch (const std::exception& error) {
        log_line(std::string("ERROR: ") + error.what());
        if (activation.session) activation.session->fail(error.what());
        SetEvent(failed);
        return 1;
    }
}
}

DWORD touchui::in::run_payload(HMODULE module) {
    g_self = module;
    return initialize(nullptr);
}
