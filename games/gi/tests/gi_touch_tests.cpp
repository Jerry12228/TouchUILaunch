#include "gi_touch.hpp"
#include "gi_pattern_fixture.hpp"
#include "gi_revised_fixture.hpp"
#include "gi_captured_fixture.hpp"
#include <map>
#include <cmath>
#include <fstream>
#include <iterator>

using namespace touchui::gi;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
template<class F> void rejects(F&& function, const char* message) {
    bool rejected = false;
    try { function(); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, message);
}

// A different PE layout and field layout from the game, without client code
// execution. Relative instruction operands point to independently seeded sections.
struct ImageFixture {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x9000, 0xcc);
    std::vector<uint32_t> locations;
    template<class T> void put(size_t at, T value) { std::memcpy(bytes.data()+at, &value, sizeof(value)); }
    explicit ImageFixture(uint32_t slide = 0, uint32_t field_shift = 0, bool alternate_order = false) {
        std::fill(bytes.begin(), bytes.begin()+0x1000, uint8_t{0});
        put<uint16_t>(0,0x5a4d); put<uint32_t>(0x3c,0x80); put<uint32_t>(0x80,0x4550);
        put<uint16_t>(0x84,0x8664); put<uint16_t>(0x86,2); put<uint16_t>(0x94,0xf0);
        put<uint16_t>(0x98,0x20b); put<uint32_t>(0x98+56,0x9000); put<uint32_t>(0x98+60,0x1000);
        auto section = [&](size_t at,uint32_t rva,uint32_t size,uint32_t flags) {
            put<uint32_t>(at+8,size); put<uint32_t>(at+12,rva); put<uint32_t>(at+16,size);
            put<uint32_t>(at+20,rva); put<uint32_t>(at+36,flags);
        };
        section(0x188,0x1000,0x6000,0x60000020); section(0x1b0,0x7000,0x2000,0xc0000040);
        bytes[0x1100]=0xc3;
        for (size_t index=0; index<gi_fixture::windows.size(); ++index) {
            const auto at=index==14 ? (alternate_order?0x5200u:0x1b00u)+slide :
                alternate_order && index<4 ? std::array<uint32_t,4>{0x5400,0x5000,0x5800,0x5600}[index]+slide :
                index==13 ? locations[12]+static_cast<uint32_t>(gi_fixture::windows[12].size()) :
                static_cast<uint32_t>(0x1400+index*0x200+slide);
            locations.push_back(at);
            auto window=gi_fixture::windows[index];
            for (size_t offset=0; offset<window.size();) {
                std::array<uint8_t,32> padded{};
                std::copy_n(window.data()+offset,std::min<size_t>(15,window.size()-offset),padded.data());
                discovery::x64::Ins ins;ins.at=at+offset;hde64_disasm(padded.data(),&ins.h);
                require(ins.h.len && ins.h.len<=window.size()-offset,"fixture decode failed");
                if (ins.base()==discovery::x64::rip) {
                    const auto delta=static_cast<int32_t>(0x7200-ins.next());
                    std::memcpy(window.data()+offset+ins.h.len-ins.immediate_size()-4,&delta,4);
                } else if (field_shift && (index<8 || index==14) && ins.base()>=0 && ins.base()!=4 && ins.displacement_size()==4) {
                    const auto displacement=ins.disp();
                    if (displacement==864 || displacement==372 || displacement==832) {
                        const auto changed=displacement+field_shift;
                        std::memcpy(window.data()+offset+ins.h.len-ins.immediate_size()-4,&changed,4);
                    }
                } else if (field_shift && index>=10 && index<14 && ins.base()>=0 && ins.base()!=4 && ins.displacement_size()) {
                    // A second gesture/joystick object layout, independent of
                    // the UI/input fields and of the production generator.
                    const auto changed=ins.disp()+4;
                    if (ins.displacement_size()==1) window[offset+ins.h.len-ins.immediate_size()-1]=static_cast<uint8_t>(changed);
                    else std::memcpy(window.data()+offset+ins.h.len-ins.immediate_size()-4,&changed,4);
                }
                if (ins.call() || ins.jump() || ins.conditional()) {
                    const auto target = (index==0 && offset==43) || (index==2 && offset==88) ? (alternate_order?0x5200:0x1b00)+slide : 0x1100;
                    const auto delta=static_cast<int32_t>(target-ins.next());
                    // Preserve local short-branch topology; relocate external calls.
                    if (ins.immediate_size()==4) std::memcpy(window.data()+offset+ins.h.len-4,&delta,4);
                }
                offset+=ins.h.len;
            }
            std::copy(window.begin(),window.end(),bytes.begin()+at);
        }
    }
    discovery::Image image() const { return discovery::Image(bytes); }
};

struct MemoryFixture {
    std::map<uint32_t,uint8_t> bytes;
    size_t writes{};
    int fail_write{-1};
    bool corrupt_write{};
    explicit MemoryFixture(const Plan& plan) {
        for (const auto& site:plan) for (size_t i=0;i<site.expected.size();++i)
            bytes[site.rva+static_cast<uint32_t>(i)]=site.expected[i];
    }
    std::vector<uint8_t> read(uint32_t rva,size_t size) {
        std::vector<uint8_t> out;
        for (size_t i=0;i<size;++i) out.push_back(bytes.at(rva+static_cast<uint32_t>(i)));
        return out;
    }
    void write_code(uint32_t rva,std::span<const uint8_t> value) {
        if (static_cast<int>(writes++)==fail_write) throw std::runtime_error("simulated write failure");
        for (size_t i=0;i<value.size();++i) bytes.at(rva+static_cast<uint32_t>(i))=value[i];
        if (corrupt_write) bytes.at(rva)^=1;
    }
};

void pad_site(ImageFixture& fixture,const Site& site,uint32_t offset,uint32_t count) {
    const auto start=site.rva;
    const auto finish=start+static_cast<uint32_t>(site.expected.size());
    const auto insertion=start+offset;
    const auto image=fixture.image();
    const auto mapped=[&](uintptr_t address) {
        return address>=insertion && address<finish?address+count:address;
    };
    auto bytes=site.expected;
    bytes.insert(bytes.begin()+offset,count,0x90);
    bool boundary=false;
    for(auto pc=uintptr_t{start};pc<finish;) {
        const auto ins=discovery::x64::decode(image,pc);
        if(pc==insertion) boundary=true;
        const auto next=mapped(ins.at)+ins.h.len;
        if(ins.call() || ins.jump() || ins.conditional()) {
            const auto delta=static_cast<int64_t>(mapped(ins.relative(image)))-static_cast<int64_t>(next);
            const auto where=next-start-ins.immediate_size();
            if(ins.immediate_size()==1) {
                require(delta>=-128 && delta<=127,"padding exceeds fixture short branch");
                bytes[where]=static_cast<uint8_t>(delta);
            } else {
                const auto value=static_cast<int32_t>(delta);
                std::memcpy(bytes.data()+where,&value,4);
            }
        }
        if(ins.base()==discovery::x64::rip) {
            const auto value=static_cast<int32_t>(ins.storage(image)-next);
            std::memcpy(bytes.data()+next-start-ins.immediate_size()-4,&value,4);
        }
        pc=ins.next();
    }
    require(boundary,"padding is not at instruction boundary");
    std::copy(bytes.begin(),bytes.end(),fixture.bytes.begin()+start);
}

void require_loaded_plan(const ImageFixture& fixture,const Plan& plan) {
    discovery::Image loaded(std::span(fixture.bytes.data(),0x1000),[&](uintptr_t rva,std::span<uint8_t> out) {
        require(rva+out.size()<=fixture.bytes.size(),"transformed fixture snapshot outside image");
        std::copy_n(fixture.bytes.data()+rva,out.size(),out.data());
    });
    const auto actual=resolve(loaded);
    require(actual.size()==plan.size(),"transformed loaded plan count differs");
    for(size_t i=0;i<plan.size();++i)
        require(actual[i].rva==plan[i].rva && actual[i].offset==plan[i].offset &&
                actual[i].expected==plan[i].expected && actual[i].replacement==plan[i].replacement &&
                actual[i].hook==plan[i].hook,"transformed loaded plan differs");
}

