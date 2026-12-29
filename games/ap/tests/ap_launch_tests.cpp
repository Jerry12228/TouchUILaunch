#include "ap_runtime.hpp"
#include "ap_session.hpp"
#include "game.hpp"
#include "load_library_diagnostic.hpp"
#include <iostream>

int wmain() {
    namespace fs = std::filesystem;
    using namespace touchui::ap;
    try {
        const auto dir = fs::path(module_path()).parent_path();
        const auto host = dir.parent_path() / "ap-fixture" / dir.filename() / "AzurPromilia.exe";
        const auto payload = dir / L"TouchUILaunch.dll";
        if (!fs::is_regular_file(host) || !fs::is_regular_file(payload)) return 1;
        const auto plan = launch_plan();
        game::Child child;
        child.start(host, true, plan.arguments);
        const auto pid = child.info.dwProcessId;
        Handle logging(create_event(pid, L"Log", true));
        Handle ready(create_event(pid, L"Ready"));
        Handle failed(create_event(pid, L"Failed"));
        touchui::loader::load_direct(child.info.hProcess, payload);
        child.resume();
        wait_for_game_assembly(child.info.hProcess, pid, 50);
        patch_loaded_atlas(child.info.hProcess, pid);
        wait_ready(child.info.hProcess, ready, failed, 15000);
        if (!touchui::loader::find_module(pid, payload.filename())) return 4;
        child.release();
        TerminateProcess(child.info.hProcess, 0);
        WaitForSingleObject(child.info.hProcess, 5000);
        std::cout << "PASS: AP Android path loads the scene selector before resume\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 3;
    }
}
