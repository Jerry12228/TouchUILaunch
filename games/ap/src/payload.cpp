#include "ap_metadata.hpp"
#include "ap_session.hpp"
#include "ap_uiscene.hpp"
#include "payload_entry.hpp"
#include <MinHook.h>
#include <atomic>
#include <cstdio>

namespace touchui::ap {
namespace {
using Convert = void* (*)(void*, const void*);
enum class Phase { Waiting, Ready, Failed };
std::atomic<Phase> phase{Phase::Waiting};
std::atomic_bool prepared{};
std::atomic<Convert> original{};
Handle ready, failed, log_file;
HWND window{};
DWORD window_thread{};
HMODULE assembly{};
Api api;
SceneMethods methods{};

void log(const char* message) noexcept {
    if (!log_file.value || log_file.value == INVALID_HANDLE_VALUE) return;
    char line[384]{};
    const int n = std::snprintf(line, sizeof(line), "[%llu] %s\r\n", GetTickCount64(), message);
    DWORD written{};
    if (n > 0 && static_cast<size_t>(n) < sizeof(line))
        WriteFile(log_file, line, static_cast<DWORD>(n), &written, nullptr);
}

void fail(const char* why) noexcept {
    Phase expected = Phase::Waiting;
    if (!phase.compare_exchange_strong(expected, Phase::Failed)) return;
    log(why);
    if (failed.value) SetEvent(failed);
}

std::u16string_view view(void* string) {
    if (!string) return {};
    const int32_t length = api.string_length(string);
    if (length <= 0 || length > 128) return {};
    const auto data = api.string_chars(string);
    return data ? std::u16string_view(data, static_cast<size_t>(length)) : std::u16string_view{};
}

Lookup locate(void* location) {
    // GetLocationPackage receives an already converted string. HasAsset would
    // run the language converter and its observer again, including this callback.
    void* args[] = {location};
    void* exception{};
    auto package = api.runtime_invoke(methods.package, nullptr, args, &exception);
    if (exception) return Lookup::Unknown;
    return package ? Lookup::Present : Lookup::Absent;
}

void report(const Scene& scene, Decision result) noexcept {
    if (!log_file.value) return;
    const char* state = "original (UI mode or language conversion)";
    switch (result) {
    case Decision::Mobile: state = "Mobile valid, unchanged"; break;
    case Decision::MissingBoth: state = "Mobile and Standlone unavailable, unchanged"; break;
    case Decision::Desktop: state = "Mobile absent, Standlone valid, using Standlone"; break;
    case Decision::Unavailable: state = "lookup inconclusive, unchanged"; break;
    default: break;
    }
    char line[180]{};
    std::snprintf(line, sizeof(line), "UIScene %s: %s", scene.name, state);
    log(line);
}

void* convert_scene(void* requested, const void* method) {
    // Always preserve the original conversion, observer and exception behavior.
    const auto convert = original.load(std::memory_order_acquire);
    static thread_local bool nested{};
    if (phase.load(std::memory_order_acquire) != Phase::Ready || nested ||
        GetCurrentThreadId() != window_thread) return convert(requested, method);

    struct Scope {
        bool& flag;
        explicit Scope(bool& value) : flag(value) { flag = true; }
        ~Scope() { flag = false; }
    } guard(nested);
    auto converted = convert(requested, method);
    if (!requested || !converted) return converted;
    const auto path = view(requested);
    const auto scene = match_scene(path);
    if (!scene) return converted;
    if ((converted != requested && view(converted) != path) || !api.thread_current()) {
        report(*scene, Decision::Unchanged);
        return converted;
    }
    void* exception{};
    auto boxed = api.runtime_invoke(methods.mobile_ui, nullptr, nullptr, &exception);
    auto mobile = !exception && boxed ? static_cast<const bool*>(api.object_unbox(boxed)) : nullptr;
    if (!mobile || !*mobile) {
        report(*scene, mobile ? Decision::Unchanged : Decision::Unavailable);
        return converted;
    }

    const auto selected = choose_scene(*scene, path, converted, locate, api.string_new_utf16);
    report(*scene, selected.decision);
    return selected.location;
}

void install() {
    require(MH_Initialize() == MH_OK, "AP: cannot initialize scene selector");
    void* previous{};
    require(MH_CreateHook(methods.convert_entry, reinterpret_cast<void*>(&convert_scene), &previous) == MH_OK &&
            previous != nullptr, "AP: cannot prepare scene selector");
    original.store(reinterpret_cast<Convert>(previous), std::memory_order_release);
    require(MH_EnableHook(methods.convert_entry) == MH_OK, "AP: cannot enable scene selector");
    Phase expected = Phase::Waiting;
    if (phase.compare_exchange_strong(expected, Phase::Ready)) {
        log("READY: ConvertLangLocation active on Unity window thread. Awaiting formation/sign-in requests.");
        if (!SetEvent(ready)) {
            phase.store(Phase::Failed);
            SetEvent(failed);
        }
    }
}

void initialize() {
    if (!api.thread_current()) return;
    const auto resolved = resolve_scenes(api, assembly);
    if (!resolved) return;
    methods = *resolved;
    install();
}

void guarded_initialize() {
    __try { initialize(); }
    __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ?
              EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        fail("AP: native fault during metadata resolution");
    }
}

void CALLBACK on_timer(HWND hwnd, UINT, UINT_PTR id, DWORD) {
    if (!prepared.load(std::memory_order_acquire) || hwnd != window ||
        id != reinterpret_cast<UINT_PTR>(&on_timer) || GetCurrentThreadId() != window_thread) return;
    static bool initializing{};
    if (initializing) return;
    initializing = true;
    if (phase.load() == Phase::Waiting) {
        try { guarded_initialize(); }
        catch (const std::exception& e) { fail(e.what()); }
        catch (...) { fail("AP: unexpected scene initialization failure"); }
    }
    if (phase.load() != Phase::Waiting) KillTimer(hwnd, id);
    initializing = false;
}

BOOL CALLBACK find_window(HWND hwnd, LPARAM output) {
    DWORD pid{};
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || GetWindow(hwnd, GW_OWNER)) return TRUE;
    wchar_t name[128]{};
    if (!GetClassNameW(hwnd, name, 128) || std::wcscmp(name, L"UnityWndClass")) return TRUE;
    RECT rect{};
    if (!GetClientRect(hwnd, &rect) || rect.right < 320 || rect.bottom < 200) return TRUE;
    *reinterpret_cast<HWND*>(output) = hwnd;
    return !IsWindowVisible(hwnd);
}
} // namespace