// Construct the observed fallback relationships independently of discovery.
void seed_caption_fallback(ImageFixture& f,uint32_t window,bool secondary,uint32_t start,
                           uint32_t padding=0) {
    auto pc=start;
    const auto emit=[&](std::initializer_list<uint8_t> data) {
        std::copy(data.begin(),data.end(),f.bytes.begin()+pc);
        pc+=static_cast<uint32_t>(data.size());
    };
    const auto relative=[&](std::initializer_list<uint8_t> op,uint32_t target) {
        emit(op);f.put<int32_t>(pc,static_cast<int32_t>(target-pc-4));pc+=4;
    };
    const auto literal=window+(secondary?13u:9u);
    if(secondary) f.put<int32_t>(window+9,static_cast<int32_t>(start-window-13));
    else {
        require(start-window-9<128,"primary fixture branch out of range");
        f.bytes[window+8]=static_cast<uint8_t>(start-window-9);
    }
    relative({0x48,0x8b,0x0d},0x7208);
    emit({0x80,0xb9,0xc7,0,0,0,0});
    relative({0x0f,0x84},0x1100);
    relative({0xe8},0x1300);
    emit({0x84,0xc0});
    relative({0x0f,0x85},literal);
    emit({0x48,0x89,0xf1});
    relative({0xe8},0x1400);
    emit({0x84,0xc0});
    relative({0x0f,0x85},literal);
    for(uint32_t i=0;i<padding;++i) emit({0x90});
    relative({0x48,0x8d,0x05},0x7200);
    relative({0xe9},window+(secondary?20u:16u));
}

struct RevisedFixture : ImageFixture {
    explicit RevisedFixture(uint32_t slide=0,uint32_t shift=0,bool captured=false) {
        std::fill(bytes.begin()+0x1000,bytes.begin()+0x7000,uint8_t{0xcc});
        bytes[0x1100]=bytes[0x1200]=0xc3;
        locations={0x2400,0x2c00,0x2800,0x1c00,0x3400,0x3800,0x3c00,
                   0x4000,0x4800,0x4c00,0x5000,0x5400,0x2000,0x1800};
        for (auto& at:locations) at+=slide;
        const auto& windows=captured?gi_fixture::captured_windows:gi_fixture::revised_windows;
        for (size_t i=0;i<windows.size();++i) {
            auto window=windows[i];
            for (size_t off=0;off<window.size();) {
                std::array<uint8_t,32> padded{};
                std::copy_n(window.data()+off,std::min<size_t>(15,window.size()-off),padded.data());
                discovery::x64::Ins ins;ins.at=locations[i]+off;hde64_disasm(padded.data(),&ins.h);
                require(ins.h.len && ins.h.len<=window.size()-off,"revised fixture decode failed");
                if (ins.base()==discovery::x64::rip) {
                    const int32_t delta=static_cast<int32_t>(0x7208-ins.next());
                    std::memcpy(window.data()+off+ins.h.len-ins.immediate_size()-4,&delta,4);
                } else if (shift && ins.base()>=0 && ins.base()!=4 && ins.displacement_size()==4 &&
                           ((!captured && (ins.disp()==796 || ins.disp()==824 || ins.disp()==348)) ||
                            (captured && (ins.disp()==840 || ins.disp()==764 || ins.disp()==336)) ||
                            (i==10 && ins.disp()==172))) {
                    const auto value=ins.disp()+shift;
                    std::memcpy(window.data()+off+ins.h.len-ins.immediate_size()-4,&value,4);
                }
                if ((ins.call() || ins.jump() || ins.conditional()) && ins.immediate_size()==4) {
                    const auto target=(i==0 && off==39) || (i==2 && off==(captured?87:83)) ? locations[12] :
                        i==12 && off==37 ? locations[13] : i==11 && off==7 ? locations[11]+(captured?0xdf:0x188) :
                        (i==9 && off==24) || (i==11 && off==32) ? 0x1200u : 0x1100u;
                    const int32_t delta=static_cast<int32_t>(target-ins.next());
                    std::memcpy(window.data()+off+ins.h.len-4,&delta,4);
                }
                off+=ins.h.len;
            }
            std::copy(window.begin(),window.end(),bytes.begin()+locations[i]);
        }
        const auto transfer=[&](uint32_t at,uint32_t target) {
            bytes[at]=0xe9;put<int32_t>(at+1,static_cast<int32_t>(target-at-5));
        };
        const std::array<uint8_t,5> tail{0x48,0x83,0xc4,0x20,0x5e};
        std::copy(tail.begin(),tail.end(),bytes.begin()+locations[4]+116);
        transfer(locations[4]+121,locations[5]);
        // Original zero-platform decision tree, with separately movable blocks.
        const auto decision=[&](uint32_t offset,uint8_t value,uint32_t destination) {
            const auto at=locations[4]+offset;
            bytes[at]=0x83;bytes[at+1]=0xf8;bytes[at+2]=value;
            bytes[at+3]=0x0f;bytes[at+4]=0x85;
            put<int32_t>(at+5,static_cast<int32_t>(locations[4]+destination-at-9));
        };
        decision(31,2,0x90);
        decision(0x90,7,0xa0);
        decision(0xa0,11,0x12d);
        const std::array<uint8_t,5> touch{0x48,0x89,0xf1,0x31,0xd2};
        std::copy(touch.begin(),touch.end(),bytes.begin()+locations[4]+0x12d);
        transfer(locations[4]+0x132,locations[4]+116);
        const std::array<uint8_t,6> ui_args{0x44,0x89,0xe2,0x45,0x31,0xc0};
        std::copy(ui_args.begin(),ui_args.end(),bytes.begin()+locations[7]+0x246);
        transfer(locations[7]+0x24c,locations[2]);bytes[locations[7]+0x24c]=0xe8;
        const std::array<uint8_t,9> input_args{0x4c,0x89,0xf1,0x44,0x89,0xfa,0x41,0xb0,1};
        const auto input_call=locations[7]+(captured?0x2a4:0x2a1);
        std::copy(input_args.begin(),input_args.end(),bytes.begin()+input_call-9);
        transfer(input_call,locations[6]);bytes[input_call]=0xe8;
        seed_caption_fallback(*this,locations[9],false,locations[9]+75);
        seed_caption_fallback(*this,locations[11],true,locations[11]+(captured?0xdf:0x188));

    }
};

