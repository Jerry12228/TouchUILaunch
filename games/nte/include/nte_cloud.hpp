#pragma once

#include "game.hpp"
#include "nte_launcher.hpp"
#include "nte_login_host.hpp"
#include "nte_relay.hpp"
#include "win_util.hpp"
#include <shlobj.h>
#include <tlhelp32.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace touchui::nte {

enum class CloudRegion { CN, Global };
enum class ClientEdition { Default, Hd, Uhd };

inline constexpr std::wstring_view cn_cloud_flags = L"-osType=11 -cloudgame=1";
inline constexpr std::wstring_view global_cloud_flags = L"-cloudgame=1";
inline constexpr std::string_view engine_ini_section = "SystemSettings";
inline constexpr std::string_view engine_ini_key = "Slate.PreventDuplicateMouseEventsForTouchForWindows7";
inline constexpr std::string_view engine_ini_entry = "Slate.PreventDuplicateMouseEventsForTouchForWindows7=1";

namespace cloud_detail {

inline bool iequals(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (towlower(a[i]) != towlower(b[i])) return false;
    }
    return true;
}

inline bool iequals_ascii(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

inline bool istarts_with(std::wstring_view text, std::wstring_view prefix) {
    return text.size() >= prefix.size() && iequals(text.substr(0, prefix.size()), prefix);
}

inline std::string_view trim_ascii(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return text;
}

inline std::vector<std::wstring> split_tokens(std::wstring_view text) {
    std::vector<std::wstring> tokens;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && iswspace(text[i])) ++i;
        if (i >= text.size()) break;
        std::wstring token;
        bool quoted = false;
        while (i < text.size()) {
            const wchar_t ch = text[i];
            if (ch == L'"') {
                quoted = !quoted;
                ++i;
                continue;
            }
            if (!quoted && iswspace(ch)) break;
            token.push_back(ch);
            ++i;
        }
        if (!token.empty()) tokens.push_back(std::move(token));
    }
    return tokens;
}

inline bool has_option_prefix(std::wstring_view args, std::wstring_view prefix) {
    for (const auto& token : split_tokens(args)) {
        if (istarts_with(token, prefix)) return true;
    }
    return false;
}

inline std::string utf16le_to_utf8(std::string_view bytes) {
    if (bytes.size() < 2) return {};
    const size_t wchar_count = bytes.size() / 2;
    std::wstring wide(wchar_count, L'\0');
    for (size_t i = 0; i < wchar_count; ++i) {
        const auto lo = static_cast<unsigned char>(bytes[i * 2]);
        const auto hi = static_cast<unsigned char>(bytes[i * 2 + 1]);
        wide[i] = static_cast<wchar_t>(lo | (static_cast<unsigned>(hi) << 8));
    }
    if (wide.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

inline std::optional<std::string> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

inline void write_bytes(const std::filesystem::path& path, std::string_view content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("NTE: cannot open Engine.ini for writing");
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) throw std::runtime_error("NTE: failed writing Engine.ini");
}

inline bool is_safe_suffix(std::wstring_view suffix) {
    if (suffix.empty() || suffix.size() > 64) return false;
    for (wchar_t ch : suffix) {
        const bool ok = (ch >= L'0' && ch <= L'9') || (ch >= L'A' && ch <= L'Z') ||
            (ch >= L'a' && ch <= L'z') || ch == L'_' || ch == L'-';
        if (!ok) return false;
    }
    return true;
}

inline HANDLE find_matching_game_handle(const std::filesystem::path& game_path, DWORD* pid_out = nullptr) {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.value == INVALID_HANDLE_VALUE) return nullptr;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) return nullptr;
    do {
        if (!iequals(entry.szExeFile, L"HTGame.exe")) continue;
        Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, entry.th32ProcessID));
        if (!process.value) continue;
        std::vector<wchar_t> buffer(32768);
        DWORD length = static_cast<DWORD>(buffer.size());
        if (QueryFullProcessImageNameW(process, 0, buffer.data(), &length)) {
            const std::filesystem::path candidate(std::wstring(buffer.data(), length));
            if (relay::same_path(candidate, game_path)) {
                if (pid_out) *pid_out = entry.th32ProcessID;
                HANDLE result = process.value;
                process.value = nullptr;
                return result;
            }
        }
    } while (Process32NextW(snapshot, &entry));
    return nullptr;
}

