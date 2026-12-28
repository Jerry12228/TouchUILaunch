#pragma once

#include "win_util.hpp"
#include <string_view>

namespace touchui::ap {

inline std::wstring event_name(DWORD pid, std::wstring_view purpose) {
    return L"Local\\TouchUILaunch.AP." + std::wstring(purpose) + L"." + std::to_wstring(pid);
}

inline HANDLE create_event(DWORD pid, std::wstring_view purpose, bool signaled = false) {
    SetLastError(ERROR_SUCCESS);
    auto event = CreateEventW(nullptr, TRUE, signaled, event_name(pid, purpose).c_str());
    if (!event) throw std::runtime_error("AP: cannot create launch event");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(event);
        throw std::runtime_error("AP: launch event already exists");
    }
    return event;
}

inline void wait_ready(HANDLE process, HANDLE ready, HANDLE failed, DWORD timeout = 120000) {
    const HANDLE handles[] = {failed, process, ready};
    const auto result = WaitForMultipleObjects(3, handles, FALSE, timeout);
    if (result == WAIT_OBJECT_0 + 2) return;
    if (result == WAIT_OBJECT_0 + 1) throw std::runtime_error("AP: game exited during scene setup");
    if (result == WAIT_TIMEOUT) throw std::runtime_error("AP: scene setup timed out; retry with --ap-atlas-only");
    throw std::runtime_error("AP: scene setup failed; use --log for diagnostics or --ap-atlas-only for the previous mode");
}

} // namespace touchui::ap