void revised_discovery_tests() {
    for (const bool captured:{false,true})
    for (const auto slide:{0u,0x70u}) for (const auto shift:{0u,16u,48u}) {
        RevisedFixture f(slide,shift,captured);
        auto plan=resolve(f.image());
        require(plan.size()==12,"revised UI/input plan is incomplete");
        for (size_t i=0;i<plan.size();++i)
            require(plan[i].rva==f.locations[i],"revised discovery used fixed addresses");
        discovery::Image loaded(std::span(f.bytes).first(0x1000),[&](uintptr_t rva,std::span<uint8_t> out) {
            std::copy_n(f.bytes.data()+rva,out.size(),out.data());
        });
        const auto snapshot=resolve(loaded);
        for (size_t i=0;i<plan.size();++i)
            require(snapshot[i].rva==plan[i].rva && snapshot[i].expected==plan[i].expected,
                    "revised file/loaded plan differs");
        MemoryFixture pending(plan);
        rejects([&]{apply_plan(pending,plan);},"unprepared mode helpers accepted");
        require(pending.writes==0,"wrote before mode helpers were ready");
        for (auto& site:plan) if (site.hook!=Hook::none)
            site.replacement=call_patch(site.rva+site.offset,0x6800,site.replacement.size());
        MemoryFixture memory(plan);apply_plan(memory,plan);
        require(memory.writes==12,"revised plan did not apply every site");
        for (size_t i=0;i<plan.size();++i) {
            auto missing=f;missing.bytes[missing.locations[i]]=0xcc;
            rejects([&]{resolve(missing.image());},"incomplete revised family accepted");
            auto duplicate=f;
            std::copy(plan[i].expected.begin(),plan[i].expected.end(),duplicate.bytes.begin()+0x6000);
            if (i!=2 && i!=3 && i!=9 && i!=11)
                rejects([&]{resolve(duplicate.image());},"ambiguous revised site accepted");
            else require(resolve(duplicate.image())[i].rva==f.locations[i],"unconnected revised candidate selected");
        }
        for(const uint32_t offset:captured?std::array<uint32_t,10>{20,23,26,29,36,42,49,55,62,65}:
                                                std::array<uint32_t,10>{20,27,33,39,41,45,49,55,58,61}) {
            auto broken=f;broken.bytes[f.locations[2]+offset]^=1;
            rejects([&]{resolve(broken.image());},"unsupported refresh argument or branch semantics accepted");
        }
        for(const uint32_t offset:captured?std::array<uint32_t,3>{20,42,70}:
                                               std::array<uint32_t,3>{20,33,66}) {
            auto padded=f;
            pad_site(padded,plan[2],offset,7);
            const auto moved_plan=resolve(padded.image());
            require(moved_plan[2].expected.size()==plan[2].expected.size()+7,"refresh tail stayed at fixed offset");
            require(moved_plan[2].offset==plan[2].offset+(offset<=plan[2].offset?7:0),
                    "refresh patch offset was not decoded");
            require_loaded_plan(padded,moved_plan);
        }
        for(const uint8_t padding:{uint8_t{0x90},uint8_t{0xcc}}) {
            auto changed=f;changed.bytes[f.locations[3]+7]=padding;
            const auto compact=resolve(changed.image());
            require(compact[3].expected.size()==8,"UI leaf requires a fixed padding encoding");
            require_loaded_plan(changed,compact);
        }
        // The UI leaf precedes the layout calculator in this compiler shape.
        // The connected canvas selector establishes its lower bound.
        auto duplicate=f;
        std::copy(plan[3].expected.begin(),plan[3].expected.end(),duplicate.bytes.begin()+0x1e00+slide);
        rejects([&]{resolve(duplicate.image());},"ambiguous revised component leaf accepted");
        auto unrelated=f;
        std::copy(plan[3].expected.begin(),plan[3].expected.end(),unrelated.bytes.begin()+0x6000);
        require(resolve(unrelated.image())[3].rva==f.locations[3],"unrelated revised leaf selected");
        auto mixed=f;
        std::copy(gi_fixture::windows[0].begin(),gi_fixture::windows[0].end(),mixed.bytes.begin()+0x6000);
        rejects([&]{resolve(mixed.image());},"conflicting compiler families accepted");
        for (const size_t i:{size_t{12},size_t{13}}) {
            auto disconnected=f;disconnected.bytes[disconnected.locations[i]]=0xcc;
            rejects([&]{resolve(disconnected.image());},"missing layout/canvas evidence accepted");
        }
        for (const size_t i:{size_t{9},size_t{11}}) {
            auto captions=f;const uint32_t at=0x6000;
            std::copy(plan[i].expected.begin(),plan[i].expected.end(),captions.bytes.begin()+at);
            const uint32_t lea=i==9?9:13,localizer=i==9?24:32;
            captions.put<int32_t>(at+1,static_cast<int32_t>(0x1100-at-5));
            captions.put<int32_t>(at+lea+3,static_cast<int32_t>(0x7208-at-lea-7));
            captions.put<int32_t>(at+localizer+1,static_cast<int32_t>(0x1200-at-localizer-5));
            seed_caption_fallback(captions,at,i==11,at+(i==11?(captured?0xdf:0x188):75));
            rejects([&]{resolve(captions.image());},"ambiguous connected caption accepted");
        }
        for (const auto [site,offset]:{std::pair{2u,captured?45u:35u},std::pair{2u,captured?58u:51u},std::pair{5u,22u},
                                      std::pair{12u,19u},std::pair{7u,0x24du},std::pair{7u,captured?0x2a5u:0x2a2u},
                                      std::pair{9u,8u},std::pair{11u,9u},std::pair{11u,1u},
                                      std::pair{11u,33u},std::pair{11u,captured?0x113u:0x1bcu},
                                      std::pair{11u,captured?0x118u:0x1c1u}}) {
            auto changed=f;changed.bytes[changed.locations[site]+offset]^=1;
            rejects([&]{resolve(changed.image());},"broken revised relationship accepted");
        }
        for (const auto delta:{16u,32u}) {
            auto shifted=f;
            for (const auto pair:{std::pair{0x246u,11u},
                                  std::pair{captured?0x29bu:0x298u,14u}}) {
                const auto from=f.locations[7]+pair.first;
                const auto to=from+delta;
                std::fill_n(shifted.bytes.begin()+from,pair.second,uint8_t{0xcc});
                std::copy_n(f.bytes.begin()+from,pair.second,shifted.bytes.begin()+to);
                const auto call=to+pair.second-5;
                const auto goal=pair.first==0x246?f.locations[2]:f.locations[6];
                shifted.put<int32_t>(call+1,static_cast<int32_t>(goal-call-5));
            }
            require(resolve(shifted.image())[7].rva==f.locations[7],"coordinator call distance fixed");
            const auto duplicate_call=f.locations[7]+0x350;
            std::copy_n(shifted.bytes.begin()+f.locations[7]+0x246+delta,11,shifted.bytes.begin()+duplicate_call);
            shifted.put<int32_t>(duplicate_call+7,static_cast<int32_t>(f.locations[2]-duplicate_call-11));
            rejects([&]{resolve(shifted.image());},"duplicate connected UI call accepted");
        }
        {
            auto moved_zero=f;
            const auto from=f.locations[4]+0x12d;
            const auto to=f.locations[4]+0x140;
            std::fill_n(moved_zero.bytes.begin()+from,10,uint8_t{0xcc});
            std::copy_n(f.bytes.begin()+from,10,moved_zero.bytes.begin()+to);
            moved_zero.put<int32_t>(to+6,static_cast<int32_t>(f.locations[4]+116-to-10));
            moved_zero.put<int32_t>(f.locations[4]+0xa5,static_cast<int32_t>(to-f.locations[4]-0xa9));
            require(resolve(moved_zero.image())[4].rva==f.locations[4],"zero input block position fixed");
            moved_zero.bytes[f.locations[4]+0xa5]^=1;
            rejects([&]{resolve(moved_zero.image());},"zero platform redirected inside instruction accepted");
        }
        for(const auto role:{9u,11u}) {
            const auto start=f.locations[role]+(role==9?75u:(captured?0xdfu:0x188u));
            for(const auto delta:{21u,29u,42u,53u,57u}) {
                auto broken=f;broken.bytes[start+delta]^=1;
                rejects([&]{resolve(broken.image());},"broken caption fallback relationship accepted");
            }
        }
        for(const auto padding:{0u,7u,25u}) {
            auto moved=f;
            seed_caption_fallback(moved,moved.locations[9],false,moved.locations[9]+91,padding);
            seed_caption_fallback(moved,moved.locations[11],true,moved.locations[11]+0x230,padding);
            const auto moved_plan=resolve(moved.image());
            require_loaded_plan(moved,moved_plan);
            require(moved_plan[9].rva==f.locations[9] && moved_plan[11].rva==f.locations[11],
                    "caption fallback retained a fixed distance");
            const auto keyboard=moved.locations[11]+0x230+0x31+padding;
            moved.bytes[keyboard+8]^=1;
            rejects([&]{resolve(moved.image());},"secondary caption fallback failed to rejoin its literal load");
        }
        auto ambiguous=f;
        const RevisedFixture other(slide,shift,!captured);
        const auto other_site=resolve(other.image())[2];
        auto window=other_site.expected;
        for (size_t off=0;off<window.size();) {
            std::array<uint8_t,32> padded{};
            std::copy_n(window.data()+off,std::min<size_t>(15,window.size()-off),padded.data());
            discovery::x64::Ins ins;ins.at=0x6000+off;hde64_disasm(padded.data(),&ins.h);
            if (ins.base()==discovery::x64::rip) {
                const int32_t delta=static_cast<int32_t>(0x7208-ins.next());
                std::memcpy(window.data()+off+ins.h.len-ins.immediate_size()-4,&delta,4);
            }
            if ((ins.call() || ins.jump() || ins.conditional()) && ins.immediate_size()==4) {
                const int32_t delta=static_cast<int32_t>(0x1100-ins.next());
                std::memcpy(window.data()+off+ins.h.len-4,&delta,4);
            }
            off+=ins.h.len;
        }
        const auto ui_mode=field(f.image(),f.locations[0]+30);
        for (const size_t offset:captured?std::array<size_t,2>{35,51}:std::array<size_t,2>{45,58})
            std::memcpy(window.data()+offset,&ui_mode,4);
        const uint32_t layout_call=captured?83u:87u;
        const int32_t layout_delta=static_cast<int32_t>(f.locations[12]-0x6000-layout_call-5);
        std::memcpy(window.data()+layout_call+1,&layout_delta,4);
        const auto result_field=field(f.image(),f.locations[0]+44);
        std::memcpy(window.data()+layout_call+7,&result_field,4);
        std::copy(window.begin(),window.end(),ambiguous.bytes.begin()+0x6000);
        rejects([&]{resolve(ambiguous.image());},"two validated refreshing setter shapes were accepted");
    }
}