inline bool any_launcher_running() {
    Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.value == INVALID_HANDLE_VALUE) return true;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) return false;
    do {
        if (relay::launcher_name(entry.szExeFile)) return true;
    } while (Process32NextW(snapshot, &entry));
    return false;
}

} // namespace cloud_detail

inline CloudRegion region_from_name(std::wstring_view region) {
    if (cloud_detail::iequals(region, L"CN")) return CloudRegion::CN;
    if (cloud_detail::iequals(region, L"Global")) return CloudRegion::Global;
    throw std::runtime_error("NTE region must be CN or Global");
}

inline CloudRegion region_from_launcher(const std::filesystem::path& launcher, const std::filesystem::path& root) {
    const auto name = launcher.filename().wstring();
    if (cloud_detail::iequals(name, L"NTEGlobalLauncher.exe") || cloud_detail::iequals(name, L"NTEGlobalGame.exe")) {
        return CloudRegion::Global;
    }
    if (cloud_detail::iequals(name, L"NTELauncher.exe") || cloud_detail::iequals(name, L"NTEGame.exe")) {
        return CloudRegion::CN;
    }
    std::error_code ec;
    const bool has_cn = std::filesystem::is_regular_file(root / L"NTELauncher" / L"NTEGame.exe", ec);
    const bool has_global = std::filesystem::is_regular_file(root / L"NTEGlobal" / L"NTEGlobalGame.exe", ec);
    loader::require(has_cn != has_global, "Cannot determine NTE region from official launcher");
    return has_global ? CloudRegion::Global : CloudRegion::CN;
}

inline ClientEdition detect_edition(const std::filesystem::path& game) {
    namespace fs = std::filesystem;
    const fs::path relative(L"Client/WindowsNoEditor/HT/Binaries/Win64/HTGame.exe");
    fs::path content_root = game;
    for (const auto& component : relative) {
        (void)component;
        content_root = content_root.parent_path();
    }
    if (!relay::same_path(content_root / relative, game)) return ClientEdition::Default;
    const auto folder = content_root.filename().wstring();
    if (cloud_detail::iequals(folder, L"hd")) return ClientEdition::Hd;
    if (cloud_detail::iequals(folder, L"uhd")) return ClientEdition::Uhd;
    return ClientEdition::Default;
}

inline std::optional<std::wstring> extract_saved_dir_suffix(std::wstring_view extra) {
    for (const auto& token : cloud_detail::split_tokens(extra)) {
        std::wstring_view view(token);
        if (cloud_detail::istarts_with(view, L"--saveddirsuffix=")) {
            view.remove_prefix(17);
        } else if (cloud_detail::istarts_with(view, L"-saveddirsuffix=")) {
            view.remove_prefix(16);
        } else {
            continue;
        }
        if (cloud_detail::is_safe_suffix(view)) return std::wstring(view);
    }
    return std::nullopt;
}

inline std::wstring saved_directory_name(CloudRegion region, ClientEdition edition, std::wstring_view extra = {}) {
    if (auto explicit_suffix = extract_saved_dir_suffix(extra)) {
        return L"Saved_" + *explicit_suffix;
    }
    if (region == CloudRegion::Global) {
        return edition == ClientEdition::Hd ? L"Saved_GlobalHd" : L"Saved_Global";
    }
    return edition == ClientEdition::Hd ? L"Saved_Hd" : L"Saved";
}

inline std::filesystem::path local_app_data_dir() {
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw);
    if (FAILED(hr) || !raw) {
        if (raw) CoTaskMemFree(raw);
        throw std::runtime_error("NTE: cannot locate %LOCALAPPDATA% directory");
    }
    std::filesystem::path result(raw);
    CoTaskMemFree(raw);
    return result;
}

inline std::filesystem::path engine_ini_path(const std::filesystem::path& local_app_data, CloudRegion region,
    ClientEdition edition, std::wstring_view extra = {}) {
    return local_app_data / L"HT" / saved_directory_name(region, edition, extra) / L"Config" / L"Windows" / L"Engine.ini";
}

inline std::wstring_view cloud_flags(CloudRegion region) noexcept {
    // Global 1.6.4 enters a login loop when -osType=11 is supplied, while
    // -cloudgame=1 alone enables mobile touch UI and preserves login.
    return region == CloudRegion::Global ? global_cloud_flags : cn_cloud_flags;
}

