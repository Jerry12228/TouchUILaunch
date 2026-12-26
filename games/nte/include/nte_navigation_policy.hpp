#pragma once
#include <cstdint>

#ifndef TOUCHUI_NTE_FORCE_TOUCH_NAVIGATION
#define TOUCHUI_NTE_FORCE_TOUCH_NAVIGATION 1
#endif

namespace touchui::nte {
enum class NavigationPolicy {ForceTouch,PreserveRequest};
inline constexpr NavigationPolicy build_navigation_policy=TOUCHUI_NTE_FORCE_TOUCH_NAVIGATION?
    NavigationPolicy::ForceTouch:NavigationPolicy::PreserveRequest;
inline constexpr const char* navigation_policy_name(NavigationPolicy policy)noexcept {
    return policy==NavigationPolicy::ForceTouch?"force-touch":"preserve-game-request";
}
inline constexpr uint8_t forwarded_navigation_type(NavigationPolicy policy,uint8_t requested)noexcept {
    return policy==NavigationPolicy::ForceTouch?2:requested;
}
}