void discovery_tests() {
    for (auto slide:{0u,0x70u,0x120u}) for (auto shift:{0u,16u,48u}) for (auto alternate:{false,true}) {
        ImageFixture fixture(slide,shift,alternate);
        auto plan=resolve(fixture.image());
        require(plan.size()==11,"unexpected UI/joystick patch count");
        for (size_t i=0;i<plan.size();++i) require(plan[i].rva==fixture.locations[i],"discovery used a fixed RVA");
        uint32_t stored{};std::memcpy(&stored,plan[3].replacement.data()+2,4);
        require(stored==864+shift,"leaf setter used a fixed field offset");
        uint32_t width_field{};std::memcpy(&width_field,plan[10].expected.data()+12,4);
        require(width_field==172u+(shift?4u:0u),"joystick field did not move");
        // Simulate the loaded PE at a different base. The image reader receives
        // RVAs and must derive exactly the same plan from its captured code.
        discovery::Image loaded(std::span(fixture.bytes).first(0x1000),[&](uintptr_t rva,std::span<uint8_t> out) {
            require(rva+out.size()<=fixture.bytes.size(),"snapshot escaped fixture");
            std::copy_n(fixture.bytes.data()+rva,out.size(),out.data());
        });
        const auto from_memory=resolve(loaded);
        for (size_t i=0;i<plan.size();++i)
            require(from_memory[i].rva==plan[i].rva && from_memory[i].expected==plan[i].expected,
                    "file/loaded discovery disagreed");
        for (auto& site:plan) if (site.hook!=Hook::none)
            site.replacement=call_patch(site.rva+site.offset,0x6800,site.replacement.size());
        for(const uint8_t padding:{uint8_t{0x90},uint8_t{0xcc}}) {
            auto changed=fixture;changed.bytes[fixture.locations[3]+7]=padding;
            const auto compact=resolve(changed.image());
            require(compact[3].expected.size()==8,"legacy UI leaf requires a fixed padding encoding");
            require_loaded_plan(changed,compact);
        }
        for(const uint32_t offset:{21u,43u,71u}) {
            auto padded=fixture;
            pad_site(padded,plan[2],offset,5);
            const auto moved_plan=resolve(padded.image());
            require(moved_plan[2].offset==plan[2].offset+(offset<=plan[2].offset?5:0),
                    "legacy refresh patch offset was not decoded");
            require_loaded_plan(padded,moved_plan);
        }
        MemoryFixture memory(plan);apply_plan(memory,plan);
        require(memory.writes==11,"not all discovered sites applied");
        for (const auto& site:plan) {
            MemoryFixture conflict(plan);conflict.bytes.at(site.rva+static_cast<uint32_t>(site.expected.size()-1))^=1;
            rejects([&]{apply_plan(conflict,plan);},"conflicting instructions accepted");
            require(conflict.writes==0,"wrote before validating entire plan");
        }
        MemoryFixture fail(plan);fail.fail_write=1;
        rejects([&]{apply_plan(fail,plan);},"write failure ignored");require(fail.writes==2,"continued writing after failure");
        MemoryFixture corrupt(plan);corrupt.corrupt_write=true;
        rejects([&]{apply_plan(corrupt,plan);},"readback failure ignored");
    }
    ImageFixture fixture;
    auto plan=resolve(fixture.image());
    MemoryFixture unprepared(plan);
    rejects([&]{apply_plan(unprepared,plan);},"unprepared hooks accepted");
    require(unprepared.writes==0,"wrote before validating helper readiness");
    for (size_t i=0;i<plan.size();++i) {
        auto missing=fixture;missing.bytes[missing.locations[i]]=0xcc;
        rejects([&]{resolve(missing.image());},"missing signature accepted");
        auto duplicate=fixture;
        std::copy(plan[i].expected.begin(),plan[i].expected.end(),duplicate.bytes.begin()+0x6400);
        // A same-field leaf outside the connected UI component belongs to
        // another type. It must not prevent discovery or be patched (7.2).
        if (i==3) {
            const auto filtered=resolve(duplicate.image());
            require(filtered[3].rva==fixture.locations[3],"unrelated same-field leaf selected");
            std::copy(plan[i].expected.begin(),plan[i].expected.end(),duplicate.bytes.begin()+0x1900);
            rejects([&]{resolve(duplicate.image());},"ambiguous UI-component leaf accepted");
        }
    }
    // Gesture producers are not part of discovery or patching anymore.
    auto without_gestures=fixture;
    for (size_t i=11;i<14;++i)
        std::fill_n(without_gestures.bytes.begin()+without_gestures.locations[i],gi_fixture::windows[i].size(),uint8_t{0xcc});
    const auto without_plan=resolve(without_gestures.image());
    require(without_plan.size()==plan.size(),"removed gesture signatures still required");
    for (size_t i=0;i<plan.size();++i)
        require(without_plan[i].rva==plan[i].rva,"gesture producers affected UI/joystick discovery");
    // No fallback to a globally unique leaf if the component relationship is lost.
    auto outside=fixture;
    std::copy(plan[3].expected.begin(),plan[3].expected.end(),outside.bytes.begin()+0x6400);
    outside.bytes[outside.locations[3]]=0xcc;
    rejects([&]{resolve(outside.image());},"out-of-component unique leaf accepted");
    auto helper_conflict=fixture;
    helper_conflict.put<int32_t>(helper_conflict.locations[2]+89,
        static_cast<int32_t>(0x1100-helper_conflict.locations[2]-93));
    rejects([&]{resolve(helper_conflict.image());},"different layout calculators accepted");
    auto layout_mode_conflict=fixture;
    layout_mode_conflict.put<uint32_t>(layout_mode_conflict.locations[14]+23,868);
    rejects([&]{resolve(layout_mode_conflict.image());},"layout calculator with different UI field accepted");
    auto layout_field_conflict=fixture;
    layout_field_conflict.put<uint32_t>(layout_field_conflict.locations[2]+95,836);
    rejects([&]{resolve(layout_field_conflict.image());},"different layout result fields accepted");
    auto disagreement=fixture;
    disagreement.put<uint32_t>(disagreement.locations[2]+46,868);
    rejects([&]{resolve(disagreement.image());},"disagreeing UI fields accepted");
    auto escaped=fixture;escaped.put<int32_t>(escaped.locations[0]+29,INT32_MAX);
    rejects([&]{resolve(escaped.image());},"out-of-image call accepted");
    auto wrong_dpi=fixture;wrong_dpi.put<uint32_t>(wrong_dpi.locations[8]+47,0x43f00000);
    rejects([&]{resolve(wrong_dpi.image());},"unknown DPI constant accepted");
    for (const auto [site, offset] : {std::pair{8u,20u},std::pair{9u,9u},std::pair{9u,44u},std::pair{9u,12u}}) {
        auto branch=fixture;branch.bytes[branch.locations[site]+offset]^=1;
        rejects([&]{resolve(branch.image());},"changed branch semantics accepted");
    }
    auto overlap=plan;overlap[1].rva=overlap[0].rva;
    rejects([&]{validate_sites(overlap);},"overlapping sites accepted");
    auto bad=plan;bad[0].offset=UINT32_MAX;
    rejects([&]{validate_sites(bad);},"invalid patch range accepted");
    rejects([]{call_patch(0x1000,0x100000000,8);},"out-of-range CALL accepted");
}

