#pragma once
#include "game.hpp"
#include "in_relay.hpp"
#include <algorithm>
#include <fstream>
#include <functional>
#include <vector>

namespace touchui::in {
struct LaunchPlan {
    std::filesystem::path entry;
    std::filesystem::path launcher_root;
    std::filesystem::path working_directory;
    std::wstring arguments;
    bool skip_launcher_ui{};
};

inline std::filesystem::path game_root_from_shipping(const std::filesystem::path& game) {
    // Expected: <GameRoot>\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe
    auto root = game;
    for (int i = 0; i < 4; ++i) root = root.parent_path();
    loader::require(!root.empty() && std::filesystem::is_directory(root),
        "Cannot resolve Infinity Nikki installation root from --game");
    return root;
}

inline bool version_directory_name(std::wstring_view name) {
    if (name.empty()) return false;
    bool saw_digit = false, saw_dot = false;
    for (const auto ch : name) {
        if (ch >= L'0' && ch <= L'9') saw_digit = true;
        else if (ch == L'.') saw_dot = true;
        else return false;
    }
    return saw_digit && saw_dot;
}

inline std::vector<unsigned> version_parts(std::wstring_view name) {
    std::vector<unsigned> parts;
    unsigned current = 0;
    bool saw_digit = false;
    for (const auto ch : name) {
        if (ch >= L'0' && ch <= L'9') {
            current = current * 10u + static_cast<unsigned>(ch - L'0');
            saw_digit = true;
        } else if (ch == L'.') {
            loader::require(saw_digit, "Invalid IN launcher version directory");
            parts.push_back(current);
            current = 0;
            saw_digit = false;
        } else {
            throw std::runtime_error("Invalid IN launcher version directory");
        }
    }
    loader::require(saw_digit, "Invalid IN launcher version directory");
    parts.push_back(current);
    return parts;
}

inline bool version_greater(std::wstring_view left, std::wstring_view right) {
    const auto a = version_parts(left), b = version_parts(right);
    const auto n = (std::max)(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const auto av = i < a.size() ? a[i] : 0u;
        const auto bv = i < b.size() ? b[i] : 0u;
        if (av != bv) return av > bv;
    }
    return false;
}

inline std::filesystem::path find_latest_xstarter(const std::filesystem::path& install_root) {
    loader::require(!install_root.empty() && std::filesystem::is_directory(install_root),
        "Official Infinity Nikki launcher directory not found");
    std::filesystem::path best;
    std::wstring best_version;
    for (const auto& entry : std::filesystem::directory_iterator(install_root)) {
        if (!entry.is_directory()) continue;
        const auto version = entry.path().filename().wstring();
        if (!version_directory_name(version)) continue;
        const auto candidate = entry.path() / L"xstarter.exe";
        if (!std::filesystem::is_regular_file(candidate)) continue;
        if (best.empty() || version_greater(version, best_version)) {
            best = candidate;
            best_version = version;
        }
    }
    loader::require(!best.empty(),
        "Official Infinity Nikki xstarter.exe not found under the launcher install directory");
    return best;
}

inline std::filesystem::path default_launcher_marker() {
    for (const auto& candidate : {
        std::filesystem::path(L"C:\\Program Files\\InfinityNikkiGlobal Launcher\\launcher.exe"),
        std::filesystem::path(L"C:\\Program Files (x86)\\InfinityNikkiGlobal Launcher\\launcher.exe"),
        std::filesystem::path(L"C:\\Program Files\\InfinityNikki Launcher\\launcher.exe")}) {
        if (std::filesystem::is_regular_file(candidate)) return candidate;
    }
    return {};
}

inline void require_x64_pe(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    file.read(reinterpret_cast<char*>(&dos), sizeof(dos));
    loader::require(file.good() && dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew >= sizeof(dos) && dos.e_lfanew < 0x100000,
        "Invalid IN launcher PE header");
    file.seekg(dos.e_lfanew);
    file.read(reinterpret_cast<char*>(&nt), sizeof(nt));
    loader::require(file.good() && nt.Signature == IMAGE_NT_SIGNATURE &&
        nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
        nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC,
        "Official Infinity Nikki launcher must be Windows x64");
}

inline LaunchPlan plan_for(const std::filesystem::path& requested = {}) {
    LaunchPlan plan;
    auto selected = requested;
    if (selected.empty()) {
        const auto marker = default_launcher_marker();
        loader::require(!marker.empty(),
            "Official Infinity Nikki launcher not found; specify --in-launcher <xstarter.exe, launcher.exe or InfinityNikki.exe>");
        plan.launcher_root = marker.parent_path();
        plan.entry = find_latest_xstarter(plan.launcher_root);
        plan.working_directory = plan.launcher_root;
        plan.arguments = L"-skiplauncher";
        plan.skip_launcher_ui = true;
    } else {
        loader::require(std::filesystem::is_regular_file(selected) &&
            (relay::launcher_executable_name(selected) || relay::bootstrap_executable_name(selected)),
            "Official Infinity Nikki launcher not found; specify --in-launcher <xstarter.exe, launcher.exe or InfinityNikki.exe>");
        const auto name = selected.filename().wstring();
        if (_wcsicmp(name.c_str(), L"xstarter.exe") == 0) {
            const auto version_dir = selected.parent_path();
            plan.launcher_root = version_directory_name(version_dir.filename().wstring())
                ? version_dir.parent_path() : version_dir;
            plan.entry = selected;
            plan.working_directory = plan.launcher_root;
            plan.arguments = L"-skiplauncher";
            plan.skip_launcher_ui = true;
        } else if (relay::bootstrap_executable_name(selected)) {
            plan.entry = selected;
            plan.working_directory = selected.parent_path();
            plan.skip_launcher_ui = false;
        } else {
            plan.launcher_root = selected.parent_path();
            plan.entry = selected;
            plan.working_directory = selected.parent_path();
            plan.skip_launcher_ui = false;
        }
    }

    loader::require(!plan.entry.empty() && std::filesystem::is_regular_file(plan.entry),
        "Official Infinity Nikki launcher not found; specify --in-launcher <xstarter.exe, launcher.exe or InfinityNikki.exe>");
    require_x64_pe(plan.entry);
    return plan;
}

inline std::filesystem::path launcher_for(const std::filesystem::path& requested = {}) {
    return plan_for(requested).entry;
}

inline void require_launcher_stopped() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    loader::require(snapshot.value != INVALID_HANDLE_VALUE, "Cannot enumerate IN launcher processes");
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    loader::require(Process32FirstW(snapshot, &entry) != FALSE, "Cannot inspect IN launcher processes");
    do {
        loader::require(!relay::launcher_executable_name(entry.szExeFile) &&
            !relay::bootstrap_executable_name(entry.szExeFile),
            "Infinity Nikki launcher or bootstrap (launcher.exe / xstarter.exe / InfinityNikki.exe) is already running. Exit it (including tray) first.");
    } while (Process32NextW(snapshot, &entry));
    loader::require(GetLastError() == ERROR_NO_MORE_FILES, "IN launcher process enumeration failed");
}

