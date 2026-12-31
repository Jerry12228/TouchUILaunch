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
    uintptr_t traceback_ref_rva{};
    uintptr_t slnt_ref_rva{};
    uintptr_t lua_getstack_addr{};
    uintptr_t lua_getinfo_addr{};
    std::vector<uintptr_t> candidate_calls;
    bool ready() const { return lua_getstack_addr != 0 && lua_getinfo_addr != 0; }
};

inline bool is_leaf_short_func(uintptr_t fn_addr, size_t max_bytes = 96) {
    if (!discovery::readable_range(fn_addr, max_bytes)) return false;
    const auto* code = reinterpret_cast<const uint8_t*>(fn_addr);
    size_t off = 0;
    while (off < max_bytes) {
        hde64s hs{};
        const unsigned len = hde64_disasm(code + off, &hs);
        if (len == 0 || (hs.flags & F_ERROR)) return false;
        if (hs.opcode == 0xE8) return false; // calls another function
        if (hs.opcode == 0xC3 || hs.opcode == 0xC2) return true; // ret
        off += len;
    }
    return false;
}

inline std::vector<uintptr_t> find_rip_lea_refs(uintptr_t base, const std::vector<discovery::SectionView>& sections,
    uintptr_t target_va, size_t max_hits = 4) {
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
                    if (static_cast<uintptr_t>(static_cast<int64_t>(rip_next) + disp) == target_va) {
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
    const auto tb_hits = discovery::find_ascii_in_rdata(base, sections, "stack traceback:", 4);
    if (tb_hits.empty()) return api;
    api.traceback_str_rva = tb_hits.front();

    const auto tb_refs = find_rip_lea_refs(base, sections, base + api.traceback_str_rva, 4);
    if (tb_refs.empty()) return api;
    api.traceback_ref_rva = tb_refs.front();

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

        // Detect RIP-relative LEA to "Slnt" / "nSl" / "Slt" / "Sl"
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

        // Detect CALL rel32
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
        // First CALL after "Slnt" LEA within 48 bytes is lua_getinfo.
        for (const auto& c : calls) {
            if (c.offset > slnt_offset && c.offset <= slnt_offset + 48) {
                api.lua_getinfo_addr = c.target;
                break;
            }
        }
        // Look backward from slnt_offset (and also in [0, slnt_offset]) for a leaf CALL = lua_getstack.
        for (auto it = calls.rbegin(); it != calls.rend(); ++it) {
            if (it->offset < slnt_offset && it->target != api.lua_getinfo_addr && is_leaf_short_func(it->target)) {
                api.lua_getstack_addr = it->target;
                break;
            }
        }
    }

    // Fallback: also check [tb_ref - 0x160, tb_ref] for lastlevel()'s lua_getstack leaf call if not found yet.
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

inline bool format_lua_stack_seh(const LuaDebugApi& api, void* L, char* out, size_t out_cap) {
    if (!api.ready() || !L || !out || out_cap < 16) return false;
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
            // Skip pure C wrapper frames unless it's the only frame.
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

struct LiveLuaTracker {
    LuaDebugApi api;
    std::atomic<uintptr_t> cached_state{0};

    bool capture_caller_stack(char* out, size_t out_cap) {
        if (!api.ready()) return false;
        const auto cached = cached_state.load(std::memory_order_acquire);
        if (cached && looks_like_lua54_state(cached)) {
            if (format_lua_stack_seh(api, reinterpret_cast<void*>(cached), out, out_cap))
                return true;
        }
        // Scan current thread stack above this frame for the active lua_State* in UnLua's CallUE frame.
        volatile uintptr_t anchor = 0;
        const auto stack_base = reinterpret_cast<uintptr_t>(&anchor);
        for (size_t off = 0x20; off < 0x2000; off += 8) {
            const uintptr_t slot = stack_base + off;
            if (!discovery::readable_range(slot, 8)) break;
            const uintptr_t cand = *reinterpret_cast<const uintptr_t*>(slot);
            if (!looks_like_lua54_state(cand)) continue;
            if (format_lua_stack_seh(api, reinterpret_cast<void*>(cand), out, out_cap)) {
                cached_state.store(cand, std::memory_order_release);
                return true;
            }
        }
        return false;
    }
};

}