inline std::wstring independent_game_arguments(CloudRegion region, ClientEdition edition, std::wstring_view extra = {}) {
    std::wstring out;
    auto append = [&](std::wstring_view token) {
        if (token.empty()) return;
        if (!out.empty()) out.push_back(L' ');
        out += token;
    };
    if (region == CloudRegion::CN && edition == ClientEdition::Hd && !extract_saved_dir_suffix(extra)) {
        append(L"--saveddirsuffix=Hd");
    }
    if (region == CloudRegion::CN && !cloud_detail::has_option_prefix(extra, L"-osType=")) {
        append(L"-osType=11");
    }
    if (!cloud_detail::has_option_prefix(extra, L"-cloudgame=")) {
        append(L"-cloudgame=1");
    }
    if (!extra.empty()) append(extra);
    return out;
}

inline std::wstring official_launcher_arguments(CloudRegion region, std::wstring_view extra = {}) {
    std::wstring out = L"\"gameCmd=";
    out += cloud_flags(region);
    out += L"\"";
    if (!extra.empty()) {
        out.push_back(L' ');
        out += extra;
    }
    return out;
}

// Section-aware INI merger that preserves all existing sections/keys while
// ensuring [SystemSettings] contains Slate.PreventDuplicateMouseEventsForTouchForWindows7=1.
inline std::string merge_engine_ini(std::string_view existing) {
    std::string decoded;
    if (existing.size() >= 2 &&
        static_cast<unsigned char>(existing[0]) == 0xFF &&
        static_cast<unsigned char>(existing[1]) == 0xFE) {
        decoded = cloud_detail::utf16le_to_utf8(existing.substr(2));
        existing = decoded;
    } else if (existing.size() >= 3 &&
        static_cast<unsigned char>(existing[0]) == 0xEF &&
        static_cast<unsigned char>(existing[1]) == 0xBB &&
        static_cast<unsigned char>(existing[2]) == 0xBF) {
        existing.remove_prefix(3);
    }

    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < existing.size()) {
        size_t end = pos;
        while (end < existing.size() && existing[end] != '\r' && existing[end] != '\n') ++end;
        lines.emplace_back(existing.substr(pos, end - pos));
        pos = end;
        if (pos < existing.size() && existing[pos] == '\r') ++pos;
        if (pos < existing.size() && existing[pos] == '\n') ++pos;
    }

    std::vector<std::string> output;
    output.reserve(lines.size() + 3);
    bool found_section = false;
    bool in_target_section = false;
    bool wrote_key = false;

    auto flush_missing_key = [&]() {
        if (!in_target_section || wrote_key) return;
        size_t insert_at = output.size();
        while (insert_at > 0 && cloud_detail::trim_ascii(output[insert_at - 1]).empty()) {
            --insert_at;
        }
        output.insert(output.begin() + static_cast<std::ptrdiff_t>(insert_at), std::string(engine_ini_entry));
        wrote_key = true;
    };

    for (const auto& line : lines) {
        const std::string_view trimmed = cloud_detail::trim_ascii(line);
        if (trimmed.size() >= 2 && trimmed.front() == '[' && trimmed.back() == ']') {
            flush_missing_key();
            const std::string_view section = cloud_detail::trim_ascii(trimmed.substr(1, trimmed.size() - 2));
            in_target_section = cloud_detail::iequals_ascii(section, engine_ini_section);
            if (in_target_section) found_section = true;
            output.push_back(line);
            continue;
        }
        if (in_target_section) {
            const size_t eq = line.find('=');
            if (eq != std::string::npos) {
                const std::string_view key = cloud_detail::trim_ascii(std::string_view(line).substr(0, eq));
                if (cloud_detail::iequals_ascii(key, engine_ini_key)) {
                    if (!wrote_key) {
                        output.emplace_back(engine_ini_entry);
                        wrote_key = true;
                    }
                    continue;
                }
            }
        }
        output.push_back(line);
    }
    flush_missing_key();

    if (!found_section) {
        if (!output.empty() && !cloud_detail::trim_ascii(output.back()).empty()) {
            output.emplace_back();
        }
        output.emplace_back("[SystemSettings]");
        output.emplace_back(engine_ini_entry);
    }

    std::string result;
    for (const auto& line : output) {
        result += line;
        result += "\r\n";
    }
    return result;
}

