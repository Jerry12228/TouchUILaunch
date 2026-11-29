#pragma once
#include "win_util.hpp"
#include <string_view>

namespace touchui::ak {
inline std::wstring event_name(DWORD pid,std::wstring_view purpose) {
    return L"Local\\TouchUILaunch.AK."+std::wstring(purpose)+L"."+std::to_wstring(pid);
}
inline HANDLE create_event(DWORD pid,std::wstring_view purpose,bool signaled=false) {
    SetLastError(ERROR_SUCCESS);
    auto event=CreateEventW(nullptr,TRUE,signaled,event_name(pid,purpose).c_str());
    if(!event)throw std::runtime_error("AK: cannot create launch coordination event");
    if(GetLastError()==ERROR_ALREADY_EXISTS) {
        CloseHandle(event);throw std::runtime_error("AK: launch coordination event already exists");
    }
    return event;
}
inline void wait_ready(HANDLE process,HANDLE ready,HANDLE failed,DWORD timeout=120000) {
    const HANDLE handles[]={failed,process,ready};
    const auto result=WaitForMultipleObjects(3,handles,FALSE,timeout);
    if(result==WAIT_OBJECT_0+2)return;
    if(result==WAIT_OBJECT_0)throw std::runtime_error("AK: touch initialization failed; use --log for details");
    if(result==WAIT_OBJECT_0+1)throw std::runtime_error("AK: game exited before touch initialization");
    if(result==WAIT_TIMEOUT)throw std::runtime_error("AK: touch initialization timed out; use --log for details");
    throw std::runtime_error("AK: cannot wait for touch initialization");
}
}
