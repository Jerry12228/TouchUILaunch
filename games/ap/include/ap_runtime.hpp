#pragma once

#include "ap_launch.hpp"
#include "win_util.hpp"
#include <tlhelp32.h>
#include <algorithm>
#include <cstring>
#include <optional>
#include <string>

namespace touchui::ap {

struct AssemblyModule {
    uintptr_t base{};
    size_t size{};
};

inline std::optional<AssemblyModule> find_game_assembly(DWORD pid) {
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
    if (snap.value == INVALID_HANDLE_VALUE) return {};
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Module32FirstW(snap, &entry)) return {};
    do {
        if (_wcsicmp(entry.szModule, L"GameAssembly.dll") == 0) {
            return AssemblyModule{reinterpret_cast<uintptr_t>(entry.modBaseAddr), entry.modBaseSize};
        }
    } while (Module32NextW(snap, &entry));
    return {};
}

inline void read_process(HANDLE process, uintptr_t at, std::span<uint8_t> bytes) {
    SIZE_T got{};
    if (!ReadProcessMemory(process, reinterpret_cast<const void*>(at), bytes.data(), bytes.size(), &got) ||
        got != bytes.size()) {
        throw std::runtime_error("AP: ReadProcessMemory failed, Windows error " + std::to_string(GetLastError()));
    }
}

inline void write_process(HANDLE process, uintptr_t at, std::span<const uint8_t> bytes) {
    const uintptr_t page = at & ~uintptr_t{0xFFF};
    DWORD old_protect{};
    if (!VirtualProtectEx(process, reinterpret_cast<void*>(page), 0x1000, PAGE_EXECUTE_READWRITE, &old_protect)) {
        throw std::runtime_error("AP: VirtualProtectEx failed, Windows error " + std::to_string(GetLastError()));
    }
    SIZE_T wrote{};
    const bool ok = WriteProcessMemory(process, reinterpret_cast<void*>(at), bytes.data(), bytes.size(), &wrote) &&
        wrote == bytes.size();
    const DWORD write_error = ok ? 0 : GetLastError();
    FlushInstructionCache(process, reinterpret_cast<void*>(at), bytes.size());
    DWORD ignored{};
    VirtualProtectEx(process, reinterpret_cast<void*>(page), 0x1000, old_protect, &ignored);
    if (!ok) throw std::runtime_error("AP: WriteProcessMemory failed, Windows error " + std::to_string(write_error));
}

inline size_t resolve_atlas_site(HANDLE process, const AssemblyModule& module) {
    constexpr size_t chunk_size = 0x100000;
    constexpr size_t overlap = 0x40;
    std::optional<size_t> found;
    std::vector<uint8_t> chunk(chunk_size);
    for (size_t offset = 0; offset < module.size; offset += chunk_size - overlap) {
        const size_t length = (std::min)(chunk_size, module.size - offset);
        if (length < atlas_pattern_size) break;
        try {
            read_process(process, module.base + offset, std::span<uint8_t>(chunk.data(), length));
        } catch (const std::runtime_error&) {
            continue;
        }
        const size_t last = length - atlas_pattern_size;
        for (size_t i = 0; i <= last; ++i) {
            if (chunk[i] != atlas_pattern[0] || !atlas_matches(chunk, i)) continue;
            const size_t site = offset + i;
            if (found && *found != site) throw std::runtime_error("AP atlas config signature is ambiguous");
            found = site;
        }
    }
    if (!found) throw std::runtime_error("AP atlas config signature not found");
    return *found;
}

inline void patch_loaded_atlas(HANDLE process, DWORD pid) {
    const auto module = find_game_assembly(pid);
    if (!module) throw std::runtime_error("AP: GameAssembly.dll is not loaded");
    const size_t site = resolve_atlas_site(process, *module);
    uint8_t current[atlas_pattern_size]{};
    read_process(process, module->base + site, current);
    if (atlas_already_patched(current)) return;
    if (!atlas_matches(current)) throw std::runtime_error("AP atlas site changed before patch");
    const uint8_t size_bytes[] = {0x00, 0x01, 0x00, 0x00};
    const uint8_t padding_bytes[] = {0x04};
    write_process(process, module->base + site + atlas_size_offset, size_bytes);
    write_process(process, module->base + site + atlas_padding_offset, padding_bytes);
    uint8_t after[atlas_pattern_size]{};
    read_process(process, module->base + site, after);
    if (!atlas_already_patched(after)) throw std::runtime_error("AP atlas patch verification failed");
}

inline void require_running(HANDLE process, DWORD wait_result, const char* stage) {
    if (wait_result == WAIT_TIMEOUT) return;
    if (wait_result == WAIT_OBJECT_0) {
        DWORD code{};
        const auto exit_code = GetExitCodeProcess(process, &code) ? std::to_string(code) : "unknown";
        throw std::runtime_error(std::string("AP: client exited ") + stage + ", exit code " + exit_code);
    }
    throw std::runtime_error("AP: cannot query owned client, Windows error " + std::to_string(GetLastError()));
}

inline AssemblyModule wait_for_game_assembly(HANDLE process, DWORD pid, int attempts = 900) {
    for (int i = 0; i < attempts; ++i) {
        require_running(process, WaitForSingleObject(process, 0), "before GameAssembly loaded");
        if (auto module = find_game_assembly(pid)) return *module;
        require_running(process, WaitForSingleObject(process, 200), "before GameAssembly loaded");
    }
    throw std::runtime_error("AP: GameAssembly module unavailable");
}

} // namespace touchui::ap