inline std::wstring combine_arguments(std::wstring_view prefix, std::wstring_view extra) {
    if (prefix.empty()) return std::wstring(extra);
    if (extra.empty()) return std::wstring(prefix);
    return std::wstring(prefix) + L" " + std::wstring(extra);
}

inline void launch_mobile(const std::filesystem::path& game_path, const LaunchPlan& plan,
    const std::filesystem::path& payload, bool logging, std::wstring_view extra_arguments,
    const std::function<void(std::string_view)>& stage) {
    require_launcher_stopped();
    const auto game_root = game_root_from_shipping(game_path);
    const auto start_arguments = combine_arguments(plan.arguments, extra_arguments);

    const auto key = L"Local\\TouchUILaunch.IN.Session." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
    relay::Session session(key, true);
    relay::copy(session.mapping->game, game_path.wstring());
    if (!plan.launcher_root.empty()) relay::copy(session.mapping->launcher_root, plan.launcher_root.wstring());
    relay::copy(session.mapping->game_root, game_root.wstring());
    relay::copy(session.mapping->payload, payload.wstring());
    session.mapping->logging = logging ? 1u : 0u;
    InterlockedExchange(&session.mapping->active, 1);

    struct Stop {
        relay::Session& session;
        ~Stop() { InterlockedExchange(&session.mapping->active, 0); }
    } stop{session};

    struct OwnedJob {
        Handle handle{CreateJobObjectW(nullptr, nullptr)};
        bool released{};
        ~OwnedJob() { if (handle.value && !released) TerminateJobObject(handle, 2); }
    } job;
    loader::require(job.handle.value != nullptr, "Cannot create owned IN launch job");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    loader::require(SetInformationJobObject(job.handle, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) != FALSE,
        "Cannot configure owned IN launch cleanup");

    stage(plan.skip_launcher_ui
        ? "IN: create official xstarter suspended"
        : "IN: create official launcher suspended");
    game::Child child;
    child.start(plan.entry, true, start_arguments, nullptr, nullptr, plan.working_directory);
    loader::require(AssignProcessToJobObject(job.handle, child.info.hProcess) != FALSE,
        "Cannot track owned IN launcher descendants");

    stage("IN: load CreateProcessW relay in owned official launcher");
    relay::Startup startup(child.info.dwProcessId, session, relay::Role::Bridge);
    startup.load(child.info.hProcess, payload);
    stage(plan.skip_launcher_ui
        ? "IN: relay installed; start the game with xstarter -skiplauncher"
        : "IN: relay installed; start the game from the official launcher (up to 10 min)");
    child.resume();

    auto deadline = GetTickCount64() + (plan.skip_launcher_ui ? 180000 : 600000);
    bool mapped{};
    Handle game_process;
    for (;;) {
        ResetEvent(session.changed);
        if (!game_process.value)
            game_process.value = reinterpret_cast<HANDLE>(InterlockedExchange64(&session.mapping->game_handle, 0));
        const auto state = relay::read(session.mapping->state);
        if (state == relay::Failed)
            throw std::runtime_error(std::string("IN relay: ") + session.mapping->error);
        if (game_process.value && WaitForSingleObject(game_process, 0) == WAIT_OBJECT_0) {
            DWORD code{};
            GetExitCodeProcess(game_process, &code);
            throw std::runtime_error("Owned IN game exited before UI acceptance, status=" + loader::hex(code));
        }
        if (state == relay::Ready) {
            limits.BasicLimitInformation.LimitFlags = 0;
            loader::require(SetInformationJobObject(job.handle, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) != FALSE,
                "Cannot release owned IN launch cleanup after successful initialization");
            stage("IN: reflection hooks installed (preview platform + TouchScreen getters + observers)");
            job.released = true;
            child.release();
            return;
        }
        if (state == relay::Mapped && !mapped) {
            mapped = true;
            deadline = GetTickCount64() + 180000;
            stage("IN: verified DLL in owned X6Game-Win64-Shipping.exe; waiting for UE5 reflection hooks");
        }
        JOBOBJECT_BASIC_ACCOUNTING_INFORMATION accounting{};
        loader::require(QueryInformationJobObject(job.handle, JobObjectBasicAccountingInformation, &accounting, sizeof(accounting), nullptr) != FALSE,
            "Cannot query owned IN launcher descendants");
        loader::require(accounting.ActiveProcesses != 0, "Owned IN launcher/game tree exited before UI initialization");
        loader::require(GetTickCount64() < deadline,
            mapped ? "IN UI initialization timed out"
                   : (plan.skip_launcher_ui
                        ? "No game launch observed from owned IN xstarter within 3 min"
                        : "No game launch observed from owned IN launcher within 10 min"));
        WaitForSingleObject(session.changed, 200);
    }
}
}