// RAII guard that temporarily merges Slate.PreventDuplicateMouseEventsForTouchForWindows7=1
// into %LOCALAPPDATA%\HT\Saved*\Config\Windows\Engine.ini with FILE_ATTRIBUTE_READONLY,
// then restores the exact original bytes and file attributes (or removes the file if new).
class EngineIniGuard {
    std::filesystem::path ini_path_;
    bool existed_{false};
    DWORD original_attributes_{INVALID_FILE_ATTRIBUTES};
    std::string original_bytes_;
    std::atomic<bool> restored_{false};

public:
    explicit EngineIniGuard(std::filesystem::path ini_path) : ini_path_(std::move(ini_path)) {
        namespace fs = std::filesystem;
        std::error_code ec;
        if (fs::exists(ini_path_, ec)) {
            loader::require(fs::is_regular_file(ini_path_, ec), "NTE: Engine.ini path is not a regular file");
            existed_ = true;
            original_attributes_ = GetFileAttributesW(ini_path_.c_str());
            loader::require(original_attributes_ != INVALID_FILE_ATTRIBUTES, "NTE: cannot read Engine.ini attributes");
            auto bytes = cloud_detail::read_bytes(ini_path_);
            loader::require(bytes.has_value(), "NTE: cannot read existing Engine.ini");
            original_bytes_ = std::move(*bytes);
        } else {
            fs::create_directories(ini_path_.parent_path(), ec);
            loader::require(!ec, "NTE: cannot create Engine.ini parent directory");
        }

        try {
            const std::string merged = merge_engine_ini(original_bytes_);
            if (existed_ && (original_attributes_ & FILE_ATTRIBUTE_READONLY) != 0) {
                const DWORD writable = original_attributes_ & ~FILE_ATTRIBUTE_READONLY;
                loader::require(SetFileAttributesW(ini_path_.c_str(), writable ? writable : FILE_ATTRIBUTE_NORMAL) != FALSE,
                    "NTE: cannot clear read-only attribute on Engine.ini");
            }
            cloud_detail::write_bytes(ini_path_, merged);
            const DWORD current_attrs = GetFileAttributesW(ini_path_.c_str());
            loader::require(current_attrs != INVALID_FILE_ATTRIBUTES, "NTE: cannot read staged Engine.ini attributes");
            loader::require(SetFileAttributesW(ini_path_.c_str(), current_attrs | FILE_ATTRIBUTE_READONLY) != FALSE,
                "NTE: cannot set read-only attribute on staged Engine.ini");
        } catch (...) {
            restore();
            throw;
        }
    }

    EngineIniGuard(const EngineIniGuard&) = delete;
    EngineIniGuard& operator=(const EngineIniGuard&) = delete;

    ~EngineIniGuard() {
        restore();
    }

    void restore() noexcept {
        if (restored_.exchange(true)) return;
        try {
            const DWORD current = GetFileAttributesW(ini_path_.c_str());
            if (current != INVALID_FILE_ATTRIBUTES && (current & FILE_ATTRIBUTE_READONLY) != 0) {
                const DWORD writable = current & ~FILE_ATTRIBUTE_READONLY;
                SetFileAttributesW(ini_path_.c_str(), writable ? writable : FILE_ATTRIBUTE_NORMAL);
            }
            if (existed_) {
                cloud_detail::write_bytes(ini_path_, original_bytes_);
                if (original_attributes_ != INVALID_FILE_ATTRIBUTES) {
                    SetFileAttributesW(ini_path_.c_str(), original_attributes_);
                }
            } else {
                std::error_code ec;
                std::filesystem::remove(ini_path_, ec);
            }
        } catch (...) {
            // Best-effort cleanup during unwinding or console shutdown.
        }
    }

    const std::filesystem::path& path() const noexcept { return ini_path_; }
};

namespace cloud_detail {

inline std::atomic<EngineIniGuard*>& active_engine_guard_slot() noexcept {
    static std::atomic<EngineIniGuard*> slot{nullptr};
    return slot;
}

inline BOOL WINAPI engine_console_ctrl_handler(DWORD ctrl_type) noexcept {
    switch (ctrl_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            if (auto* guard = active_engine_guard_slot().load(std::memory_order_acquire)) {
                guard->restore();
            }
            return FALSE;
        default:
            return FALSE;
    }
}

} // namespace cloud_detail