struct Allocation {
    HANDLE process;
    uint8_t* data;
    explicit Allocation(HANDLE value,size_t size=4096):process(value),data(static_cast<uint8_t*>(
        VirtualAllocEx(value,nullptr,size,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE))) {
        require(data!=nullptr,"fixture allocation failed");
    }
    ~Allocation(){if(data)VirtualFreeEx(process,data,0,MEM_RELEASE);}
};

void revised_execution_tests() {
    const auto discovered=resolve(RevisedFixture{}.image());
    Allocation allocation(GetCurrentProcess(),8192);
    const auto base=reinterpret_cast<uintptr_t>(allocation.data);
    Plan comparisons{discovered[2],discovered[6]};
    for (size_t i=0;i<comparisons.size();++i) {
        comparisons[i].rva=static_cast<uint32_t>(0x100+i*0x200);
        std::copy(comparisons[i].expected.begin(),comparisons[i].expected.end(),allocation.data+comparisons[i].rva);
    }
    DWORD previous{};
    require(VirtualProtect(allocation.data,4096,PAGE_EXECUTE_READ,&previous)!=0,"revised code protection failed");
    RemoteCode memory(GetCurrentProcess(),base,4096);
    const auto write=[&](uint32_t at,std::initializer_list<uint8_t> code) {
        memory.write_code(at,{code.begin(),code.size()});
    };
    auto helpers=std::make_unique<JoystickCode>(GetCurrentProcess(),base);
    helpers->prepare(comparisons,base);apply_plan(memory,comparisons);
    const std::array<uint8_t,4> enter{0x48,0x83,0xec,0x28};
    const std::array<uint8_t,14> leave{0x9c,0x58, // pushfq; pop rax
        0x41,0x89,0x11,0x45,0x89,0x41,0x04, // save EDX and notification R8D
        0x48,0x83,0xc4,0x28,0xc3};
    using Compare=uint64_t(*)(void*,int,int,int*);
    uintptr_t first_helper{};
    for (const auto& site:comparisons) {
        const auto at=site.rva+site.offset;
        memory.write_code(at-4,enter);memory.write_code(at+6,leave);
        memory.write_code(0x700,enter);
        memory.write_code(0x704,std::span(site.expected).subspan(site.offset,6));
        memory.write_code(0x70a,leave);
        uint32_t field_offset{};std::memcpy(&field_offset,site.expected.data()+site.offset+2,4);
        auto actual=reinterpret_cast<Compare>(allocation.data+at-4);
        auto original=reinterpret_cast<Compare>(allocation.data+0x700);
        for (int current:{0,1,2,3,-1,INT_MIN,INT_MAX}) for (int requested:{0,1,2,3,-1,INT_MIN,INT_MAX})
            for (int notify:{0,1,0x55}) {
                std::array<uint8_t,1024> object;object.fill(0x7e);
                std::memcpy(object.data()+field_offset,&current,4);const auto before=object;
                int got[2]{-1,-1},baseline[2]{-1,-1};
                const auto expected_flags=original(object.data(),0,notify,baseline);
                const auto flags=actual(object.data(),requested,notify,got);
                require(((flags^expected_flags)&0x8d5)==0,"mode helper changed CMP flags/equality semantics");
                require(got[0]==0 && got[1]==notify && object==before,"mode helper corrupted state/notification");
            }
        int32_t delta{};std::memcpy(&delta,site.replacement.data()+1,4);
        const auto target=base+at+5+delta;
        MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(target),&info,sizeof(info));
        require(info.Protect==PAGE_EXECUTE_READ,"mode helper is not RX");first_helper=target;
    }
    // Execute the revised coordinator's two substitutions with ABI-safe saves.
    write(0x800,{0x53,0x57});
    memory.write_code(0x802,discovered[7].replacement);
    write(0x807,{0x89,0x19,0x89,0x79,0x04,0x5f,0x5b,0xc3});
    using Coordinate=void(*)(int*,int,int);
    for (int ui:{0,1,2}) for (int input:{0,1,2,3}) {
        int result[]{-1,-1,0x12345678};
        reinterpret_cast<Coordinate>(allocation.data+0x800)(result,ui,input);
        require(result[0]==0 && result[1]==0 && result[2]==0x12345678,"revised coordinator modes disagree");
    }
    // Keep both real label branches and their literal loads. Only engine/localizer
    // calls and the unrelated receiver continuation are replaced by owned stubs.
    constexpr uint64_t literal=0x2222;
    std::memcpy(allocation.data+4096,&literal,8);
    for (size_t i=0;i<2;++i) {
        const auto& site=discovered[i?11:9];const uint32_t at=i?0xc00:0x900;
        memory.write_code(at,site.expected);
        const uint32_t lea=i?13:9;
        const int32_t displacement=static_cast<int32_t>(4096-at-lea-7);
        memory.write_code(at+lea+3,{reinterpret_cast<const uint8_t*>(&displacement),4});
        if (i) {
            write(at+23,{0x48,0x89,0xc8,0xc3});
            write(at+0x188,{0xb8,0x11,0x11,0,0,0xc3});
        } else {
            write(at-1,{0x57});
            write(at+19,{0x48,0x89,0xf8,0x5f,0xc3});
            write(at+75,{0xb8,0x11,0x11,0,0,0x5f,0xc3});
        }
        using Caption=uint64_t(*)();
        auto evaluate=reinterpret_cast<Caption>(allocation.data+at-(i?0:1));
        write(at,{0xb8,0,0,0,0});
        require(evaluate()==0x1111,"revised keyboard caption fixture is invalid");
        memory.write_code(at,site.replacement);
        require(evaluate()==literal,"revised caption missed touchscreen literal");
    }
    helpers.reset();
    MEMORY_BASIC_INFORMATION info{};VirtualQuery(reinterpret_cast<void*>(first_helper),&info,sizeof(info));
    require(info.State==MEM_FREE,"revised helper allocation leaked");
}

