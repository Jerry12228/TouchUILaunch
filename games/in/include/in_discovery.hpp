#pragma once
#include "win_util.hpp"
#include <array>
#include <cstdint>
#include <cstring>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace touchui::in::discovery {

struct SectionView {
    uintptr_t start{};
    size_t size{};
    DWORD characteristics{};
};

inline bool is_user_pointer(uintptr_t address) {
    return address >= 0x10000 && address <= 0x00007FFFFFFFFFFFULL;
}

inline bool is_readable_protect(DWORD protect) {
    constexpr DWORD ok = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
        PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    constexpr DWORD bad = PAGE_GUARD | PAGE_NOACCESS;
    return (protect & ok) != 0 && (protect & bad) == 0;
}

inline bool readable_range(uintptr_t address, size_t size) {
    if (!is_user_pointer(address) || size == 0)
        return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(address), &mbi, sizeof(mbi)) != sizeof(mbi))
        return false;
    if (mbi.State != MEM_COMMIT || !is_readable_protect(mbi.Protect))
        return false;
    const auto region_end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    return address + size <= region_end;
}

inline bool writable_range(uintptr_t address, size_t size) {
    if (!readable_range(address, size))
        return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(address), &mbi, sizeof(mbi)) != sizeof(mbi))
        return false;
    const DWORD prot = mbi.Protect & 0xFFu;
    return prot == PAGE_READWRITE || prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_READWRITE;
}

inline std::vector<SectionView> module_sections(uintptr_t base) {
    std::vector<SectionView> out;
    if (!readable_range(base, sizeof(IMAGE_DOS_HEADER))) return out;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return out;
    if (!readable_range(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64))) return out;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return out;
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (sec[i].VirtualAddress && sec[i].Misc.VirtualSize)
            out.push_back({base + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, sec[i].Characteristics});
    }
    return out;
}

inline bool is_in_executable_section(const std::vector<SectionView>& sections, uintptr_t address) {
    for (const auto& s : sections) {
        if ((s.characteristics & IMAGE_SCN_MEM_EXECUTE) && address >= s.start && address < s.start + s.size)
            return true;
    }
    return false;
}

// Walks committed readable sub-ranges inside [start, start + size) using one VirtualQuery per region.
template<class Fn>
inline bool for_each_readable_subrange(uintptr_t start, size_t size, Fn&& fn) {
    const uintptr_t limit = start + size;
    uintptr_t cursor = start;
    while (cursor < limit) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<const void*>(cursor), &mbi, sizeof(mbi)) != sizeof(mbi))
            break;
        const uintptr_t region_end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (region_end <= cursor) break;
        const uintptr_t chunk_end = region_end < limit ? region_end : limit;
        if (mbi.State == MEM_COMMIT && is_readable_protect(mbi.Protect)) {
            if (fn(cursor, static_cast<size_t>(chunk_end - cursor)))
                return true;
        }
        cursor = chunk_end;
    }
    return false;
}

// UE5.4 FChunkedFixedUObjectArray (standard layout observed in Infinity Nikki 5.4.4)
struct ChunkedObjectArrayView {
    uintptr_t address{};
    uint32_t item_size{0x18};
    uint32_t elements_per_chunk{0x10000};

    int32_t num_elements() const {
        if (!readable_range(address + 0x14, 4)) return 0;
        return *reinterpret_cast<const int32_t*>(address + 0x14);
    }
    int32_t num_chunks() const {
        if (!readable_range(address + 0x1C, 4)) return 0;
        return *reinterpret_cast<const int32_t*>(address + 0x1C);
    }
    uintptr_t get_object(int32_t index) const {
        if (index < 0 || index >= num_elements()) return 0;
        const auto chunk_index = static_cast<uint32_t>(index) / elements_per_chunk;
        const auto within_chunk = static_cast<uint32_t>(index) % elements_per_chunk;
        if (!readable_range(address, sizeof(uintptr_t))) return 0;
        const auto chunks_ptr = *reinterpret_cast<const uintptr_t*>(address);
        if (!readable_range(chunks_ptr + chunk_index * sizeof(uintptr_t), sizeof(uintptr_t))) return 0;
        const auto chunk = *reinterpret_cast<const uintptr_t*>(chunks_ptr + chunk_index * sizeof(uintptr_t));
        const auto item_addr = chunk + static_cast<uintptr_t>(within_chunk) * item_size;
        if (!readable_range(item_addr, sizeof(uintptr_t))) return 0;
        return *reinterpret_cast<const uintptr_t*>(item_addr);
    }
};

