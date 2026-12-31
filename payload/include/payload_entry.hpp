#pragma once
#include "win_util.hpp"

namespace touchui::payload {
inline constexpr auto filename=L"TouchUILaunch.dll";
enum class Kind {Inactive,ZZZ,NTE,EF,AK,PP,AP,InfinityNikki};
// Treat conflicting or incomplete activation as invalid, never start both
// workers. NTE/IN workers validate their own session/role before doing work.
inline Kind select(bool zzz_logging,bool nte_ready,bool nte_failed,bool nte_config,
                   bool ef_logging=false,bool ef_ready=false,bool ef_failed=false,
                   bool ak_logging=false,bool ak_ready=false,bool ak_failed=false,
                   bool pp_logging=false,bool pp_ready=false,bool pp_failed=false,
                   bool ap_logging=false,bool ap_ready=false,bool ap_failed=false,
                   bool in_ready=false,bool in_failed=false,bool in_config=false) {
    const bool nte_any=nte_ready||nte_failed||nte_config;
    const bool ef_any=ef_logging||ef_ready||ef_failed;
    const bool ak_any=ak_logging||ak_ready||ak_failed;
    const bool pp_any=pp_logging||pp_ready||pp_failed;
    const bool ap_any=ap_logging||ap_ready||ap_failed;
    const bool in_any=in_ready||in_failed||in_config;
    if(in_any)
        return !zzz_logging&&!nte_any&&!ef_any&&!ak_any&&!pp_any&&!ap_any&&in_ready&&in_failed?Kind::InfinityNikki:Kind::Inactive;
    if(ap_any)
        return !zzz_logging&&!nte_any&&!ef_any&&!ak_any&&!pp_any&&ap_logging&&ap_ready&&ap_failed?Kind::AP:Kind::Inactive;
    if(pp_any)return !zzz_logging&&!nte_any&&!ef_any&&!ak_any&&pp_logging&&pp_ready&&pp_failed?Kind::PP:Kind::Inactive;
    if(ak_any)return !zzz_logging&&!nte_any&&!ef_any&&ak_logging&&ak_ready&&ak_failed?Kind::AK:Kind::Inactive;
    if(ef_any)return !zzz_logging&&!nte_any&&ef_logging&&ef_ready&&ef_failed?Kind::EF:Kind::Inactive;
    if(zzz_logging)return nte_any?Kind::Inactive:Kind::ZZZ;
    return nte_ready&&nte_failed?Kind::NTE:Kind::Inactive;
}
}
namespace touchui::zzz {DWORD run_payload(HMODULE module);}
namespace touchui::nte {DWORD run_payload(HMODULE module);}
namespace touchui::ef {DWORD run_payload(HMODULE module);}
namespace touchui::ak {DWORD run_payload(HMODULE module);}
namespace touchui::pp {DWORD run_payload(HMODULE module);}
namespace touchui::ap {DWORD run_payload(HMODULE module);}
namespace touchui::in {DWORD run_payload(HMODULE module);}
