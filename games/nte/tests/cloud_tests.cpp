#include "nte_cloud.hpp"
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
            (L"touchui-nte-cloud-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        fs::create_directories(base);
        path = base;
    }
    ~TempDir() {
        std::error_code ec;
        for (const auto& entry : fs::recursive_directory_iterator(path, ec)) {
            if (entry.is_regular_file(ec)) {
                SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
            }
        }
        fs::remove_all(path, ec);
    }
};

void write_bytes(const fs::path& path, std::string_view bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write fixture file");
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!out.good()) throw std::runtime_error("failed writing fixture file");
}

std::string read_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read file");
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void test_ini_merging() {
    // Empty file produces the exact two-line section with CRLF endings.
    const auto empty_merged = touchui::nte::merge_engine_ini("");
    require(empty_merged == "[SystemSettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n",
        "empty Engine.ini merge mismatch");

    // Existing sections without [SystemSettings] are preserved verbatim and appended.
    const std::string without_section =
        "[Core.System]\r\nPaths=../../../Engine/Content\r\n\r\n[/Script/Engine.RendererSettings]\r\nr.VSync=0\r\n";
    const auto appended = touchui::nte::merge_engine_ini(without_section);
    require(appended.find("[Core.System]\r\nPaths=../../../Engine/Content\r\n") != std::string::npos,
        "existing section lost");
    require(appended.find("r.VSync=0\r\n\r\n[SystemSettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n") != std::string::npos,
        "SystemSettings not appended cleanly");

    // Existing [SystemSettings] without the Slate key gets the key inserted inside that section.
    const std::string existing_section =
        "[SystemSettings]\r\nr.MaxAnisotropy=8\r\n\r\n[OtherSection]\r\nFoo=Bar\r\n";
    const auto inserted = touchui::nte::merge_engine_ini(existing_section);
    require(inserted ==
        "[SystemSettings]\r\nr.MaxAnisotropy=8\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n\r\n[OtherSection]\r\nFoo=Bar\r\n",
        "key not inserted into existing SystemSettings");

    // Existing key with value 0 or duplicate occurrences is normalized to a single =1 entry.
    const std::string existing_key =
        "[systemsettings]\nslate.preventduplicatemouseeventsfortouchforwindows7 = 0\n"
        "Slate.PreventDuplicateMouseEventsForTouchForWindows7=0\nr.ShadowQuality=2\n";
    const auto updated = touchui::nte::merge_engine_ini(existing_key);
    require(updated ==
        "[systemsettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\nr.ShadowQuality=2\r\n",
        "existing Slate key not normalized cleanly");

    // UTF-8 BOM is handled cleanly.
    const std::string utf8_bom = std::string("\xEF\xBB\xBF") + "[Core.System]\r\nKey=Val\r\n";
    const auto bom_merged = touchui::nte::merge_engine_ini(utf8_bom);
    require(bom_merged.find("[Core.System]\r\nKey=Val\r\n") == 0, "UTF-8 BOM not stripped cleanly");
    require(bom_merged.find("Slate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n") != std::string::npos,
        "UTF-8 BOM merge missing key");

    // UTF-16 LE BOM is decoded before merging.
    std::string utf16_bom("\xFF\xFE", 2);
    for (char ch : std::string_view("[Core.System]\r\nA=1\r\n")) {
        utf16_bom.push_back(ch);
        utf16_bom.push_back('\0');
    }
    const auto utf16_merged = touchui::nte::merge_engine_ini(utf16_bom);
    require(utf16_merged.find("[Core.System]\r\nA=1\r\n") == 0, "UTF-16 LE decode mismatch");
    require(utf16_merged.find("[SystemSettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n") != std::string::npos,
        "UTF-16 LE merge missing key");
}

