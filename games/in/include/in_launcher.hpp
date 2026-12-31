#pragma once
#include "game.hpp"
#include "in_relay.hpp"
#include <fstream>
#include <functional>

namespace touchui::in {
inline std::filesystem::path game_root_from_shipping(const std::filesystem::path& game) {
    // Expected: <GameRoot>\X6Game\Binaries\Win64\X6Game-Win64-Shipping.exe
    auto root = game;
    for (int i = 0; i < 4; ++i) root = root.parent_path();
    loader::require(!root.empty() && std::filesystem::is_directory(root),
        "Cannot resolve Infinity Nikki installation root from --game");
    return root;
}

inline std::filesystem::path launcher_for(const std::filesystem::path& requested = {}) {
    auto launcher = requested;
    if (launcher.empty()) {
        for (const auto& candidate : {
            std::filesystem::path(L"C:\\Program Files\\InfinityNikkiGlobal Launcher\\launcher.exe"),
            std::filesystem::path(L"C:\\Program Files (x86)\\InfinityNikkiGlobal Launcher\\launcher.exe"),
            std::filesystem::path(L"C:\\Program Files\\InfinityNikki Launcher\\launcher.exe")}) {
            if (std::filesystem::is_regular_file(candidate)) {
                launcher = candidate;
                break;
            }
        }
    }
    loader::require(!launcher.empty() && std::filesystem::is_regular_file(launcher) &&
        (relay::launcher_executable_name(launcher) || relay::bootstrap_executable_name(launcher)),
        "Official Infinity Nikki launcher not found; specify --in-launcher <launcher.exe or InfinityNikki.exe>");

    // Validate x64 PE before elevation without executing the launcher.
    std::ifstream file(launcher, std::ios::binary);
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
    return launcher;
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

inline void launch_mobile(const std::filesystem::path& game_path, const std::filesystem::path& launcher,
    const std::filesystem::path& payload, bool logging, std::wstring_view arguments,
    const std::function<void(std::string_view)>& stage) {
    require_launcher_stopped();
    const auto game_root = game_root_from_shipping(game_path);
    const auto launcher_root = relay::launcher_executable_name(launcher) ? launcher.parent_path() : std::filesystem::path{};

    const auto key = L"Local\\TouchUILaunch.IN.Session." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetTickCount64());
    relay::Session session(key, true);
    relay::copy(session.mapping->game, game_path.wstring());
    if (!launcher_root.empty()) relay::copy(session.mapping->launcher_root, launcher_root.wstring());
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

    stage("IN: create official launcher suspended");
    game::Child child;
    child.start(launcher, true, std::wstring(arguments));
    loader::require(AssignProcessToJobObject(job.handle, child.info.hProcess) != FALSE,
        "Cannot track owned IN launcher descendants");

    stage("IN: load CreateProcessW relay in owned official launcher");
    relay::Startup startup(child.info.dwProcessId, session, relay::Role::Bridge);
    startup.load(child.info.hProcess, payload);
    stage("IN: relay installed; start the game from the official launcher (up to 10 min)");
    child.resume();

    auto deadline = GetTickCount64() + 600000;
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
            mapped ? "IN UI initialization timed out" : "No game launch observed from owned IN launcher within 10 min");
        WaitForSingleObject(session.changed, 200);
    }
}
}
