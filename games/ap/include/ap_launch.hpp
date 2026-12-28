#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace touchui::ap {

// Game arguments owned by the AP module. The generic launcher must not keep
// Azur Promilia literals. These match the working third-party touch launcher:
// start through the official launcher token and request the Android UI path.
inline constexpr std::wstring_view mobile_arguments =
    L"-start=azurpromilia_launcher -clientPlatform=android";

// The Windows client parses input mode separately. Omitting clientPlatform
// keeps the UI on its native path, including the desktop scene locations.
inline constexpr std::wstring_view pc_touch_arguments =
    L"-start=azurpromilia_launcher -inputMode=touch";

struct LaunchPlan {
    std::wstring_view arguments;
    bool align_atlas;
    bool load_scene;
};

inline LaunchPlan launch_plan(bool atlas_only, bool pc_touch, std::wstring_view extra) {
    if (pc_touch && atlas_only)
        throw std::runtime_error("--ap-pc-touch cannot be combined with --ap-atlas-only");
    if (!pc_touch) return {mobile_arguments, true, !atlas_only};
    std::wstring options(extra);
    for (auto& c : options)
        if (c >= L'A' && c <= L'Z') c = static_cast<wchar_t>(c - L'A' + L'a');
    if (options.find(L"-clientplatform") != options.npos || options.find(L"-inputmode") != options.npos)
        throw std::runtime_error("--ap-pc-touch owns clientPlatform and inputMode; remove these from --extra");
    return {pc_touch_arguments, false, false};
}

// Locate the mobile atlas config by a unique signature scan of the loaded
// GameAssembly image. The site RVA is not hardcoded.
inline constexpr size_t atlas_pattern_size = 28;
inline constexpr size_t atlas_size_offset = 3;
inline constexpr size_t atlas_padding_offset = 0x18;

inline constexpr uint8_t atlas_pattern[atlas_pattern_size] = {
    0xC7, 0x40, 0x20, 0xFC, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x88, 0xB8, 0x00, 0x00, 0x00,
    0xC7, 0x41, 0x24, 0x06, 0x00, 0x00, 0x00
};

// RIP-relative displacement bytes are ignored, matching the reference scan.
inline constexpr uint8_t atlas_mask[atlas_pattern_size] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};

inline bool atlas_matches(std::span<const uint8_t> bytes, size_t offset = 0) {
    if (offset > bytes.size() || bytes.size() - offset < atlas_pattern_size) return false;
    for (size_t i = 0; i < atlas_pattern_size; ++i) {
        if (atlas_mask[i] && bytes[offset + i] != atlas_pattern[i]) return false;
    }
    return true;
}

inline bool atlas_already_patched(std::span<const uint8_t> bytes, size_t offset = 0) {
    if (offset > bytes.size() || bytes.size() - offset < atlas_pattern_size) return false;
    return bytes[offset + atlas_size_offset] == 0x00 &&
        bytes[offset + atlas_size_offset + 1] == 0x01 &&
        bytes[offset + atlas_padding_offset] == 0x04;
}

inline std::vector<size_t> find_atlas_sites(std::span<const uint8_t> image) {
    std::vector<size_t> sites;
    if (image.size() < atlas_pattern_size) return sites;
    const size_t last = image.size() - atlas_pattern_size;
    for (size_t i = 0; i <= last; ++i) {
        if (image[i] != atlas_pattern[0]) continue;
        if (atlas_matches(image, i)) sites.push_back(i);
    }
    return sites;
}

inline size_t resolve_atlas_site(std::span<const uint8_t> image) {
    const auto sites = find_atlas_sites(image);
    if (sites.empty()) throw std::runtime_error("AP atlas config signature not found");
    if (sites.size() != 1) throw std::runtime_error("AP atlas config signature is ambiguous");
    return sites.front();
}

inline void apply_atlas_patch_bytes(std::span<uint8_t> site) {
    if (site.size() < atlas_pattern_size) throw std::runtime_error("AP atlas site is truncated");
    if (atlas_already_patched(site)) return;
    if (!atlas_matches(site)) throw std::runtime_error("AP atlas site no longer matches the mobile config");
    site[atlas_size_offset] = 0x00;
    site[atlas_size_offset + 1] = 0x01;
    site[atlas_size_offset + 2] = 0x00;
    site[atlas_size_offset + 3] = 0x00;
    site[atlas_padding_offset] = 0x04;
    if (!atlas_already_patched(site)) throw std::runtime_error("AP atlas patch verification failed");
}

} // namespace touchui::ap