void test_editions_saved_dirs_and_args() {
    using namespace touchui::nte;
    const fs::path cn_default(L"G:/NTE/Client/WindowsNoEditor/HT/Binaries/Win64/HTGame.exe");
    const fs::path cn_hd(L"G:/NTE/hd/Client/WindowsNoEditor/HT/Binaries/Win64/HTGame.exe");
    const fs::path global_default(L"G:/NTEGlobal/Client/WindowsNoEditor/HT/Binaries/Win64/HTGame.exe");
    const fs::path global_hd(L"G:/NTEGlobal/hd/Client/WindowsNoEditor/HT/Binaries/Win64/HTGame.exe");

    require(detect_edition(cn_default) == ClientEdition::Default, "CN default edition mismatch");
    require(detect_edition(cn_hd) == ClientEdition::Hd, "CN HD edition mismatch");
    require(detect_edition(global_default) == ClientEdition::Default, "Global default edition mismatch");
    require(detect_edition(global_hd) == ClientEdition::Hd, "Global HD edition mismatch");

    require(saved_directory_name(CloudRegion::CN, ClientEdition::Default) == L"Saved", "CN default saved dir mismatch");
    require(saved_directory_name(CloudRegion::CN, ClientEdition::Hd) == L"Saved_Hd", "CN HD saved dir mismatch");
    require(saved_directory_name(CloudRegion::Global, ClientEdition::Default) == L"Saved_Global", "Global default saved dir mismatch");
    require(saved_directory_name(CloudRegion::Global, ClientEdition::Hd) == L"Saved_GlobalHd", "Global HD saved dir mismatch");
    require(saved_directory_name(CloudRegion::CN, ClientEdition::Hd, L"--saveddirsuffix=Custom") == L"Saved_Custom",
        "explicit saveddirsuffix override mismatch");

    require(independent_game_arguments(CloudRegion::CN, ClientEdition::Default) == L"-osType=11 -cloudgame=1",
        "CN default independent args mismatch");
    require(independent_game_arguments(CloudRegion::CN, ClientEdition::Hd) == L"--saveddirsuffix=Hd -osType=11 -cloudgame=1",
        "CN HD independent args mismatch");
    require(independent_game_arguments(CloudRegion::Global, ClientEdition::Default) == L"-cloudgame=1",
        "Global default independent args must omit -osType=11");
    require(independent_game_arguments(CloudRegion::Global, ClientEdition::Hd) == L"-cloudgame=1",
        "Global HD independent args must omit -osType=11");

    // Deduplicate user-supplied flags in --extra.
    require(independent_game_arguments(CloudRegion::CN, ClientEdition::Hd, L"--saveddirsuffix=Hd -cloudgame=1 -ResX=1920")
        == L"-osType=11 --saveddirsuffix=Hd -cloudgame=1 -ResX=1920",
        "independent args deduplication mismatch");

    require(official_launcher_arguments(CloudRegion::CN) == L"\"gameCmd=-osType=11 -cloudgame=1\"",
        "CN official launcher args mismatch");
    require(official_launcher_arguments(CloudRegion::Global) == L"\"gameCmd=-cloudgame=1\"",
        "Global official launcher args must omit -osType=11");
    require(official_launcher_arguments(CloudRegion::Global, L"--foo") == L"\"gameCmd=-cloudgame=1\" --foo",
        "official launcher extra args mismatch");

    require(region_from_launcher(L"G:/NTE/NTELauncher/NTELauncher.exe", L"G:/NTE") == CloudRegion::CN,
        "CN launcher region detection failed");
    require(region_from_launcher(L"G:/NTEGlobal/NTEGlobal/NTEGlobalLauncher.exe", L"G:/NTEGlobal") == CloudRegion::Global,
        "Global launcher region detection failed");

    require(with_low_level_mouse_filter(L"", false) == L"-FilterLowLevelMouse",
        "independent injection low-level mouse filter mismatch");
    require(with_low_level_mouse_filter(L"-ResX=1920", false) == L"-FilterLowLevelMouse -ResX=1920",
        "independent injection low-level mouse filter extra append mismatch");
    require(with_low_level_mouse_filter(L"-filterlowlevelmouse -ResX=1920", false) == L"-filterlowlevelmouse -ResX=1920",
        "independent injection low-level mouse filter deduplication mismatch");
    require(with_low_level_mouse_filter(L"", true) == L"\"gameCmd=-FilterLowLevelMouse\"",
        "official relay low-level mouse filter mismatch");
    require(with_low_level_mouse_filter(L"\"gameCmd=-custom=1\"", true) == L"\"gameCmd=-custom=1\"",
        "official relay must preserve user-supplied gameCmd");
}

