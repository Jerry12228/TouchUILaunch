#include "ap_launch.hpp"
#include "ap_session.hpp"
#include "ap_uiscene.hpp"
#include "game.hpp"
#include <algorithm>
#include <iostream>
#include <vector>

namespace {
using namespace touchui::ap;
unsigned checks{};
void check(bool ok, const char* text) {
    ++checks;
    if (!ok) throw std::runtime_error(text);
}
template<class F>
void rejects(F f, const char* text) {
    bool rejected{};
    try { f(); } catch (const std::exception&) { rejected = true; }
    check(rejected, text);
}

void scene_tests() {
    for (auto path : {u"", u"Program/UIScene/Mobile/Shop/pre_shopScene_ui_01.prefab",
                      u"Program/UIScene/Mobile/Formations/pre_formation_ui_default.prefab.bak",
                      u"Program/UIScene/Mobile/Formations/pre_formation_ui_default.png",
                      u"Program/UIScene/mobile/Attendance/pre_attendance_ui_02.prefab",
                      u"Assets/ResourcesAssetsHX/Program/UIScene/Mobile/Attendance/pre_attendance_ui_02.prefab",
                      u"Program/UIScene/Standlone/Formations/pre_formation_ui_default.prefab",
                      u"UI/DynamicTexture/tex_DXT5_252x252__ig.png"})
        check(!match_scene(path), "unrelated resources must pass through");
    for (const auto& scene : scenes) {
        for (auto prefix : {std::u16string_view{}, asset_root}) {
            std::u16string path(prefix);
            path += scene.mobile;
            check(match_scene(path) == &scene, "only exact short and qualified requests match");
            for (auto first : {Lookup::Unknown, Lookup::Absent, Lookup::Present}) {
                for (auto second : {Lookup::Unknown, Lookup::Absent, Lookup::Present}) {
                    std::u16string target;
                    int probes{}, allocations{};
                    const auto probe = [&](void* obj) {
                        ++probes;
                        check(obj == (probes == 1 ? &path : &target), "probe order");
                        return probes == 1 ? first : second;
                    };
                    const auto make = [&](const char16_t* value, int32_t n) -> void* {
                        ++allocations;
                        target.assign(value, n);
                        check(target == std::u16string(prefix) + std::u16string(scene.desktop),
                              "retain prefix and exact Standlone spelling");
                        return &target;
                    };
                    const auto selected = choose_scene(scene, path, &path, probe, make);
                    const bool use_pc = first == Lookup::Absent && second == Lookup::Present;
                    check(selected.location == (use_pc ? &target : &path), "single selected scene location");
                    check((selected.decision == Decision::Desktop) == use_pc, "accurate scene decision");
                    check(allocations == (first == Lookup::Absent) && probes == 1 + allocations,
                          "no candidate allocation or second lookup for valid or unknown mobile");
                }
            }
            const auto failed = choose_scene(scene, path, &path, [](void*) { return Lookup::Absent; },
                                              [](const char16_t*, int32_t) -> void* { return nullptr; });
            check(failed.location == &path && failed.decision == Decision::Unavailable, "failed string allocation");
        }
    }
    const DWORD pid = GetCurrentProcessId();
    Handle log(create_event(pid, L"Log"));
    rejects([&] { Handle duplicate(create_event(pid, L"Log")); }, "reject stale AP launch events");
    Handle ready(create_event(pid, L"Ready"));
    Handle failed(create_event(pid, L"Failed"));
    Handle exited(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    check(exited.value != nullptr, "create child-exit fixture");
    rejects([&] { wait_ready(exited, ready, failed, 0); }, "timeout is not ready");
    check(SetEvent(ready) != FALSE, "publish Ready");
    wait_ready(exited, ready, failed, 0);
    check(SetEvent(exited) != FALSE, "publish simulated child exit");
    rejects([&] { wait_ready(exited, ready, failed, 0); }, "exit wins over ready");
    check(ResetEvent(exited) && SetEvent(failed), "publish Failed");
    rejects([&] { wait_ready(exited, ready, failed, 0); }, "failure wins over ready");
}

std::vector<uint8_t> site_bytes(uint8_t disp0 = 0x11, uint8_t disp1 = 0x22, uint8_t disp2 = 0x33, uint8_t disp3 = 0x44) {
    std::vector<uint8_t> bytes(atlas_pattern, atlas_pattern + atlas_pattern_size);
    bytes[10] = disp0;
    bytes[11] = disp1;
    bytes[12] = disp2;
    bytes[13] = disp3;
    return bytes;
}
}

int wmain() {
    try {
        scene_tests();
        check(game::parse(L"--AP") == game::Kind::AP && game::accepts(game::Kind::AP, L"AzurPromilia.exe") &&
            game::accepts(game::Kind::AP, L"azurpromilia.EXE"), "explicit AP executable identity");
        check(mobile_arguments == L"-start=azurpromilia_launcher -clientPlatform=android",
            "AP launch arguments stay on the Android UI path");
        const auto mobile = launch_plan(false, false, {});
        check(mobile.align_atlas && mobile.load_scene && mobile.arguments == mobile_arguments,
              "default Android UI aligns the atlas and loads the scene selector");
        const auto atlas_only = launch_plan(true, false, {});
        check(atlas_only.align_atlas && !atlas_only.load_scene && atlas_only.arguments == mobile_arguments,
              "atlas-only keeps mobile UI without the scene selector");
        const auto pc = launch_plan(false, true, L"-screen-width 1600");
        check(!pc.align_atlas && !pc.load_scene && pc.arguments == L"-start=azurpromilia_launcher -inputMode=touch",
              "native UI must not set an Android override or modify the atlas");
        rejects([] { launch_plan(true, true, {}); }, "exclusive AP modes");
        rejects([] { launch_plan(false, true, L"-ClientPlatform=android"); }, "conflicting platform");
        rejects([] { launch_plan(false, true, L"-screen-width 1600 -inputMode=gamepad"); }, "conflicting input");

        auto original = site_bytes();
        check(atlas_matches(original), "wildcard RIP displacement still matches");
        original[10] = 0x99;
        check(atlas_matches(original), "changed displacement remains a match");
        original[3] = 0xFB;
        check(!atlas_matches(original), "wrong atlas size immediate is rejected");

        std::vector<uint8_t> image(0x80, 0x90);
        auto site = site_bytes();
        std::copy(site.begin(), site.end(), image.begin() + 0x20);
        check(resolve_atlas_site(image) == 0x20, "unique signature locates the atlas site");

        std::vector<uint8_t> relocated(0x120, 0x90);
        std::copy(site.begin(), site.end(), relocated.begin() + 0xA0);
        check(resolve_atlas_site(relocated) == 0xA0, "relocated unique signature is accepted");

        std::vector<uint8_t> ambiguous(0x80, 0x90);
        std::copy(site.begin(), site.end(), ambiguous.begin() + 0x10);
        std::copy(site.begin(), site.end(), ambiguous.begin() + 0x40);
        rejects([&] { resolve_atlas_site(ambiguous); }, "ambiguous atlas signatures rejected");
        rejects([&] { resolve_atlas_site(std::vector<uint8_t>(0x40, 0x90)); }, "missing atlas signature rejected");

        auto patched = site_bytes();
        apply_atlas_patch_bytes(patched);
        check(atlas_already_patched(patched) && patched[atlas_size_offset] == 0x00 &&
            patched[atlas_size_offset + 1] == 0x01 && patched[atlas_padding_offset] == 0x04,
            "mobile 252/6 atlas immediates become desktop 256/4");
        apply_atlas_patch_bytes(patched);
        check(atlas_already_patched(patched), "already patched atlas site is accepted");
        rejects([&] { apply_atlas_patch_bytes(original); }, "unrelated bytes are not patched");

        std::cout << "PASS: " << checks << " AP checks\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