void captured_refresh_execution_tests() {
    // Execute the captured setter prologue and CMP using an owned continuation.
    // The only replaced engine operations are its guard and post-CMP calls.
    const auto discovered=resolve(RevisedFixture{0,0,true}.image());
    const auto& site=discovered[2];
    require(site.offset==23 && site.hook==Hook::none,"captured UI mode used a comparison helper");
    Allocation allocation(GetCurrentProcess());
    const auto base=reinterpret_cast<uintptr_t>(allocation.data);
    for (const uint32_t start:{0u,0x200u})
        std::copy(site.expected.begin(),site.expected.end(),allocation.data+start);
    DWORD previous{};
    require(VirtualProtect(allocation.data,4096,PAGE_EXECUTE_READ,&previous)!=0,"captured fixture protection failed");
    RemoteCode memory(GetCurrentProcess(),base,4096);
    for (const uint32_t start:{0u,0x200u}) {
        memory.write_code(start+29,std::vector<uint8_t>(13,0x90)); // no engine guard
        const std::array<uint8_t,20> leave{0x9c,0x58, // flags -> RAX
            0x45,0x89,0x01,0x41,0x89,0x59,0x04, // R8D and saved notification EBX -> R9
            0x48,0x83,0xc4,0x50,0x5b,0x5e,0x5d,0xc3,0x90,0x90};
        memory.write_code(start+49,leave);
    }
    memory.write_code(site.offset,site.replacement);
    using Setter=uint64_t(*)(void*,int,int,int*);
    const auto actual=reinterpret_cast<Setter>(allocation.data);
    const auto original=reinterpret_cast<Setter>(allocation.data+0x200);
    uint32_t field_offset{};std::memcpy(&field_offset,site.expected.data()+45,4);
    for (int current:{0,1,2,3,-1,INT_MIN,INT_MAX}) for (int requested:{0,1,2,3,-1,INT_MIN,INT_MAX})
        for (int notify:{0,1,0x55}) {
            std::array<uint8_t,1024> object;object.fill(0x7e);
            std::memcpy(object.data()+field_offset,&current,4);const auto before=object;
            int got[]{-1,-1},expected[]{-1,-1};
            const auto reference_flags=original(object.data(),0,notify,expected);
            const auto flags=actual(object.data(),requested,notify,got);
            require(((flags^reference_flags)&0x8d5)==0,"captured UI clamp changed CMP flags/equality");
            require(got[0]==0 && got[1]==notify && object==before,"captured UI clamp corrupted mode, notification or state");
        }
}
auto seed(HANDLE process,Allocation& allocation,bool with_joystick=false,bool revised=false,bool captured=false) {
    auto plan=revised?resolve(RevisedFixture{0,0,captured}.image()):resolve(ImageFixture{}.image());
    if (!with_joystick) plan.resize(10);
    for (size_t i=0;i<plan.size();++i)
        plan[i].expected=revised?(captured?gi_fixture::captured_windows[i]:gi_fixture::revised_windows[i]):gi_fixture::windows[i];
    for(size_t i=0;i<plan.size();++i) {
        plan[i].rva=static_cast<uint32_t>(i*128);
        SIZE_T written{};
        require(WriteProcessMemory(process,allocation.data+plan[i].rva,plan[i].expected.data(),plan[i].expected.size(),&written)&&
                written==plan[i].expected.size(),"fixture seed failed");
    }
    DWORD old{};
    require(VirtualProtectEx(process,allocation.data,4096,PAGE_EXECUTE_READ,&old)!=0,"fixture protection failed");
    return plan;
}
void execution_tests() {
    // seed protects only the first page as RX. The second page stays RW for
    // the DPI instruction fixture's actual store, separate from executable code.
    Allocation allocation(GetCurrentProcess(),8192);
    const auto plan=seed(GetCurrentProcess(),allocation);
    RemoteCode memory(GetCurrentProcess(),reinterpret_cast<uintptr_t>(allocation.data),4096);
    apply_plan(memory,plan);
    MEMORY_BASIC_INFORMATION info{};
    VirtualQuery(allocation.data,&info,sizeof(info));
    require(info.Protect==PAGE_EXECUTE_READ,"code protection not restored");
    // Test the replaced call window with a leaf continuation. Init's original
    // stack prologue/epilogue and existing refresh calls stay byte-identical.
    constexpr uint8_t ret[]{0xc3};
    using Default=int(*)();
    for(size_t index:{size_t{0},size_t{4}}) {
        const auto at=plan[index].rva+plan[index].offset;
        memory.write_code(at+5,ret);
        require(reinterpret_cast<Default>(allocation.data+at)()==0,"initial UI/input branch did not select touch");
    }
    struct Object {std::array<uint8_t,864> prefix;int mode;int guard;};
    Object object{};object.prefix.fill(0x7e);object.mode=2;object.guard=0x12345678;
    using Setter=void(*)(Object*,int);
    reinterpret_cast<Setter>(allocation.data+plan[3].rva)(&object,1);
    require(object.mode==0&&object.guard==0x12345678&&
            std::all_of(object.prefix.begin(),object.prefix.end(),[](auto b){return b==0x7e;}),"leaf setter corrupted object");
    // Execute each argument substitution with an independent continuation that
    // reports r8d; the game's original refresh/dispatch code is not executed.
    for(size_t index:{size_t{1},size_t{2},size_t{5}}) {
        const auto at=plan[index].rva+plan[index].offset;
        constexpr uint8_t continuation[]{0x44,0x89,0xc0,0xc3}; // mov eax,r8d; ret
        memory.write_code(at+3,continuation);
        using Argument=int(*)(void*,int,int);
        for(int mode:{0,1,2,3,-1,INT_MAX})
            require(reinterpret_cast<Argument>(allocation.data+at)(nullptr,mode,0x77)==0,"setter argument not clamped");
    }
    // Input transition stores edi, not r8d. Save its nonvolatile register in
    // our independent leaf harness and verify the notification flag survives.
    {
        const auto at=plan[6].rva+plan[6].offset;
        constexpr uint8_t save[]{0x57}; // push rdi
        constexpr uint8_t continuation[]{
            0x89,0x79,0x00,        // mov [rcx],edi
            0x44,0x89,0x41,0x04,   // mov [rcx+4],r8d
            0x5f,0xc3};            // pop rdi; ret
        memory.write_code(at-1,save);memory.write_code(at+2,continuation);
        using Transition=void(*)(int*,int,int);
        for(int mode:{0,1,2,3,-1,INT_MAX})for(int notify:{0,1}) {
            int result[]{-1,-1,0x12345678};
            reinterpret_cast<Transition>(allocation.data+at-1)(result,mode,notify);
            require(result[0]==0&&result[1]==notify&&result[2]==0x12345678,"input transition mode/flag regression");
        }
    }
    // The coordinator must clamp both UI (ebx) and input (r14d). Otherwise its
    // inlined UI store and notifications would still request keyboard mode.
    {
        const auto at=plan[7].rva+plan[7].offset;
        constexpr uint8_t save[]{0x53,0x41,0x56}; // push rbx; push r14
        constexpr uint8_t continuation[]{
            0x89,0x19,             // mov [rcx],ebx
            0x44,0x89,0x71,0x04,   // mov [rcx+4],r14d
            0x41,0x5e,0x5b,0xc3}; // pop r14; pop rbx; ret
        memory.write_code(at-3,save);memory.write_code(at+5,continuation);
        using Switch=void(*)(int*,int,int);
        for(int layout:{0,1,2})for(int device:{0,1,2,3}) {
            int result[]{-1,-1,0x12345678};
            reinterpret_cast<Switch>(allocation.data+at-3)(result,layout,device);
            require(result[0]==0&&result[1]==0&&result[2]==0x12345678,"UI and input switch became inconsistent");
        }
    }
    // Execute the actual DPI decision/store window, relocating only its data
    // references to owned memory. Class initialization is already complete in
    // this fixture; no engine call or game data is executed. Compare the
    // original positive-host-DPI branch with the patched built-in fallback.
    {
        const auto at=plan[8].rva;
        constexpr uint32_t dpi_at=4096,pointer_at=3088;
        std::array<uint8_t,208> initialized_class{};initialized_class[199]=1;
        const auto class_pointer=reinterpret_cast<uintptr_t>(initialized_class.data());
        auto put=[&](uint32_t where,const auto& value) {
            memory.write_code(where,{reinterpret_cast<const uint8_t*>(&value),sizeof(value)});
        };
        put(pointer_at,class_pointer);
        put(at+9,static_cast<int32_t>(dpi_at-at-13));
        put(at+24,static_cast<int32_t>(pointer_at-at-28));
        put(at+43,static_cast<int32_t>(dpi_at-at-51));
        constexpr uint8_t continuation[]{0xf3,0x0f,0x10,0x05,0,0,0,0,0xc3};
        memory.write_code(at+51,continuation);
        put(at+55,static_cast<int32_t>(dpi_at-at-59));
        using Dpi=float(*)(float);
        auto evaluate=reinterpret_cast<Dpi>(allocation.data+at+5);
        memory.write_code(at+19,std::span(plan[8].expected).subspan(19,2));
        for(float host:{96.0f,144.0f,360.0f,480.0f})
            require(evaluate(host)==host,"original DPI branch fixture is invalid");
        require(evaluate(0.0f)==360.0f,"game DPI fallback is not 360");
        memory.write_code(at+19,plan[8].replacement);
        for(float host:{-1.0f,0.0f,96.0f,144.0f,360.0f,480.0f,
                        std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})
            require(evaluate(host)==360.0f,"touch scale retained invalid or host-specific DPI");
    }
    // Keep the original caption-selection branches and mobile literal load.
    // Replace the Windows/cloud helper path with a keyboard-caption sentinel;
    // the mobile branch must load its own literal, regardless of host platform.
    {
        const auto at=plan[9].rva;
        constexpr uint32_t literal_at=3120;
        constexpr uint64_t touch_literal=42475;
        memory.write_code(literal_at,{reinterpret_cast<const uint8_t*>(&touch_literal),sizeof(touch_literal)});
        const int32_t displacement=static_cast<int32_t>(literal_at-at-102);
        memory.write_code(at+98,{reinterpret_cast<const uint8_t*>(&displacement),sizeof(displacement)});
        constexpr uint8_t save[]{0x56}; // push rsi
        constexpr uint8_t continuation[]{0x48,0x89,0xf0,0x5e,0xc3}; // mov rax,rsi; pop rsi; ret
        constexpr uint8_t desktop[]{0xb8,0xea,0xa5,0x00,0x00,0x5e,0xc3}; // keyboard literal 42474
        memory.write_code(at-1,save);memory.write_code(at+105,continuation);
        memory.write_code(at+62,desktop);
        using Caption=uint64_t(*)();
        auto evaluate=reinterpret_cast<Caption>(allocation.data+at-1);
        constexpr uint8_t windows_platform[]{0xb8,0x02,0x00,0x00,0x00};
        memory.write_code(at,windows_platform);
        require(evaluate()==42474,"original Windows caption fixture is invalid");
        memory.write_code(at,plan[9].replacement);
        require(evaluate()==touch_literal,"settings caption did not take touchscreen branch");
    }
    rejects([&]{memory.read(4095,2);},"out-of-image read accepted");
}
void child_tests() {
    // This EXE is the only process these tests start. A failed initialization
    // must keep the main thread suspended and let Child terminate its own PID.
    for (const int shape:{0,1,2}) {
        HANDLE observe{};
        {
            game::Child child;child.start(module_path(),true,L"--child");
            require(DuplicateHandle(GetCurrentProcess(),child.info.hProcess,GetCurrentProcess(),&observe,
                                    SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,0)!=0,"child observer failed");
            const auto base=child_image_base(child);
            uint16_t magic{};read_process(child.info.hProcess,base,&magic,sizeof(magic));
            require(magic==0x5a4d,"suspended child base was not ASLR-rebased EXE");
            Allocation allocation(child.info.hProcess);
            auto plan=seed(child.info.hProcess,allocation,true,shape!=0,shape==2);
            RemoteCode memory(child.info.hProcess,reinterpret_cast<uintptr_t>(allocation.data),4096);
            JoystickCode helpers(child.info.hProcess,reinterpret_cast<uintptr_t>(allocation.data));
            helpers.prepare(plan,reinterpret_cast<uintptr_t>(allocation.data));
            apply_plan(memory,plan);
            require(WaitForSingleObject(child.info.hProcess,0)==WAIT_TIMEOUT,"child ran before resume");
            // An already modified target is a conflict, not an implicit success.
            rejects([&]{apply_plan(memory,plan);},"duplicate initialization accepted");
        }
        Handle observer(observe);
        require(WaitForSingleObject(observer,5000)==WAIT_OBJECT_0,"failed child leaked");
        DWORD code{};GetExitCodeProcess(observer,&code);require(code==2,"failed child was resumed");
    }
    DWORD code{};
    game::Child success;success.start(module_path(),true,L"--child");
    success.resume();
    require(WaitForSingleObject(success.info.hProcess,5000)==WAIT_OBJECT_0,"owned child failed to resume");
    GetExitCodeProcess(success.info.hProcess,&code);require(code==71,"unexpected child exit");success.release();
}

