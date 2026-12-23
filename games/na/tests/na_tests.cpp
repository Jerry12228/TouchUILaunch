#include "na_hooks.hpp"
#include "na_launch.hpp"
#include "game.hpp"
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

namespace na=touchui::na;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
template<class F> void rejects(F function,const char* why) {
    bool rejected{};try{function();}catch(const std::runtime_error&){rejected=true;}check(rejected,why);
}
// Deliberately different field layout. No client code executes in these tests.
struct Manager {int32_t input_mode=9;uintptr_t adapters=1;int32_t platform=2;unsigned refreshes{};};
Manager* current{};
unsigned setter_calls{},recompute_calls{},fault_notifications{};
bool refuse_write{},throw_cpp{},throw_native{},reenter{};
__declspec(noinline) void* fixture_getter(){return current;}
__declspec(noinline) void fixture_setter(void* object,int32_t key) {
    ++setter_calls;
    if(throw_cpp)throw std::runtime_error("owned setter exception");
    if(throw_native)RaiseException(EXCEPTION_ACCESS_VIOLATION,0,0,nullptr);
    auto self=static_cast<Manager*>(object);
    if(!refuse_write&&self&&self->platform!=key){self->platform=key;++self->refreshes;}
    if(reenter){auto getter=&fixture_getter;check(getter()==self,"reentry preserves manager result");}
}
__declspec(noinline) void fixture_recompute(void* object) {
    ++recompute_calls;fixture_setter(object,2);
}
__declspec(noinline) void foreign_setter(void* object,int32_t key) {
    if(object)static_cast<Manager*>(object)->platform=key+10;
}
na::Contract contract() {
    return {fixture_getter,fixture_recompute,fixture_setter,offsetof(Manager,platform),offsetof(Manager,adapters),1};
}
void reset(Manager& self) {
    current=&self;setter_calls=recompute_calls=fault_notifications=0;
    refuse_write=throw_cpp=throw_native=reenter=false;
}
void notified(DWORD)noexcept{++fault_notifications;}
bool catch_native_setter(na::Contract::Setter setter,void* self) {
    __try{setter(self,2);return false;}
    __except(EXCEPTION_EXECUTE_HANDLER){return true;}
}
void hook_tests() {
    Manager a;reset(a);a.adapters=0;
    na::Hooks hooks;hooks.install(contract(),GetCurrentThreadId(),notified);
    auto getter=&fixture_getter;auto setter=&fixture_setter;auto recompute=&fixture_recompute;
    check(getter()==&a&&a.platform==2&&!hooks.completed(),"wait for adapter initialization without retaining an object");
    a.adapters=1;reenter=true;
    check(getter()==&a&&a.platform==1&&hooks.completed()==1&&a.refreshes==1,"getter repairs through real setter and checks state");
    check(setter_calls==1&&a.input_mode==9,"single original call; input mode remains independent");
    getter();getter();
    check(setter_calls==1&&a.refreshes==1,"stable getter is idempotent");
    setter(&a,2);
    check(a.platform==1&&setter_calls==2&&a.refreshes==1,"game setter coerces candidate key without duplicate notifications");
    recompute(&a);
    check(a.platform==1&&recompute_calls==0,"inlined recomputation uses original setter instead of restoring PC key");
    reenter=false;
    std::thread other([&]{setter(&a,2);getter();recompute(&a);});other.join();
    check(a.platform==2&&recompute_calls==1,"foreign thread forwards original requests");
    getter();check(a.platform==1,"eligible game callback repairs later drift");
    Manager b;current=&b;getter();
    check(b.platform==1&&b.refreshes==1&&a.platform==1,"fresh manager instance is resolved each callback");
    rejects([&]{na::Hooks duplicate;duplicate.install(contract(),GetCurrentThreadId());},"reject duplicate owner");
    hooks.deactivate();setter(&b,2);
    check(b.platform==2,"deactivated callbacks forward original mode");
    hooks.remove_fixture();

    for(unsigned failure=0;failure<3;++failure) {
        Manager self;reset(self);
        na::Hooks failing;failing.install(contract(),GetCurrentThreadId(),notified);
        refuse_write=failure==0;throw_cpp=failure==1;throw_native=failure==2;
        check(getter()==&self,"repair failure preserves getter return");
        check(!failing.active()&&failing.fault()&&!failing.completed()&&fault_notifications==1,
            "failed readback/managed/native call never publishes completion");
        refuse_write=throw_cpp=throw_native=false;
        setter(&self,2);check(self.platform==2,"failed experiment leaves forwarding callbacks");
        failing.remove_fixture();
    }
    for(unsigned failure=0;failure<2;++failure) {
        Manager self;reset(self);
        na::Hooks failing;failing.install(contract(),GetCurrentThreadId(),notified);
        throw_cpp=failure==0;throw_native=failure==1;
        bool propagated{};
        if(throw_cpp)try{setter(&self,2);}catch(const std::runtime_error&){propagated=true;}
        else propagated=catch_native_setter(setter,&self);
        check(propagated&&!failing.active()&&!failing.completed()&&fault_notifications==1,
            "original game setter exceptions propagate without a false completion");
        throw_cpp=throw_native=false;failing.remove_fixture();
    }
    Manager invalid;reset(invalid);invalid.platform=44;
    na::Hooks rejecting;rejecting.install(contract(),GetCurrentThreadId(),notified);
    getter();check(!rejecting.active()&&!rejecting.completed()&&invalid.platform==44,"reject unexpected object state without writing it");
    rejecting.remove_fixture();
}
void rollback_tests() {
    check(MH_Initialize()==MH_OK,"create independent MinHook owner");
    void* trampoline{};
    check(MH_CreateHook(reinterpret_cast<void*>(&fixture_setter),reinterpret_cast<void*>(&foreign_setter),&trampoline)==MH_OK,
        "reserve foreign setter detour");
    na::Hooks failed;
    rejects([&]{failed.install(contract(),GetCurrentThreadId());},"third hook conflict rolls back earlier owned hooks");
    check(MH_RemoveHook(reinterpret_cast<void*>(&fixture_getter))==MH_ERROR_NOT_CREATED,"owned getter removed");
    check(MH_RemoveHook(reinterpret_cast<void*>(&fixture_recompute))==MH_ERROR_NOT_CREATED,"owned recompute removed");
    check(MH_EnableHook(reinterpret_cast<void*>(&fixture_setter))==MH_OK,"foreign owner and MinHook initialization preserved");
    Manager self;reset(self);fixture_setter(&self,2);
    check(self.platform==12,"foreign hook still executes");
    check(MH_DisableHook(reinterpret_cast<void*>(&fixture_setter))==MH_OK&&
        MH_RemoveHook(reinterpret_cast<void*>(&fixture_setter))==MH_OK&&MH_Uninitialize()==MH_OK,"foreign owner cleans up itself");
}
struct ProfileFixture {
    uint8_t* base{};
    ProfileFixture() {
        base=static_cast<uint8_t*>(VirtualAlloc(nullptr,na::sample_image_size,MEM_RESERVE,PAGE_NOACCESS));
        check(base!=nullptr,"reserve relocated profile fixture");
        check(VirtualAlloc(base,0x1000,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit fixture headers");
        auto dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);dos->e_magic=IMAGE_DOS_SIGNATURE;dos->e_lfanew=0x80;
        auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+0x80);
        nt->Signature=IMAGE_NT_SIGNATURE;nt->FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;
        nt->FileHeader.NumberOfSections=1;nt->FileHeader.SizeOfOptionalHeader=sizeof(IMAGE_OPTIONAL_HEADER64);
        nt->FileHeader.TimeDateStamp=na::sample_timestamp;nt->OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        nt->OptionalHeader.SizeOfImage=na::sample_image_size;nt->OptionalHeader.SizeOfHeaders=0x1000;
        auto section=IMAGE_FIRST_SECTION(nt);section->VirtualAddress=0x1000;
        section->Misc.VirtualSize=na::sample_image_size-0x1000;
        section->Characteristics=IMAGE_SCN_MEM_READ|IMAGE_SCN_MEM_EXECUTE;
        for(const auto& anchor:na::anchors) {
            auto page=base+(anchor.rva&~0xfffu);
            check(VirtualAlloc(page,0x1000,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"commit anchor page");
            const auto bytes=na::anchor_bytes(anchor.bytes);std::memcpy(base+anchor.rva,bytes.data(),bytes.size());
            protect(page,PAGE_EXECUTE_READ);
        }
    }
    ~ProfileFixture(){if(base)VirtualFree(base,0,MEM_RELEASE);}
    static void protect(void* page,DWORD value) {
        DWORD old{};check(VirtualProtect(page,0x1000,value,&old)!=FALSE,"change owned fixture protection");
    }
    HMODULE module()const{return reinterpret_cast<HMODULE>(base);}
};
void profile_tests() {
    ProfileFixture f;const auto result=na::bind(f.module());
    check(reinterpret_cast<uintptr_t>(result.setter)==reinterpret_cast<uintptr_t>(f.base)+na::anchors[2].rva,
        "relocate validated RVA to current module base");
    auto nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(f.base+0x80);
    ++nt->FileHeader.TimeDateStamp;rejects([&]{na::bind(f.module());},"reject different module identity");--nt->FileHeader.TimeDateStamp;
    auto section=IMAGE_FIRST_SECTION(nt);section->Characteristics|=IMAGE_SCN_MEM_WRITE;
    rejects([&]{na::bind(f.module());},"reject writable code section");section->Characteristics&=~IMAGE_SCN_MEM_WRITE;
    for(const auto& anchor:na::anchors) {
        auto page=f.base+(anchor.rva&~0xfffu);ProfileFixture::protect(page,PAGE_READWRITE);
        rejects([&]{na::bind(f.module());},"reject non-executable live entry");
        f.base[anchor.rva]^=1;ProfileFixture::protect(page,PAGE_EXECUTE_READ);
        rejects([&]{na::bind(f.module());},"every code anchor is required before hooks");
        ProfileFixture::protect(page,PAGE_READWRITE);f.base[anchor.rva]^=1;ProfileFixture::protect(page,PAGE_EXECUTE_READ);
    }
    check(na::bind(f.module()).candidate_mobile==1,"restored fixture passes profile validation");
}
void coordination_tests() {
    Handle process(CreateEventW(nullptr,TRUE,FALSE,nullptr));
    Handle ready(CreateEventW(nullptr,TRUE,TRUE,nullptr)),failed(CreateEventW(nullptr,TRUE,TRUE,nullptr));
    check(process.value&&ready.value&&failed.value,"create wait-set fixture handles");
    rejects([&]{na::wait_ready(process,ready,failed,0);},"failure takes precedence over simultaneous Ready");
    ResetEvent(failed);na::wait_ready(process,ready,failed,0);
    ResetEvent(ready);rejects([&]{na::wait_ready(process,ready,failed,0);},"timeout is not readiness");
    check(game::parse(L"--NA")==game::Kind::NA&&game::accepts(game::Kind::NA,L"C:/Fixture/NexusAnima.exe")&&
        !game::accepts(game::Kind::NA,L"C:/Fixture/PetitPlanet.exe"),"NA selection has an exclusive executable identity");
}
void external_sample(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary);
    check(input.good(),"open explicitly supplied sample read-only");
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    check(bytes.size()>sizeof(IMAGE_DOS_HEADER),"sample headers exist");
    IMAGE_DOS_HEADER dos{};std::memcpy(&dos,bytes.data(),sizeof(dos));
    check(dos.e_lfanew>0&&size_t(dos.e_lfanew)+sizeof(IMAGE_NT_HEADERS64)<=bytes.size(),"sample NT header bounds");
    IMAGE_NT_HEADERS64 nt{};std::memcpy(&nt,bytes.data()+dos.e_lfanew,sizeof(nt));
    check(nt.FileHeader.TimeDateStamp==na::sample_timestamp&&nt.OptionalHeader.SizeOfImage==na::sample_image_size,"sample PE identity");
    const auto table=size_t(dos.e_lfanew)+24+nt.FileHeader.SizeOfOptionalHeader;
    check(table+size_t(nt.FileHeader.NumberOfSections)*sizeof(IMAGE_SECTION_HEADER)<=bytes.size(),"sample section bounds");
    for(const auto& anchor:na::anchors) {
        unsigned matches{};const auto expected=na::anchor_bytes(anchor.bytes);
        for(unsigned i=0;i<nt.FileHeader.NumberOfSections;++i) {
            IMAGE_SECTION_HEADER s{};std::memcpy(&s,bytes.data()+table+i*sizeof(s),sizeof(s));
            if(anchor.rva<s.VirtualAddress||uint64_t(anchor.rva)+expected.size()>uint64_t(s.VirtualAddress)+s.SizeOfRawData)continue;
            const auto raw=uint64_t(s.PointerToRawData)+anchor.rva-s.VirtualAddress;
            check(raw+expected.size()<=bytes.size(),"sample anchor raw bounds");
            check(std::equal(expected.begin(),expected.end(),bytes.begin()+raw),"production anchor matches preserved sample");++matches;
        }
        check(matches==1,"sample anchor has one file mapping");
    }
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3&&std::wstring_view(argv[1])==L"--sample")external_sample(argv[2]);
        else {check(argc==1,"test arguments");profile_tests();hook_tests();rollback_tests();coordination_tests();}
        std::cout<<"PASS: "<<checks<<" NA checks\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
}
