#pragma once
#include "in_discovery.hpp"
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "third_party/hde64/hde64.h"
}

namespace touchui::in::lua_probe {

// Lua 5.4 x64 lua_Debug prefix (offsets +0x00..+0x43 are independent of LUA_IDSIZE).
struct Lua54Debug {
    int event{};
    int pad0{};
    const char* name{};
    const char* namewhat{};
    const char* what{};
    const char* source{};
    size_t srclen{};
    int currentline{};
    int linedefined{};
    int lastlinedefined{};
    unsigned char nups{};
    unsigned char nparams{};
    char isvararg{};
    char istailcall{};
    unsigned short ftransfer{};
    unsigned short ntransfer{};
    char short_src[60]{};
    void* i_ci{};
    uint8_t extra_pad[256]{};
};

using LuaGetStackFn = int (*)(void* L, int level, Lua54Debug* ar);
using LuaGetInfoFn = int (*)(void* L, const char* what, Lua54Debug* ar);

struct LuaDebugApi {
    uintptr_t traceback_str_rva{};
    uintptr_t traceback_str_start_rva{};
    uintptr_t traceback_ref_rva{};
    uintptr_t slnt_ref_rva{};
    uintptr_t lua_getstack_addr{};
    uintptr_t lua_getinfo_addr{};
    std::vector<uintptr_t> candidate_calls;
    bool api_ready() const { return lua_getstack_addr != 0 && lua_getinfo_addr != 0; }
};

inline bool is_leaf_short_func(uintptr_t fn_addr, size_t max_bytes = 96) {
    if (!discovery::readable_range(fn_addr, max_bytes)) return false;
    const auto* code = reinterpret_cast<const uint8_t*>(fn_addr);
    size_t off = 0;
    while (off < max_bytes) {
        hde64s hs{};
        const unsigned len = hde64_disasm(code + off, &hs);
        if (len == 0 || (hs.flags & F_ERROR)) return false;
        if (hs.opcode == 0xE8) return false;
        if (hs.opcode == 0xC3 || hs.opcode == 0xC2) return true;
        off += len;
    }
    return false;
}

inline uintptr_t walk_back_to_cstr_start(uintptr_t base, uintptr_t match_rva, size_t max_back = 32) {
    uintptr_t rva = match_rva;
    for (size_t i = 0; i < max_back && rva > 0; ++i) {
        if (!discovery::readable_range(base + rva - 1, 1)) break;
        if (*reinterpret_cast<const uint8_t*>(base + rva - 1) == 0) break;
        --rva;
    }
    return rva;
}

inline std::vector<uintptr_t> find_rip_lea_refs_range(uintptr_t base, const std::vector<discovery::SectionView>& sections,
    uintptr_t target_lo_va, uintptr_t target_hi_va, size_t max_hits = 4) {
    std::vector<uintptr_t> refs;
    for (const auto& s : sections) {
        if (!(s.characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        discovery::for_each_readable_subrange(s.start, s.size, [&](uintptr_t sub_start, size_t sub_size) -> bool {
            const auto* bytes = reinterpret_cast<const uint8_t*>(sub_start);
            for (size_t i = 0; i + 7 <= sub_size; ++i) {
                if ((bytes[i] & 0xF8u) == 0x48u && bytes[i + 1] == 0x8Du && (bytes[i + 2] & 0xC7u) == 0x05u) {
                    int32_t disp{};
                    std::memcpy(&disp, bytes + i + 3, 4);
                    const uintptr_t rip_next = sub_start + i + 7;
                    const uintptr_t target = static_cast<uintptr_t>(static_cast<int64_t>(rip_next) + disp);
                    if (target >= target_lo_va && target <= target_hi_va) {
                        refs.push_back((sub_start + i) - base);
                        if (refs.size() >= max_hits) return true;
                    }
                }
            }
            return false;
        });
        if (refs.size() >= max_hits) break;
    }
    return refs;
}

// Discovers Lua 5.4 lua_getstack & lua_getinfo dynamically via "stack traceback:" in .rdata.
inline LuaDebugApi discover_lua_debug_api(uintptr_t base, const std::vector<discovery::SectionView>& sections) {
    LuaDebugApi api;
    const auto tb_hits = discovery::find_ascii_in_rdata(base, sections, "stack traceback:", 8);
    if (tb_hits.empty()) return api;
    api.traceback_str_rva = tb_hits.front();

    for (auto hit_rva : tb_hits) {
        const auto start_rva = walk_back_to_cstr_start(base, hit_rva);
        const auto refs = find_rip_lea_refs_range(base, sections, base + start_rva, base + hit_rva, 4);
        if (!refs.empty()) {
            api.traceback_str_rva = hit_rva;
            api.traceback_str_start_rva = start_rva;
            api.traceback_ref_rva = refs.front();
            break;
        }
    }
    if (!api.traceback_ref_rva) return api;

    const uintptr_t scan_start = base + api.traceback_ref_rva;
    if (!discovery::readable_range(scan_start, 0x300)) return api;
    const auto* code = reinterpret_cast<const uint8_t*>(scan_start);

    struct CallSite {
        size_t offset{};
        uintptr_t target{};
    };
    std::vector<CallSite> calls;
    size_t slnt_offset = 0;

    size_t off = 0;
    while (off < 0x2C0) {
        hde64s hs{};
        const unsigned len = hde64_disasm(code + off, &hs);
        if (len == 0 || (hs.flags & F_ERROR)) break;
        const uintptr_t cur_va = scan_start + off;
        const uintptr_t next_va = cur_va + len;

        if (hs.opcode == 0x8D && (hs.modrm & 0xC7u) == 0x05u && slnt_offset == 0) {
            const uintptr_t target = static_cast<uintptr_t>(static_cast<int64_t>(next_va) + static_cast<int32_t>(hs.disp.disp32));
            if (discovery::readable_range(target, 6)) {
                const auto* s = reinterpret_cast<const char*>(target);
                if ((std::memcmp(s, "Slnt", 5) == 0) || (std::memcmp(s, "nSl", 4) == 0) ||
                    (std::memcmp(s, "Slt", 4) == 0) || (std::memcmp(s, "Sl", 3) == 0)) {
                    slnt_offset = off;
                    api.slnt_ref_rva = cur_va - base;
                }
            }
        }

        if (hs.opcode == 0xE8) {
            const uintptr_t target = static_cast<uintptr_t>(static_cast<int64_t>(next_va) + static_cast<int32_t>(hs.imm.imm32));
            if (discovery::is_in_executable_section(sections, target)) {
                calls.push_back({off, target});
                api.candidate_calls.push_back(target - base);
            }
        }
        off += len;
    }

    if (slnt_offset != 0) {
        for (const auto& c : calls) {
            if (c.offset > slnt_offset && c.offset <= slnt_offset + 48) {
                api.lua_getinfo_addr = c.target;
                break;
            }
        }
        for (auto it = calls.rbegin(); it != calls.rend(); ++it) {
            if (it->offset < slnt_offset && it->target != api.lua_getinfo_addr && is_leaf_short_func(it->target)) {
                api.lua_getstack_addr = it->target;
                break;
            }
        }
    }

    if (!api.lua_getstack_addr && api.traceback_ref_rva > 0x160 && discovery::readable_range(scan_start - 0x160, 0x160)) {
        const auto* pre = reinterpret_cast<const uint8_t*>(scan_start - 0x160);
        for (size_t i = 0; i + 5 <= 0x160; ++i) {
            if (pre[i] != 0xE8) continue;
            int32_t rel{};
            std::memcpy(&rel, pre + i + 1, 4);
            const uintptr_t target = static_cast<uintptr_t>(static_cast<int64_t>((scan_start - 0x160) + i + 5) + rel);
            if (target != api.lua_getinfo_addr && discovery::is_in_executable_section(sections, target) &&
                is_leaf_short_func(target)) {
                api.lua_getstack_addr = target;
                break;
            }
        }
    }

    return api;
}

inline bool looks_like_lua54_state(uintptr_t cand) {
    if (!discovery::is_user_pointer(cand) || (cand & 7u) != 0) return false;
    if (!discovery::readable_range(cand, 0x40)) return false;
    __try {
        const uint8_t tt = *reinterpret_cast<const uint8_t*>(cand + 0x08);
        const uint8_t status = *reinterpret_cast<const uint8_t*>(cand + 0x0A);
        const uint16_t nci = *reinterpret_cast<const uint16_t*>(cand + 0x0C);
        if (tt != 0x08 || status != 0x00 || nci == 0 || nci > 2000) return false;
        const uintptr_t l_g = *reinterpret_cast<const uintptr_t*>(cand + 0x18);
        const uintptr_t ci = *reinterpret_cast<const uintptr_t*>(cand + 0x20);
        if (!discovery::is_user_pointer(l_g) || (l_g & 7u) != 0) return false;
        if (!discovery::is_user_pointer(ci) || (ci & 7u) != 0) return false;
        return discovery::readable_range(ci, 0x30);
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline bool read_lua54_tstring(uintptr_t ts_addr, char* out, size_t out_cap) {
    if (!discovery::is_user_pointer(ts_addr) || (ts_addr & 7u) != 0 || out_cap < 4) return false;
    if (!discovery::readable_range(ts_addr, 0x20)) return false;
    const uint8_t tt = *reinterpret_cast<const uint8_t*>(ts_addr + 0x08);
    if (tt != 0x04 && tt != 0x14) return false; // LUA_VSHRSTR / LUA_VLNGSTR
    size_t len = (tt == 0x04)
        ? static_cast<size_t>(*reinterpret_cast<const uint8_t*>(ts_addr + 0x0B))
        : static_cast<size_t>(*reinterpret_cast<const size_t*>(ts_addr + 0x10));
    if (len < 2 || len > 512) return false;
    if (!discovery::readable_range(ts_addr + 0x18, len)) return false;
    const auto* chars = reinterpret_cast<const char*>(ts_addr + 0x18);
    const size_t copy_len = len < (out_cap - 1) ? len : (out_cap - 1);
    size_t printable = 0;
    for (size_t i = 0; i < copy_len; ++i) {
        const unsigned char c = static_cast<unsigned char>(chars[i]);
        if (c >= 0x20 && c < 0x7F) {
            out[i] = static_cast<char>(c);
            ++printable;
        } else {
            return false;
        }
    }
    out[copy_len] = '\0';
    return printable == copy_len;
}

// Pure read-only Lua 5.4 CallInfo -> StackValue -> LClosure -> Proto -> TString* source walker.
// Calls zero game functions and works even if luaL_traceback was inlined or optimized.
inline bool walk_lua54_stack_direct_seh(uintptr_t L_addr, char* out, size_t out_cap) {
    if (!looks_like_lua54_state(L_addr) || !out || out_cap < 16) return false;
    out[0] = '\0';
    __try {
        uintptr_t ci = *reinterpret_cast<const uintptr_t*>(L_addr + 0x20);
        size_t pos = 0;
        int captured = 0;
        for (int depth = 0; depth < 12 && captured < 4 && discovery::is_user_pointer(ci); ++depth) {
            if (!discovery::readable_range(ci, 0x28)) break;
            const uintptr_t func_slot = *reinterpret_cast<const uintptr_t*>(ci + 0x00);
            const uintptr_t prev_ci = *reinterpret_cast<const uintptr_t*>(ci + 0x10);
            if (discovery::is_user_pointer(func_slot) && (func_slot & 7u) == 0 && discovery::readable_range(func_slot, 0x10)) {
                const uintptr_t gc_ptr = *reinterpret_cast<const uintptr_t*>(func_slot + 0x00);
                const uint8_t tt = *reinterpret_cast<const uint8_t*>(func_slot + 0x08);
                // LUA_VLCL = 0x06, with BIT_ISCOLLECTABLE (0x40) => 0x46.
                if ((tt & 0x3Fu) == 0x06u && discovery::is_user_pointer(gc_ptr) && (gc_ptr & 7u) == 0 &&
                    discovery::readable_range(gc_ptr, 0x20)) {
                    const uint8_t cl_tt = *reinterpret_cast<const uint8_t*>(gc_ptr + 0x08);
                    const uintptr_t proto = *reinterpret_cast<const uintptr_t*>(gc_ptr + 0x18);
                    if (cl_tt == 0x06u && discovery::is_user_pointer(proto) && (proto & 7u) == 0 &&
                        discovery::readable_range(proto, 0x90)) {
                        // Scan Proto pointer slots for TString* source (typically +0x60..+0x78 in Lua 5.4).
                        for (size_t poff = 0x20; poff <= 0x88; poff += 8) {
                            const uintptr_t ts = *reinterpret_cast<const uintptr_t*>(proto + poff);
                            char src[128]{};
                            if (!read_lua54_tstring(ts, src, sizeof(src))) continue;
                            // Prefer chunk names ("@...", "=...", or paths with '/' or '.').
                            if (src[0] == '@' || src[0] == '=' || std::strchr(src, '/') || std::strchr(src, '.')) {
                                const int w = std::snprintf(out + pos, out_cap - pos, "%s%s",
                                    captured > 0 ? " <- " : "", src);
                                if (w > 0 && static_cast<size_t>(w) < out_cap - pos) {
                                    pos += static_cast<size_t>(w);
                                    ++captured;
                                }
                                break;
                            }
                        }
                    }
                }
            }
            if (prev_ci == 0 || prev_ci == ci) break;
            ci = prev_ci;
        }
        return captured > 0;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        out[0] = '\0';
        return false;
    }
}

inline bool format_lua_stack_seh(const LuaDebugApi& api, void* L, char* out, size_t out_cap) {
    if (!api.api_ready() || !L || !out || out_cap < 16) return false;
    out[0] = '\0';
    const auto getstack = reinterpret_cast<LuaGetStackFn>(api.lua_getstack_addr);
    const auto getinfo = reinterpret_cast<LuaGetInfoFn>(api.lua_getinfo_addr);
    __try {
        size_t pos = 0;
        int captured = 0;
        for (int level = 0; level < 6 && captured < 4; ++level) {
            Lua54Debug ar{};
            if (!getstack(L, level, &ar)) break;
            if (!getinfo(L, "Sl", &ar)) continue;
            const char* what = (ar.what && discovery::readable_range(reinterpret_cast<uintptr_t>(ar.what), 2)) ? ar.what : "";
            if (what[0] == 'C' && level == 0) continue;
            const char* src = (ar.source && discovery::readable_range(reinterpret_cast<uintptr_t>(ar.source), 2))
                ? ar.source : ar.short_src;
            if (!src || !src[0]) continue;
            char clean[128]{};
            size_t clen = 0;
            for (; clen + 1 < sizeof(clean) && src[clen]; ++clen) {
                const unsigned char ch = static_cast<unsigned char>(src[clen]);
                clean[clen] = (ch >= 0x20 && ch < 0x7F) ? static_cast<char>(ch) : '?';
            }
            clean[clen] = '\0';
            const int written = std::snprintf(out + pos, out_cap - pos, "%s%s:%d",
                captured > 0 ? " <- " : "", clean, ar.currentline);
            if (written <= 0 || static_cast<size_t>(written) >= out_cap - pos) break;
            pos += static_cast<size_t>(written);
            ++captured;
        }
        return captured > 0;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        out[0] = '\0';
        return false;
    }
}

inline bool contains_icase(std::string_view hay, std::string_view needle) {
    if (needle.empty() || hay.size() < needle.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            unsigned char a = static_cast<unsigned char>(hay[i + j]);
            unsigned char b = static_cast<unsigned char>(needle[j]);
            if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a + ('a' - 'A'));
            if (b >= 'A' && b <= 'Z') b = static_cast<unsigned char>(b + ('a' - 'A'));
            if (a != b) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

// Decides whether GameplayStatics.GetPlatformName() should return "Android" for a given
// Lua 5.4 caller stack ("frame0 <- frame1 <- frame2 <- frame3").
// Inspects the direct non-wrapper caller (skipping PaperGlobalFunctions.lua) so that
// UI/Setting/CenterInfo/Input modules launched from HotUpdate or SysLogin still receive
// "Android", while PaperSDK (anywhere in the stack) and direct SDK/HotUpdate/SysLogin/
// Download/Display callers always stay "Windows".
inline bool should_spoof_platform_for_lua_stack(std::string_view lua_stack) {
    if (lua_stack.empty()) return false;
    // PaperSDK anywhere on the stack must always stay Windows (including via BP_PaperMultiPlatformManager).
    if (contains_icase(lua_stack, "PaperSDK")) return false;

    // Split frames on " <- " and find the first non-wrapper caller frame.
    std::string_view direct_caller;
    size_t pos = 0;
    while (pos < lua_stack.size()) {
        const size_t sep = lua_stack.find(" <- ", pos);
        const std::string_view frame = (sep == std::string_view::npos)
            ? lua_stack.substr(pos)
            : lua_stack.substr(pos, sep - pos);
        if (!contains_icase(frame, "PaperGlobalFunctions.lua") &&
            !contains_icase(frame, "Utils/GameplayHelpers.lua")) {
            direct_caller = frame;
            break;
        }
        if (sep == std::string_view::npos) break;
        pos = sep + 4;
    }
    if (direct_caller.empty()) direct_caller = lua_stack;

    // Direct caller denylist: HotUpdate, SysLogin, downloads, analytics, network, PC display, raw data/app.
    static constexpr std::string_view kDenyDirect[] = {
        "HotUpdate/",
        "SysLogin/",
        "PackageDownload",
        "ClothesPackage",
        "GFManage",
        "Analytics/",
        "PerfSceneMonitor",
        "PaperNetworkMgr",
        "BinkMedia",
        "DisplaySettingHelper",
        "PaperDataMgr",
    };
    for (const auto token : kDenyDirect) {
        if (contains_icase(direct_caller, token)) return false;
    }

    // Direct caller allowlist: MultiPlatform, GameAdapter, Input, UI, HUD, Settings, CenterInfo, X6GameLauncher, Camera/Touch.
    static constexpr std::string_view kAllowDirect[] = {
        "BP_PaperMultiPlatformManager",
        "GameAdapter",
        "GameBP/",
        "Logics/Input/",
        "Logics/UI/",
        "Logics/MainHUd/",
        "PaperPanelManager",
        "Logics/Setting/",
        "Logics/CenterInfo/",
        "Logics/Loading/",
        "Logics/FeatureUnlock/",
        "X6GameLauncher",
        "@UI/",
        "/UI/",
        "NikkiPlayerController",
        "CameraPlayerSettingProcessor",
        "Logics/Ability/",
        "Logics/Combat/",
        "Logics/Photograph",
        "UTC",
        "Joystick",
    };
    for (const auto token : kAllowDirect) {
        if (contains_icase(direct_caller, token)) return true;
    }
    return false;
}

struct LiveLuaTracker {
    LuaDebugApi api;
    std::atomic<uintptr_t> cached_state{0};

    bool capture_from_state(uintptr_t L_addr, char* out, size_t out_cap) {
        if (api.api_ready() && format_lua_stack_seh(api, reinterpret_cast<void*>(L_addr), out, out_cap))
            return true;
        return walk_lua54_stack_direct_seh(L_addr, out, out_cap);
    }

    bool capture_caller_stack(char* out, size_t out_cap) {
        // Scan current C++ thread stack first so active coroutines are preferred over a stale cached state.
        volatile uintptr_t anchor = 0;
        const auto stack_base = reinterpret_cast<uintptr_t>(&anchor);
        for (size_t off = 0x20; off < 0x1800; off += 8) {
            const uintptr_t slot = stack_base + off;
            const uintptr_t cand = *reinterpret_cast<const uintptr_t*>(slot);
            if (!discovery::is_user_pointer(cand) || (cand & 7u) != 0) continue;
            if (!looks_like_lua54_state(cand)) continue;
            if (capture_from_state(cand, out, out_cap)) {
                cached_state.store(cand, std::memory_order_release);
                return true;
            }
        }
        const auto cached = cached_state.load(std::memory_order_acquire);
        if (cached && looks_like_lua54_state(cached)) {
            if (capture_from_state(cached, out, out_cap))
                return true;
        }
        return false;
    }
};

}
