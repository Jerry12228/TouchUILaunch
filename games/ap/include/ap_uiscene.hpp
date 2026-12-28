#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace touchui::ap {

struct Scene {
    const char* name;
    std::u16string_view mobile;
    std::u16string_view desktop;
};

// Standlone is the spelling in the client's resource locations.
inline constexpr Scene scenes[] = {
    {"formation", u"Program/UIScene/Mobile/Formations/pre_formation_ui_default.prefab",
                  u"Program/UIScene/Standlone/Formations/pre_formation_ui_default.prefab"},
    {"attendance", u"Program/UIScene/Mobile/Attendance/pre_attendance_ui_02.prefab",
                   u"Program/UIScene/Standlone/Attendance/pre_attendance_ui_02.prefab"},
};
inline constexpr std::u16string_view asset_root = u"Assets/ResourcesAssets/";

inline const Scene* match_scene(std::u16string_view path) {
    if (path.starts_with(asset_root)) path.remove_prefix(asset_root.size());
    for (const auto& scene : scenes)
        if (path == scene.mobile) return &scene;
    return nullptr;
}

enum class Lookup { Unknown, Absent, Present };
enum class Decision { Unchanged, Unavailable, Mobile, MissingBoth, Desktop };

struct Selection {
    void* location;
    Decision decision;
};

// Only select a location. The client owns pool keys, loading, callbacks,
// cancellation and release. Never retain a managed object across requests.
template<class Probe, class MakeString>
Selection choose_scene(const Scene& scene, std::u16string_view path, void* converted,
                       Probe probe, MakeString make_string) {
    const auto mobile = probe(converted);
    if (mobile == Lookup::Present) return {converted, Decision::Mobile};
    if (mobile != Lookup::Absent) return {converted, Decision::Unavailable};

    const auto root = path.starts_with(asset_root) ? asset_root : std::u16string_view{};
    std::array<char16_t, 128> buffer{};
    if (root.size() + scene.desktop.size() > buffer.size()) return {converted, Decision::Unavailable};
    root.copy(buffer.data(), root.size());
    scene.desktop.copy(buffer.data() + root.size(), scene.desktop.size());
    auto candidate = make_string(buffer.data(), static_cast<int32_t>(root.size() + scene.desktop.size()));
    if (!candidate) return {converted, Decision::Unavailable};
    switch (probe(candidate)) {
    case Lookup::Present: return {candidate, Decision::Desktop};
    case Lookup::Absent: return {converted, Decision::MissingBoth};
    default: return {converted, Decision::Unavailable};
    }
}

} // namespace touchui::ap