DWORD run_payload(HMODULE module) {
    try {
        const auto pid = GetCurrentProcessId();
        failed.value = OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name(pid, L"Failed").c_str());
        ready.value = OpenEventW(EVENT_MODIFY_STATE, FALSE, event_name(pid, L"Ready").c_str());
        Handle logging(OpenEventW(SYNCHRONIZE, FALSE, event_name(pid, L"Log").c_str()));
        require(ready.value && failed.value && logging.value, "AP: incomplete launch session");
        require(_wcsicmp(std::filesystem::path(module_path()).filename().c_str(), L"AzurPromilia.exe") == 0,
                "AP: wrong process");
        if (WaitForSingleObject(logging, 0) == WAIT_OBJECT_0) {
            auto path = std::filesystem::path(module_path(module)).parent_path() / L"logs";
            std::error_code error;
            std::filesystem::create_directories(path, error);
            path /= L"ap-" + std::to_wstring(pid) + L"-" + std::to_wstring(GetTickCount64()) + L".log";
            log_file.value = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                         CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        HMODULE pinned{};
        constexpr auto pin = GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN;
        require(GetModuleHandleExW(pin, reinterpret_cast<LPCWSTR>(module), &pinned) != FALSE,
                "AP: cannot retain callbacks");
        log("Waiting for GameAssembly.dll");
        const auto deadline = GetTickCount64() + 115000;
        while (!assembly && GetTickCount64() < deadline) {
            assembly = GetModuleHandleW(L"GameAssembly.dll");
            if (!assembly) Sleep(50);
        }
        require(assembly && GetModuleHandleExW(pin, reinterpret_cast<LPCWSTR>(assembly), &pinned),
                "AP: GameAssembly unavailable");
        api = Api::bind(assembly);
        log("Waiting for Unity window and attached IL2CPP thread");
        while (!window && GetTickCount64() < deadline) {
            EnumWindows(find_window, reinterpret_cast<LPARAM>(&window));
            if (!window) Sleep(50);
        }
        require(window != nullptr, "AP: Unity window unavailable");
        window_thread = GetWindowThreadProcessId(window, nullptr);
        require(window_thread && SetTimer(window, reinterpret_cast<UINT_PTR>(&on_timer), 50, on_timer),
                "AP: could not schedule scene initialization");
        prepared.store(true, std::memory_order_release);
        while (phase.load() == Phase::Waiting && GetTickCount64() < deadline) Sleep(50);
        if (phase.load() == Phase::Waiting) fail("AP: attached Unity thread or metadata timed out");
        return phase.load() == Phase::Ready ? ERROR_SUCCESS : ERROR_DLL_INIT_FAILED;
    } catch (const std::exception& e) {
        fail(e.what());
        return ERROR_DLL_INIT_FAILED;
    }
}

} // namespace touchui::ap
