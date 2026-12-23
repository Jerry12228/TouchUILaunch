#pragma once
#include "win_util.hpp"
#include <algorithm>
#include <span>
#include <string_view>

namespace touchui::na {
inline void require(bool condition,const char* why) {
    if(!condition)throw std::runtime_error(why);
}
template<class T> bool read(uintptr_t address,T& value)noexcept {
    SIZE_T copied{};
    return address&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),
        &value,sizeof(value),&copied)&&copied==sizeof(value);
}
struct Contract {
    // These native entries do not consume a trailing MethodInfo argument in
    // this exact build. No IL2CPP API layout or hashed-name decoder is assumed.
    using Getter=void*(*)();
    using Recompute=void(*)(void*);
    using Setter=void(*)(void*,int32_t);
    Getter getter{};
    Recompute recompute{};
    Setter setter{};
    size_t platform_offset=564;
    size_t adapters_offset=152;
    int32_t candidate_mobile=1;
};
struct Anchor {uint32_t rva;std::string_view bytes;};
// Experimental profile for the preserved 2026-12-23 sample (version unknown).
// Preferred VA base: 0x180000000. These are module RVAs, never absolute VAs.
// Require the PE identity AND every 64-byte anchor before creating any hook.
inline constexpr uint32_t sample_timestamp=0x6abd8d73;
inline constexpr uint32_t sample_image_size=0x091f1000;
inline constexpr std::array<Anchor,3> anchors{{
    {0x041fc1c0,"56 57 53 48 83 ec 40 80 3d cd 53 10 fe 00 74 6b f6 05 41 d6 37 fe 80 75 7c 48 8b 35 b8 45 12 fe 48 85 f6 0f 84 cc 00 00 00 48 8b 1d 60 26 03 fe 48 8b 43 10 48 8b 08 0f b6 81 21 01 00 00 a8 01"},
    {0x0424faf0,"56 57 48 83 ec 38 48 89 ce 80 3d b2 1a 0b fe 00 0f 84 61 01 00 00 f6 05 11 9d 32 fe 02 0f 85 72 01 00 00 48 8b 0d f6 78 fa fd 83 b9 e0 00 00 00 00 74 46 bf 02 00 00 00 e8 33 09 32 00 84 c0 75"},
    {0x04253a90,"56 48 83 ec 40 f6 05 8a 5d 32 fe 08 75 29 39 91 34 02 00 00 75 06 48 83 c4 40 5e c3 89 91 34 02 00 00 48 89 ce e8 76 13 ff ff 48 89 f1 48 83 c4 40 5e e9 b9 56 00 00 48 8b 05 fa 55 1d fe 89 54"},
}};
inline std::vector<uint8_t> anchor_bytes(std::string_view text) {
    const auto digit=[](char c)->unsigned {
        if(c>='0'&&c<='9')return c-'0';
        if(c>='a'&&c<='f')return c-'a'+10;
        throw std::runtime_error("NA: malformed profile byte");
    };
    std::vector<uint8_t> result;
    for(size_t i=0;i<text.size();) {
        require(i+2<=text.size(),"NA: truncated profile byte");
        result.push_back(static_cast<uint8_t>((digit(text[i])<<4)|digit(text[i+1])));i+=2;
        if(i<text.size()){require(text[i]==' ',"NA: malformed profile separator");++i;}
    }
    return result;
}
inline Contract bind(HMODULE module) {
    const auto base=reinterpret_cast<uintptr_t>(module);
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    require(read(base,dos)&&dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>=sizeof(dos)&&dos.e_lfanew<0x100000,
        "NA: unreadable or invalid module DOS header");
    require(read(base+dos.e_lfanew,nt)&&nt.Signature==IMAGE_NT_SIGNATURE&&
        nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC&&
        nt.FileHeader.TimeDateStamp==sample_timestamp&&nt.OptionalHeader.SizeOfImage==sample_image_size,
        "NA: unsupported GameAssembly PE identity; no hooks installed");
    require(nt.FileHeader.NumberOfSections&&nt.FileHeader.NumberOfSections<=96&&
        nt.FileHeader.SizeOfOptionalHeader>=sizeof(IMAGE_OPTIONAL_HEADER64),"NA: invalid section table");
    const auto table=base+dos.e_lfanew+24+nt.FileHeader.SizeOfOptionalHeader;
    require(table-base+size_t(nt.FileHeader.NumberOfSections)*sizeof(IMAGE_SECTION_HEADER)<=nt.OptionalHeader.SizeOfHeaders&&
        nt.OptionalHeader.SizeOfHeaders<=sample_image_size,"NA: section headers outside module headers");
    for(const auto& anchor:anchors) {
        const auto expected=anchor_bytes(anchor.bytes);
        require(expected.size()==64&&uint64_t(anchor.rva)+expected.size()<=sample_image_size,"NA: invalid profile bounds");
        unsigned matches{};
        for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
            IMAGE_SECTION_HEADER section{};
            require(read(table+i*sizeof(section),section),"NA: unreadable section header");
            const uint64_t size=std::max(section.Misc.VirtualSize,section.SizeOfRawData);
            if(anchor.rva>=section.VirtualAddress&&uint64_t(anchor.rva)+expected.size()<=section.VirtualAddress+size&&
                (section.Characteristics&(IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_WRITE))==
                    (IMAGE_SCN_MEM_EXECUTE|IMAGE_SCN_MEM_READ))++matches;
        }
        require(matches==1,"NA: hook entry is not in one read-only executable section");
        MEMORY_BASIC_INFORMATION memory{};
        const auto address=base+anchor.rva;
        require(VirtualQuery(reinterpret_cast<void*>(address),&memory,sizeof(memory))&&memory.State==MEM_COMMIT&&
            !(memory.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&
            (memory.Protect==PAGE_EXECUTE_READ||memory.Protect==PAGE_EXECUTE)&&
            address-reinterpret_cast<uintptr_t>(memory.BaseAddress)+expected.size()<=memory.RegionSize,
            "NA: hook entry has unexpected live memory protection");
        std::array<uint8_t,64> actual{};
        require(read(address,actual)&&std::equal(actual.begin(),actual.end(),expected.begin()),
            "NA: GameAssembly code anchor mismatch; no hooks installed");
    }
    return {reinterpret_cast<Contract::Getter>(base+anchors[0].rva),
        reinterpret_cast<Contract::Recompute>(base+anchors[1].rva),
        reinterpret_cast<Contract::Setter>(base+anchors[2].rva)};
}
}
