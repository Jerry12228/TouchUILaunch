#pragma once
#include "x64_reader.hpp"
#include <array>
#include <string_view>

namespace touchui::gi {
inline void check(bool ok, const std::string& message) {
    if (!ok) throw std::runtime_error("GI: " + message);
}

enum class Hook { none, joystick, mode_compare };
struct Site {
    std::string name;
    uint32_t rva{};
    std::vector<uint8_t> expected;
    uint32_t offset{};
    std::vector<uint8_t> replacement;
    Hook hook{};
};
using Plan = std::vector<Site>;

// Like the retained GI resolver, use masked candidates followed by decoded
// targets/field agreement. No sample addresses or file fingerprints select a plan.
struct Rule {
    const char* name;
    std::vector<uint8_t> bytes, mask;
    Rule(const char* label, std::string_view text) : name(label) {
        const auto digit = [](char c) {
            check((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'), "invalid rule digit");
            return c <= '9' ? c - '0' : c - 'A' + 10;
        };
        while (!text.empty()) {
            if (text.front() == ' ') { text.remove_prefix(1); continue; }
            check(text.size() >= 2, "truncated rule");
            const bool any = text.substr(0, 2) == "??";
            bytes.push_back(any ? 0 : static_cast<uint8_t>(digit(text[0]) * 16 + digit(text[1])));
            mask.push_back(any ? 0 : 255);
            text.remove_prefix(2);
        }
    }
    binary::Pattern pattern() const { return {name, bytes, mask}; }
};

inline const std::array<Rule,11> rules{{
    {"initial UI mode", "41 56 56 57 53 48 83 EC 28 49 89 CE 80 3D ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? 4C 89 F1 E8 ?? ?? ?? ?? 41 89 86 ?? ?? ?? ?? 4C 89 F1 E8 ?? ?? ?? ?? 41 89 86 ?? ?? ?? ??"},
    {"silent UI setter", "48 83 EC 28 41 89 D0 48 89 CA 80 3D ?? ?? ?? ?? 00 75 ?? 44 39 82 ?? ?? ?? ?? 74 ?? 44 89 82 ?? ?? ?? ?? 48 83 C4 28 C3"},
    {"refreshing UI setter", "55 56 57 53 48 83 EC 58 48 8D 6C 24 ?? 48 C7 45 ?? FE FF FF FF"},
    {"UI property setter", "89 91 ?? ?? ?? ?? C3 66 0F 1F 84 00 ?? ?? 00 00"},
    {"initial touch input branch", "56 48 83 EC 30 48 89 CE 80 3D ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 F8 0B 7E ??"},
    {"input mode setter and refresh", "48 83 EC 28 41 89 D0 48 89 CA 80 3D ?? ?? ?? ?? 00 75 ?? 44 89 82 ?? ?? ?? ?? 48 89 D1 31 D2 48 83 C4 28 E9 ?? ?? ?? ??"},
    {"input mode transition", "56 57 53 48 83 EC 70 44 89 C3 89 D7 48 89 CE 80 3D ?? ?? ?? ?? 00 0F 85 ?? ?? ?? ?? 8B 86 ?? ?? ?? ?? 39 F8 75 ?? 48 83 C4 70 5B 5F 5E C3"},
    {"coordinated UI and input switch", "55 41 56 56 57 53 48 81 EC C0 00 00 00 48 8D AC 24 ?? ?? ?? ?? 0F 29 75 ?? 48 C7 45 ?? FE FF FF FF 45 89 C6 89 D3 48 89 CF 80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ??"},
    {"physical touch scale fallback", "E8 ?? ?? ?? ?? F3 0F 11 05 ?? ?? ?? ?? 0F 57 C9 0F 2E C8 72 ?? 48 8B 0D ?? ?? ?? ?? 80 B9 ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? C7 05 ?? ?? ?? ?? 00 00 B4 43"},
    {"touchscreen settings caption", "E8 ?? ?? ?? ?? 83 F8 0B 7E ?? 8D 48 ?? 83 F9 FD 73 ?? 83 F8 17 74 ?? 83 F8 23 74 ?? EB ?? 48 83 C4 28 5B 5F 5E 41 5E C3 83 F8 08 74 ?? 83 F8 0B 74 ?? EB ?? E8 ?? ?? ?? ?? 83 F8 01 74 ?? 48 8B 0D ?? ?? ?? ?? 80 B9 ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 48 8D 35 ?? ?? ?? ?? 48 8B 36"},
    {"joystick physical width", "F3 0F 10 05 ?? ?? ?? ?? F3 0F 11 86 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 48 89 C1"},
}};

inline uint32_t field(const discovery::Image& image, uintptr_t at) {
    const auto ins = discovery::x64::decode(image, at);
    check(ins.base() >= 0 && ins.index() == discovery::x64::none,
          "expected an object field access");
    const auto value = ins.disp();
    check(value >= 16 && value < 0x10000 && value % 4 == 0, "invalid object field");
    return static_cast<uint32_t>(value);
}

inline void validate_window(const discovery::Image& image, uintptr_t at, size_t size) {
    discovery::x64::Cursor cursor(image, at, size);
    while (cursor.at < cursor.end) {
        const auto ins = cursor.take();
        if (ins.call() || ins.jump() || ins.conditional()) image.code(ins.relative(image));
        if (ins.base() == discovery::x64::rip) {
            const auto* section = image.section(ins.storage(image), 1);
            check(section && !section->code(), "instruction references code as data");
        }
    }
}

template<class Accept>
uintptr_t locate(const discovery::Image& image, const Rule& rule, Accept accept) {
    const auto candidates = image.find(rule.pattern(), 4096, 8);
    std::vector<uintptr_t> accepted;
    for (auto at : candidates) {
        if (!accept(at)) continue;
        validate_window(image, at, rule.bytes.size());
        accepted.push_back(at);
    }
    check(accepted.size() == 1, std::string(rule.name) + ": expected one validated match, got " + std::to_string(accepted.size()));
    return accepted.front();
}
inline uintptr_t locate(const discovery::Image& image, const Rule& rule) {
    return locate(image, rule, [](uintptr_t) { return true; });
}

// Decode from a known boundary. The cap is an evidence budget, not a required
// distance between instructions. Never select byte matches inside operands.
template<class Accept>
uintptr_t local_instruction(const discovery::Image& image, uintptr_t start, size_t budget,
                            const char* role, Accept accept) {
    std::vector<uintptr_t> matches;
    discovery::x64::Cursor cursor(image,start,budget);
    while (cursor.at<cursor.end) {
        const auto ins=discovery::x64::decode(image,cursor.at);
        if (ins.next()>cursor.end) break;
        cursor.at=ins.next();
        if (accept(ins)) matches.push_back(ins.at);
    }
    check(matches.size()==1,std::string(role)+": expected one connected instruction, got "+std::to_string(matches.size()));
    return matches.front();
}

inline void validate_sites(std::span<const Site> plan) {
    check(!plan.empty(), "empty patch plan");
    for (size_t i = 0; i < plan.size(); ++i) {
        const auto& site = plan[i];
        check(!site.expected.empty() && !site.replacement.empty() && site.offset <= site.expected.size() &&
              site.replacement.size() <= site.expected.size() - site.offset &&
              uint64_t(site.rva) + site.expected.size() <= UINT32_MAX, "invalid patch bounds");
        for (size_t j = 0; j < i; ++j)
            check(uint64_t(site.rva) >= uint64_t(plan[j].rva) + plan[j].expected.size() ||
                  uint64_t(plan[j].rva) >= uint64_t(site.rva) + site.expected.size(), "overlapping patch sites");
    }
}

// A cursor over one observed semantic sequence. Padding may change without
// changing the registers or ABI required by a patch.
struct SemanticCursor {
    const discovery::Image& image;
    uintptr_t at, end;
    discovery::x64::Ins take() {
        while (at<end) {
            const auto ins=discovery::x64::decode(image,at);
            check(ins.next()<=end,"semantic sequence exceeds evidence budget");
            at=ins.next();
            if (!ins.nop()) return ins;
        }
        check(false,"incomplete semantic sequence");
        return {};
    }
    discovery::x64::Ins bytes(std::initializer_list<uint8_t> expected) {
        const auto ins=take();
        image.expect(ins.at,expected);
        check(ins.h.len==expected.size(),"semantic instruction length changed");
        return ins;
    }
};

struct RefreshEvidence {
    Site site;
    uintptr_t layout_call{}, layout_store{};
};

struct CaptionEvidence {
    uintptr_t predicate{}, localizer{}, slot{}, fallback_predicate{};
};

inline CaptionEvidence caption_evidence(const discovery::Image& image, uintptr_t at,
                                        const Rule& rule, bool secondary) {
    validate_window(image,at,rule.bytes.size());
    const auto branch=discovery::x64::decode(image,at+7);
    check(branch.condition(4),"caption predicate branch changed");
    const auto start=branch.relative(image);
    const auto load=at+(secondary?20:16);
    const auto literal=at+(secondary?13:9);
    check(start>=at+rule.bytes.size() && start-at<0x1000,"caption fallback exceeds evidence budget");
    SemanticCursor c{image,start,start+0x300};
    const auto cache=c.take();
    check(cache.mov_load() && cache.reg()==1 && cache.base()==discovery::x64::rip,
          "caption fallback cache changed");
    const auto guard=c.take();
    check(guard.cmp_zero_byte(1),"caption fallback guard changed");
    const auto initialization=c.take();
    check(initialization.condition(4),"caption fallback initialization branch changed");
    const auto predicate=c.take();
    check(predicate.call(),"caption fallback predicate changed");
    c.bytes({0x84,0xc0});
    const auto first=c.take();
    check(first.condition(5) && first.relative(image)==literal,"caption fallback retry changed");
    c.bytes({0x48,0x89,0xf1});
    const auto getter=c.take();
    check(getter.call(),"caption fallback getter changed");
    c.bytes({0x84,0xc0});
    const auto second=c.take();
    check(second.condition(5) && second.relative(image)==literal,"caption fallback second retry changed");
    const auto keyboard=c.take();
    check(keyboard.h.opcode==0x8d && keyboard.base()==discovery::x64::rip && keyboard.reg()==0,
          "caption keyboard reference changed");
    const auto slot=discovery::x64::decode(image,literal).storage(image);
    check(keyboard.storage(image)+8==slot,"caption keyboard slot is not adjacent");
    const auto rejoin=c.take();
    check(rejoin.jump() && rejoin.relative(image)==load,"caption fallback rejoin changed");
    validate_window(image,start,c.at-start);
    return {discovery::x64::decode(image,at).relative(image),
            discovery::x64::decode(image,at+(secondary?32:24)).relative(image),
            slot,predicate.relative(image)};
}

inline RefreshEvidence discover_refresh(const discovery::Image& image, uint32_t mode,
                                        uintptr_t layout, uint32_t result, bool revised, const Rule& prefix) {
    const Rule tail{"refresh notification and layout",
        "48 89 F1 48 89 C2 41 89 D8 E8 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 89 86 ?? ?? ?? ??"};
    std::vector<RefreshEvidence> accepted;
    for (const auto anchor:image.find(tail.pattern(),4096,8)) {
        if (discovery::x64::decode(image,anchor+17).relative(image)!=layout ||
            field(image,anchor+22)!=result) continue;
        const auto* section=image.section(anchor,tail.bytes.size());
        const auto first=std::max<uintptr_t>(section->rva,anchor>0x180?anchor-0x180:0);
        for (auto start=first;start<anchor;++start) {
            if (!image.matches(start,prefix.pattern())) continue;
            try {
                SemanticCursor c{image,start+prefix.bytes.size(),anchor};
                auto ins=c.take();
                const bool captured=ins.mov(3,8,false);
                uintptr_t patch{};
                if (captured) {
                    const auto capture=c.bytes({0x41,0x89,0xd0});
                    patch=capture.at;
                    c.bytes({0x48,0x89,0xce});
                    ins=c.take();
                }
                check(ins.h.opcode==0x80 && ins.h.modrm_reg==7 &&
                      ins.base()==discovery::x64::rip && ins.imm()==(revised?1u:0u),
                      "refresh initialization guard changed");
                const auto guard=c.take();
                check(guard.condition(revised?4:5),"refresh initialization branch changed");
                const auto cmp=c.take();
                check(cmp.h.opcode==0x39 && !cmp.h.rex_w && field(image,cmp.at)==mode &&
                      cmp.base()==(captured?6:1) && cmp.reg()==(captured?8:2),
                      "refresh comparison changed");
                const auto branch=c.take();
                uintptr_t store{};
                if (captured) {
                    check(branch.condition(4),"refresh equality exit changed");
                    store=c.take().at;
                } else {
                    check(revised && branch.condition(5),"refresh direct branch changed");
                    patch=cmp.at;
                    check(cmp.h.len==6,"refresh comparison helper requires six bytes");
                    c.bytes({0x48,0x83,0xc4,0x50});
                    c.bytes({0x5b});c.bytes({0x5e});c.bytes({0x5d});c.bytes({0xc3});
                    store=c.take().at;
                    check(branch.relative(image)==store,"refresh direct store is disconnected");
                }
                const auto write=discovery::x64::decode(image,store);
                check(write.h.opcode==0x89 && !write.h.rex_w &&
                      write.base()==(captured?6:1) && write.reg()==(captured?8:2) &&
                      field(image,store)==mode,"refresh store changed");
                if (captured) c.bytes({0x48,0x89,0xf1});
                else { c.bytes({0x48,0x89,0xce});c.bytes({0x44,0x89,0xc3}); }
                const auto canvas=c.take();
                check(canvas.call(),"refresh canvas getter changed");
                // The common tail starts at a boundary reached from the frame.
                while (c.at<anchor) {
                    const auto padding=discovery::x64::decode(image,c.at);
                    check(padding.nop() && padding.next()<=anchor,"unexpected refresh tail prefix");
                    c.at=padding.next();
                }
                check(c.at==anchor,"refresh tail is not connected");
                const auto finish=anchor+tail.bytes.size();
                validate_window(image,start,finish-start);
                const auto data=image.view(start,finish-start);
                Site site{"refreshing UI setter",static_cast<uint32_t>(start),
                    {data.begin(),data.end()},static_cast<uint32_t>(patch-start),
                    captured?std::vector<uint8_t>{0x45,0x31,0xc0}:std::vector<uint8_t>(6,0x90),
                    captured?Hook::none:Hook::mode_compare};
                if (revised && captured) site.name="refreshing UI setter (captured mode)";
                accepted.push_back({std::move(site),anchor+17,anchor+22});
            } catch (const std::runtime_error&) {
                // A shared tail may belong to another type or unsupported ABI.
            }
        }
    }
    check(accepted.size()==1,"refreshing UI setter: expected one connected match, got "+std::to_string(accepted.size()));
    return std::move(accepted.front());
}

inline Site discover_ui_leaf(const discovery::Image& image,uint32_t mode,uintptr_t begin,uintptr_t end) {
    Rule body{"UI property setter","89 91 ?? ?? ?? ?? C3 90"};
    std::memcpy(body.bytes.data()+2,&mode,4);
    std::fill(body.mask.begin()+2,body.mask.begin()+6,uint8_t{255});
    std::vector<Site> accepted;
    for(const uint8_t first_padding:{uint8_t{0x90},uint8_t{0xcc},uint8_t{0x66},uint8_t{0x0f}}) {
        body.bytes.back()=first_padding;
        for(const auto at:image.find(body.pattern(),4096,8)) {
            if(at<=begin || at>=end || field(image,at)!=mode) continue;
            const auto padding=discovery::x64::decode(image,at+7);
            if(!padding.nop() && padding.h.opcode!=0xcc) continue;
            validate_window(image,at,7);
            const auto bytes=image.view(at,7+padding.h.len);
            std::vector<uint8_t> replacement{0x83,0xa1,0,0,0,0,0,0xc3};
            std::memcpy(replacement.data()+2,&mode,4);
            accepted.push_back({body.name,static_cast<uint32_t>(at),{bytes.begin(),bytes.end()},
                                0,std::move(replacement),Hook::none});
        }
    }
    check(accepted.size()==1,"UI property setter: expected one component leaf, got "+std::to_string(accepted.size()));
    return std::move(accepted.front());
}

inline Plan resolve_legacy(const discovery::Image& image) {
    Plan plan;
    const auto add = [&](size_t rule, uintptr_t at, uint32_t offset, std::vector<uint8_t> replacement, Hook hook = Hook::none) {
        auto bytes = image.view(at, rules[rule].bytes.size());
        plan.push_back({rules[rule].name, static_cast<uint32_t>(at), {bytes.begin(), bytes.end()}, offset, std::move(replacement), hook});
    };
    const auto ui_init = locate(image, rules[0]);
    const auto ui_field = field(image, ui_init + 33);
    const auto layout = discovery::x64::decode(image, ui_init + 43).relative(image);
    const auto refresh_evidence=discover_refresh(image,ui_field,layout,field(image,ui_init+48),false,rules[2]);
    const uintptr_t ui_refresh=refresh_evidence.site.rva;
    const auto ui_silent = locate(image, rules[1], [&](uintptr_t at) { return field(image, at + 19) == ui_field; });
    check(field(image, ui_silent + 28) == ui_field, "UI silent setter fields disagree");
    // The leaf body has no type identity: unrelated types can use the same
    // displacement (7.2 has two +880 candidates). GI clusters each type's
    // methods in code. Bound that component by the discovered UI entry points
    // and their shared layout calculator, rather than a version RVA/distance.
    // This layout assumption is required even if the leaf is globally unique.
    check(discovery::x64::decode(image, refresh_evidence.layout_call).relative(image) == layout &&
          field(image, ui_init + 48) == field(image, refresh_evidence.layout_store) &&
          field(image, ui_init + 48) != ui_field,
          "UI initializer/refresh layout calculations disagree");
    image.expect(layout, {0x56,0x48,0x83,0xec,0x20,0x48,0x89,0xca});
    const auto layout_guard = discovery::x64::decode(image, layout + 8);
    const auto layout_branch = discovery::x64::decode(image, layout + 15);
    const auto layout_mode = discovery::x64::decode(image, layout + 21);
    check(layout_guard.cmp_zero_byte(discovery::x64::rip) && layout_branch.condition(5) &&
          layout_mode.h.opcode == 0x8b && layout_mode.base() == 2 && layout_mode.reg() == 6 &&
          field(image, layout + 21) == ui_field, "layout calculator does not read the UI mode");
    validate_window(image, layout, 27);
    const auto ui_begin = std::min({ui_init, ui_refresh, ui_silent, layout});
    const auto ui_end = std::max({ui_init, ui_refresh, ui_silent, layout});
    const auto ui_leaf=discover_ui_leaf(image,ui_field,ui_begin,ui_end);
    const auto input_init = locate(image, rules[4]);
    const auto transition = locate(image, rules[6]);
    const auto input_field = field(image, transition + 28);
    check(ui_field != input_field, "UI/input fields unexpectedly overlap");
    const auto input_setter = locate(image, rules[5], [&](uintptr_t at) { return field(image, at + 19) == input_field; });
    const auto coordinated = locate(image, rules[7]);
    const auto dpi = locate(image, rules[8]);
    const auto label = locate(image, rules[9]);
    // These are offsets inside matched instruction windows, never module RVAs.
    // Mask branch encodings for discovery, then verify the paths we will force.
    check(discovery::x64::decode(image, dpi + 19).relative(image) == dpi + 51,
          "DPI branch no longer skips the fallback store");
    check(discovery::x64::decode(image, label + 8).relative(image) == label + 40 &&
          discovery::x64::decode(image, label + 43).relative(image) == label + 95 &&
          discovery::x64::decode(image, label + 10).disp() == -21,
          "touchscreen caption branch changed");
    const std::vector<uint8_t> zero_result{0x31,0xc0,0x90,0x90,0x90};
    const std::vector<uint8_t> zero_argument{0x45,0x31,0xc0};
    add(0, ui_init, 28, zero_result);
    add(1, ui_silent, 4, zero_argument);
    plan.push_back(refresh_evidence.site);
    plan.push_back(ui_leaf);
    add(4, input_init, 21, zero_result);
    add(5, input_setter, 4, zero_argument);
    add(6, transition, 10, {0x31,0xff});
    add(7, coordinated, 33, {0x45,0x31,0xf6,0x31,0xdb});
    // Keep the established 360 baseline. Joystick size is changed independently.
    const auto dpi_store = discovery::x64::decode(image, dpi + 41);
    check(dpi_store.imm() == 0x43b40000 &&
          dpi_store.storage(image) == discovery::x64::decode(image, dpi + 5).storage(image),
          "DPI fallback and cached DPI do not agree");
    add(8, dpi, 19, {0x90,0x90});
    add(9, label, 0, {0xb8,0x08,0,0,0});

    const auto joystick = locate(image, rules[10]);
    (void)field(image, joystick + 8);
    add(10, joystick, 8, std::vector<uint8_t>(8,0x90), Hook::joystick);
    validate_sites(plan);
    return plan;
}

// A second compiler shape: the mode remains in EDX until the field comparison,
// and the two settings contexts build their captions independently. Operands
// remain decoded from the image; no version identity or address selects this.
inline const std::array<Rule,8> revised_rules{{
    {"initial UI mode", "56 57 48 83 EC 28 48 89 CE 80 3D ?? ?? ?? ?? 01 0F 84 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 89 86 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 89 86 ?? ?? ?? ??"},
    {"silent UI setter", "48 83 EC 28 41 89 D0 48 89 CA 80 3D ?? ?? ?? ?? 01 74 ?? 44 39 82 ?? ?? ?? ?? 74 ?? 44 89 82 ?? ?? ?? ?? 48 83 C4 28 C3"},
    {"refreshing UI setter", "55 56 53 48 83 EC 50 48 8D 6C 24 ?? 48 C7 45 ?? FE FF FF FF"},
    {"UI layout calculator", "56 48 83 EC 20 48 89 CA 80 3D ?? ?? ?? ?? 01 74 ?? 8B B2 ?? ?? ?? ?? E8 ?? ?? ?? ?? 89 F1 89 C2 48 83 C4 20 5E E9 ?? ?? ?? ??"},
    {"initial touch input branch", "56 48 83 EC 20 48 89 CE 80 3D ?? ?? ?? ?? 01 74 ?? E8 ?? ?? ?? ?? 83 F8 0B 0F 8F ?? ?? ?? ??"},
    {"input mode setter and refresh", "48 83 EC 28 41 89 D0 48 89 CA 80 3D ?? ?? ?? ?? 01 74 ?? 44 89 82 ?? ?? ?? ?? 48 89 D1 31 D2 48 83 C4 28 E9 ?? ?? ?? ??"},
    {"input mode transition", "56 57 53 48 83 EC 40 80 3D ?? ?? ?? ?? 01 0F 84 ?? ?? ?? ?? 39 91 ?? ?? ?? ?? 75 08 48 83 C4 40 5B 5F 5E C3 44 89 C3 89 D7 48 89 CE"},
    {"coordinated UI and input switch", "55 41 57 41 56 41 54 56 57 53 48 81 EC B0 00 00 00 48 8D AC 24 ?? ?? ?? ?? 0F 29 75 ?? 48 C7 45 ?? FE FF FF FF 48 89 CE 80 3D ?? ?? ?? ?? 00 0F 84 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 80 3D ?? ?? ?? ?? 01 0F 84 ?? ?? ?? ?? 48 8B 88 ?? ?? ?? ?? 48 85 C9 74 ?? 89 D3 44 89 C7 E8 ?? ?? ?? ??"},
}};
inline const std::array<Rule,2> revised_captions{{
    {"touchscreen settings caption", "E8 ?? ?? ?? ?? 84 C0 74 ?? 48 8D 05 ?? ?? ?? ?? 48 8B 38 48 89 F9 31 D2 E8 ?? ?? ?? ??"},
    {"touchscreen settings caption (secondary)", "E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 8B 08 48 8B BE ?? ?? ?? ?? 31 D2 E8 ?? ?? ?? ??"},
}};
inline Plan resolve_revised(const discovery::Image& image) {
    Plan plan;
    const auto add = [&](const Rule& rule, uintptr_t at, uint32_t offset,
                         std::vector<uint8_t> replacement, Hook hook = Hook::none) {
        const auto bytes = image.view(at, rule.bytes.size());
        plan.push_back({rule.name, static_cast<uint32_t>(at), {bytes.begin(),bytes.end()},
                        offset, std::move(replacement), hook});
    };
    const auto target = [&](uintptr_t at) {
        const auto ins = discovery::x64::decode(image, at);
        check(ins.call() || ins.jump(), "expected a direct control transfer");
        const auto result = ins.relative(image); image.code(result); return result;
    };
    const auto init = locate(image, revised_rules[0]);
    const auto ui_field = field(image, init + 30);
    const auto layout = target(init + 39);
    const auto refresh_evidence=discover_refresh(image,ui_field,layout,field(image,init+44),true,revised_rules[2]);
    const uintptr_t refresh=refresh_evidence.site.rva;
    const auto silent = locate(image, revised_rules[1], [&](uintptr_t at) {
        return field(image, at + 19) == ui_field && field(image, at + 28) == ui_field;
    });
    check(layout == target(refresh_evidence.layout_call) && image.matches(layout,revised_rules[3].pattern()) &&
          field(image, layout + 17) == ui_field &&
          field(image, init + 44) == field(image, refresh_evidence.layout_store) &&
          field(image, init + 44) != ui_field, "UI layout relationships disagree");
    validate_window(image, layout, revised_rules[3].bytes.size());
    const auto canvas = target(layout + 37);
    const Rule canvas_rule{"UI canvas selector", "48 83 EC 28 41 89 D0 89 CA 80 3D ?? ?? ?? ?? 01 74 ?? 83 FA 01 75 ?? B8 04 00 00 00"};
    check(image.matches(canvas,canvas_rule.pattern()), "UI canvas selector changed");
    validate_window(image,canvas,canvas_rule.bytes.size());
    const auto begin = std::min({init,refresh,silent,layout,canvas});
    const auto end = std::max({init,refresh,silent,layout,canvas});
    const auto leaf=discover_ui_leaf(image,ui_field,begin,end);
    const auto transition = locate(image,revised_rules[6]);
    const auto input_field = field(image,transition + 20);
    check(input_field != ui_field, "UI/input fields unexpectedly overlap");
    const auto setter = locate(image,revised_rules[5], [&](uintptr_t at) {
        return field(image,at + 19) == input_field;
    });
    const Rule input_tail{"input setter tail","48 83 C4 20 5E E9 ?? ?? ?? ??"};
    const Rule touch_zero{"zero touch mode","48 89 F1 31 D2 E9 ?? ?? ?? ??"};
    const auto input_init = locate(image,revised_rules[4], [&](uintptr_t at) {
        const auto tail=local_instruction(image,at,0x160,"input setter tail",[&](const auto& ins) {
            return image.matches(ins.at,input_tail.pattern()) && target(ins.at+5)==setter;
        });
        const auto zero=local_instruction(image,at,0x160,"zero touch path",[&](const auto& ins) {
            return image.matches(ins.at,touch_zero.pattern()) && target(ins.at+5)==tail;
        });
        const auto decision=[&](uintptr_t pc,uint8_t value,int condition,bool taken) {
            const auto cmp=discovery::x64::decode(image,pc);
            const auto branch=discovery::x64::decode(image,cmp.next());
            check(cmp.cmp(0,value) && branch.condition(condition),"input platform decision changed");
            const auto next=taken?branch.relative(image):branch.next();
            check(next>=at && next<at+0x160,"input platform branch exceeds evidence budget");
            return next;
        };
        auto pc=decision(at+22,11,15,false);
        pc=decision(pc,2,5,true);
        pc=decision(pc,7,5,true);
        pc=decision(pc,11,5,true);
        check(pc==zero,"zero platform does not reach touch mode");
        return true;
    });
    const Rule ui_arguments{"coordinator UI arguments","44 89 E2 45 31 C0 E8 ?? ?? ?? ??"};
    const Rule input_arguments{"coordinator input arguments", "4C 89 F1 44 89 FA 41 B0 01 E8 ?? ?? ?? ??"};
    const auto coordinator = locate(image,revised_rules[7], [&](uintptr_t at) {
        const auto ui=local_instruction(image,at,0x400,"coordinator UI call",[&](const auto& ins) {
            return image.matches(ins.at,ui_arguments.pattern()) && target(ins.at+6)==refresh;
        });
        const auto input=local_instruction(image,at,0x400,"coordinator input call",[&](const auto& ins) {
            return image.matches(ins.at,input_arguments.pattern()) && target(ins.at+9)==transition;
        });
        check(ui<input,"coordinator call order changed");
        return true;
    });

    const auto dpi = locate(image,rules[8]);
    const auto dpi_store = discovery::x64::decode(image,dpi + 41);
    check(discovery::x64::decode(image,dpi + 19).relative(image) == dpi + 51 &&
          dpi_store.imm() == 0x43b40000 &&
          dpi_store.storage(image) == discovery::x64::decode(image,dpi + 5).storage(image),
          "DPI fallback and cached DPI do not agree");
    // Local label builders, connected by the same predicate, string slot and
    // localization routine. Their keyboard fallback is the preceding slot.
    const auto caption = locate(image,revised_captions[0], [&](uintptr_t at) {
        try {
            (void)caption_evidence(image,at,revised_captions[0],false);
            return true;
        } catch (const std::runtime_error&) { return false; }
    });
    const auto first_caption=caption_evidence(image,caption,revised_captions[0],false);
    const auto caption2 = locate(image,revised_captions[1], [&](uintptr_t at) {
        try {
            const auto second=caption_evidence(image,at,revised_captions[1],true);
            return second.predicate==first_caption.predicate &&
                second.localizer==first_caption.localizer && second.slot==first_caption.slot &&
                second.fallback_predicate==first_caption.fallback_predicate;
        } catch (const std::runtime_error&) { return false; }
    });
    const auto joystick = locate(image,rules[10]); (void)field(image,joystick + 8);
    const std::vector<uint8_t> zero_result{0x31,0xc0,0x90,0x90,0x90};
    const std::vector<uint8_t> zero_argument{0x45,0x31,0xc0};
    add(revised_rules[0],init,25,zero_result);
    add(revised_rules[1],silent,4,zero_argument);
    plan.push_back(refresh_evidence.site);
    plan.push_back(leaf);
    add(revised_rules[4],input_init,17,zero_result);
    add(revised_rules[5],setter,4,zero_argument);
    add(revised_rules[6],transition,20,std::vector<uint8_t>(6,0x90),Hook::mode_compare);
    add(revised_rules[7],coordinator,85,{0x31,0xdb,0x31,0xff,0x90});
    add(rules[8],dpi,19,{0x90,0x90});
    add(revised_captions[0],caption,0,{0xb8,1,0,0,0});
    add(rules[10],joystick,8,std::vector<uint8_t>(8,0x90),Hook::joystick);
    add(revised_captions[1],caption2,0,{0xb8,1,0,0,0});
    validate_sites(plan);
    return plan;
}

inline Plan resolve(const discovery::Image& image) {
    const auto old = image.find(rules[0].pattern(),4096,8);
    const auto revised = image.find(revised_rules[0].pattern(),4096,8);
    check(old.empty() || revised.empty(), "conflicting UI instruction families");
    return revised.empty() ? resolve_legacy(image) : resolve_revised(image);
}

template<class Memory>
void validate_plan(Memory& memory, std::span<const Site> plan) {
    validate_sites(plan);
    for (const auto& site : plan) {
        const auto actual = memory.read(site.rva, site.expected.size());
        check(std::equal(actual.begin(), actual.end(), site.expected.begin(), site.expected.end()),
              "loaded instruction mismatch at " + site.name);
    }
}
template<class Memory>
void apply_plan(Memory& memory, std::span<const Site> plan) {
    validate_plan(memory, plan);
    for (const auto& site : plan)
        check(site.hook == Hook::none || site.replacement.front() == 0xe8, "joystick hook is not prepared");
    for (const auto& site : plan) {
        memory.write_code(site.rva + site.offset, site.replacement);
        const auto actual = memory.read(site.rva + site.offset, site.replacement.size());
        check(std::equal(actual.begin(), actual.end(), site.replacement.begin(), site.replacement.end()),
              "patch verification failed at " + site.name);
    }
}
}
