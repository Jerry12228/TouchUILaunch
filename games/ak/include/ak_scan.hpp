#pragma once
#include "win_util.hpp"
#include <algorithm>
#include <filesystem>
#include <stdexcept>
#include <vector>

namespace touchui::ak {
inline void scan_require(bool ok,const char* reason) {if(!ok)throw std::runtime_error(reason);}
// IsPCMode body shared by Arknights PC 37.7.41 and the 2026-11-22 CN client.
// RIP-relative displacements and the class-init call are masked.
inline constexpr uint8_t is_pc_mode_bytes[]={
    0x48,0x83,0xEC,0x28,0x80,0x3D,0,0,0,0,0x00,0x75,0x13,0x48,0x8D,0x0D,
    0,0,0,0,0xE8,0,0,0,0,0xC6,0x05,0,0,0,0,0x01,
    0x48,0x8B,0x05,0,0,0,0,0x48,0x8B,0x88,0xB8,0x00,0x00,0x00,0x48,0x8B,
    0x49,0x28,0x48,0x85,0xC9,0x75,0x07,0xB0,0x01,0x48,0x83,0xC4,0x28,0xC3,
    0x48,0x8B,0x41,0x18,0x48,0x8B,0x51,0x28,0x48,0x8B,0x49,0x40,0x48,0x83,
    0xC4,0x28,0x48,0xFF,0xE0
};
inline constexpr uint8_t is_pc_mode_mask[]={
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0,0,0,0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0,0,0,0,0xFF,0,0,0,0,0xFF,0xFF,0,0,0,0,0xFF,
    0xFF,0xFF,0xFF,0,0,0,0,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF,0xFF
};
static_assert(sizeof(is_pc_mode_bytes)==sizeof(is_pc_mode_mask));

inline bool game_assembly_module(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    if(!module||!GetModuleFileNameW(module,path,MAX_PATH))return false;
    const auto name=std::filesystem::path(path).filename().wstring();
    return _wcsicmp(name.c_str(),L"GameAssembly.dll")==0;
}
inline bool masked_match(const uint8_t* data,size_t size,size_t at) {
    if(at+sizeof(is_pc_mode_bytes)>size)return false;
    for(size_t i=0;i<sizeof(is_pc_mode_bytes);++i)
        if(is_pc_mode_mask[i]&&data[at+i]!=is_pc_mode_bytes[i])return false;
    return true;
}
inline std::vector<const uint8_t*> scan_is_pc_mode_buffer(const uint8_t* data,size_t size) {
    std::vector<const uint8_t*> hits;
    if(!data||size<sizeof(is_pc_mode_bytes))return hits;
    for(size_t at=0;at+sizeof(is_pc_mode_bytes)<=size;++at)
        if(masked_match(data,size,at))hits.push_back(data+at);
    return hits;
}
inline void* scan_is_pc_mode(HMODULE module) {
    scan_require(module!=nullptr,"AK: GameAssembly unavailable");
    const auto base=reinterpret_cast<const uint8_t*>(module);
    const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    scan_require(dos->e_magic==IMAGE_DOS_SIGNATURE,"AK: GameAssembly DOS header missing");
    const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    scan_require(nt->Signature==IMAGE_NT_SIGNATURE&&nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC,
        "AK: GameAssembly PE32+ header missing");
    const auto sections=IMAGE_FIRST_SECTION(nt);
    void* found{};
    unsigned hits{};
    for(unsigned i=0;i<nt->FileHeader.NumberOfSections;++i) {
        const auto& section=sections[i];
        if((section.Characteristics&IMAGE_SCN_MEM_EXECUTE)==0)continue;
        const auto size=section.Misc.VirtualSize?section.Misc.VirtualSize:section.SizeOfRawData;
        if(section.VirtualAddress>=nt->OptionalHeader.SizeOfImage)continue;
        const auto available=std::min<size_t>(size,nt->OptionalHeader.SizeOfImage-section.VirtualAddress);
        const auto data=base+section.VirtualAddress;
        for(size_t at=0;at+sizeof(is_pc_mode_bytes)<=available;++at) {
            if(!masked_match(data,available,at))continue;
            ++hits;
            scan_require(hits==1,"AK: ambiguous IsPCMode signature");
            found=const_cast<uint8_t*>(data+at);
        }
    }
    return found;
}
}
