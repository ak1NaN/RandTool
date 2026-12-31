#pragma once
#include "REStyle.hpp"

namespace sml {
constexpr unsigned width=528,height=reui::canvasHeight;

namespace zoom {
constexpr int normal=150;
constexpr bool supported(int percent)noexcept{
    for(int z:reui::zoomValues)if(z==percent)return true;
    return false;
}
static_assert(supported(normal));
}

// Only the menu selects a zoom level. The host view uses logical points
// while the drawing and hit targets stay on the unscaled canvas.
struct ZoomLink {
    void* token=nullptr;
    void (*select)(void*,int percent)=nullptr;
};
}
