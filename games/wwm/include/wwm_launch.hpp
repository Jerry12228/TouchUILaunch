#pragma once

#include "win_util.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace touchui::wwm {

inline constexpr std::wstring_view unisdk_base_dll = L"NtUniSdkBase.dll";
inline constexpr std::wstring_view config_filename = L"ntunisdk.cfg";
inline constexpr std::wstring_view fallback_config_short = L"ntunisdk";
inline constexpr std::wstring_view fallback_config_default = L"ntunisdk_config";

inline constexpr std::string_view cloud_platform_key = "CLOUD_GAME_CLIENT_PLATFORM";
inline constexpr std::string_view cloud_platform_value = "ad";
inline constexpr std::string_view cloud_device_info_key = "CLOUD_GAME_CLIENT_DEVICE_INFO";
inline constexpr std::string_view cloud_device_info_default = R"({"hasCutout":false,"cutoutWidth":0})";

namespace detail {

inline bool iequals(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (towlower(a[i]) != towlower(b[i])) return false;
    }
    return true;
}

inline void skip_ws(std::string_view text, size_t& pos) {
    while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) ++pos;
}

inline std::optional<std::string> parse_json_string(std::string_view text, size_t& pos) {
    if (pos >= text.size() || text[pos] != '"') return std::nullopt;
    ++pos;
    std::string out;
    while (pos < text.size()) {
        const char ch = text[pos++];
        if (ch == '"') return out;
        if (ch != '\\') {
            out.push_back(ch);
            continue;
        }
        if (pos >= text.size()) return std::nullopt;
        const char esc = text[pos++];
        switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos + 4 > text.size()) return std::nullopt;
                unsigned code = 0;
                for (int i = 0; i < 4; ++i) {
                    const char h = text[pos++];
                    code <<= 4;
                    if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
                    else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(h - 'A' + 10);
                    else return std::nullopt;
                }
                if (code <= 0x7F) {
                    out.push_back(static_cast<char>(code));
                } else if (code <= 0x7FF) {
                    out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                    out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                } else {
                    out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                    out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                    out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                }
                break;
            }
            default:
                return std::nullopt;
        }
    }
    return std::nullopt;
}

