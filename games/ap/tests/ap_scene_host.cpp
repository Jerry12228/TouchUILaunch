#include "ap_session.hpp"
#include <fstream>
#include <iostream>

extern "C" __declspec(dllimport) void fixture_ambiguous(bool);
extern "C" __declspec(dllimport) int fixture_check();
extern "C" __declspec(dllimport) bool fixture_aligned();

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    const auto pid = GetCurrentProcessId();
    if (std::wstring_view(argv[1]) == L"-start=azurpromilia_launcher") {
        const bool android = std::wstring_view(argv[2]) == L"-clientPlatform=android";
        if (!android && std::wstring_view(argv[2]) != L"-inputMode=touch") return 9;
        Handle logging(OpenEventW(SYNCHRONIZE, FALSE, touchui::ap::event_name(pid, L"Log").c_str()));
        if (logging.value) {
            WNDCLASSW wc{};
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"UnityWndClass";
            wc.lpfnWndProc = DefWindowProcW;
            if (!RegisterClassW(&wc)) return 2;
            auto hwnd = CreateWindowW(wc.lpszClassName, L"AP test", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480,
                                      nullptr, nullptr, wc.hInstance, nullptr);
            if (!hwnd) return 3;
            ShowWindow(hwnd, SW_SHOW);
            for (;;) {
                MSG msg{};
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
                Sleep(10);
            }
        }
        const auto until = GetTickCount64() + 15000;
        while (GetTickCount64() < until) {
            Handle done(OpenEventW(SYNCHRONIZE, FALSE, touchui::ap::event_name(pid, L"FixtureDone").c_str()));
            if (done.value && WaitForSingleObject(done, 0) == WAIT_OBJECT_0)
                return !GetModuleHandleW(L"TouchUILaunch.dll") && fixture_aligned() == android ? 0 : 10;
            Sleep(10);
        }
        return 11;
    }
    const bool ambiguous = std::wstring_view(argv[2]) == L"ambiguous";
    fixture_ambiguous(ambiguous);
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"UnityWndClass";
    wc.lpfnWndProc = DefWindowProcW;
    if (!RegisterClassW(&wc)) return 2;
    auto hwnd = CreateWindowW(wc.lpszClassName, L"AP test", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480,
                              nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 3;
    ShowWindow(hwnd, SW_SHOW);
    const auto started = GetTickCount64();
    const auto logged = [&](std::string_view expected) {
        const auto root = std::filesystem::path(argv[1]).parent_path() / L"logs";
        const auto prefix = L"ap-" + std::to_wstring(pid) + L"-";
        for (const auto& item : std::filesystem::directory_iterator(root)) {
            const auto file = item.path().filename().wstring();
            if (!file.starts_with(prefix) || std::stoull(file.substr(prefix.size())) < started) continue;
            std::ifstream stream(item.path());
            std::string line;
            while (std::getline(stream, line))
                if (line.find(expected) != line.npos) return true;
        }
        return false;
    };
    Handle logging(touchui::ap::create_event(pid, L"Log", true));
    Handle ready(touchui::ap::create_event(pid, L"Ready"));
    Handle failed(touchui::ap::create_event(pid, L"Failed"));
    if (!LoadLibraryW(argv[1])) return 4;
    const auto end = GetTickCount64() + 10000;
    const HANDLE signals[]{failed, ready};
    while (GetTickCount64() < end) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        const auto result = MsgWaitForMultipleObjects(2, signals, FALSE, 100, QS_ALLINPUT);
        if (result == WAIT_OBJECT_0)
            return ambiguous && WaitForSingleObject(ready, 0) == WAIT_TIMEOUT &&
                   logged("AP: ambiguous scene method") ? 0 : 5;
        if (result == WAIT_OBJECT_0 + 1) {
            if (ambiguous) return 6;
            const int check = fixture_check();
            if (!logged("formation: Mobile absent, Standlone valid, using Standlone") ||
                !logged("attendance: Mobile valid, unchanged") ||
                !logged("lookup inconclusive, unchanged")) return 8;
            if (check) std::cerr << "AP scene fixture failed at step " << check << "\n";
            else std::cout << "PASS: production AP scene selection on synthetic IL2CPP runtime\n";
            return check ? 10 + check : 0;
        }
    }
    return 7;
}
