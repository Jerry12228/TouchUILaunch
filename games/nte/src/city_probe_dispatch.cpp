#include "nte_city_skill.hpp"

extern "C" bool nte_native_mobile_dispatch(const touchui::nte::city_skill::NativeRegisters* registers)noexcept {
    return touchui::nte::city_skill::native_mobile_probe(*registers);
}