inline std::string escape_json_string(std::string_view value) {
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (unsigned char ch : value) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (ch < 0x20) {
                    static constexpr char hex[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(hex[ch >> 4]);
                    out.push_back(hex[ch & 0x0F]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

inline std::vector<std::pair<std::string, std::string>> parse_flat_json_object(std::string_view text) {
    // Strip optional UTF-8 BOM before parsing.
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }
    size_t pos = 0;
    skip_ws(text, pos);
    if (pos >= text.size() || text[pos] != '{') return {};
    ++pos;
    std::vector<std::pair<std::string, std::string>> entries;
    while (pos < text.size()) {
        skip_ws(text, pos);
        if (pos < text.size() && text[pos] == '}') return entries;
        auto key = parse_json_string(text, pos);
        if (!key) return {};
        skip_ws(text, pos);
        if (pos >= text.size() || text[pos] != ':') return {};
        ++pos;
        skip_ws(text, pos);
        if (pos >= text.size()) return {};
        std::string value;
        if (text[pos] == '"') {
            auto parsed = parse_json_string(text, pos);
            if (!parsed) return {};
            value = std::move(*parsed);
        } else {
            const size_t start = pos;
            while (pos < text.size() && text[pos] != ',' && text[pos] != '}' &&
                   !std::isspace(static_cast<unsigned char>(text[pos]))) {
                ++pos;
            }
            if (pos == start) return {};
            value.assign(text.substr(start, pos - start));
        }
        auto existing = std::find_if(entries.begin(), entries.end(),
                                     [&](const auto& kv) { return kv.first == *key; });
        if (existing != entries.end()) existing->second = std::move(value);
        else entries.emplace_back(std::move(*key), std::move(value));
        skip_ws(text, pos);
        if (pos < text.size() && text[pos] == ',') {
            ++pos;
            continue;
        }
        if (pos < text.size() && text[pos] == '}') return entries;
        return {};
    }
    return {};
}

inline std::optional<std::string> read_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

inline void write_bytes(const std::filesystem::path& path, std::string_view content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("WWM: cannot open ntunisdk.cfg for writing");
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) throw std::runtime_error("WWM: failed writing ntunisdk.cfg");
}

inline void add_unique_dir(std::vector<std::filesystem::path>& dirs, const std::filesystem::path& candidate) {
    std::error_code ec;
    const auto normalized = std::filesystem::weakly_canonical(candidate, ec);
    const auto& value = ec ? candidate : normalized;
    for (const auto& existing : dirs) {
        if (iequals(existing.wstring(), value.wstring())) return;
    }
    dirs.push_back(value);
}

} // namespace detail

// Merge WWM cloud-mobile properties into an existing flat JSON config object
// (such as {"EB":"1"} from ntunisdk_config), preserving all unrelated keys.
inline std::string build_config_json(std::string_view existing_json) {
    auto entries = detail::parse_flat_json_object(existing_json);
    auto upsert = [&](std::string_view key, std::string_view value, bool overwrite) {
        auto it = std::find_if(entries.begin(), entries.end(),
                               [&](const auto& kv) { return kv.first == key; });
        if (it != entries.end()) {
            if (overwrite) it->second = std::string(value);
        } else {
            entries.emplace_back(std::string(key), std::string(value));
        }
    };
    upsert(cloud_platform_key, cloud_platform_value, true);
    upsert(cloud_device_info_key, cloud_device_info_default, false);

    std::string out;
    out.push_back('{');
    for (size_t i = 0; i < entries.size(); ++i) {
        if (i > 0) out.push_back(',');
        out += detail::escape_json_string(entries[i].first);
        out.push_back(':');
        out += detail::escape_json_string(entries[i].second);
    }
    out.push_back('}');
    return out;
}

// Validate the selected WWM executable layout and discover its NtUniSdkBase.dll
// directory plus any mirrored BinPatch / base Engine\Binaries\<arch> directory.
inline std::vector<std::filesystem::path> target_directories(const std::filesystem::path& game) {
    namespace fs = std::filesystem;
    const fs::path exe_dir = game.parent_path();
    std::error_code ec;
    if (!fs::is_regular_file(exe_dir / unisdk_base_dll, ec)) {
        throw std::runtime_error("WWM requires NtUniSdkBase.dll beside the game executable");
    }
    std::vector<fs::path> dirs;
    detail::add_unique_dir(dirs, exe_dir);

    // Match <root>\Engine\Binaries\<arch> and <root>\LocalData\Patch\BinPatch\Engine\Binaries\<arch>.
    const fs::path arch = exe_dir.filename();
    const fs::path binaries = exe_dir.parent_path();
    const fs::path engine = binaries.parent_path();
    if (detail::iequals(binaries.filename().wstring(), L"Binaries") &&
        detail::iequals(engine.filename().wstring(), L"Engine")) {
        const fs::path engine_parent = engine.parent_path();
        const fs::path patch_dir = engine_parent.parent_path();
        const fs::path local_data = patch_dir.parent_path();
        const bool is_bin_patch =
            detail::iequals(engine_parent.filename().wstring(), L"BinPatch") &&
            detail::iequals(patch_dir.filename().wstring(), L"Patch") &&
            detail::iequals(local_data.filename().wstring(), L"LocalData");
        const fs::path mirror = is_bin_patch
            ? (local_data.parent_path() / L"Engine" / L"Binaries" / arch)
            : (engine_parent / L"LocalData" / L"Patch" / L"BinPatch" / L"Engine" / L"Binaries" / arch);
        if (fs::is_regular_file(mirror / unisdk_base_dll, ec)) {
            detail::add_unique_dir(dirs, mirror);
        }
    }
    return dirs;
}

// RAII guard that stages temporary ntunisdk.cfg next to NtUniSdkBase.dll without
// modifying ntunisdk_config or any other shipped file, and restores/removes it on exit.
class ConfigGuard {
    struct Entry {
        std::filesystem::path cfg_path;
        std::optional<std::string> original_bytes;
    };
    std::vector<Entry> entries_;
    std::atomic<bool> restored_{false};

public:
    explicit ConfigGuard(const std::filesystem::path& game) {
        namespace fs = std::filesystem;
        const auto dirs = target_directories(game);
        try {
            for (const auto& dir : dirs) {
                const fs::path cfg_path = dir / config_filename;
                std::error_code ec;
                std::optional<std::string> existing_cfg;
                if (fs::is_regular_file(cfg_path, ec)) {
                    existing_cfg = detail::read_bytes(cfg_path);
                    if (!existing_cfg) {
                        throw std::runtime_error("WWM: cannot read existing ntunisdk.cfg");
                    }
                }
                std::string base_json;
                if (existing_cfg) {
                    base_json = *existing_cfg;
                } else if (fs::is_regular_file(dir / fallback_config_short, ec)) {
                    if (auto bytes = detail::read_bytes(dir / fallback_config_short)) base_json = std::move(*bytes);
                } else if (fs::is_regular_file(dir / fallback_config_default, ec)) {
                    if (auto bytes = detail::read_bytes(dir / fallback_config_default)) base_json = std::move(*bytes);
                }
                const std::string payload = build_config_json(base_json);
                entries_.push_back({cfg_path, std::move(existing_cfg)});
                detail::write_bytes(cfg_path, payload);
            }
        } catch (...) {
            restore();
            throw;
        }
    }

    ConfigGuard(const ConfigGuard&) = delete;
    ConfigGuard& operator=(const ConfigGuard&) = delete;

    ~ConfigGuard() {
        restore();
    }

    void restore() noexcept {
        if (restored_.exchange(true)) return;
        for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
            try {
                if (it->original_bytes) {
                    detail::write_bytes(it->cfg_path, *it->original_bytes);
                } else {
                    std::error_code ec;
                    std::filesystem::remove(it->cfg_path, ec);
                }
            } catch (...) {
                // Best-effort cleanup during unwinding or console shutdown.
            }
        }
    }

    const std::vector<Entry>& staged() const noexcept { return entries_; }
};

namespace detail {

inline std::atomic<ConfigGuard*>& active_guard_slot() noexcept {
    static std::atomic<ConfigGuard*> slot{nullptr};
    return slot;
}

inline BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) noexcept {
    switch (ctrl_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            if (auto* guard = active_guard_slot().load(std::memory_order_acquire)) {
                guard->restore();
            }
            return FALSE;
        default:
            return FALSE;
    }
}

} // namespace detail

// Ensures temporary ntunisdk.cfg files are still cleaned up if the user closes
// the launcher console window or sends Ctrl+C while the game is running.
class ActiveGuardScope {
    bool installed_{};

public:
    explicit ActiveGuardScope(ConfigGuard& guard) noexcept {
        detail::active_guard_slot().store(&guard, std::memory_order_release);
        installed_ = SetConsoleCtrlHandler(detail::console_ctrl_handler, TRUE) != 0;
    }

    ActiveGuardScope(const ActiveGuardScope&) = delete;
    ActiveGuardScope& operator=(const ActiveGuardScope&) = delete;

    ~ActiveGuardScope() {
        if (installed_) SetConsoleCtrlHandler(detail::console_ctrl_handler, FALSE);
        detail::active_guard_slot().store(nullptr, std::memory_order_release);
    }
};

} // namespace touchui::wwm
