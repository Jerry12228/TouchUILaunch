#include "wwm_launch.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    TempDir() {
        const auto base = fs::temp_directory_path() /
            (L"touchui-wwm-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        fs::create_directories(base);
        path = base;
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void write_text(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write fixture file");
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out.good()) throw std::runtime_error("failed writing fixture file");
}

std::string read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read file");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void test_json_merging() {
    const auto global_cfg = touchui::wwm::build_config_json(R"({"EB":"1"})");
    require(global_cfg == R"({"EB":"1","CLOUD_GAME_CLIENT_PLATFORM":"ad","CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":false,\"cutoutWidth\":0}"})",
            "global ntunisdk_config merge mismatch");

    const auto empty_cfg = touchui::wwm::build_config_json("");
    require(empty_cfg == R"({"CLOUD_GAME_CLIENT_PLATFORM":"ad","CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":false,\"cutoutWidth\":0}"})",
            "empty config merge mismatch");

    // Preserve user-supplied CLOUD_GAME_CLIENT_DEVICE_INFO while enforcing platform="ad".
    const auto custom_cfg = touchui::wwm::build_config_json(
        R"({"EB":"1","CLOUD_GAME_CLIENT_PLATFORM":"pc","CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":true,\"cutoutWidth\":42}"})");
    require(custom_cfg == R"({"EB":"1","CLOUD_GAME_CLIENT_PLATFORM":"ad","CLOUD_GAME_CLIENT_DEVICE_INFO":"{\"hasCutout\":true,\"cutoutWidth\":42}"})",
            "custom device info should be preserved and platform overridden");

    // Strip UTF-8 BOM gracefully.
    const std::string with_bom = std::string("\xEF\xBB\xBF") + R"({"EB":"1"})";
    require(touchui::wwm::build_config_json(with_bom) == global_cfg, "BOM handling mismatch");
}

void test_missing_unisdk_rejected() {
    TempDir temp;
    const fs::path exe = temp.path / L"Engine" / L"Binaries" / L"Win64r" / L"wwm.exe";
    write_text(exe, "stub");
    bool threw = false;
    try {
        (void)touchui::wwm::target_directories(exe);
    } catch (const std::runtime_error& ex) {
        threw = std::string(ex.what()).find("NtUniSdkBase.dll") != std::string::npos;
    }
    require(threw, "missing NtUniSdkBase.dll must be rejected");
}

void test_guard_stages_mirrors_and_cleans_up() {
    TempDir temp;
    const fs::path base_dir = temp.path / L"Engine" / L"Binaries" / L"Win64r";
    const fs::path patch_dir = temp.path / L"LocalData" / L"Patch" / L"BinPatch" / L"Engine" / L"Binaries" / L"Win64r";
    const fs::path base_exe = base_dir / L"wwm.exe";
    const fs::path patch_exe = patch_dir / L"wwm.exe";

    write_text(base_exe, "stub");
    write_text(base_dir / L"NtUniSdkBase.dll", "dll");
    write_text(base_dir / L"ntunisdk_config", R"({"EB":"1"})");

    write_text(patch_exe, "stub");
    write_text(patch_dir / L"NtUniSdkBase.dll", "dll");
    write_text(patch_dir / L"ntunisdk_config", R"({"EB":"1"})");

    // Test starting from Engine\Binaries\Win64r discovers both base and BinPatch directories.
    const auto dirs = touchui::wwm::target_directories(base_exe);
    require(dirs.size() == 2, "expected both base and BinPatch directories");
    const auto rev_dirs = touchui::wwm::target_directories(patch_exe);
    require(rev_dirs.size() == 2, "expected reverse mirror discovery from BinPatch");

    {
        touchui::wwm::ConfigGuard guard(base_exe);
        require(fs::is_regular_file(base_dir / L"ntunisdk.cfg"), "base ntunisdk.cfg not created");
        require(fs::is_regular_file(patch_dir / L"ntunisdk.cfg"), "BinPatch ntunisdk.cfg not created");
        const auto staged = read_text(base_dir / L"ntunisdk.cfg");
        require(staged.find(R"("EB":"1")") != std::string::npos, "EB key missing in staged config");
        require(staged.find(R"("CLOUD_GAME_CLIENT_PLATFORM":"ad")") != std::string::npos, "cloud platform missing");
        require(read_text(patch_dir / L"ntunisdk.cfg") == staged, "mirror config mismatch");
        require(read_text(base_dir / L"ntunisdk_config") == R"({"EB":"1"})", "ntunisdk_config must never be modified");
    }

    require(!fs::exists(base_dir / L"ntunisdk.cfg"), "base ntunisdk.cfg must be removed after guard exit");
    require(!fs::exists(patch_dir / L"ntunisdk.cfg"), "BinPatch ntunisdk.cfg must be removed after guard exit");
    require(read_text(base_dir / L"ntunisdk_config") == R"({"EB":"1"})", "ntunisdk_config altered after cleanup");
}

void test_guard_restores_preexisting_cfg() {
    TempDir temp;
    const fs::path base_dir = temp.path / L"Engine" / L"Binaries" / L"Win64r";
    const fs::path exe = base_dir / L"yysls.exe";
    const std::string original = R"({"EB":"0","USER_KEY":"keep"})";

    write_text(exe, "stub");
    write_text(base_dir / L"NtUniSdkBase.dll", "dll");
    write_text(base_dir / L"ntunisdk.cfg", original);

    {
        touchui::wwm::ConfigGuard guard(exe);
        const auto staged = read_text(base_dir / L"ntunisdk.cfg");
        require(staged.find(R"("USER_KEY":"keep")") != std::string::npos, "existing user key lost");
        require(staged.find(R"("CLOUD_GAME_CLIENT_PLATFORM":"ad")") != std::string::npos, "platform key missing");
        touchui::wwm::ActiveGuardScope active(guard);
        guard.restore();
        guard.restore(); // Must be idempotent.
        require(read_text(base_dir / L"ntunisdk.cfg") == original, "pre-existing ntunisdk.cfg not restored");
    }
    require(read_text(base_dir / L"ntunisdk.cfg") == original, "pre-existing ntunisdk.cfg not preserved");
}

} // namespace

int main() {
    try {
        test_json_merging();
        test_missing_unisdk_rejected();
        test_guard_stages_mirrors_and_cleans_up();
        test_guard_restores_preexisting_cfg();
        std::cout << "PASS: WWM config staging, mirroring, preservation, and cleanup tests\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