class ActiveEngineIniGuardScope {
    bool installed_{};

public:
    explicit ActiveEngineIniGuardScope(EngineIniGuard& guard) noexcept {
        cloud_detail::active_engine_guard_slot().store(&guard, std::memory_order_release);
        installed_ = SetConsoleCtrlHandler(cloud_detail::engine_console_ctrl_handler, TRUE) != 0;
    }

    ActiveEngineIniGuardScope(const ActiveEngineIniGuardScope&) = delete;
    ActiveEngineIniGuardScope& operator=(const ActiveEngineIniGuardScope&) = delete;

    ~ActiveEngineIniGuardScope() {
        if (installed_) SetConsoleCtrlHandler(cloud_detail::engine_console_ctrl_handler, FALSE);
        cloud_detail::active_engine_guard_slot().store(nullptr, std::memory_order_release);
    }
};

inline void launch_no_inject(const std::filesystem::path& game_path, const std::filesystem::path& launcher,
    std::wstring_view extra_arguments, const std::function<void(std::string_view)>& stage,
    const LoginHostPlan* host = nullptr) {
    require_launcher_stopped();
    const CloudRegion region = host
        ? region_from_name(host->region)
        : region_from_launcher(launcher, installation_root(game_path, launcher));
    const ClientEdition edition = detect_edition(game_path);
    const std::filesystem::path ini_path = engine_ini_path(local_app_data_dir(), region, edition, extra_arguments);

    stage("NTE: stage temporary read-only Engine.ini for touch input");
    EngineIniGuard config_guard(ini_path);
    ActiveEngineIniGuardScope active_guard(config_guard);

    if (host) {
        const std::wstring effective_args = independent_game_arguments(region, edition, extra_arguments);
        stage("NTE: start independent SDK login host without DLL injection");
        game::Child child;
        child.start(host->executable, false, host->arguments(effective_args));
        child.release();
        stage("NTE: waiting for independent login host and game to exit before restoring Engine.ini");
        if (WaitForSingleObject(child.info.hProcess, INFINITE) != WAIT_OBJECT_0) {
            throw std::runtime_error("NTE: cannot wait for independent login host exit");
        }
        // Defensively keep Engine.ini staged if HTGame.exe outlives the login host.
        if (Handle game(cloud_detail::find_matching_game_handle(game_path)); game.value) {
            stage("NTE: login host exited while game is still running; waiting for game exit");
            WaitForSingleObject(game, INFINITE);
        }
        config_guard.restore();
        stage("NTE: game exited and temporary Engine.ini restored");
        return;
    }

    const std::wstring launcher_args = official_launcher_arguments(region, extra_arguments);
    stage("NTE: start official launcher with cloud touch UI arguments (no DLL injection)");
    game::Child child;
    child.start(launcher, false, launcher_args);
    child.release();
    stage("NTE: start the game from the official launcher (up to 5 min); waiting to restore Engine.ini on exit");

    const ULONGLONG deadline = GetTickCount64() + 300000;
    ULONGLONG no_launcher_since = 0;
    for (;;) {
        if (Handle game(cloud_detail::find_matching_game_handle(game_path)); game.value) {
            stage("NTE: game started; waiting for game exit to restore Engine.ini");
            if (WaitForSingleObject(game, INFINITE) != WAIT_OBJECT_0) {
                throw std::runtime_error("NTE: cannot wait for game exit");
            }
            config_guard.restore();
            stage("NTE: game exited and temporary Engine.ini restored");
            return;
        }
        const bool bootstrap_alive = WaitForSingleObject(child.info.hProcess, 0) == WAIT_TIMEOUT;
        if (!bootstrap_alive && !cloud_detail::any_launcher_running()) {
            const ULONGLONG now = GetTickCount64();
            if (no_launcher_since == 0) no_launcher_since = now;
            if (now - no_launcher_since >= 5000) {
                throw std::runtime_error("NTE official launcher exited before starting the game");
            }
        } else {
            no_launcher_since = 0;
        }
        if (GetTickCount64() >= deadline) {
            throw std::runtime_error("No game launch observed from official NTE launcher within 5 min");
        }
        Sleep(200);
    }
}

} // namespace touchui::nte