// Pure read-only UE5 FNamePool reader (no game code invocation).
struct NamePoolView {
    uintptr_t address{};
    uintptr_t blocks_offset{0x10};
    uint32_t block_bits{16};
    uint32_t stride{2};
    uint32_t header_len_shift{6};

    bool read_name_from_block(uintptr_t block_ptr, uint32_t offset, std::string& out, bool verify_mem) const {
        out.clear();
        if (!is_user_pointer(block_ptr)) return false;
        if (verify_mem && !readable_range(block_ptr + offset, 2)) return false;
        const uint16_t header = *reinterpret_cast<const uint16_t*>(block_ptr + offset);
        const bool is_wide = (header & 1u) != 0;
        const uint32_t len = header >> header_len_shift;
        if (len == 0 || len > 512) return false;
        const uintptr_t str_addr = block_ptr + offset + 2;
        if (!is_wide) {
            if (verify_mem && !readable_range(str_addr, len)) return false;
            out.assign(reinterpret_cast<const char*>(str_addr), len);
            return true;
        }
        if (verify_mem && !readable_range(str_addr, static_cast<size_t>(len) * 2)) return false;
        const auto* wide = reinterpret_cast<const wchar_t*>(str_addr);
        out.reserve(len);
        for (uint32_t i = 0; i < len; ++i)
            out.push_back(wide[i] < 0x80 ? static_cast<char>(wide[i]) : '?');
        return true;
    }

    bool read_name(uint32_t comp_idx, std::string& out) const {
        out.clear();
        const uint32_t block_idx = comp_idx >> block_bits;
        const uint32_t offset = (comp_idx & ((1u << block_bits) - 1u)) * stride;
        if (block_idx >= 0x2000) return false;
        const uintptr_t block_slot = address + blocks_offset + static_cast<uintptr_t>(block_idx) * sizeof(uintptr_t);
        if (!readable_range(block_slot, sizeof(uintptr_t))) return false;
        const uintptr_t block_ptr = *reinterpret_cast<const uintptr_t*>(block_slot);
        return read_name_from_block(block_ptr, offset, out, true);
    }

    bool validate() const {
        std::string n0, n1;
        if (!read_name(0, n0) || n0 != "None") return false;
        for (uint32_t idx = 2; idx <= 8; ++idx) {
            if (read_name(idx, n1) && n1 == "ByteProperty")
                return true;
        }
        return false;
    }
};