void joystick_and_unmodified_gesture_tests() {
    Allocation allocation(GetCurrentProcess());
    auto plan=resolve(ImageFixture{}.image());
    for (size_t i=0;i<gi_fixture::windows.size();++i) {
        if (i<plan.size()) {
            plan[i].rva=static_cast<uint32_t>(i*128);
            plan[i].expected=gi_fixture::windows[i];
        }
        std::memcpy(allocation.data+i*128,gi_fixture::windows[i].data(),gi_fixture::windows[i].size());
    }
    DWORD previous{};
    require(VirtualProtect(allocation.data,4096,PAGE_EXECUTE_READ,&previous)!=0,"gesture fixture protection failed");
    const auto base=reinterpret_cast<uintptr_t>(allocation.data);
    RemoteCode memory(GetCurrentProcess(),base,4096);
    auto helpers=std::make_unique<JoystickCode>(GetCurrentProcess(),base);
    helpers->prepare(plan,base);apply_plan(memory,plan);
    for (size_t i=11;i<gi_fixture::windows.size();++i)
        require(memory.read(static_cast<uint32_t>(i*128),gi_fixture::windows[i].size())==gi_fixture::windows[i],
                "gesture producer was modified by the patch plan");
    int32_t relative{};std::memcpy(&relative,plan[10].replacement.data()+1,4);
    const auto helper_target=base+plan[10].rva+plan[10].offset+5+static_cast<intptr_t>(relative);
    MEMORY_BASIC_INFORMATION helper_info{};
    VirtualQuery(reinterpret_cast<void*>(helper_target),&helper_info,sizeof(helper_info));
    require(helper_info.Protect==PAGE_EXECUTE_READ,"helper code is not RX");
    constexpr uint8_t ret[]{0xc3};
    constexpr std::array<uint32_t,4> offsets{8,28,22,19}, lengths{8,8,9,6};
    const auto window_at=[&](size_t index) { return static_cast<uint32_t>(index*128)+offsets[index-10]; };
    for (size_t index=10;index<14;++index) {
        memory.write_code(window_at(index)+lengths[index-10],ret);
    }
    // Independent Win64 harnesses arrange the game's register inputs. Each
    // calls the patched joystick window or an UNMODIFIED gesture copy/store,
    // then restores its caller's registers. No game function is executed.
    auto wrapper=[&](uint32_t at,size_t index,std::initializer_list<uint8_t> before,
                     std::initializer_list<uint8_t> after) {
        std::vector<uint8_t> code(before);
        auto call=call_patch(base+at+code.size(),base+window_at(index),5);
        code.insert(code.end(),call.begin(),call.end());code.insert(code.end(),after);
        memory.write_code(at,code);
        return allocation.data+at;
    };
    using Joystick=void(*)(void*,float);
    auto joystick=reinterpret_cast<Joystick>(wrapper(2048,10,
        {0x56,0x48,0x89,0xce,0x0f,0x28,0xc1}, // save rsi; rsi=rcx; xmm0=xmm1
        {0x5e,0xc3}));
    using Finger=uint64_t(*)(void*,const void*);
    auto finger=reinterpret_cast<Finger>(wrapper(2176,11,
        {0x56,0x48,0x89,0xc8,0x48,0x89,0xd6}, // save rsi; rax=rcx; rsi=rdx
        {0x48,0x89,0xc8,0x5e,0xc3})); // return rcx from original copy
    using Two=uint64_t(*)(void*,uint64_t,const float*);
    auto two=reinterpret_cast<Two>(wrapper(2304,12,
        {0x53,0x41,0x54,0x48,0x83,0xec,0x18,0x0f,0x11,0x3c,0x24, // save rbx/r12/xmm7
         0x48,0x89,0xcb,0x49,0x89,0xd4,0xf3,0x41,0x0f,0x10,0x38}, // rbx=rcx;r12=rdx;xmm7=[r8]
        {0x4c,0x89,0xe0,0x0f,0x10,0x3c,0x24,0x48,0x83,0xc4,0x18,0x41,0x5c,0x5b,0xc3}));
    using Pinch=float(*)(void*,float);
    auto pinch=reinterpret_cast<Pinch>(wrapper(2432,13,
        {0x53,0x48,0x83,0xec,0x10,0x44,0x0f,0x11,0x0c,0x24, // save rbx/xmm9
         0x48,0x89,0xcb,0x44,0x0f,0x28,0xc9}, // rbx=rcx;xmm9=xmm1
        {0x41,0x0f,0x28,0xc1,0x44,0x0f,0x10,0x0c,0x24,0x48,0x83,0xc4,0x10,0x5b,0xc3}));
    using Object=std::array<uint8_t,256>;
    const auto put=[](Object& object,size_t offset,const auto& value) {
        std::memcpy(object.data()+offset,&value,sizeof(value));
    };
    for (float width:{0.5f,4.0f,10.0f}) {
        Object actual;actual.fill(0x7e);auto expected=actual;
        put(expected,172,width);joystick(actual.data(),width);
        require(actual==expected,"joystick baseline width or neighboring fields changed");
    }
    for (const auto delta: {std::array{0.0f,0.0f},std::array{16.0f,-32.0f},std::array{-4.0f,8.0f}}) {
        Object source;source.fill(0x6d);put(source,88,delta);const auto saved=source;
        uint64_t packed{};std::memcpy(&packed,delta.data(),8);
        for (int repeat=0;repeat<4;++repeat) {
            Object actual;actual.fill(0x7e);auto expected=actual;put(expected,88,delta);
            require(finger(actual.data(),source.data())==packed,"finger copy register changed");
            require(actual==expected && source==saved,"finger delta was scaled or absolute state changed");
            actual.fill(0x7e);expected=actual;
            const float time=3.5f;put(expected,88,delta);put(expected,104,time);
            require(two(actual.data(),packed,&time)==packed,"two-finger nonvolatile register changed");
            require(actual==expected,"two-finger delta/time or absolute state changed");
            actual.fill(0x7e);expected=actual;put(expected,116,delta[0]);
            require(pinch(actual.data(),delta[0])==delta[0],"pinch original xmm9 changed");
            require(actual==expected,"pinch sign, delta, distance or absolute state changed");
        }
    }
    MEMORY_BASIC_INFORMATION info{};VirtualQuery(allocation.data,&info,sizeof(info));
    require(info.Protect==PAGE_EXECUTE_READ,"gesture patch protection not restored");
    helpers.reset();
    VirtualQuery(reinterpret_cast<void*>(helper_target),&helper_info,sizeof(helper_info));
    require(helper_info.State==MEM_FREE,"unreleased helper allocation leaked");
}

