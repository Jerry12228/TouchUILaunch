#include <Windows.h>
#include <cstdint>
#include <cstring>

// Owned fixture only. No game binary is loaded by the default tests.
extern "C" {
__declspec(dllexport) DWORD* PPFixtureTLSHolder{};
__declspec(dllexport) unsigned PPFixtureWrites{};
void PPFixtureFieldGetValue(void* object,void* field,void* output) {
    const auto* layout=static_cast<const uint32_t*>(field);
    std::memcpy(output,static_cast<const uint8_t*>(object)+layout[0],layout[1]);
}
void PPFixtureStaticGetValue(void* field,void* output) {
    std::memcpy(output,field,sizeof(int32_t));
}
void PPFixtureFieldSetValue(void* object,void* field,void* value) {
    ++PPFixtureWrites;const auto* layout=static_cast<const uint32_t*>(field);
    std::memcpy(static_cast<uint8_t*>(object)+layout[0],value,layout[1]);
}
void PPFixtureFieldWriteTrap(void*,void*,void*){++PPFixtureWrites;}
void* PPFixtureObjectGetClass(void* object){return *static_cast<void**>(object);}
}
#pragma comment(linker,"/export:il2cpp_get_api_table")