void test_engine_ini_guard_new_file() {
    TempDir temp;
    const fs::path ini = touchui::nte::engine_ini_path(temp.path, touchui::nte::CloudRegion::CN, touchui::nte::ClientEdition::Hd);
    require(!fs::exists(ini), "fixture Engine.ini should not exist yet");

    {
        touchui::nte::EngineIniGuard guard(ini);
        require(fs::is_regular_file(ini), "Engine.ini should be created");
        const DWORD attrs = GetFileAttributesW(ini.c_str());
        require(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0,
            "staged Engine.ini must be read-only");
        require(read_bytes(ini) == "[SystemSettings]\r\nSlate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n",
            "staged new Engine.ini contents mismatch");
    }

    require(!fs::exists(ini), "new Engine.ini must be removed on restore");
}

void test_engine_ini_guard_preserves_writable_and_readonly() {
    TempDir temp;
    const fs::path ini = touchui::nte::engine_ini_path(temp.path, touchui::nte::CloudRegion::Global, touchui::nte::ClientEdition::Default);
    const std::string original = "[Core.System]\r\nPaths=../../../Engine/Content\r\n\r\n[SystemSettings]\r\nr.VSync=1\r\n";
    write_bytes(ini, original);

    {
        touchui::nte::EngineIniGuard guard(ini);
        touchui::nte::ActiveEngineIniGuardScope scope(guard);
        const DWORD staged_attrs = GetFileAttributesW(ini.c_str());
        require((staged_attrs & FILE_ATTRIBUTE_READONLY) != 0, "staged Engine.ini must be read-only");
        const auto staged = read_bytes(ini);
        require(staged.find("r.VSync=1\r\n") != std::string::npos, "existing setting lost");
        require(staged.find("Slate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n") != std::string::npos,
            "Slate setting missing");
        guard.restore();
        guard.restore(); // Must be idempotent.
        require(read_bytes(ini) == original, "writable Engine.ini bytes not restored");
        const DWORD restored_attrs = GetFileAttributesW(ini.c_str());
        require((restored_attrs & FILE_ATTRIBUTE_READONLY) == 0, "original writable attribute must be restored");
    }

    // Pre-existing read-only Engine.ini must remain read-only with original bytes after restore.
    require(SetFileAttributesW(ini.c_str(), FILE_ATTRIBUTE_READONLY) != FALSE, "cannot mark fixture read-only");
    {
        touchui::nte::EngineIniGuard guard(ini);
        const auto staged = read_bytes(ini);
        require(staged.find("Slate.PreventDuplicateMouseEventsForTouchForWindows7=1\r\n") != std::string::npos,
            "pre-existing read-only Engine.ini was not merged");
    }
    require(read_bytes(ini) == original, "pre-existing read-only Engine.ini bytes not restored");
    const DWORD final_attrs = GetFileAttributesW(ini.c_str());
    require((final_attrs & FILE_ATTRIBUTE_READONLY) != 0, "pre-existing read-only attribute must be preserved");
}

} // namespace

int main() {
    try {
        test_ini_merging();
        test_editions_saved_dirs_and_args();
        test_engine_ini_guard_new_file();
        test_engine_ini_guard_preserves_writable_and_readonly();
        std::cout << "PASS: NTE zero-injection cloud arguments and Engine.ini guard tests\n";
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "FAIL: " << ex.what() << "\n";
        return 1;
    }
}