void sample_loaded_check(const std::filesystem::path& path,const PreparedImage& prepared) {
    std::ifstream stream(path,std::ios::binary);
    require(stream.good(),"sample snapshot read failed");
    const std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(stream),std::istreambuf_iterator<char>()};
    const discovery::Image disk(bytes);
    discovery::Image loaded(std::span(bytes).first(prepared.header_size),[&](uintptr_t rva,std::span<uint8_t> out) {
        const auto* section=disk.section(rva,out.size());
        require(section!=nullptr,"sample snapshot escaped a PE section");
        std::fill(out.begin(),out.end(),uint8_t{0});
        const auto offset=rva-section->rva;
        if (offset<section->raw_size) {
            const auto count=std::min<size_t>(out.size(),section->raw_size-offset);
            const auto source=disk.view(rva,count);std::copy(source.begin(),source.end(),out.begin());
        }
    });
    const auto snapshot=resolve(loaded);
    require(snapshot.size()==prepared.plan.size(),"sample file/loaded site counts differ");
    for (size_t i=0;i<snapshot.size();++i)
        require(snapshot[i].rva==prepared.plan[i].rva && snapshot[i].expected==prepared.plan[i].expected &&
                snapshot[i].offset==prepared.plan[i].offset && snapshot[i].replacement==prepared.plan[i].replacement &&
                snapshot[i].hook==prepared.plan[i].hook,"sample file/loaded plans differ");
}

int wmain(int argc,wchar_t** argv) {
    try {
        if (argc==2 && std::wstring_view(argv[1])==L"--child") return 71;
        if (argc==3 && (std::wstring_view(argv[1])==L"--sample" || std::wstring_view(argv[1])==L"--sample-7.2" || std::wstring_view(argv[1])==L"--sample-7.3" || std::wstring_view(argv[1])==L"--sample-7.3-cn" || std::wstring_view(argv[1])==L"--discover")) {
            PreparedImage image(argv[2]);
            const auto mode=std::wstring_view(argv[1]);
            if (mode==L"--sample" || mode==L"--sample-7.2") require(image.plan.size()==11,"legacy oracle requires eleven sites");
            if (mode==L"--sample-7.3") require(image.plan.size()==std::size(gi_fixture::sample73_rvas),"7.3 oracle requires twelve sites");
            if (mode==L"--sample-7.3-cn") require(image.plan.size()==std::size(gi_fixture::sample73_cn_rvas),"CN 7.3 oracle requires twelve sites");
            for (size_t i=0;i<image.plan.size();++i) {
                if (std::wstring_view(argv[1])==L"--sample")
                    require(image.plan[i].rva==gi_fixture::sample_rvas[i],"sample discovery differs from independent IDA oracle");
                if (std::wstring_view(argv[1])==L"--sample-7.2")
                    require(image.plan[i].rva==gi_fixture::sample72_rvas[i],"7.2 discovery differs from independent IDA oracle");
                if (mode==L"--sample-7.3")
                    require(image.plan[i].rva==gi_fixture::sample73_rvas[i],"7.3 discovery differs from independent IDA oracle");
                if (mode==L"--sample-7.3-cn")
                    require(image.plan[i].rva==gi_fixture::sample73_cn_rvas[i],"CN 7.3 discovery differs from independent IDA oracle");
                std::cout<<image.plan[i].name<<": 0x"<<std::hex<<image.plan[i].rva<<std::dec<<'\n';
            }
            sample_loaded_check(argv[2],image);
            std::cout<<"PASS: all "<<image.plan.size()<<" UI/joystick sample sites located; file/simulated-loaded plans agree (read-only). No game launched.\n";
            return 0;
        }
        require(argc==1,"usage: GITouchTests [--sample <7.1-exe> | --sample-7.2 <7.2-exe> | --sample-7.3 <7.3-exe> | --sample-7.3-cn <CN-7.3-exe> | --discover <exe>]");
        discovery_tests();revised_discovery_tests();execution_tests();revised_execution_tests();captured_refresh_execution_tests();
        child_tests();joystick_and_unmodified_gesture_tests();
        rejects([]{PreparedImage unsupported(module_path());},"unrelated executable accepted");
        std::cout<<"PASS: GI discovery, UI/joystick execution, unmodified gesture deltas and owned child lifecycle.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr<<error.what()<<'\n'; return 1; }
}