namespace detail {
inline bool check_gobjects_candidate_raw(uintptr_t addr, uint32_t& out_item_size) {
    const auto num_elements = *reinterpret_cast<const int32_t*>(addr + 0x14);
    if (num_elements < 2000 || num_elements > 4000000) return false;
    const auto max_elements = *reinterpret_cast<const int32_t*>(addr + 0x10);
    if (max_elements < num_elements || max_elements > 8000000) return false;
    const auto num_chunks = *reinterpret_cast<const int32_t*>(addr + 0x1C);
    const auto max_chunks = *reinterpret_cast<const int32_t*>(addr + 0x18);
    if (num_chunks < 1 || num_chunks > 256 || max_chunks < num_chunks || max_chunks > 512) return false;
    const int32_t expected_chunks = (num_elements + 0xFFFF) / 0x10000;
    if (num_chunks != expected_chunks && num_chunks != expected_chunks + 1) return false;
    const auto objects = *reinterpret_cast<const uintptr_t*>(addr + 0x00);
    if (!is_user_pointer(objects) || (objects & 7u) != 0) return false;
    if (!readable_range(objects, static_cast<size_t>(num_chunks) * sizeof(uintptr_t))) return false;
    const auto chunk0 = *reinterpret_cast<const uintptr_t*>(objects);
    if (!is_user_pointer(chunk0) || (chunk0 & 7u) != 0 || !readable_range(chunk0, 0x200)) return false;

    for (uint32_t item_size : {0x18u, 0x10u}) {
        int valid = 0;
        for (int i = 0; i < 8; ++i) {
            const auto obj = *reinterpret_cast<const uintptr_t*>(chunk0 + static_cast<uintptr_t>(i) * item_size);
            if (!is_user_pointer(obj) || (obj & 7u) != 0 || !readable_range(obj, 0x28)) { valid = 0; break; }
            const auto vft = *reinterpret_cast<const uintptr_t*>(obj);
            const auto idx = *reinterpret_cast<const int32_t*>(obj + 0x0C);
            if (!is_user_pointer(vft) || !readable_range(vft, 8) || idx != i) { valid = 0; break; }
            ++valid;
        }
        if (valid == 8) {
            out_item_size = item_size;
            return true;
        }
    }
    return false;
}

inline bool check_gobjects_candidate_seh(uintptr_t addr, uint32_t& out_item_size) {
    __try {
        return check_gobjects_candidate_raw(addr, out_item_size);
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

// Fast zero-syscall pre-filter for UE5 FNamePool:
//   +0x00 FRWLock (8 bytes)
//   +0x08 uint32 CurrentBlock (0..4096)
//   +0x0C uint32 CurrentByteCursor (16..0x40000)
//   +0x10 uint8* Blocks[8192]
inline bool check_namepool_candidate_raw(uintptr_t addr, uintptr_t range_end, NamePoolView& out) {
    for (uintptr_t blocks_off : {uintptr_t{0x10}, uintptr_t{0x08}, uintptr_t{0x18}}) {
        if (addr + blocks_off + 2 * sizeof(uintptr_t) > range_end) continue;
        if (blocks_off >= 8) {
            const auto current_block = *reinterpret_cast<const uint32_t*>(addr + blocks_off - 8);
            const auto current_cursor = *reinterpret_cast<const uint32_t*>(addr + blocks_off - 4);
            if (current_block > 0x1000 || current_cursor < 16 || current_cursor > 0x40000) continue;
            const auto block0 = *reinterpret_cast<const uintptr_t*>(addr + blocks_off);
            const auto block1 = *reinterpret_cast<const uintptr_t*>(addr + blocks_off + sizeof(uintptr_t));
            if (!is_user_pointer(block0) || (block0 & 7u) != 0) continue;
            if (current_block == 0) {
                if (block1 != 0) continue;
            } else {
                if (!is_user_pointer(block1) || (block1 & 7u) != 0) continue;
            }
            if (!readable_range(block0, 64)) continue;
            // Quick check for "None" at block0 + 2 before constructing strings.
            if (*reinterpret_cast<const uint32_t*>(block0 + 2) != 0x656E6F4Eu) continue;
            NamePoolView view{addr, blocks_off, 16, 2, 6};
            if (view.validate()) {
                out = view;
                return true;
            }
        }
    }
    return false;
}

inline bool check_namepool_candidate_seh(uintptr_t addr, uintptr_t range_end, NamePoolView& out) {
    __try {
        return check_namepool_candidate_raw(addr, range_end, out);
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline bool safe_read_u32(uintptr_t addr, uint32_t& out) {
    __try {
        out = *reinterpret_cast<const uint32_t*>(addr);
        return true;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline bool safe_read_ptr(uintptr_t addr, uintptr_t& out) {
    __try {
        out = *reinterpret_cast<const uintptr_t*>(addr);
        return true;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline bool safe_read_name_cached(const NamePoolView& names, const uintptr_t* blocks, size_t block_count,
    uint32_t comp_idx, char* buf, size_t buf_cap, size_t& out_len) {
    const uint32_t block_idx = comp_idx >> names.block_bits;
    const uint32_t offset = (comp_idx & ((1u << names.block_bits) - 1u)) * names.stride;
    if (block_idx >= block_count) return false;
    const uintptr_t block_ptr = blocks[block_idx];
    if (!is_user_pointer(block_ptr)) return false;
    __try {
        const uint16_t header = *reinterpret_cast<const uint16_t*>(block_ptr + offset);
        const bool is_wide = (header & 1u) != 0;
        const uint32_t len = header >> names.header_len_shift;
        if (len == 0 || len >= buf_cap || len > 512) return false;
        const uintptr_t str_addr = block_ptr + offset + 2;
        if (!is_wide) {
            std::memcpy(buf, reinterpret_cast<const char*>(str_addr), len);
        } else {
            const auto* wide = reinterpret_cast<const wchar_t*>(str_addr);
            for (uint32_t i = 0; i < len; ++i)
                buf[i] = wide[i] < 0x80 ? static_cast<char>(wide[i]) : '?';
        }
        buf[len] = '\0';
        out_len = len;
        return true;
    } __except ((GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                 GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR)
                    ? EXCEPTION_EXECUTE_HANDLER
                    : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}
}

inline std::optional<ChunkedObjectArrayView> find_gobjects(const std::vector<SectionView>& sections) {
    std::optional<ChunkedObjectArrayView> found;
    for (const auto& s : sections) {
        if (!(s.characteristics & IMAGE_SCN_MEM_WRITE) || (s.characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        if (s.size < 0x30) continue;
        for_each_readable_subrange(s.start, s.size, [&](uintptr_t sub_start, size_t sub_size) -> bool {
            const uintptr_t aligned = (sub_start + 7u) & ~uintptr_t{7};
            const uintptr_t end = sub_start + sub_size;
            for (uintptr_t addr = aligned; addr + 0x28 <= end; addr += 8) {
                uint32_t item_size{};
                if (detail::check_gobjects_candidate_seh(addr, item_size)) {
                    found = ChunkedObjectArrayView{addr, item_size, 0x10000};
                    return true;
                }
            }
            return false;
        });
        if (found) return found;
    }
    return {};
}

// Finds FNamePool purely by scanning writable non-executable sections for a valid
// FNamePool whose Blocks[0] starts with "None" and "ByteProperty".
inline std::optional<NamePoolView> find_namepool(const std::vector<SectionView>& sections) {
    std::optional<NamePoolView> found;
    for (const auto& s : sections) {
        if (!(s.characteristics & IMAGE_SCN_MEM_WRITE) || (s.characteristics & IMAGE_SCN_MEM_EXECUTE))
            continue;
        if (s.size < 0x40) continue;
        for_each_readable_subrange(s.start, s.size, [&](uintptr_t sub_start, size_t sub_size) -> bool {
            const uintptr_t aligned = (sub_start + 7u) & ~uintptr_t{7};
            const uintptr_t end = sub_start + sub_size;
            for (uintptr_t addr = aligned; addr + 0x30 <= end; addr += 8) {
                NamePoolView view;
                if (detail::check_namepool_candidate_seh(addr, end, view)) {
                    found = view;
                    return true;
                }
            }
            return false;
        });
        if (found) return found;
    }
    return {};
}

struct ObjectLayout {
    int32_t flags_offset{0x08};
    int32_t index_offset{0x0C};
    int32_t class_offset{0x10};
    int32_t name_offset{0x18};
    int32_t outer_offset{0x20};
    int32_t function_flags_offset{0xB0};
    int32_t function_exec_offset{0xD8};
};

inline bool verify_object_layout(const ChunkedObjectArrayView& objects, const NamePoolView& names, ObjectLayout& layout) {
    const int32_t count = objects.num_elements();
    const int32_t limit = count < 512 ? count : 512;
    if (limit < 64) return false;

    // Verify Outer (+0x20 or +0x18) via round-trip UObject::Index -> GObjects lookup.
    int32_t verified_outer = -1;
    int32_t best_outer_hits = 0;
    for (int32_t candidate : {0x20, 0x18, 0x28}) {
        int32_t hits = 0, bad = 0;
        for (int32_t i = 0; i < limit; ++i) {
            const auto obj = objects.get_object(i);
            if (!obj || !readable_range(obj + candidate, sizeof(uintptr_t))) continue;
            uintptr_t outer{};
            if (!detail::safe_read_ptr(obj + candidate, outer) || !outer) continue;
            if (outer == obj || !readable_range(outer + layout.index_offset, 4)) { ++bad; continue; }
            uint32_t outer_idx_u{};
            if (!detail::safe_read_u32(outer + layout.index_offset, outer_idx_u)) { ++bad; continue; }
            const auto outer_idx = static_cast<int32_t>(outer_idx_u);
            if (outer_idx >= 0 && outer_idx < count && objects.get_object(outer_idx) == outer) ++hits;
            else ++bad;
        }
        if (hits >= 32 && bad == 0 && hits > best_outer_hits) {
            best_outer_hits = hits;
            verified_outer = candidate;
        }
    }
    if (verified_outer < 0) return false;
    layout.outer_offset = verified_outer;

    // Verify Name (+0x18 or +0x20, never colliding with Outer) against CoreUObject names.
    int32_t verified_name = -1;
    for (int32_t candidate : {0x18, 0x20, 0x28}) {
        if (candidate == verified_outer) continue;
        int core_hits = 0;
        bool seen_object{}, seen_class{}, seen_package{}, seen_function{};
        for (int32_t i = 0; i < limit; ++i) {
            const auto obj = objects.get_object(i);
            if (!obj || !readable_range(obj + candidate, 8)) continue;
            uint32_t comp_idx{};
            if (!detail::safe_read_u32(obj + candidate, comp_idx)) continue;
            std::string text;
            if (!names.read_name(comp_idx, text)) continue;
            if (!seen_object && text == "Object") { seen_object = true; ++core_hits; }
            else if (!seen_class && text == "Class") { seen_class = true; ++core_hits; }
            else if (!seen_package && text == "Package") { seen_package = true; ++core_hits; }
            else if (!seen_function && text == "Function") { seen_function = true; ++core_hits; }
        }
        if (core_hits >= 3) {
            verified_name = candidate;
            break;
        }
    }
    if (verified_name < 0) return false;
    layout.name_offset = verified_name;
    return true;
}

struct FunctionSlot {
    std::string owner_name;
    std::string function_name;
    uintptr_t ufunction_object{};
    uintptr_t func_slot_address{};
    uintptr_t original_exec{};
    uint32_t function_flags{};
};

struct TargetQuery {
    std::string owner_name;
    std::string function_name;
    bool required{true};
};

// Scans GObjects once (using cached chunk + NamePool block tables for ~ms latency)
// and resolves exact UFunction objects by (Outer->Name, Obj->Name).
// Validates FUNC_Native (0x400), writable +0xD8 slot, and executable target.
inline std::map<std::string, FunctionSlot> resolve_ufunctions(
    const ChunkedObjectArrayView& objects,
    const NamePoolView& names,
    const ObjectLayout& layout,
    const std::vector<SectionView>& sections,
    const std::vector<TargetQuery>& queries,
    bool require_executable_section = true) {

    std::map<std::string, FunctionSlot> found;
    std::map<std::string, std::vector<std::string>> wanted_by_func;
    for (const auto& q : queries)
        wanted_by_func[q.function_name].push_back(q.owner_name);

    const int32_t total = objects.num_elements();
    const int32_t chunk_count = objects.num_chunks();
    if (total <= 0 || chunk_count <= 0 || chunk_count > 256) return found;

    uintptr_t chunks_ptr{};
    if (!readable_range(objects.address, sizeof(uintptr_t)) || !detail::safe_read_ptr(objects.address, chunks_ptr))
        return found;
    if (!readable_range(chunks_ptr, static_cast<size_t>(chunk_count) * sizeof(uintptr_t)))
        return found;

    std::vector<uintptr_t> chunks(static_cast<size_t>(chunk_count));
    for (int32_t c = 0; c < chunk_count; ++c) {
        if (!detail::safe_read_ptr(chunks_ptr + static_cast<uintptr_t>(c) * sizeof(uintptr_t), chunks[static_cast<size_t>(c)]))
            chunks[static_cast<size_t>(c)] = 0;
    }

    // Snapshot FNamePool block pointers once so inner object checks avoid per-object VirtualQuery.
    std::vector<uintptr_t> name_blocks;
    name_blocks.reserve(256);
    for (uint32_t b = 0; b < 0x2000; ++b) {
        const uintptr_t slot = names.address + names.blocks_offset + static_cast<uintptr_t>(b) * sizeof(uintptr_t);
        uintptr_t ptr{};
        if (!readable_range(slot, sizeof(uintptr_t)) || !detail::safe_read_ptr(slot, ptr) || !is_user_pointer(ptr))
            break;
        name_blocks.push_back(ptr);
    }
    if (name_blocks.empty()) return found;

    char name_buf[520]{};
    size_t name_len{};
    std::string fname, oname, cname;
    const size_t min_ufunc_size = static_cast<size_t>(layout.function_exec_offset) + sizeof(uintptr_t);

    for (int32_t i = 0; i < total; ++i) {
        const uint32_t ci = static_cast<uint32_t>(i) / objects.elements_per_chunk;
        if (ci >= chunks.size() || !is_user_pointer(chunks[ci])) continue;
        const uint32_t wi = static_cast<uint32_t>(i) % objects.elements_per_chunk;
        uintptr_t obj{};
        if (!detail::safe_read_ptr(chunks[ci] + static_cast<uintptr_t>(wi) * objects.item_size, obj)) continue;
        if (!is_user_pointer(obj) || (obj & 7u) != 0) continue;

        uint32_t name_idx{};
        if (!detail::safe_read_u32(obj + layout.name_offset, name_idx)) continue;
        if (!detail::safe_read_name_cached(names, name_blocks.data(), name_blocks.size(), name_idx, name_buf, sizeof(name_buf), name_len))
            continue;
        fname.assign(name_buf, name_len);
        const auto it = wanted_by_func.find(fname);
        if (it == wanted_by_func.end()) continue;

        // Candidate matched a wanted function name; perform full strict checks.
        if (!readable_range(obj, min_ufunc_size)) continue;
        uintptr_t outer{};
        if (!detail::safe_read_ptr(obj + layout.outer_offset, outer) || !readable_range(outer + layout.name_offset, 4))
            continue;
        uint32_t outer_idx{};
        if (!detail::safe_read_u32(outer + layout.name_offset, outer_idx)) continue;
        if (!names.read_name(outer_idx, oname)) continue;

        bool owner_match = false;
        for (const auto& expected_owner : it->second) {
            if (oname == expected_owner) { owner_match = true; break; }
        }
        if (!owner_match) continue;

        uintptr_t cls{};
        if (!detail::safe_read_ptr(obj + layout.class_offset, cls) || !readable_range(cls + layout.name_offset, 4))
            continue;
        uint32_t cls_idx{};
        if (!detail::safe_read_u32(cls + layout.name_offset, cls_idx)) continue;
        if (!names.read_name(cls_idx, cname) || cname != "Function") continue;

        uint32_t flags{};
        if (!detail::safe_read_u32(obj + layout.function_flags_offset, flags)) continue;
        constexpr uint32_t func_native = 0x00000400u;
        if ((flags & func_native) == 0) continue;

        const uintptr_t slot_addr = obj + layout.function_exec_offset;
        if (!writable_range(slot_addr, sizeof(uintptr_t))) continue;
        uintptr_t exec{};
        if (!detail::safe_read_ptr(slot_addr, exec) || !exec) continue;
        if (require_executable_section && !is_in_executable_section(sections, exec)) continue;

        const std::string key = oname + "." + fname;
        if (!found.contains(key)) {
            found.emplace(key, FunctionSlot{oname, fname, obj, slot_addr, exec, flags});
        }
    }
    return found;
}

// Read-only diagnostic scan in non-executable readable PE sections for ASCII needles
// (e.g. Lua version string or "stack traceback:"). Returns RVAs relative to base.
inline std::vector<uintptr_t> find_ascii_in_rdata(uintptr_t base, const std::vector<SectionView>& sections,
    std::string_view needle, size_t max_hits = 4) {
    std::vector<uintptr_t> hits;
    if (needle.empty()) return hits;
    for (const auto& s : sections) {
        if ((s.characteristics & IMAGE_SCN_MEM_EXECUTE) || (s.characteristics & IMAGE_SCN_MEM_WRITE))
            continue;
        for_each_readable_subrange(s.start, s.size, [&](uintptr_t sub_start, size_t sub_size) -> bool {
            if (sub_size < needle.size()) return false;
            const auto* bytes = reinterpret_cast<const char*>(sub_start);
            for (size_t i = 0; i + needle.size() <= sub_size; ++i) {
                if (bytes[i] == needle[0] && std::memcmp(bytes + i, needle.data(), needle.size()) == 0) {
                    hits.push_back((sub_start + i) - base);
                    if (hits.size() >= max_hits) return true;
                }
            }
            return false;
        });
        if (hits.size() >= max_hits) break;
    }
    return hits;
}

}
